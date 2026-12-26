/**
 * TODO(@nekrald): Documentation
 */

#pragma once
#include "../interface.h"


namespace sea {
namespace backend {
namespace solver {
namespace knitro {


/**
 * @brief TODO(@nekrald): Documentation
 */
struct KnitroSolverConfig {
};


/**
 * @brief TODO(@nekrald): Documentation
 */
class KnitroSolver: public DeterministicSolver {
public:
    KnitroSolver(const KnitroSolverConfig& aConfig)
        : DeterministicSolver(NonlinearSolver::KNITRO_SOLVER)
        , config(aConfig) {};
    virtual SolverResponse solve(
            const SolverRequest& request) override final;
    virtual ~KnitroSolver() {};
private:
    const KnitroSolverConfig& config;
};


} // namespace knitro
} // namespace solver
} // namespace backend
} // namespace sea

