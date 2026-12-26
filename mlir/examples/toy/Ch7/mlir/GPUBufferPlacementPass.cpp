//===- GPUBufferPlacementPass.cpp - MLIR GPU lowering passes --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements a pass to orchestrates buffers placement and memory transfers
// between host and device.
// Concretely
// 0. Initialize GPU async dependency (gpu.wait async)

// 1. Allocate GPU memory for input
// 2. Copy %args (host) → GPU memory
// 3. Allocate GPU memory for output
// 4. Launch kernel using GPU memories
// 5. Copy result (GPU) → host memory
// 6. Deallocate GPU memories

// 7. Synchronize with the host (gpu.wait)
// 8. Return host result
// to device memory and manage 
//
//===---------

#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/Affine/IR/AffineOps.h"
#include "mlir/Dialect/Linalg/IR/Linalg.h"
#include "mlir/Dialect/GPU/IR/GPUDialect.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/Dialect/SCF/Transforms/TileUsingInterface.h"
#include "mlir/Dialect/SCF/Transforms/Transforms.h"
#include "mlir/Dialect/Linalg/Transforms/Transforms.h"
#include "mlir/Dialect/Vector/IR/VectorOps.h"
#include "mlir/Dialect/Linalg/Transforms/TilingInterfaceImpl.h"
#include "mlir/Interfaces/TilingInterface.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Transforms/GreedyPatternRewriteDriver.h"
#include "mlir/Interfaces/SideEffectInterfaces.h"
#include "mlir/Analysis/AliasAnalysis.h"
#include "mlir/Pass/Pass.h"
#include "toy/Dialect.h"
#include "toy/Passes.h"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/raw_ostream.h"

using namespace mlir;

namespace {

struct GPUBufferPlacementPass
    : public PassWrapper<GPUBufferPlacementPass, OperationPass<ModuleOp>> {
        MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(GPUBufferPlacementPass)
    StringRef getArgument() const override { return "toy-buffer-placement"; }
    StringRef getDescription() const override {
        return "allocate and place buffers to host and device.";
    }

    void getDependentDialects(DialectRegistry &registry) const override {
        registry.insert<mlir::gpu::GPUDialect>();
    }

    void runOnOperation() final;
};

void GPUBufferPlacementPass::runOnOperation() {
    
    ModuleOp moduleOp = getOperation();
    MLIRContext *ctx = &getContext();
    SmallVector<gpu::LaunchFuncOp> launcFuncOps;

    moduleOp.walk([&](gpu::LaunchFuncOp op) {
        launcFuncOps.push_back(op);
    });

    for (gpu::LaunchFuncOp funcLaunchOp : launcFuncOps) {

    }
}

} // namespace.