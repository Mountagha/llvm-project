//===- toyc.cpp - The Toy Compiler ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the entry point for the Toy compiler.
//
//===----------------------------------------------------------------------===//

#include "mlir/Dialect/Func/Extensions/AllExtensions.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/Transforms/InlinerInterfaceImpl.h"
#include "toy/AST.h"
#include "toy/Dialect.h"
#include "toy/Lexer.h"
#include "toy/MLIRGen.h"
#include "toy/Parser.h"
#include "toy/Passes.h"
#include "toy/ComputeCostInterfaceImpl.h"

#include "mlir/Dialect/Affine/Transforms/Passes.h"
#include "mlir/Dialect/MemRef/Transforms/Passes.h"
#include "mlir/Dialect/Linalg/IR/Linalg.h"
#include "mlir/Dialect/Linalg/Passes.h"
#include "mlir/Dialect/LLVMIR/Transforms/Passes.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/Dialect/SCF/Transforms/Passes.h"
#include "mlir/Dialect/GPU/Transforms/Passes.h"
#include "mlir/Conversion/GPUToNVVM/GPUToNVVMPass.h"
#include "mlir/Conversion/SCFToGPU/SCFToGPUPass.h"
#include "mlir/Dialect/UB/IR/UBOps.h"

#include "mlir/Conversion/UBToLLVM/UBToLLVM.h"
#include "mlir/Conversion/MemRefToLLVM/MemRefToLLVM.h"
#include "mlir/Conversion/MathToLLVM/MathToLLVM.h"
#include "mlir/Conversion/ArithToLLVM/ArithToLLVM.h"
#include "mlir/Conversion/FuncToLLVM/ConvertFuncToLLVM.h"
#include "mlir/Conversion/ComplexToLLVM/ComplexToLLVM.h"
#include "mlir/Conversion/NVVMToLLVM/NVVMToLLVM.h"
#include "mlir/Conversion/VectorToLLVM/ConvertVectorToLLVM.h"

#include "mlir/ExecutionEngine/ExecutionEngine.h"
#include "mlir/ExecutionEngine/OptUtils.h"
#include "mlir/IR/AsmState.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/IR/Verifier.h"
#include "mlir/InitAllDialects.h"
#include "mlir/Parser/Parser.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Target/LLVMIR/Dialect/Builtin/BuiltinToLLVMIRTranslation.h"
#include "mlir/Target/LLVMIR/Dialect/LLVMIR/LLVMToLLVMIRTranslation.h"
#include "mlir/Target/LLVMIR/Export.h"
#include "mlir/Transforms/Passes.h"

#include "mlir/Conversion/AffineToStandard/AffineToStandard.h"
#include "mlir/Conversion/ArithToLLVM/ArithToLLVM.h"
#include "mlir/Conversion/ControlFlowToLLVM/ControlFlowToLLVM.h"
#include "mlir/Conversion/FuncToLLVM/ConvertFuncToLLVMPass.h"
#include "mlir/Conversion/MemRefToLLVM/MemRefToLLVM.h"
#include "mlir/Conversion/SCFToControlFlow/SCFToControlFlow.h"
#include "mlir/Conversion/VectorToLLVM/ConvertVectorToLLVMPass.h"
#include "mlir/Conversion/ReconcileUnrealizedCasts/ReconcileUnrealizedCasts.h"


#include "llvm/ADT/StringRef.h"
#include "llvm/ExecutionEngine/Orc/JITTargetMachineBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/ErrorOr.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"
#include <cassert>
#include <memory>
#include <string>
#include <system_error>
#include <utility>

/// For bufferization. Later extract.
#include "mlir/Dialect/Bufferization/Transforms/Passes.h"
#include "mlir/Dialect/Bufferization/Transforms/OneShotAnalysis.h"

#include "mlir/Dialect/Arith/Transforms/BufferizableOpInterfaceImpl.h"
#include "mlir/Dialect/Bufferization/Transforms/FuncBufferizableOpInterfaceImpl.h"
#include "mlir/Dialect/Bufferization/Transforms/BufferizableOpInterfaceImpl.h"
#include "mlir/Dialect/Linalg/Transforms/BufferizableOpInterfaceImpl.h"
#include "mlir/Dialect/SCF/Transforms/BufferizableOpInterfaceImpl.h"
#include "mlir/Dialect/Tensor/Transforms/BufferizableOpInterfaceImpl.h"
#include "mlir/Dialect/Vector/Transforms/BufferizableOpInterfaceImpl.h"
#include "mlir/Dialect/SCF/IR/ValueBoundsOpInterfaceImpl.h"
#include "mlir/Dialect/Vector/Transforms/SubsetOpInterfaceImpl.h"

