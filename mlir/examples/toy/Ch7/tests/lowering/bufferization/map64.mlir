// RUN: toyc-ch7 -x=mlir -emit=toy-oneshot-bufferize -tile-sizes=32,32 %s 2>&1 | FileCheck %s --implicit-check-not=memref.copy --implicit-check-not=tensor.

// CHECK-LABEL: func.func @map_64
// CHECK-SAME: memref<64x64xf64

// CHECK: memref.alloc
// CHECK: scf.for
// CHECK: scf.for

// CHECK: memref.subview
// CHECK: memref.subview

// CHECK: vector.transfer_read
// CHECK-SAME: vector<32x32xf64>

// CHECK: arith.mulf
// CHECK-SAME: vector<32x32xf64>

// CHECK: vector.transfer_write
// CHECK-SAME: vector<32x32xf64>

// CHECK: return
// CHECK-SAME: memref<64x64xf64>

 module {
   func.func @map_64(
       %input: tensor<64x64xf64>
   ) -> tensor<64x64xf64> {
     %empty = tensor.empty() : tensor<64x64xf64>
     %result = linalg.generic {
       indexing_maps = [
         affine_map<(d0, d1) -> (d0, d1)>,
         affine_map<(d0, d1) -> (d0, d1)>
       ],
       iterator_types = ["parallel", "parallel"]
     }
     ins(%input : tensor<64x64xf64>)
     outs(%empty : tensor<64x64xf64>) {
     ^bb0(%in: f64, %out: f64):
       %two = arith.constant 2.0 : f64
       %value = arith.mulf %in, %two : f64
       linalg.yield %value : f64
     } -> tensor<64x64xf64>

     return %result : tensor<64x64xf64>
   }
 }
