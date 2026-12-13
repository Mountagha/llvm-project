#ifndef TOY_COMPUTE_COST_INTERFACE_IMPL_H
#define TOY_COMPUTE_COST_INTERFACE_IMPL_H

namespace mlir {
class DialectRegistry;

namespace toy {
void registerComputeCostExternalModels(
    DialectRegistry &registry
);

}   // namespace toy.
}   // namespace mlir. 

#endif