using namespace toy;
namespace cl = llvm::cl;

namespace {

enum class LinalgStage {
  Lowered,
  Tiled,
  Peeled,
  Vectorized,
  Bufferized,
  VectorOptimized,
  VectorChainOpt,
  VectorLowered,
  LLVMLowered
};



enum class GPUStage {
  LinalgLowered,
  Bufferized,
  parallelLoops,
  ParallelTiled,
  Mapped,
  Launch,
  OutLined,
  NVVMLowered,
  Binary
};

enum Action {
  None,
  DumpAST,
  DumpMLIR,
  DumpCost,
  DumpMLIRAffine,
  DumpMLIRLinalg,
  DumpLinalgTiled,
  DumpLinalgPeeled,
  DumpLinalgVectorized,
  DumpVectorOptimized,
  DumpVectorLowered,
  DumpVectorChainOpt,
  DumpLLVMLowered,
  DumpOneShotBufferized,
  DumpMLIRLLVM,
  DumpLLVMIR,
  RunJIT
};

} // namespace

static void registerToLLVMConversionInterfaces(
  mlir::DialectRegistry &registry
) {

  mlir::arith::registerConvertArithToLLVMInterface(registry);

  mlir::ub::registerConvertUBToLLVMInterface(registry);

  mlir::cf::registerConvertControlFlowToLLVMInterface(registry);

  // bothering they not put under the same namespace. 
  mlir::registerConvertMemRefToLLVMInterface(registry);

  mlir::registerConvertMathToLLVMInterface(registry);

  mlir::registerConvertFuncToLLVMInterface(registry);

  mlir::registerConvertComplexToLLVMInterface(registry);

  mlir::registerConvertNVVMToLLVMInterface(registry);

  mlir::vector::registerConvertVectorToLLVMInterface(registry);
    
}

static void registerBufferizationInterfaces(
  // Dialect like (arith, tensor, linalg, vector) implements BufferizableOpInterface
  // through external models. So we should register
  mlir::DialectRegistry &registry) {

  mlir::arith::
      registerBufferizableOpInterfaceExternalModels(registry);

  mlir::tensor::
      registerBufferizableOpInterfaceExternalModels(registry);

  mlir::linalg::
      registerBufferizableOpInterfaceExternalModels(registry);

  mlir::scf::
      registerBufferizableOpInterfaceExternalModels(registry);
  mlir::scf::
      registerValueBoundsOpInterfaceExternalModels(registry);

  mlir::vector::
      registerBufferizableOpInterfaceExternalModels(registry);
  
  // used by the one-shot bufferization to decide whether to perform
  // In-place Bufferization or out-of-place copy.
  mlir::vector::registerSubsetOpInterfaceExternalModels(registry);

  mlir::bufferization::func_ext::
      registerBufferizableOpInterfaceExternalModels(registry);
  
  mlir::bufferization::registerBufferizableOpInterfaceExternalModels(registry);
}

static void addCleanupPasses(
  mlir::OpPassManager &pm
) {
  pm.addPass(mlir::createCanonicalizerPass());
  pm.addPass(mlir::createCSEPass());
}

static void buildBufferizationPipeline(
  mlir::OpPassManager& pm
) {
  
  mlir::bufferization::OneShotBufferizePassOptions opts;

  opts.bufferizeFunctionBoundaries = true; // we want to convert tensors from signatures functions.
  opts.allowUnknownOps = false; // To avoid silent failing.
  opts.functionBoundaryTypeConversion =
    mlir::bufferization::LayoutMapOption::IdentityLayoutMap; // enforcing a static layout (contiguous buffer memory)

  pm.addPass(
    mlir::bufferization::createEmptyTensorToAllocTensorPass()
  );

  pm.addPass(mlir::createCanonicalizerPass());

  pm.addPass(
    mlir::bufferization::createOneShotBufferizePass(opts)
  );

  addCleanupPasses(pm);

  // Eliminate redundancies exposed by CSE,
  // including memref self-copies.
  pm.addPass(mlir::createCanonicalizerPass());
}

