/**
 * TODO(@nekrald): Documentation
 */

#pragma once
#include "../interface.h"

#include <vector>

#include <knitro.h>
#include <cppad/cppad.hpp>


namespace sea {
namespace backend {
namespace solver {
namespace knitro {


enum class HessianMethod {
    AUTO,
    EXACT,
    BFGS,
    SR1,
    LBFGS,
};

enum class ConcurrentEvals {
    YES,
    NO
};

enum class LinearSolver {
    AUTO, // automatic choice of linear solver
    INTERNAL, // internal KNITRO linear solver
    HYBRID, // hybrid approach, solver is chosed each individual time
    DENSE_QR, // dense, lapack-based, small scale only
    MA27, // symmetric, indefinite, small scale
    MA57, // symmetric, indefinite, medium scale
    PARDISO, // parallel, deterministic, sparse, symmetric, indefinite
    MA97, // sparse, symmetric, indefinite, parallel, deterministic
    MA86, // sparse, symmetric, indefinite, parallel, non-deterministic
};


/**
 * @brief TODO(@nekrald): Documentation
 */
struct KnitroSolverConfig {
    HessianMethod hessianApproach;
    ConcurrentEvals concurrentEvals;
    LinearSolver linearSolver;
};



struct KnitroProblem {
    size_t nVariables;
    size_t mConstraints;
    CppAD::ADFun<double> functional;

    CppAD::sparse_rc<std::vector<size_t>> jacobianPattern;
    CppAD::sparse_rcv<std::vector<size_t>, std::vector<double>> jacobianElements;
    CppAD::sparse_jac_work jacobianWork;
    std::vector<KNINT> jacobianRows; // constraints
    std::vector<KNINT> jacobianColumns; // variables

    CppAD::sparse_rc<std::vector<size_t>> hessianPattern; // symmetric matrix
    CppAD::sparse_rcv<std::vector<size_t>, std::vector<double>> hessianElements; //upper triangle
    CppAD::sparse_hes_work hessianWork;
    std::vector<KNINT> hessianRows; // row <= column
    std::vector<KNINT> hessianColumns; // row <= column
};


void fillSparseJacobianPositions(KnitroProblem* knitroProblemPtr);
void fillSparseHessianPositions(KnitroProblem* knitroProblemPtr);
int callbackFunctionsEvaluation(
        KN_context_ptr knitroContextPtr, CB_context_ptr callbackContextPtr,
        KN_eval_request_ptr const requestPtr, KN_eval_result_ptr const responsePtr,
        void* const knitroProblemVoidPtr);
int callbackGradientEvaluation(
        KN_context_ptr knitroContextPtr, CB_context_ptr callbackContextPtr,
        KN_eval_request_ptr const requestPtr, KN_eval_result_ptr const responsePtr,
        void* const knitroProblemVoidPtr);
int callbackHessianEvaluation(
        KN_context_ptr knitroContextPtr, CB_context_ptr callbackContextPtr,
        KN_eval_request_ptr const requestPtr, KN_eval_result_ptr const responsePtr,
        void* const knitroProblemVoidPtr);
void setHessianApproach(
        KN_context_ptr knitroContextPtr, const HessianMethod& method);
void setConcurrency(
        KN_context_ptr knitroContextPtr, const ConcurrentEvals& concurrency);
void setLinearApproach(
        KN_context_ptr knitroContextPtr, const LinearSolver& solver);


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
    void specifyVariablesAndConstraints(
            const SolverRequest& request,
            const KnitroProblem& knitroProblem,
            KN_context_ptr knitroContextPtr) const;
    void specifyCallbacks(
            KnitroProblem* knitroProblemPtr,
            KN_context_ptr knitroContextPtr,
            CB_context_ptr callbackContextPtr) const;

private:
    const KnitroSolverConfig& config;
};


} // namespace knitro
} // namespace solver
} // namespace backend
} // namespace sea

