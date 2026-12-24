#include "ipopt_solver.h"
#include "../interface.h"
#include "../../optimization_problem.h"

namespace sea {
namespace backend {
namespace solver {
namespace ipopt {

SolverResponse IpoptSolver::solve(const SolverRequest& request) {
    vector<double> variables = request.initialization;

    OptimizationProblem problem(request.problemConfig);

    std::string options = makeIpoptOptionsFromConfig(config);
    logIpoptOptions(options);

    CppAD::ipopt::solve_result<vector<double>> solution;
    CppAD::ipopt::solve<std::vector<double>, OptimizationProblem>(
          options, variables,
          request.vlower, request.vupper,
          request.glower, request.gupper,
          problem, solution
    );
    assert(variables.size() == solution.x.size());

    SolverResponse response;
    response.solutions = solution.x;
    response.lagrangians = solution.lambda;
    response.objectiveValue = -solution.solve_result::obj_value;

    return response;
}

} // namespace ipopt
} // namespace solver
} // namespace backend
} // namespace sea