// Programmatically executing mlir-opt with the given options
/*
./bin/mlir-opt map_vector_lowered.mlir \
    --lower-affine \
    --convert-scf-to-cf \
    --convert-vector-to-llvm \
    --expand-strided-metadata \
    --finalize-memref-to-llvm \
    --convert-arith-to-llvm \
    --convert-func-to-llvm \
    --convert-cf-to-llvm \
    --reconcile-unrealized-casts \
    --canonicalize \
    --cse \
    -o map_llvm.mlir
*/

static void buildLLVMLoweringPipeline(
    mlir::OpPassManager &pm) {

    pm.addPass(mlir::createLowerAffinePass());

    pm.addPass(mlir::createSCFToControlFlowPass());

    pm.addPass(mlir::createConvertVectorToLLVMPass(
      mlir::ConvertVectorToLLVMPassOptions{}
    ));

    pm.addPass(mlir::memref::createExpandStridedMetadataPass());

    pm.addPass(mlir::createFinalizeMemRefToLLVMConversionPass());

    pm.addPass(mlir::createArithToLLVMConversionPass());

    pm.addPass(mlir::createConvertFuncToLLVMPass());

    pm.addPass(mlir::createConvertControlFlowToLLVMPass());

    pm.addPass(mlir::createReconcileUnrealizedCastsPass());

    addCleanupPasses(pm);
}

static void buildGPULoweringPipeline(
  mlir::OpPassManager &pm,
  GPUStage stage
) {

  pm.addPass(
    mlir::toy::createLowerToLinalgPass()
  );
  addCleanupPasses(pm);

  if (stage == GPUStage::LinalgLowered)
    return;
  
  buildBufferizationPipeline(pm);

  if (stage == GPUStage::Bufferized)
    return;

  pm.addPass(
    mlir::createConvertLinalgToParallelLoopsPass()
  );
  addCleanupPasses(pm);

  if (stage == GPUStage::parallelLoops)
    return;

  pm.addPass(
    mlir::createParallelLoopTilingPass(
      {8, 32},
      /*noMinMaxBounds*/true
    )
  );
  // addCleanupPasses(pm);
  if (stage == GPUStage::ParallelTiled)
    return;
  
  mlir::OpPassManager &funcPM = pm.nest<mlir::func::FuncOp>();

  mlir::GpuMapParallelLoopsPassOptions opts;
  opts.mappingPolicyStr = "innermost-first";
  funcPM.addPass(
    mlir::createGpuMapParallelLoopsPass(opts)
  );

  if (stage == GPUStage::Mapped)
    return;

  pm.addPass(
    mlir::createConvertParallelLoopToGpuPass()
  );

  addCleanupPasses(pm);

  if (stage == GPUStage::Launch)
    return;

  pm.addPass(
    mlir::createGpuKernelOutliningPass()
  );

  addCleanupPasses(pm);

  if (stage == GPUStage::OutLined)
    return;

  auto &gpuPM = pm.nest<mlir::gpu::GPUModuleOp>();

  gpuPM.addPass(
    mlir::createLowerAffinePass()
  );

  gpuPM.addPass(
    mlir::createConvertGpuOpsToNVVMOps()
  );

  addCleanupPasses(gpuPM);

  if (stage == GPUStage::NVVMLowered) 
    return;

  // ...
}

static void buildLinalgPipeline(
  mlir::OpPassManager &pm,
  LinalgStage stage,
  llvm::ArrayRef<int64_t> tileSizes) {
  
  // Stage 1: Toy -> Linalg.
  pm.addPass(
    mlir::toy::createLowerToLinalgPass()
  );

  if (stage == LinalgStage::Lowered)
    return;
  
  // Important: create the nested pipeline AFTER
  // the module-level lowerign pass.
  auto &funcPM = pm.nest<mlir::func::FuncOp>();

  // Stage 2: Tiling.
  funcPM.addPass(
    mlir::toy::createLinalgTilingPass(tileSizes)
  );

  if (stage == LinalgStage::Tiled)
    return;
  
  // Stage 3: loop peeling.
  addCleanupPasses(funcPM);

  funcPM.addPass(
    mlir::toy::createLoopPeelingPass()
  );

  addCleanupPasses(funcPM);

  if (stage == LinalgStage::Peeled)
    return;
  
  // Stage 4: Vectorization.
  funcPM.addPass(
    mlir::toy::createVectorizationPass()
  );

  addCleanupPasses(funcPM);

  if (stage == LinalgStage::Vectorized)
    return;
  
  // Stage 5: Module Level Bufferization.
  buildBufferizationPipeline(pm);

  if (stage == LinalgStage::Bufferized)
    return;
  
  // Stage 6: Post-bufferization vector optimization.
  auto &postBufferPM = pm.nest<mlir::func::FuncOp>();

  postBufferPM.addPass(
    mlir::toy::createVectorOptimizationPass()
  );

  addCleanupPasses(postBufferPM);

  if (stage == LinalgStage::VectorOptimized)
    return;

  postBufferPM.addPass(
    mlir::toy::createVectorChainSchedulingPass()
  );

  addCleanupPasses(postBufferPM);

  if (stage == LinalgStage::VectorChainOpt)
    return;

  postBufferPM.addPass(
    mlir::toy::createLowerVectorTransfersPass()
  );

  addCleanupPasses(postBufferPM);

  if (stage == LinalgStage::VectorLowered)
    return;

  buildLLVMLoweringPipeline(pm);
  addCleanupPasses(pm);
  if (stage == LinalgStage::LLVMLowered)
    return;
}

