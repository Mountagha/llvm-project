# Vector unrolling and register pressure

December 2, 2026 — MLIR Toy Ch7 extension, CPU code generation.

**Status:** baseline assembly investigation complete; tile-size sweep, runtime correctness and performance measurements pending.

## 1. Objective

Determine whether fully unrolling a large logical vector into hardware-width vectors produces efficient native code, and whether LLVM's O3 optimization pipeline can recover from excessive register pressure introduced by MLIR transformations.

This follows [the bufferization pass-ordering experiment](bufferization-pass-ordering.md), which moved OneShotBufferize before vector unrolling to avoid expensive analysis of expanded tensor SSA chains. That change improved compilation time, but did not address the quality of the generated machine code.

## 2. Workload and baseline

Input: `map_tile_64.mlir`, function `map_64`, an all-parallel `linalg.generic` with identity indexing maps and scalar multiplication by 2.0.

```cpp
for (int i = 0; i < 64; ++i)
    for (int j = 0; j < 64; ++j)
        output[i][j] = input[i][j] * 2.0;
```

- Shape: 64×64 f64, contiguous row-major layout.
- Tile: 32×32, four tiles per invocation.
- Native vector width: four doubles (256 bits).
- Target register model: x86-64 AVX, 16 architectural YMM registers.
- Output: newly allocated, 64-byte-aligned buffer.

Pipeline (cleanup passes omitted):

```text
Linalg → tiling → peeling → vectorization → OneShotBufferize
       → vector unrolling → vector transfer lowering
       → LLVM dialect → LLVM IR → x86 assembly
```

Baseline artifacts: `map_tile_64.mlir`, `map_llvm.mlir`, `map.ll`, `map_opt.ll`, `map.s`, `map_opt.s`. The optimized variant includes the LLVM IR O3 pipeline. Exact LLVM revision, CPU model, build configuration and original command-line flags should be recorded before publishing reproducibility claims.

## 3. Mechanism: operation-major unrolling

A 32×32 logical vector contains 1024 doubles. Unrolling to four-lane vectors creates 256 chunks per tile. The vector unroll patterns rewrite individual operations, rather than scheduling an entire producer-consumer chain together.

Conceptual resulting order:

```mlir
%v0 = vector.load ...
%v1 = vector.load ...
// ... 256 loads
%r0 = arith.mulf %v0, %factor : vector<4xf64>
%r1 = arith.mulf %v1, %factor : vector<4xf64>
// ... 256 multiplications
vector.store %r0, ...
vector.store %r1, ...
// ... 256 stores
```

The transfer-read unroll pattern constructs smaller reads and reconstructs the original logical vector using insert_strided_slice. Transfer-write unrolling extracts smaller chunks. Cleanup eliminates the intermediate reconstruction/extraction operations in this workload, but does not necessarily interleave the resulting loads, arithmetic and stores.

Immediately before the first multiplication in the illustrated grouped ordering, all 256 input chunks are live. Their interference graph contains a clique of 256 values. A 16-register target cannot accommodate that ordering without changing live ranges, spilling or otherwise transforming the computation.

An interleaved schedule has much shorter live ranges:

```mlir
%v0 = vector.load ...
%r0 = arith.mulf %v0, %factor : vector<4xf64>
vector.store %r0, ...
%v1 = vector.load ...
%r1 = arith.mulf %v1, %factor : vector<4xf64>
vector.store %r1, ...
```

Peak live chunk values in this strict interleaving are one, excluding constants, address operands and machine temporaries. A small batch of independent chunks may provide better instruction-level parallelism than strict one-at-a-time execution.

## 4. Observed results

Counts below were rechecked directly against the saved assembly and LLVM IR files. Assembly counts are static, not retired instruction counts or performance-counter measurements.

| Metric | map.s | map_opt.s |
|---|---:|---:|
| Assembly lines | 2,331 | 2,498 |
| Packed double additions (vaddpd) | 256 | 256 |
| 32-byte spill annotations | 241 | 241 |
| 32-byte reload annotations | 241 | 241 |
| 8-byte spill annotations | 250 | 321 |
| 8-byte reload annotations | 480 | 557 |
| Explicit stack reservation (bytes) | 9,720 | 10,056 |

