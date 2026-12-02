# Bufferization pass ordering

December 1, 2026 — MLIR Toy Ch7 extension, `map_tile_64.mlir`, 64×64 f64 elementwise multiplication by 2.

## Investigation

Initial pass timing: OneShotBufferizePass took 85.5110 s out of 85.5379 s (99.97%); vector optimization took 11.5 ms. Unrolling a 32×32 tile into 1×4 vectors creates 256 tensor transfer writes, each returning a tensor SSA value. The hypothesis was that this expanded graph makes alias and read-after-write analysis expensive. The exact internal hotspot was not profiled.

## Intervention

Before: Toy → Linalg → tiling → peeling → vectorization → unrolling → bufferization.

After: Toy → Linalg → tiling → peeling → vectorization → bufferization → unrolling.

Cleanup passes omitted in the pipeline sketches. Bufferization is module-level with function boundary conversion enabled. Create a new nested func.func pass manager after bufferization; reusing the earlier manager would schedule unrolling before it.

## Results

Reported OneShotBufferizePass wall times:

| Tile | Original tensor writes per static tile | Before (s) | After (s) | Approx. speedup |
|---|---:|---:|---:|---:|
| 4×8 | 8 | 0.0014 | 0.0006 | 2.3× |
| 8×8 | 16 | 0.0045 | 0.0006 | 7.5× |
| 16×16 | 64 | 0.3644 | 0.0004 | 911× |
| 32×32 | 256 | 86.6157 | 0.0004 | 216,539× |

The 32×32 case improved by approximately 99.9995%. Ratios use rounded single-run timings. The last two original measurements suggest near-quartic empirical scaling, not a proven algorithmic complexity bound. The reordered pipeline through bufferization took 0.0024 s total; it excludes post-bufferization unrolling, so total pipeline speedup is not established.

## Reproduction

From the LLVM build directory, with timing enabled in the driver:

```bash
for tile in 4,8 8,8 16,16 32,32; do
  ./bin/toyc-ch7 -x=mlir -emit=toy-oneshot-bufferize \
    -tile-sizes="$tile" \
    ../mlir/examples/toy/Ch7/tests/lowering/tiling/map_tile_64.mlir \
    > /dev/null 2> "timing-${tile}.log"
  grep 'OneShotBufferizePass' "timing-${tile}.log"
done
```

Run on both pipeline revisions. Use `-emit=toy-vector-opt` to measure the complete reordered pipeline. Record LLVM commit, local changes, CPU model, build type, assertions and repeated-run statistics before publication; these metadata were not supplied.

## IR and conclusion

The reordered output has one aligned allocation, two SCF loops, input/output memref subviews and one large vector read/multiply/write sequence per tile body. Tensor operations and loop-carried tensors disappear. The initial reordered output contained a redundant `memref.copy %subview_1, %subview_1`; the follow-up experiment below eliminates it.

Preserving compact tensor IR until bufferization removes the observed bottleneck without reducing tile size. Exact internal cause, numerical correctness and generated-code performance remain unverified. Next: verify post-bufferization unrolling, lower to LLVM, execute against a reference and inspect assembly.

## Follow-up: eliminating the redundant memref self-copy

### Observation and isolated reproduction

The initial reordered pipeline emitted the following operation inside the tiled loop body, immediately after the vector transfer write:

```mlir
memref.copy %subview_1, %subview_1
    : memref<32x32xf64, strided<[64, 1], offset: ?>>
    to memref<32x32xf64, strided<[64, 1], offset: ?>>
```

The source and destination are the same SSA value. The vector transfer write has already updated the destination subview in place.

To establish whether the local MLIR checkout supports self-copy elimination independently of the Toy pipeline, create `self_copy.mlir`:

```mlir
module {
  func.func @self_copy(%arg0: memref<32x32xf64>) {
    memref.copy %arg0, %arg0
        : memref<32x32xf64> to memref<32x32xf64>
    return
  }
}
```

Run:

```bash
./bin/mlir-opt self_copy.mlir -canonicalize
```

Observed output:

```mlir
module {
  func.func @self_copy(%arg0: memref<32x32xf64>) {
    return
  }
}
```

### Source-code confirmation

Inspection of the local MLIR source confirmed the existing MemRef canonicalization pattern:

```cpp
/// Fold memref.copy(%x, %x).
struct FoldSelfCopy : public OpRewritePattern<CopyOp> {
  using OpRewritePattern<CopyOp>::OpRewritePattern;

  LogicalResult matchAndRewrite(CopyOp copyOp,
                                PatternRewriter &rewriter) const override {
    if (copyOp.getSource() != copyOp.getTarget())
      return failure();

    rewriter.eraseOp(copyOp);
    return success();
  }
};
```

Despite its name, this is a rewrite pattern, not an operation `fold()` hook. It belongs to MemRef canonicalization rather than One-Shot Bufferization itself. It checks SSA identity, not type equality or general memory aliasing. No custom pass is needed.

### Hypothesis: optimization enabling

