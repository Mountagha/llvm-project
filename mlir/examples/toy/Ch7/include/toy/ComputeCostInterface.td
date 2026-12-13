//===- ComputeCostInterface.td - Compute Cost interface Interface -*- tablegen -==//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Defines the operations of the Compute Cost Op Interface.
//
//===---------------------------------------------------------------

#ifndef TOY_COMPUTE_COST_INTERFACE
#define TOY_COMPUTE_COST_INTERFACE

include "mlir/IR/OpBase.td"

def ComputeCostInterface
    : OpInterface<"ComputeCostInterface"> {
    let cppNamespace = "::mlir::toy";

    let description = [{
        Interface for operations that can estimate their
        floating-point computational cost.
    }];

    let methods = [
        InterfaceMethod<
            /*description=*/[{
                Returns the estimated number of floating point
                operations, or -1 if the cost if unknown.
            }],
            /*retTy=*/"int64_t",
            /*methodName=*/"estimateFLOPs",
            /*args=*/(ins)
        >
    ];
}

#endif // TOY_COMPUTE_COST_INTERFACE