| LLVM IR operation | map.ll | map_opt.ll |
|---|---:|---:|
| load <4 x double> | 256 | 256 |
| fmul <4 x double> | 256 | 256 |
| store <4 x double> | 256 | 256 |
| getelementptr | 512 | 512 |

O3 did not eliminate the expanded computation or vector spills. The optimized variant has more annotated integer spills/reloads and a larger stack reservation. These facts do not establish that it runs slower.

## 5. Assembly analysis

### Successful SIMD instruction selection

```asm
vmovupd (%r14,%r13,8), %ymm0
# intervening instructions omitted
vaddpd  %ymm0, %ymm0, %ymm0
```

The four-lane f64 vector survives lowering and uses a YMM register. Multiplication by two becomes packed addition to itself. `vmovups` elsewhere in the assembly moves raw bits and does not convert doubles to floats.

### Vector spilling

Actual excerpt from `map_opt.s`:

```asm
vmovups (%r14,%rbp,8), %ymm1
vmovups %ymm1, 2496(%rsp)   # 32-byte Spill
movq    2120(%rsp), %rbp
vmovups (%r14,%rbp,8), %ymm1
vmovups %ymm1, 2560(%rsp)   # 32-byte Spill
```

Instead of consuming each loaded vector promptly, the machine code stores many vectors to stack slots for later use. The 241 spills are consistent with 256 chunks and roughly 15 registers retaining values while another register handles temporary loads. This is an interpretation, not a reconstruction of the register allocator's exact decisions.

### Integer register pressure

```asm
leaq 4(%r13,%rbx), %rdx
movq %rdx, 2072(%rsp)       # 8-byte Spill
leaq 8(%r13,%rbx), %rdx
movq %rdx, 2080(%rsp)       # 8-byte Spill
```

For tile origin (i,j) and local coordinates (r,c), the element index is `64*(i+r)+j+c`. The byte address is `base + 8*index`. Fully expanding the tile creates hundreds of address expressions, many reused across input loads and output stores. Their extended live ranges create pressure on general-purpose registers as well as vector registers.

### Stack and allocation

```asm
subq $10056, %rsp
movl $32832, %edi
callq malloc@PLT
movq %rax, %rcx
addq $63, %rcx
andq $-64, %rcx
```

Nonconsecutive instructions shown together for clarity. The optimized function reserves about 9.82 KiB of stack space, excluding callee-saved pushes. The output matrix is separately allocated on the heap: 32768 bytes of data plus 64 bytes of alignment allowance. Alignment is computed as `(address + 63) & ~63`.

## 6. Estimated vector memory traffic

For one execution of the static 32×32 tile body:

| Traffic | Bytes |
|---|---:|
| Useful input reads | 8,192 |
| Useful output writes | 8,192 |
| Vector spills (241 × 32) | 7,712 |
| Vector reloads (241 × 32) | 7,712 |
| Total vector load/store traffic | 31,808 |

The additional 15,424 bytes represent approximately 94.1% more vector memory traffic than the useful 16,384 bytes. This estimate assumes each annotated vector spill/reload in the tile body executes once per tile. It excludes integer spills, write allocation, allocation overhead and cache effects. It is not a measurement of DRAM traffic; stack accesses may hit L1 cache.

The useful arithmetic intensity is only 1024 additions / 16384 bytes = 0.0625 FLOP/byte. Extra data movement is particularly undesirable for such a low-arithmetic-intensity kernel.

## 7. Interpretation and proposed intervention

The current pipeline conflates cache tile size, SIMD width and unrolling factor. Matmul can exploit reuse across rows, columns and reduction iterations; this standalone elementwise map consumes each input element once. A large fully unrolled two-dimensional tile is not necessarily appropriate for map.

First test smaller, operation-specific tiles while keeping native vector width fixed. If necessary, preserve loops during vector lowering instead of fully expanding the cache tile. Consider dependency-aware scheduling only after these simpler experiments.

Moving stores earlier is legal only when SSA dependencies and memory effects permit it. The fresh output allocation simplifies this workload, but a general scheduling transformation must account for aliasing and overlapping accesses.

