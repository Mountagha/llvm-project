//===- ComputeCostAnalysis.cpp - Cost analysis ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements a Function level pass performing a comp
//
//===----------------------------------------------------------------------===//

#include "mlir/IR/BuiltinTypes.h"
#include "mlir/IR/Operation.h"
#include "mlir/IR/Types.h"
#include "mlir/Pass/Pass.h"
#include "mlir/Support/LLVM.h"
#include "mlir/Support/TypeID.h"
#include "toy/Dialect.h"
#include "toy/Passes.h"
#include "toy/ComputeCostInterface.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/DebugLog.h"
#include "llvm/Support/raw_ostream.h"
#include <memory>

#define DEBUG_TYPE "compute-cost"

using namespace mlir;
using namespace toy;

/// Include the auto-generated definitions for the compute cost interfaces interfaces.
#include "toy/ComputeCostInterface.cpp.inc"

namespace {

struct ComputeCostPass
    : public mlir::PassWrapper<ComputeCostPass, OperationPass<toy::FuncOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(ComputeCostPass)
  StringRef getArgument() const override { return "toy-compute-cost"; }

  void runOnOperation() override {
    auto f = getOperation();

    f.walk([&](mlir::Operation *op) {
        auto costInterface = dyn_cast<toy::ComputeCostInterface>(op);

        if (!costInterface)
            return;
        

        llvm::outs() << op->getName()
                    << " ->"
                    << costInterface.estimateFLOPs()
                    << " FLOPs\n";
    });
  }
};

} // namespace

/// Create a Shape Inference pass.
std::unique_ptr<mlir::Pass> mlir::toy::createCostAnalysisPass() {
  return std::make_unique<ComputeCostPass>();
}