static void buildToyOptimizationPipeline(
  mlir::OpPassManager &pm
) {
  pm.addPass(mlir::createInlinerPass());

  auto &toyPM = pm.nest<mlir::toy::FuncOp>();

  toyPM.addPass(
    mlir::createCanonicalizerPass()
  );

  toyPM.addPass(
    mlir::toy::createShapeInferencePass()
  );

  addCleanupPasses(toyPM);
}

static void buildToyComputeCostPipeline(
  mlir::OpPassManager &pm
) {
  pm.addPass(mlir::createInlinerPass());

  auto &toyPM = pm.nest<mlir::toy::FuncOp>();
  toyPM.addPass(
    mlir::toy::createShapeInferencePass()
  );

  toyPM.addPass(
    mlir::toy::createCostAnalysisPass()
  );
  addCleanupPasses(toyPM);
}

static void buildAffinePipeline(
  mlir::OpPassManager &pm,
  bool enableOpt
) {

  pm.addPass(
    mlir::toy::createLowerToAffinePass()
  );

  auto &funcPM = pm.nest<mlir::func::FuncOp>();

  addCleanupPasses(funcPM);

  if (enableOpt) {
    funcPM.addPass(
      mlir::affine::createLoopFusionPass()
    );

    funcPM.addPass(
      mlir::affine::createAffineScalarReplacementPass()
    );
  }
}

static cl::opt<std::string> inputFilename(cl::Positional,
                                          cl::desc("<input toy file>"),
                                          cl::init("-"),
                                          cl::value_desc("filename"));

namespace {
enum InputType { Toy, MLIR };

enum class Target {
  CPU,
  GPU
};

} // namespace
static cl::opt<enum InputType> inputType(
    "x", cl::init(Toy), cl::desc("Decided the kind of output desired"),
    cl::values(clEnumValN(Toy, "toy", "load the input file as a Toy source.")),
    cl::values(clEnumValN(MLIR, "mlir",
                          "load the input file as an MLIR file")));

static cl::opt<enum Target> TargetType(
    "target", cl::init(Target::CPU), cl::desc("Decided the target device we are generating code for."),
    cl::values(clEnumValN(Target::CPU, "cpu", "Generate code for cpu device.")),
    cl::values(clEnumValN(Target::GPU, "gpu", "Generate code for gpu device.")));

 static cl::opt<enum GPUStage> gpuStage(
    "gpu-stage", cl::desc("Decide the level of gpu lowering."),
    cl::values(clEnumValN(GPUStage::LinalgLowered, "linalg", "Lower up to linalg dialect.")),
    cl::values(clEnumValN(GPUStage::Bufferized, "bufferize", "Lower up to bufferization")), 
    cl::values(clEnumValN(GPUStage::parallelLoops, "parallel-loops", "Lower up to Parallel loops")), 
    cl::values(clEnumValN(GPUStage::ParallelTiled, "parallel-tiled", "Lower up to Parallel loops tiling")), 
    cl::values(clEnumValN(GPUStage::Mapped, "mapped", "Lower up to gpu mapping")), 
    cl::values(clEnumValN(GPUStage::Launch, "launch", "Lower up to gpu launch.")),  // TODO: ugly description
    cl::values(clEnumValN(GPUStage::OutLined, "outlined", "Separate the host code and the devide code.")),
    cl::values(clEnumValN(GPUStage::NVVMLowered, "nvvm", "lower up to nvvm.")));
    