Bufferizing `tensor.insert_slice` may introduce a copy between two distinct but equivalent subviews. CSE can merge those subviews, exposing a self-copy that the earlier canonicalizer could not recognize. A second canonicalizer can then apply `FoldSelfCopy`.

```text
copy %a, %b  ->  CSE  ->  copy %a, %a  ->  canonicalize  ->  erased
```

This intermediate sequence is a hypothesis, not a verified pass-by-pass trace. The isolated canonicalization test, source inspection and final elimination are verified. To establish the exact origin and intermediate sequence, inspect `-mlir-print-ir-after-all` with threading disabled.

### Intervention

Keep the additional canonicalizer localized to the bufferization pipeline:

```cpp
static void buildBufferizationPipeline(mlir::OpPassManager &pm) {
  mlir::bufferization::OneShotBufferizePassOptions opts;
  opts.bufferizeFunctionBoundaries = true;
  opts.allowUnknownOps = false;

  pm.addPass(mlir::bufferization::createEmptyTensorToAllocTensorPass());
  pm.addPass(mlir::bufferization::createOneShotBufferizePass(opts));
  addCleanupPasses(pm); // Canonicalizer, then CSE.
  pm.addPass(mlir::createCanonicalizerPass());
}
```

Canonicalization reaching a fixed point with respect to its own patterns does not imply that it remains at a fixed point after another transformation changes the IR. CSE can enable new canonicalization opportunities.

### Final measurements

After rebuilding with `ninja -j6 toyc-ch7`, the same four tile-size experiments produced:

| Tile | Original (s) | Reordered (s) | Reordered + extra canonicalizer (s) | Approx. original/final speedup |
|---|---:|---:|---:|---:|
| 4×8 | 0.0014 | 0.0006 | 0.0005 | 2.8× |
| 8×8 | 0.0045 | 0.0006 | 0.0005 | 9× |
| 16×16 | 0.3644 | 0.0004 | 0.0005 | 728.8× |
| 32×32 | 86.6157 | 0.0004 | 0.0005 | 173,231× |

For the final 32×32 run, total reported pass execution time was 0.0026 s, OneShotBufferizePass took 0.0005 s (17.4% of the total), and the additional canonicalizer took 0.0001 s (4.2%). These are rounded single-run measurements; the small differences between sub-millisecond runs should not be interpreted as statistically significant. The large original-to-final speedup is attributable primarily to moving bufferization before unrolling, not to the additional canonicalizer.

### Final generated IR (32×32 tile)

```mlir
module {
  func.func @map_64(%arg0: memref<64x64xf64, strided<[?, ?], offset: ?>>) -> memref<64x64xf64> {
    %cst = arith.constant dense<2.000000e+00> : vector<32x32xf64>
    %cst_0 = arith.constant 0.000000e+00 : f64
    %c32 = arith.constant 32 : index
    %c64 = arith.constant 64 : index
    %c0 = arith.constant 0 : index
    %alloc = memref.alloc() {alignment = 64 : i64} : memref<64x64xf64>
    scf.for %arg1 = %c0 to %c64 step %c32 {
      scf.for %arg2 = %c0 to %c64 step %c32 {
        %subview = memref.subview %arg0[%arg1, %arg2] [32, 32] [1, 1] : memref<64x64xf64, strided<[?, ?], offset: ?>> to memref<32x32xf64, strided<[?, ?], offset: ?>>
        %subview_1 = memref.subview %alloc[%arg1, %arg2] [32, 32] [1, 1] : memref<64x64xf64> to memref<32x32xf64, strided<[64, 1], offset: ?>>
        %0 = vector.transfer_read %subview[%c0, %c0], %cst_0 {in_bounds = [true, true]} : memref<32x32xf64, strided<[?, ?], offset: ?>>, vector<32x32xf64>
        %1 = arith.mulf %0, %cst : vector<32x32xf64>
        vector.transfer_write %1, %subview_1[%c0, %c0] {in_bounds = [true, true]} : vector<32x32xf64>, memref<32x32xf64, strided<[64, 1], offset: ?>>
      }
    }
    return %alloc : memref<64x64xf64>
  }
}
```

Structural results: one aligned output allocation, two nested loops, two subviews, one compact vector read/multiply/write sequence per tile body, no tensor operations, no loop-carried tensors, and no `memref.copy` operations.

### Regression testing and remaining work

Add a dedicated FileCheck test using the existing `map_tile_64.mlir` input and `--implicit-check-not=memref.copy --implicit-check-not=tensor.`. Check the memref function signature, allocation, loops, subviews, vector operations and return. This is a proposed regression test, not yet executed.

The bufferization milestone is structurally complete for this map case. The full reordered pipeline including post-bufferization vector unrolling, numerical correctness, allocation ownership/deallocation and native execution remain to be validated. The timing measurements do not establish generated-kernel performance.

### Engineering takeaway

Pass ordering affects both compilation cost and optimization coverage. Keeping the tensor representation compact until bufferization avoids expensive analysis of expanded SSA chains; running canonicalization after CSE eliminates newly exposed redundancies. Both improvements reuse existing MLIR infrastructure without introducing custom transformations.
