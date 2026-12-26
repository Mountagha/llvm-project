//====- nvvmCustomPass.cpp - Attach attributes to gpu modules. --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements a simple pass to attach attributes to our gpu modules
// so that we can generate code compatible with our hardware.
//
//===----------------------------------------------------------------------===//

#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/GPU/IR/GPUDialect.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/LLVMIR/NVVMDialect.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Pass/Pass.h"
#include "toy/Passes.h"

#include "llvm/Support/raw_ostream.h"

using namespace mlir;

namespace {

    struct NVVMAttachAttributesPass
        : public PassWrapper<NVVMAttachAttributesPass, OperationPass<ModuleOp>> {
        MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(NVVMAttachAttributesPass)
        StringRef getArgument() const override { return "toy-nvvm-attach-target"; }
        StringRef getDescription() const override {
            return "attach attributes to gpu modules";
        }

        void getDependentDialects(DialectRegistry &registry) const override {
            registry.insert<
                gpu::GPUDialect,
                LLVM::LLVMDialect,
                NVVM::NVVMDialect>();
        }


        void runOnOperation() final;
    };
} // namespace.

static NVVM::NVVMTargetAttr
    makeNVVMTargetAttr(mlir::MLIRContext *ctx,
                        unsigned optLevel = 3,
                        llvm::StringRef triple = "nvptx64-nvidia-cuda",
                        llvm::StringRef chip = "sm_75",
                        llvm::StringRef features = "+ptx64",
                        bool verifyTarget = true)
{
    return mlir::NVVM::NVVMTargetAttr::get(
      ctx, optLevel, triple, chip, features,
      /*flags=*/mlir::DictionaryAttr{},
      /*linkFiles=*/mlir::ArrayAttr{},
      /*verifyTarget=*/verifyTarget);
}

static void attachNVVMTarget(mlir::gpu::GPUModuleOp gpuMod,
                            mlir::NVVM::NVVMTargetAttr targetAttr)
{
    mlir::Builder builder(gpuMod.getContext());
    llvm::SmallVector<mlir::Attribute> targets;

    if (auto existing = gpuMod.getTargetsAttr()) {
        for (mlir::Attribute attr: existing) {
            if (attr != targetAttr)
                targets.push_back(attr);
        }
    }

    targets.push_back(targetAttr);
    gpuMod.setTargetsAttr(builder.getArrayAttr(targets));
}

void NVVMAttachAttributesPass::runOnOperation() {
    auto moduleOp = getOperation();
    MLIRContext *ctx = &getContext();
   
    auto target = makeNVVMTargetAttr(
            ctx,
            /*optLevel*/3,
            "nvptx64-nvidia-cuda",
            "sm_75",
            "+ptx64"
        );

    moduleOp.walk([&](gpu::GPUModuleOp gpuMod) {

        attachNVVMTarget(gpuMod, target);
    });
}

std::unique_ptr<mlir::Pass> mlir::toy::createNVVMAttachAttributesPass() {
    return std::make_unique<NVVMAttachAttributesPass>();
}