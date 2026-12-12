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

        auto vectorized_op = linalg::vectorize(
            rewriter,
            op.getOperation()
        );
        
        if(failed(vectorized_op)) {
            op->emitError("failed to vectorize operation.");
            signalPassFailure();
            return;
        }

        rewriter.replaceOp(op, vectorized_op->replacements);

    }

}

std::unique_ptr<mlir::Pass> mlir::toy::createVectorizationPass() {
    return std::make_unique<VectorizePass>();
}

namespace {

    struct VectorOptimizationPass
        : public PassWrapper<VectorOptimizationPass, OperationPass<func::FuncOp>> {
        MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(VectorOptimizationPass)
        StringRef getArgument() const override { return "toy-vector-opt"; }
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


void VectorOptimizationPass::runOnOperation() {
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

std::unique_ptr<mlir::Pass> mlir::toy::createVectorOptimizationPass() {
    return std::make_unique<VectorOptimizationPass>();
}

namespace {

    struct VectorChainSchedulingPass
        : public PassWrapper<VectorChainSchedulingPass, OperationPass<func::FuncOp>> {
        MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(VectorChainSchedulingPass)
        StringRef getArgument() const override { return "toy-vector-chain-opt"; }
        StringRef getDescription() const override {
            return " A simple vector scheduling pass that moves ops around to minimize \
            register pressure.";
        }

        void getDependentDialects(DialectRegistry &registry) const override {
            registry.insert<
                vector::VectorDialect,
                arith::ArithDialect,
                tensor::TensorDialect,
                scf::SCFDialect,
                linalg::LinalgDialect>();
        }
        void runOnOperation() final;
    };
}

namespace {
static bool conflicsWithRead(
    mlir::Operation *candidateOp,
    mlir::Value readSrc,
    mlir::AliasAnalysis &aliasAnalysis
) {
    // check explicit deallocation on aliasing memref.
    if (auto deallocOp = llvm::dyn_cast<mlir::memref::DeallocOp>(candidateOp)) {
        if(!aliasAnalysis.alias(readSrc, deallocOp.getMemref()).isNo())
            return true;
    } else if (mlir::hasEffect<mlir::MemoryEffects::Free>(candidateOp)) {
        if (!aliasAnalysis.getModRef(candidateOp, readSrc).isNoModRef())
            return true;
    }

    // Check whether candidateOp modifies memory aliasing readSrc
    if (aliasAnalysis.getModRef(candidateOp, readSrc).isMod())
        return true;
    return false;
}

static bool canSinkRead(
    vector::TransferReadOp readOp,
    Operation *destination,
    AliasAnalysis &aliasAnalysis
) {
    // We only allow this for MemRefType.
    if (!isa<MemRefType>(readOp.getBase().getType()))
        return false;
    // Read and the op should be in the same block.
    if (readOp->getBlock() != destination->getBlock())
        return false;
    // Read must be before the destination op
    if (!readOp->isBeforeInBlock(destination))
        return false;

    // std::next so that we start at the op after readOp.
    auto itBegin = std::next(readOp->getIterator());
    auto itEnd = destination->getIterator();
    mlir::Value readSrc = readOp.getBase();

    for (auto &op : llvm::make_range(itBegin, itEnd)) {
        if (conflicsWithRead(&op, readSrc, aliasAnalysis))
            return false;

        // Explicitely walk nested regions/blocks if `op` has any.
        if (op.getNumRegions() > 0) {
            bool nestedConflict = false;
            op.walk([&](mlir::Operation *nestedOp) {
                if (nestedOp == &op)
                    return;
                if (conflicsWithRead(nestedOp, readSrc, aliasAnalysis)) {
                    nestedConflict = true;
                    return; // Note: WalkResult::interrupt() stops early if needed
                }
            });
            if (nestedConflict)
                return false;
        }
    }

    return true;
}
}

// Schedule each unrolled vector chain as (read -> compute -> write)
// to minimize live vector register pressure.
void VectorChainSchedulingPass::runOnOperation() {
    MLIRContext *ctx = &getContext();
    IRRewriter rewriter(ctx);
    func::FuncOp funcOp = getOperation();
    mlir::AliasAnalysis &aliasAnalysis = getAnalysis<mlir::AliasAnalysis>();

    funcOp.walk([&](mlir::scf::ForOp forOp) {
        mlir::Block *body = forOp.getBody();

        // Collect writes in original program order.
        mlir::SmallVector<mlir::vector::TransferWriteOp> writes;
        for (mlir::Operation &op: *body) {
            if (auto writeOp = llvm::dyn_cast<mlir::vector::TransferWriteOp>(&op)) {
                writes.push_back(writeOp);
            }
        }

        for (auto writeOp : writes) {
            // enforce that transfer operations are only use memref instead of tensors.
            if (!isa<MemRefType>(writeOp.getBase().getType()))
                continue;
            // Trace the vector value being stored (e.g. %1 = arith.mulf %0 %cst)
            mlir::Operation *computeOp = writeOp.getVector().getDefiningOp();
            if (!computeOp || computeOp->getBlock() != body || !computeOp->hasOneUse())
                continue;
            
            // ONly move pure operations so we don't reorder side-effecting ops
            if (!mlir::isPure(computeOp))
                continue;
            
            // Move computeOp right before writeOp.   
            rewriter.moveOpBefore(computeOp, writeOp);

            // Sink pure single-use operands (such as vector.transfer_read) right before computeOp.
            for (mlir::Value operand : computeOp->getOperands()) {
                mlir::Operation *defOp = operand.getDefiningOp();
                if (!defOp || defOp->getBlock() != body || !defOp->hasOneUse())
                    continue;

                // Safe to move vector.transfer_read when reading from a distinct buffer
                // (e.g %subview vs %subview_1) and indices are already defined above
                 
                if (auto readOp = llvm::dyn_cast<mlir::vector::TransferReadOp>(defOp)) {
                    // ensure that we can sink it
                    if (!canSinkRead(readOp, computeOp, aliasAnalysis))
                        continue;
                    // Ensure all operands of defOp dominate computeOp before moving.
                    bool operandsReady = llvm::all_of(defOp->getOperands(), [&](mlir::Value v) {
                        mlir::Operation *op = v.getDefiningOp();
                        return !op || op->getBlock() != body || op->isBeforeInBlock(computeOp);
                    });
                    if (operandsReady)
                        rewriter.moveOpBefore(defOp, computeOp);
                } 
            }
        }
    });
}

std::unique_ptr<mlir::Pass> mlir::toy::createVectorChainSchedulingPass() {
    return std::make_unique<VectorChainSchedulingPass>();
}