static cl::opt<enum Action> emitAction(
    "emit", cl::desc("Select the kind of output desired"),
    cl::values(clEnumValN(DumpAST, "ast", "output the AST dump")),
    cl::values(clEnumValN(DumpMLIR, "mlir", "output the MLIR dump")),
    cl::values(clEnumValN(DumpCost, "cost", "output the costs of ops")),
    cl::values(clEnumValN(DumpMLIRAffine, "mlir-affine",
                          "output the MLIR dump after affine lowering")),
    cl::values(clEnumValN(DumpMLIRLinalg, "toy-to-linalg",
                          "output the MLIR dump after linalg lowering")),
    cl::values(clEnumValN(DumpLinalgTiled, "toy-linalg-tile",
                          "output the MLIR dump after tiling linalg ops")),
    cl::values(clEnumValN(DumpLinalgPeeled, "toy-linalg-peeling",
                          "output the MLIR dump after peeling of loops for linalg")),
    cl::values(clEnumValN(DumpLinalgVectorized,  "toy-linalg-vectorize",
                          "output the MLIR dump after vectorizing linalg ops")),
    cl::values(clEnumValN(DumpVectorOptimized,  "toy-vector-opt",
                          "output the MLIR dump after vector optimization.")),
    cl::values(clEnumValN(DumpVectorLowered, "toy-lower-vector",
                          "output the MLIR dump after lowering vector to more hw friendly hw ops.")),
    cl::values(clEnumValN(DumpVectorChainOpt, "toy-vector-chain-opt",
                          "output the MLIR dump after vector ops have been scheduled.")),
    cl::values(clEnumValN(DumpOneShotBufferized,  "toy-oneshot-bufferize",
                          "output the MLIR dump after one shot bufferization.")),
    cl::values(clEnumValN(DumpLLVMLowered,  "toy-lower-llvm",
                          "output the MLIR dump after lowering all the way to llvm.")),
    cl::values(clEnumValN(DumpMLIRLLVM, "mlir-llvm",
                          "output the MLIR dump after llvm lowering")),
    cl::values(clEnumValN(DumpLLVMIR, "llvm", "output the LLVM IR dump")),
    cl::values(
        clEnumValN(RunJIT, "jit",
                   "JIT the code and run it by invoking the main function")));

static cl::opt<bool> enableOpt("opt", cl::desc("Enable optimizations"));
static cl::list<int64_t> tileSizes("tile-sizes",
                                  cl::desc("Tile sizes for matmul tiling (comma-separated)"),
                                  cl::CommaSeparated);


/// Returns a Toy AST resulting from parsing the file or a nullptr on error.
static std::unique_ptr<toy::ModuleAST>
parseInputFile(llvm::StringRef filename) {
  llvm::ErrorOr<std::unique_ptr<llvm::MemoryBuffer>> fileOrErr =
      llvm::MemoryBuffer::getFileOrSTDIN(filename);
  if (std::error_code ec = fileOrErr.getError()) {
    llvm::errs() << "Could not open input file: " << ec.message() << "\n";
    return nullptr;
  }
  auto buffer = fileOrErr.get()->getBuffer();
  LexerBuffer lexer(buffer.begin(), buffer.end(), std::string(filename));
  Parser parser(lexer);
  return parser.parseModule();
}

static int loadMLIR(mlir::MLIRContext &context,
                    mlir::OwningOpRef<mlir::ModuleOp> &module) {
  // Handle '.toy' input to the compiler.
  if (inputType != InputType::MLIR &&
      !llvm::StringRef(inputFilename).ends_with(".mlir")) {
    auto moduleAST = parseInputFile(inputFilename);
    if (!moduleAST)
      return 6;
    module = mlirGen(context, *moduleAST);
    return !module ? 1 : 0;
  }

  // Otherwise, the input is '.mlir'.
  llvm::ErrorOr<std::unique_ptr<llvm::MemoryBuffer>> fileOrErr =
      llvm::MemoryBuffer::getFileOrSTDIN(inputFilename);
  if (std::error_code ec = fileOrErr.getError()) {
    llvm::errs() << "Could not open input file: " << ec.message() << "\n";
    return -1;
  }

  // Parse the input mlir.
  llvm::SourceMgr sourceMgr;
  sourceMgr.AddNewSourceBuffer(std::move(*fileOrErr), llvm::SMLoc());
  module = mlir::parseSourceFile<mlir::ModuleOp>(sourceMgr, &context);
  if (!module) {
    llvm::errs() << "Error can't load file " << inputFilename << "\n";
    return 3;
  }
  return 0;
}