## 8. Reproduction and next experiment

From the LLVM build directory, use the existing Toy driver to emit LLVM dialect for each tile size. The following commands illustrate the downstream stages; confirm the driver's current emission flag and original target options before comparing against the baseline.

```bash
./bin/mlir-translate --mlir-to-llvmir map_llvm.mlir -o map.ll
./bin/opt -passes='default<O3>' -S map.ll -o map_opt.ll
./bin/llc -O3 -mcpu=native map.ll -o map.s
./bin/llc -O3 -mcpu=native map_opt.ll -o map_opt.s
```

Keep LLVM revision, target flags, input, layout and optimization settings constant across the sweep. Save each tile's artifacts under distinct filenames.

```bash
for f in map*.s; do
    echo "===== $f ====="
    wc -l < "$f"
    for pattern in '32-byte.*Spill' '32-byte.*Reload' \
                   '8-byte.*Spill' '8-byte.*Reload' '^[[:space:]]+vaddpd'; do
        printf '%s: ' "$pattern"
        grep -Ec "$pattern" "$f" || true
    done
    grep -E 'subq.*%rsp' "$f" || true
done
```

Spill annotations are a convenient diagnostic, not a complete classification of all memory traffic. Inspect folded reloads and stack accesses if comparing different backend strategies.

### Tile-size sweep (pending)

| Tile | Four-lane chunks | Predicted pressure | Vector spills | Integer spills | Stack bytes | Runtime |
|---|---:|---|---:|---:|---:|---:|
| 1×4 | 1 | Minimal | — | — | — | — |
| 1×16 | 4 | Low | — | — | — | — |
| 1×32 | 8 | Low | — | — | — | — |
| 2×16 | 8 | Low | — | — | — | — |
| 4×8 | 8 | Low | — | — | — | — |
| 4×16 | 16 | Near capacity | — | — | — | — |
| 8×8 | 16 | Near capacity | — | — | — | — |
| 16×16 | 64 | High | — | — | — | — |
| 32×32 | 256 | Severe | 241 | 321 | 10,056 | — |

The populated row is the O3 baseline. Predictions assume grouped operation ordering; actual backend scheduling may differ. Compare code size and compile time too. Zero spills is a useful target, not proof of optimal performance.

### Reference kernel

For contiguous input and output, a compact SIMD loop is a useful comparison:

```cpp
for (int i = 0; i < 4096; i += 4) {
    auto v = vector_load(input + i);
    vector_store(output + i, v + v);
}
```

This is pseudocode, not an implemented Toy transformation. Compare a modest unroll factor (e.g. four or eight chunks) to balance loop overhead, ILP and register pressure. Flattening requires compatible contiguous layouts and elementwise semantics.

## 9. Validation and completion criteria

- Verify numerical results against a scalar reference, including negative values, zeros, random inputs and boundary tiles (e.g. 70×50).
- Respect the generated memref ABI and free the original allocated pointer, not the adjusted aligned pointer.
- Measure repeated execution with warmup; report median and variability. Separate allocation-inclusive latency from kernel-only timing where possible.
- Compare scalar, current 32×32 SIMD and smaller-tile SIMD baselines. Record compile time separately.
- Inspect assembly for spills, reloads, loop structure, SIMD width and code size. Optionally collect hardware counters for cycles, instructions and cache behavior.
- Select a map tiling/unrolling policy using measured performance, not spill counts alone.
- Record the exact toolchain revision, CPU, flags and benchmark harness.

## 10. Conclusion

The current compiler successfully generates native SIMD instructions, but fully expanding a 32×32 elementwise tile creates substantial register pressure. LLVM O3 preserves the 256-vector computation and does not eliminate the 241 vector spills. This demonstrates why high-level tiling and unrolling decisions must account for hardware resources and why vectorization alone is insufficient to guarantee efficient code.

The assembly establishes the existence of spilling. The proposed causal mechanism is supported by the expanded IR structure, but individual backend scheduling decisions have not been traced. Runtime correctness, execution speed, the best tile size and the benefit of alternative scheduling remain open experimental questions.
