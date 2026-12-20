# This chapter depends on JIT support enabled.
if(NOT MLIR_ENABLE_EXECUTION_ENGINE)
  return()
endif()

# For a better template to copy, see examples/standalone
include_directories(include)
add_subdirectory(include)

set(LLVM_LINK_COMPONENTS
  Core
  Support
  nativecodegen
  OrcJIT
  )

set(LLVM_TARGET_DEFINITIONS mlir/ToyCombine.td)
mlir_tablegen(ToyCombine.inc -gen-rewriters)
add_public_tablegen_target(ToyCh7CombineIncGen)

add_toy_chapter(toyc-ch7
  toyc.cpp
  utils.cpp
  parser/AST.cpp
  mlir/MLIRGen.cpp
  mlir/Dialect.cpp
  mlir/LowerToAffineLoops.cpp
  mlir/LowerToLinalg.cpp
  mlir/linalgTilingPass.cpp
  mlir/loopPeelingPass.cpp
  mlir/vectorizePass.cpp
  mlir/LowerToVector.cpp
  mlir/LowerToLLVM.cpp
  mlir/ShapeInferencePass.cpp
  mlir/ToyCombine.cpp
  mlir/ComputeCostAnalysis.cpp
  mlir/ComputeCostInterfaceImpl.cpp

  DEPENDS
  ToyCh7ShapeInferenceInterfaceIncGen
  ToyCh7OpsIncGen
  ToyCh7CombineIncGen
  ToyComputeCostInterfaceIncGen
  )

include_directories(${CMAKE_CURRENT_BINARY_DIR})
include_directories(${CMAKE_CURRENT_BINARY_DIR}/include/)
target_link_libraries(toyc-ch7
  PRIVATE
    MLIRAnalysis
    MLIRArithDialect
    MLIRArithToLLVM
    MLIRBufferizationDialect
    MLIRBufferizationTransforms
    MLIRBuiltinToLLVMIRTranslation
    MLIRCallInterfaces
    MLIRCastInterfaces
    MLIRComplexToLLVM
    MLIRControlFlowToLLVM
    MLIRExecutionEngine
    MLIRFunctionInterfaces
    MLIRFuncToLLVM
    MLIRIR
    MLIRLinalgDialect
    MLIRLLVMCommonConversion
    MLIRLLVMToLLVMIRTranslation
    MLIRMathToLLVM
    MLIRMemRefDialect
    MLIRMemRefToLLVM
    MLIRMemRefTransforms
    MLIRParser
    MLIRPass
    MLIRRegisterAllDialects
    MLIRRegisterAllExtensions
    MLIRRegisterAllPasses
    MLIRReconcileUnrealizedCasts
    MLIRSCFDialect
    MLIRSCFToControlFlow
    MLIRSideEffectInterfaces
    MLIRTargetLLVMIRExport
    MLIRTensorDialect
    MLIRTransforms
    MLIRUBToLLVM
    MLIRVectorDialect
    MLIRVectorToLLVM
  )