static int loadAndProcessMLIR(mlir::MLIRContext &context,
                              mlir::OwningOpRef<mlir::ModuleOp> &module) {
  if (int error = loadMLIR(context, module))
    return error;

  mlir::PassManager pm(module.get()->getName());
  // Apply any generic pass manager command line options and run the pipeline.
  if (mlir::failed(mlir::applyPassManagerCLOptions(pm)))
    return 4;

  if (TargetType == Target::GPU) {
      // later extract this for both gpu and cpu.
      buildToyOptimizationPipeline(pm);

      buildGPULoweringPipeline(pm, gpuStage);
  } else { // Cpu branch
    // Frontend preparation.
    if (enableOpt || emitAction == Action::DumpMLIRAffine) {
      buildToyOptimizationPipeline(pm);
    }

    switch (emitAction)
    {
    case Action::DumpMLIRAffine:
      buildAffinePipeline(pm, enableOpt);
      break;
    
    case Action::DumpMLIRLinalg:
      buildLinalgPipeline(
        pm, LinalgStage::Lowered, tileSizes
      );
      break;

    case Action::DumpLinalgTiled:
      buildLinalgPipeline(
        pm, LinalgStage::Tiled, tileSizes
      );
      break;
    
    case Action::DumpLinalgPeeled:
      buildLinalgPipeline(
        pm, LinalgStage::Peeled, tileSizes
      );
      break;
    
    case Action::DumpLinalgVectorized:
      buildLinalgPipeline(
        pm, LinalgStage::Vectorized, tileSizes
      );
      break;

    case Action::DumpVectorOptimized:
      buildLinalgPipeline(
        pm, LinalgStage::VectorOptimized, tileSizes
      );
      break;

    case Action::DumpVectorChainOpt:
      buildLinalgPipeline(
        pm, LinalgStage::VectorChainOpt, tileSizes
      );
      break;

    case Action::DumpOneShotBufferized:
      buildLinalgPipeline(
        pm, LinalgStage::Bufferized, tileSizes
      );
      break;

    case Action::DumpVectorLowered:
      buildLinalgPipeline(
        pm, LinalgStage::VectorLowered, tileSizes
      );
      break;
    
    case Action::DumpLLVMLowered:
      buildLinalgPipeline(
        pm, LinalgStage::LLVMLowered, tileSizes
      );
      break;

    // Just for testing.
    case Action::DumpCost:
      buildToyComputeCostPipeline(pm);
      break;
    
    case Action::DumpMLIRLLVM:
    case Action::DumpLLVMIR:
    case Action::RunJIT:
      // Preserve the existing LLVM route for now.
      pm.addPass(
        mlir::toy::createLowerToLLVMPass()
      );

      pm.addPass(
        mlir::LLVM::createDIScopeForLLVMFuncOpPass()
      );
      break;
    
    case Action::None:
    case Action::DumpAST:
    case Action::DumpMLIR:
      break;

    }
  }
  if (mlir::failed(pm.run(*module)))
    return 4;
  return 0;
}

static int dumpAST() {
  if (inputType == InputType::MLIR) {
    llvm::errs() << "Can't dump a Toy AST when the input is MLIR\n";
    return 5;
  }

  auto moduleAST = parseInputFile(inputFilename);
  if (!moduleAST)
    return 1;

  dump(*moduleAST);
  return 0;
}

