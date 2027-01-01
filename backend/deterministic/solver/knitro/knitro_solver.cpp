#include "../../optimization_problem.h"
#include "knitro_solver.h"

#include <map>
#include <vector>

#include <knitro.h>
#include <cppad/cppad.hpp>

namespace sea {
namespace backend {
namespace solver {
namespace knitro {

using std::vector;
using std::map;
using std::size_t;

using CppAD::ADFun; // NOLINT(misc-unused-using-decls)
using CppAD::sparse_jac_work; // NOLINT(misc-unused-using-decls)
using CppAD::sparse_hes_work; // NOLINT(misc-unused-using-decls)
using CppAD::sparse_rc;
using CppAD::sparse_rcv;


void fillSparseJacobianPositions(KnitroProblem* knitroProblemPtr) {
    auto& knitroProblem = *knitroProblemPtr;
    unsigned variableCount = knitroProblem.nVariables;
    sparse_rc<vector<size_t>> identity(
            variableCount, variableCount, variableCount);
    for (unsigned idx = 0; idx < variableCount; ++idx) {
        identity.set(idx, idx, idx);
    }
    sparse_rc<vector<size_t>> jacobian;
    bool transpose = false;
    bool dependency = false; // ignore conditional branching
    bool internalBoolean = false; // faster when sparse
    knitroProblem.functional.for_jac_sparsity(
            identity, transpose, dependency, internalBoolean, jacobian);

    vector<size_t> rows;
    vector<size_t> columns;
    for (unsigned idxEntry = 0; idxEntry < jacobian.nnz(); ++idxEntry) {
        unsigned idxRow = jacobian.row()[idxEntry];
        unsigned idxColumn = jacobian.col()[idxEntry];
        // Row 0 stands for the objective. Usually, this row is complete, and
        // therefore for fast sparsity, skipping is more effective.
        if (idxRow != 0) {
            rows.push_back(idxRow);
            // CppAD row i is KNITRO constraint i - 1.
            knitroProblem.jacobianRows.push_back(
                    static_cast<KNINT>(idxRow - 1));
            columns.push_back(idxColumn);
            knitroProblem.jacobianColumns.push_back(
                    static_cast<KNINT>(idxColumn));
        }
    }
    unsigned constraintCount = knitroProblem.mConstraints;
    knitroProblem.jacobianPattern.resize(
        1 + constraintCount, variableCount, rows.size());
    for (unsigned idxEntry = 0; idxEntry < rows.size(); ++idxEntry) {
        knitroProblem.jacobianPattern.set(
                idxEntry, rows[idxEntry], columns[idxEntry]);
    }
    knitroProblem.jacobianElements = sparse_rcv<vector<size_t>, vector<double>>(
            knitroProblem.jacobianPattern);
}


void fillSparseHessianPositions(KnitroProblem* knitroProblemPtr) {
    auto& knitroProblem = *knitroProblemPtr;
    vector<bool> domainSelection(knitroProblem.nVariables);
    vector<bool> rangeSelection(knitroProblem.mConstraints);
    bool packedBoolean = false;
    knitroProblem.functional.for_hes_sparsity(
            domainSelection, rangeSelection,
            packedBoolean, knitroProblem.hessianPattern);
    // Upper triangle for KNITRO
    for (unsigned idxEntry = 0; idxEntry < knitroProblem.hessianPattern.nnz(); ++idxEntry) {
        unsigned rowIdx = knitroProblem.hessianPattern.row()[idxEntry];
        unsigned columnIdx = knitroProblem.hessianPattern.col()[idxEntry];
        if (rowIdx <= columnIdx) {
            knitroProblem.hessianRows.push_back(static_cast<KNINT>(rowIdx));
            knitroProblem.hessianColumns.push_back(static_cast<KNINT>(columnIdx));
        }
    }
    sparse_rc<vector<size_t>> upperPattern;
    for (unsigned idxPosition = 0; idxPosition < knitroProblem.hessianRows.size(); ++idxPosition) {
        upperPattern.set(idxPosition,
                knitroProblem.hessianRows[idxPosition],
                knitroProblem.hessianColumns[idxPosition]);
    }
    knitroProblem.hessianElements = sparse_rcv<vector<size_t>, vector<double>>(upperPattern);
}


int callbackFunctionsEvaluation(
        [[maybe_unused]] KN_context_ptr knitroContextPtr,
        [[maybe_unused]] CB_context_ptr callbackContextPtr,
        KN_eval_request_ptr const requestPtr,
        KN_eval_result_ptr const responsePtr,
        void* const knitroProblemVoidPtr) {
    KnitroProblem& knitroProblem = *static_cast<KnitroProblem*>(knitroProblemVoidPtr);
    vector<double> point(requestPtr->x, requestPtr->x + knitroProblem.nVariables);
    vector<double> values = knitroProblem.functional.Forward(0, point);
    responsePtr->obj[0] = values[0];
    for (unsigned idx = 0; idx < knitroProblem.mConstraints; ++idx) {
        responsePtr->c[idx] = values[idx + 1];
    }
    return 0;
}


int callbackGradientEvaluation(
        [[maybe_unused]] KN_context_ptr knitroContextPtr,
        [[maybe_unused]] CB_context_ptr callbackContextPtr,
        KN_eval_request_ptr const requestPtr,
        KN_eval_result_ptr const responsePtr,
        void* const knitroProblemVoidPtr) {
    KnitroProblem& knitroProblem = *static_cast<KnitroProblem*>(knitroProblemVoidPtr);
    vector<double> point(requestPtr->x, requestPtr->x + knitroProblem.nVariables);
    vector<double> functionWeights(1 + knitroProblem.mConstraints, 0.0);
    functionWeights[0] = 1.0;
    knitroProblem.functional.Forward(0, point);
    vector<double> objectiveGradient
        = knitroProblem.functional.Reverse(1, functionWeights);
    for (unsigned idx = 0; idx < knitroProblem.nVariables; ++idx) {
        responsePtr->objGrad[idx] = objectiveGradient[idx];
    }
    knitroProblem.functional.sparse_jac_for(1, point,
            knitroProblem.jacobianElements,
            knitroProblem.jacobianPattern,
            "cppad", knitroProblem.jacobianWork);
    for (unsigned idx = 0; idx < knitroProblem.jacobianElements.nnz(); ++idx) {
        responsePtr->jac[idx] = knitroProblem.jacobianElements.val()[idx];
    }
    return 0;
}


int callbackHessianEvaluation(
        [[maybe_unused]] KN_context_ptr knitroContextPtr,
        [[maybe_unused]] CB_context_ptr callbackContextPtr,
        KN_eval_request_ptr const requestPtr,
        KN_eval_result_ptr const responsePtr,
        void* const knitroProblemVoidPtr) {
    KnitroProblem& knitroProblem = *static_cast<KnitroProblem*>(knitroProblemVoidPtr);
    vector<double> point(requestPtr->x, requestPtr->x + knitroProblem.nVariables);
    vector<double> weights(1 + knitroProblem.mConstraints, 0.0);
    for (unsigned idx = 0; idx < knitroProblem.mConstraints; ++idx) {
        weights[idx + 1] = requestPtr->lambda[idx];
    }
    if (requestPtr->type != KN_RC_EVALH_NO_F) {
        weights[0] = requestPtr->sigma[0];
    }
    knitroProblem.functional.sparse_hes(
            point, weights,
            knitroProblem.hessianElements, knitroProblem.hessianPattern,
            "cppad.symmetric", knitroProblem.hessianWork);
    for (unsigned idxPlace = 0; idxPlace < knitroProblem.hessianElements.nnz(); ++idxPlace) {
        responsePtr->hess[idxPlace] = knitroProblem.hessianElements.val()[idxPlace];
    }
    return 0;
}


SolverResponse KnitroSolver::solve(const SolverRequest& request) {
    KnitroProblem knitroProblem;
    knitroProblem.nVariables = request.initialization.size();
    knitroProblem.mConstraints = request.glower.size();

    OptimizationProblem deterministicModel(request.problemConfig);
    OptimizationProblem::ADvector adVariables(knitroProblem.nVariables);
    OptimizationProblem::ADvector adFunctions(1 + knitroProblem.mConstraints);
    for (unsigned idx = 0; idx < knitroProblem.nVariables; ++idx) {
        adVariables[idx] = request.initialization[idx];
    }

    CppAD::Independent(adVariables);
    deterministicModel(adFunctions, adVariables);
    knitroProblem.functional.Dependent(adVariables, adFunctions);

    fillSparseJacobianPositions(&knitroProblem);
    fillSparseHessianPositions(&knitroProblem);

    KN_context_ptr knitroContextPtr = nullptr;
    KN_new(&knitroContextPtr);
    specifyVariablesAndConstraints(request, knitroProblem, knitroContextPtr);

    CB_context_ptr callbackContextPtr = nullptr;
    specifyCallbacks(&knitroProblem, knitroContextPtr, callbackContextPtr);

    KN_set_int_param(knitroContextPtr, KN_PARAM_GRADOPT, KN_GRADOPT_EXACT);
    setHessianApproach(knitroContextPtr, config.hessianApproach);
    setConcurrency(knitroContextPtr, config.concurrentEvals);
    setLinearApproach(knitroContextPtr, config.linearSolver);

    int optimizationStatus = KN_solve(knitroContextPtr);
    SolverResponse response;
    response.solutions.resize(knitroProblem.nVariables);
    response.lagrangians.resize(knitroProblem.nVariables + knitroProblem.mConstraints);
    KN_get_solution(
            knitroContextPtr, &optimizationStatus, &response.objectiveValue,
            response.solutions.data(), response.lagrangians.data());
    response.lagrangians.resize(knitroProblem.mConstraints);
    KN_free(&knitroContextPtr);
    return response;
}


void KnitroSolver::specifyVariablesAndConstraints(
        const SolverRequest& request,
        const KnitroProblem& knitroProblem,
        KN_context_ptr knitroContextPtr) const {
    KN_add_vars(knitroContextPtr, knitroProblem.nVariables, nullptr);
    KN_set_var_lobnds_all(knitroContextPtr, request.vlower.data());
    KN_set_var_upbnds_all(knitroContextPtr, request.vupper.data());
    KN_set_var_primal_init_values_all(knitroContextPtr, request.initialization.data());
    KN_add_cons(knitroContextPtr,  knitroProblem.mConstraints, nullptr);
    KN_set_con_lobnds_all(knitroContextPtr, request.glower.data());
    KN_set_con_upbnds_all(knitroContextPtr, request.gupper.data());
}

void KnitroSolver::specifyCallbacks(
        KnitroProblem* knitroProblemPtr,
        KN_context_ptr knitroContextPtr,
        CB_context_ptr callbackContextPtr) const {
    auto& knitroProblem = *knitroProblemPtr;
    KN_add_eval_callback_all(knitroContextPtr, callbackFunctionsEvaluation, &callbackContextPtr);

    KN_set_cb_user_params(knitroContextPtr, callbackContextPtr, &knitroProblem);

    KNINT nonzerosInObjective = KN_DENSE; // All variables present in objective
    KNINT* objectiveGradientIndexValues =  nullptr; // Because KN_DENSE selected above
    KNLONG nonzeroCountInJacobian = static_cast<KNLONG>(knitroProblem.jacobianRows.size());
    KN_set_cb_grad(
            knitroContextPtr, callbackContextPtr,
            nonzerosInObjective, objectiveGradientIndexValues,
            nonzeroCountInJacobian,
            knitroProblem.jacobianRows.data(),
            knitroProblem.jacobianColumns.data(),
            callbackGradientEvaluation);

    KNLONG nonzeroCountInHessian = static_cast<KNLONG>(knitroProblem.hessianRows.size());
    KN_set_cb_hess(knitroContextPtr, callbackContextPtr,
            nonzeroCountInHessian,
            knitroProblem.hessianRows.data(),
            knitroProblem.hessianColumns.data(),
            callbackHessianEvaluation);

}

void setHessianApproach(
        KN_context_ptr knitroContextPtr,
        const HessianMethod& method) {
    map<HessianMethod, KNINT> converter;
    converter[HessianMethod::AUTO] = KN_HESSOPT_AUTO;
    converter[HessianMethod::EXACT] = KN_HESSOPT_EXACT;
    converter[HessianMethod::BFGS] = KN_HESSOPT_BFGS;
    converter[HessianMethod::SR1] = KN_HESSOPT_SR1;
    converter[HessianMethod::LBFGS] = KN_HESSOPT_LBFGS;
    KN_set_int_param(knitroContextPtr, KN_PARAM_HESSOPT, converter[method]);
}

void setConcurrency(
        KN_context_ptr knitroContextPtr,
        const ConcurrentEvals& concurrency) {
    map<ConcurrentEvals, KNINT> converter;
    converter[ConcurrentEvals::NO] = KN_CONCURRENT_EVALS_NO;
    converter[ConcurrentEvals::YES] = KN_CONCURRENT_EVALS_YES;
    KN_set_int_param(knitroContextPtr, KN_PARAM_CONCURRENT_EVALS, converter[concurrency]);
}

void setLinearApproach(
        KN_context_ptr knitroContextPtr,
        const LinearSolver& solver) {
    map<LinearSolver, KNINT> converter;
    converter[LinearSolver::AUTO] = KN_LINSOLVER_AUTO;
    converter[LinearSolver::INTERNAL] = KN_LINSOLVER_INTERNAL;
    converter[LinearSolver::HYBRID] = KN_LINSOLVER_HYBRID;
    converter[LinearSolver::DENSE_QR] = KN_LINSOLVER_DENSEQR;
    converter[LinearSolver::MA27] = KN_LINSOLVER_MA27;
    converter[LinearSolver::MA57] = KN_LINSOLVER_MA57;
    converter[LinearSolver::PARDISO] = KN_LINSOLVER_MKLPARDISO;
    converter[LinearSolver::MA97] = KN_LINSOLVER_MA97;
    converter[LinearSolver::MA86] = KN_LINSOLVER_MA86;
    KN_set_int_param(knitroContextPtr, KN_PARAM_LINSOLVER, converter[solver]);
}

} // namespace knitro
} // namespace solver
} // namespace backend
} // namespace sea

