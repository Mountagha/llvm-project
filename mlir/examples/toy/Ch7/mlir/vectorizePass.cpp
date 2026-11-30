//====- vectorizePass.cpp - Vectorize linalg ops --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements a vectorization pass for the suited linalg ops.
//
//===----------------------------------------------------------------------===//

#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/Linalg/IR/Linalg.h"
#include "mlir/Dialect/Affine/IR/AffineOps.h"
#include "mlir/Dialect/Linalg/IR/Linalg.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/Dialect/SCF/Transforms/TileUsingInterface.h"
#include "mlir/Dialect/SCF/Transforms/Transforms.h"
#include "mlir/Dialect/Linalg/Transforms/Transforms.h"
#include "mlir/Dialect/Vector/IR/VectorOps.h"
#include "mlir/Dialect/Linalg/Transforms/TilingInterfaceImpl.h"
#include "mlir/Interfaces/TilingInterface.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Transforms/GreedyPatternRewriteDriver.h"
#include "mlir/Pass/Pass.h"
#include "toy/Dialect.h"
#include "toy/Passes.h"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/raw_ostream.h"

using namespace mlir;

namespace {

    struct VectorizePass
        : public PassWrapper<VectorizePass, OperationPass<func::FuncOp>> {
        MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(VectorizePass)
        StringRef getArgument() const override { return "toy-linalg-vectorize"; }
        StringRef getDescription() const override {
            return "Apply vectorization to linalg suitable ops";
        }

        void getDependentDialects(DialectRegistry &registry) const override {
            registry.insert<
                vector::VectorDialect,
                arith::ArithDialect,
                tensor::TensorDialect,
                linalg::LinalgDialect>();
        }
        void runOnOperation() final;
    };
} // namespace.

void VectorizePass::runOnOperation() {
    func::FuncOp funcOP = getOperation();
    MLIRContext *ctx = &getContext();
    IRRewriter rewriter(ctx);
    // Collect ops suited for vectorization. For now matmul/map

    SmallVector<linalg::LinalgOp, 2> toVectorize;
    funcOP.walk([&](linalg::LinalgOp op) {
        bool isMatmul = isa<linalg::MatmulOp>(op.getOperation());

        bool isMapLike = false;

        if (auto genericOp = dyn_cast<linalg::GenericOp>(op.getOperation())) {
            isMapLike = llvm::all_of(
                genericOp.getIteratorTypesArray(),
                [](utils::IteratorType type) {
                    return type == utils::IteratorType::parallel;
                }
            );
        }

        if (!isMatmul && !isMapLike) {
            return;
        }
        
        if (op.hasDynamicShape())
            // maybe later add masked vectorization.
            return;
        toVectorize.push_back(op);
    });

    for(linalg::LinalgOp op : toVectorize) {
        rewriter.setInsertionPoint(op);

        if(failed(linalg::vectorize(
            rewriter,
            op.getOperation()))) {
                op->emitError("failed to vectorize operation.");
                signalPassFailure();
                return;
        }

    }

}

std::unique_ptr<mlir::Pass> mlir::toy::createVectorizePass() {
    return std::make_unique<VectorizePass>();
}

namespace {

    struct VectorizeOptimizationPass
        : public PassWrapper<VectorizeOptimizationPass, OperationPass<func::FuncOp>> {
        MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(VectorizeOptimizationPass)
        StringRef getArgument() const override { return "vector-opt"; }
        StringRef getDescription() const override {
            return "Apply optimizations to already vectorize ops";
        }

        void getDependentDialects(DialectRegistry &registry) const override {
            registry.insert<
                vector::VectorDialect,
                arith::ArithDialect,
                tensor::TensorDialect,
                linalg::LinalgDialect>();
        }
        void runOnOperation() final;
    };
}
// extract the native shape computation method
static std::optional<mlir::SmallVector<int64_t>> getNativeShape(Operation *op) {
    VectorType vecType;
    if (auto writeOp = dyn_cast<vector::TransferWriteOp>(op)) {
        vecType = writeOp.getVectorType();
    } else if (auto readOp = dyn_cast<vector::TransferReadOp>(op)) {
        vecType = readOp.getVectorType();
    } else if (op->hasTrait<OpTrait::Elementwise>() && 
                op->getNumResults() == 1) {
        vecType = dyn_cast<VectorType>(
            op->getResult(0).getType()
        );
    }

    if (!vecType || vecType.getRank() == 0) 
        return std::nullopt;
    
    if (vecType.isScalable())
        return std::nullopt;
    
    // Currently only targeting f64 computations.
    if (!vecType.getElementType().isF64())
        return std::nullopt;
    
    constexpr int64_t nativeLanes = 4; // 256 bits for AVX2

    SmallVector<int64_t> nativeShape(
        vecType.getRank(), 1);
    
    int64_t innerDim = vecType.getShape().back();

    // Select a supported width that divides the innermost dimension.
    int64_t lanes = nativeLanes;

    while(innerDim % lanes != 0)
        lanes /= 2;
    nativeShape.back() = lanes;

    return nativeShape;
}


void VectorizeOptimizationPass::runOnOperation() {
    func::FuncOp funcOp = getOperation();
    MLIRContext *ctx = &getContext();
    mlir::RewritePatternSet patterns(ctx);

    vector::UnrollVectorOptions vectorOptions;
    vectorOptions.setNativeShapeFn(getNativeShape);

    mlir::vector::populateVectorUnrollPatterns(patterns, vectorOptions);

    // Apply greedily across the target region/op.
    if (failed(mlir::applyPatternsGreedily(funcOp, std::move(patterns)))) {
        funcOp->emitError("vector unrolling pattern application failed");
        signalPassFailure();
        return;
    }
}

std::unique_ptr<mlir::Pass> mlir::toy::createVectorizeOptimizationPass() {
    return std::make_unique<VectorizeOptimizationPass>();
}