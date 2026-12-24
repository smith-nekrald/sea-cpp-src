/**
 * TODO(@nekrald): Documentation
 */

#pragma once
#include "../optimization_problem.h"

#include <vector>
#include <string>

namespace sea {
namespace backend {
namespace solver {

/**
 * TODO(@nekrald): Documentation
 */
enum class NonlinearSolver {
    KNITRO_SOLVER,
    IPOPT_SOLVER
};


/**
 * TODO(@nekrald): Documentation
 */
struct SolverRequest {
    std::vector<double> vlower;
    std::vector<double> vupper;
    std::vector<double> glower;
    std::vector<double> gupper;
    std::vector<double> initialization;
    bool allotmentsSupplied;
    OptimizationConfig problemConfig;
};


/**
 * TODO(@nekrald): Documentation
 */
struct SolverResponse {
    std::vector<double> solutions;
    std::vector<double> lagrangians;
    double objectiveValue;
};


/**
 * TODO(@nekrald): Documentation
 */
class DeterministicSolver {
public:
    DeterministicSolver(const NonlinearSolver& typeId) : solverType(typeId) {} ;
    virtual SolverResponse solve(const SolverRequest& request) = 0;
    virtual ~DeterministicSolver() {};
protected:
    NonlinearSolver solverType;
};

} // namespace solver
} // namespace backend
} // namespace sea
