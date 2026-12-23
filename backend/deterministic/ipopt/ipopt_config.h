
namespace sea {
namespace backend {
namespace ipopt {

/**
 * @brief Describes memory management and/or approximations for Ipopt when computing Hessian.
 */
enum class MemoryStrategy {
    EXACT_COMPUTATION,      ///< Computing Hessian completely.
    LIMITED_MEMORY_BFGS,    ///< BFGS approximation when computing Hessian.
    LIMITED_MEMORY_SR1,     ///< SR1 approximation when computing Hessian.
};

/**
 * @brief Describes CppAD Auto-Derivation strategy.
 */
enum class DerivativeStrategy {
    FORWARD,    ///< Forward Auto-Derivatives.
    BACKWARD    ///< Backward Auto-Derivatives.
};

/**
 * @brief Describes type of Linear Solver to used in Ipopt Solver.
 */
enum class LinearSolver {
    MA27,   ///< HSL-MA27 Linear Solver.
    MA57,   ///< HSL-MA57 Linear Solver.
    MA86,   ///< HSL-MA86 Linear Solver.
    MA97,   ///< HSL-MA97 Linear Solver.
    MA77,   ///< HSL-MA77 Linear Solver.
    MUMPS,  ///< MUMPS Linear Solver.
};


/**
 * TODO(nekrald): Document new interface
 */
struct IpoptSolverConfig {
    /// @brief Type of memory management when computing Hessian.
    MemoryStrategy memoryManagement = MemoryStrategy::EXACT_COMPUTATION;
    /// @brief Strategy for CppAD auto-derivation.
    DerivativeStrategy derivativeComputation = DerivativeStrategy::BACKWARD;
    /// @brief Type of linear solver to use in Ipopt.
    LinearSolver solver = LinearSolver::MA27;

    /// @brief Level of verbose output while running Ipopt solver to log file.
    int filePrintLevel = 5;
    /// @brief Level of verbose output while running Ipopt solver to CLI.
    int printLevel = 5;


};


} // namespace ipopt
} // namespace backend
} // namespace sea