static int dumpLLVMIR(mlir::ModuleOp module) {
  // Register the translation to LLVM IR with the MLIR context.
  mlir::registerBuiltinDialectTranslation(*module->getContext());
  mlir::registerLLVMDialectTranslation(*module->getContext());

  // Convert the module to LLVM IR in a new LLVM IR context.
  llvm::LLVMContext llvmContext;
  auto llvmModule = mlir::translateModuleToLLVMIR(module, llvmContext);
  if (!llvmModule) {
    llvm::errs() << "Failed to emit LLVM IR\n";
    return -1;
  }

  // Initialize LLVM targets.
  llvm::InitializeNativeTarget();
  llvm::InitializeNativeTargetAsmPrinter();

  // Create target machine and configure the LLVM Module
  auto tmBuilderOrError = llvm::orc::JITTargetMachineBuilder::detectHost();
  if (!tmBuilderOrError) {
    llvm::errs() << "Could not create JITTargetMachineBuilder\n";
    return -1;
  }

  auto tmOrError = tmBuilderOrError->createTargetMachine();
  if (!tmOrError) {
    llvm::errs() << "Could not create TargetMachine\n";
    return -1;
  }
  mlir::ExecutionEngine::setupTargetTripleAndDataLayout(llvmModule.get(),
                                                        tmOrError.get().get());

  /// Optionally run an optimization pipeline over the llvm module.
  auto optPipeline = mlir::makeOptimizingTransformer(
      /*optLevel=*/enableOpt ? 3 : 0, /*sizeLevel=*/0,
      /*targetMachine=*/nullptr);
  if (auto err = optPipeline(llvmModule.get())) {
    llvm::errs() << "Failed to optimize LLVM IR " << err << "\n";
    return -1;
  }
  llvm::errs() << *llvmModule << "\n";
  return 0;
}

static int runJit(mlir::ModuleOp module) {
  // Initialize LLVM targets.
  llvm::InitializeNativeTarget();
  llvm::InitializeNativeTargetAsmPrinter();

  // Register the translation from MLIR to LLVM IR, which must happen before we
  // can JIT-compile.
  mlir::registerBuiltinDialectTranslation(*module->getContext());
  mlir::registerLLVMDialectTranslation(*module->getContext());

  // An optimization pipeline to use within the execution engine.
  auto optPipeline = mlir::makeOptimizingTransformer(
      /*optLevel=*/enableOpt ? 3 : 0, /*sizeLevel=*/0,
      /*targetMachine=*/nullptr);

  // Create an MLIR execution engine. The execution engine eagerly JIT-compiles
  // the module.
  mlir::ExecutionEngineOptions engineOptions;
  engineOptions.transformer = optPipeline;
  auto maybeEngine = mlir::ExecutionEngine::create(module, engineOptions);
  assert(maybeEngine && "failed to construct an execution engine");
  auto &engine = maybeEngine.get();

  // Invoke the JIT-compiled function.
  auto invocationResult = engine->invokePacked("main");
  if (invocationResult) {
    llvm::errs() << "JIT invocation failed\n";
    return -1;
  }

  return 0;
}

int main(int argc, char **argv) {
  // Register any command line options.
  mlir::registerAsmPrinterCLOptions();
  mlir::registerMLIRContextCLOptions();
  mlir::registerPassManagerCLOptions();

  cl::ParseCommandLineOptions(argc, argv, "toy compiler\n");

  if (emitAction == Action::DumpAST)
    return dumpAST();

  // If we aren't dumping the AST, then we are compiling with/to MLIR.
  mlir::DialectRegistry registry;
  mlir::func::registerAllExtensions(registry);
  mlir::LLVM::registerInlinerInterface(registry);

  // register our external computecostmodel interface
  mlir::toy::registerComputeCostExternalModels(registry);

  // Insert the dialects used in the lowerings and test files.
  registry.insert<mlir::arith::ArithDialect,
                  mlir::tensor::TensorDialect,
                  mlir::linalg::LinalgDialect,
                  mlir::scf::SCFDialect,
                  mlir::ub::UBDialect,
                  mlir::func::FuncDialect>();
  
  // Register bufferization capabilities.
  registerBufferizationInterfaces(registry);

  // Register Convert to GPU related externals interfaces
  registerToLLVMConversionInterfaces(registry);
  
  mlir::MLIRContext context(registry);
  // Load our Dialect in this MLIR Context.
  context.getOrLoadDialect<mlir::toy::ToyDialect>();

  mlir::OwningOpRef<mlir::ModuleOp> module;
  if (int error = loadAndProcessMLIR(context, module))
    return error;

  // If we aren't exporting to non-mlir, then we are done.
  bool isOutputingMLIR = emitAction <= Action::DumpMLIRLLVM;
  if (isOutputingMLIR) {
    module->print(llvm::errs());
    return 0;
  }

  // Check to see if we are compiling to LLVM IR.
  if (emitAction == Action::DumpLLVMIR)
    return dumpLLVMIR(*module);

  // Otherwise, we must be running the jit.
  if (emitAction == Action::RunJIT)
    return runJit(*module);

  llvm::errs() << "No action specified (parsing only?), use -emit=<action>\n";
  return -1;
}
