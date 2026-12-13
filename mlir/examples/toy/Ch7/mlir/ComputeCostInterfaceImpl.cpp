#include "toy/ComputeCostInterface.h"
#include "toy/ComputeCostInterfaceImpl.h"
#include "toy/Dialect.h"

#include "mlir/IR/DialectRegistry.h"

using namespace mlir;


namespace {

struct MulOpCostModel
    : public toy::ComputeCostInterface::ExternalModel<
        MulOpCostModel,
        toy::MulOp> {
    
    int64_t estimateFLOPs(Operation* op) const {
        auto mulOp = cast<toy::MulOp>(op);

        auto type = dyn_cast<RankedTensorType>(
            mulOp->getResult(0).getType()
        );

        if (!type || !type.hasStaticShape())
            return -1;
        
        return type.getNumElements();
    }
};

} // namespace

void mlir::toy::registerComputeCostExternalModels(
    DialectRegistry &registry
) {
    registry.addExtension(
        +[](MLIRContext *ctx, ToyDialect *dialect) {
            MulOp::attachInterface<MulOpCostModel>(*ctx);
        }
    );
}
