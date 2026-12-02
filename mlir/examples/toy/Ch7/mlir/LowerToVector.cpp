//====- loopPeelingPass.cpp - Loop Peeling suited linalg ops. --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements a Lowering of vectorTransfers to vector.store/read
//
//===---------------------------------------------------------------

#include "toy/Dialect.h"
#include "toy/Passes.h"

#include "mlir/Dialect/Affine/IR/AffineOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/Linalg/IR/Linalg.h"
#include "mlir/Dialect/Linalg/Transforms/Transforms.h"
#include "mlir/Dialect/MemRef/Transforms/Passes.h"
#include "mlir/Dialect/MemRef/Transforms/Transforms.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/Dialect/SCF/Transforms/TileUsingInterface.h"
#include "mlir/Dialect/SCF/Transforms/Transforms.h"
#include "mlir/Dialect/Vector/IR/VectorOps.h"
#include "mlir/Dialect/Vector/Transforms/LoweringPatterns.h"
#include "mlir/Dialect/Vector/Transforms/VectorRewritePatterns.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Interfaces/TilingInterface.h"
#include "mlir/Pass/Pass.h"
#include "mlir/Transforms/GreedyPatternRewriteDriver.h"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/raw_ostream.h"

using namespace mlir;

namespace {

    struct LowerVectorTransfersPass
        : public PassWrapper<LowerVectorTransfersPass, OperationPass<func::FuncOp>> {
        MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(LowerVectorTransfersPass)
        StringRef getArgument() const override { return "toy-lower-vector"; }
        StringRef getDescription() const override {
            return "Lower vectors transfer/read/write to more hw friendly ops vector.store/read among others.";
        }

        void getDependentDialects(DialectRegistry &registry) const override {
            registry.insert<
                vector::VectorDialect,
                arith::ArithDialect,
                tensor::TensorDialect,
                linalg::LinalgDialect,
                scf::SCFDialect>();
        }
        void runOnOperation() final;
    };
} // namespace.

void LowerVectorTransfersPass::runOnOperation() {
    MLIRContext *ctx = &getContext();
    IRRewriter rewriter(ctx);
    func::FuncOp funcOp = getOperation();
    RewritePatternSet patterns(ctx);

    // 1. Fold memref.subview into vector.transfer_read/write indices
    memref::populateFoldMemRefAliasOpPatterns(patterns);

    // 2. Drop leading unit dims: vector<1x4xf64> -> vector<4xf64>
    vector::populateVectorTransferDropUnitDimsPatterns(patterns);
    vector::populateDropUnitDimWithShapeCastPatterns(patterns);

    // 3. Lower 1D contiguous transfers to vector.load / vector.store
    // Note: Will lower %subview_1 writes (stride 1). Will skip %arg0 reads
    // unless %arg0 has unit inner stride (`strided<[?, 1]>`).

    vector::populateVectorTransferLoweringPatterns(patterns, /*maxTransferRank=*/1);

    if (failed(applyPatternsGreedily(funcOp, std::move(patterns)))) {
        funcOp->emitError(
            "vector hw friendly lowering failed."
        );
        signalPassFailure();
        return;
    }
}

std::unique_ptr<mlir::Pass> mlir::toy::createLowerVectorTransfersPass() {
    return std::make_unique<LowerVectorTransfersPass>();
}