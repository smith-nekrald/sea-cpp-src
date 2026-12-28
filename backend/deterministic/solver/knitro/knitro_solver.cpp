#include "../../optimization_problem.h"
#include "knitro_solver.h"

#include <knitro.h>
#include <cppad/cppad.hpp>

namespace sea {
namespace backend {
namespace solver {
namespace knitro {

using std::vector;
using std::size_t;

using CppAD::ADFun;
using CppAD::sparse_jac_work;
using CppAD::sparse_hes_work;
using CppAD::sparse_rc;
using CppAD::sparse_rcv;


struct KnitroProblem {
    size_t nVariables;
    size_t mConstraints;
    ADFun<double> functional;

    sparse_rc<vector<size_t>> jacobianPattern;
    sparse_rcv<vector<size_t>, vector<double>> jacobianElements;
    sparse_jac_work jacobianWork;
    vector<KNINT> jacobianRows; // constraints
    vector<KNINT> jacobianColumns; // variables

    sparse_rc<vector<size_t>> hessianPattern;
    sparse_rcv<vector<size_t>, vector<double>> hessianElements;
    sparse_hes_work hessianWork;
    vector<KNINT> hessianRows;
    vector<KNINT> hessianColumns;
};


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

    vector<size_t> rows, columns;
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

    // TODO: find_jacobian_positions
    // TODO: find_hessian_positions
    //

    KN_context_ptr knitroContextPtr = nullptr;
    KN_new(&knitroContextPtr);
    KN_add_vars(knitroContextPtr, knitroProblem.nVariables, nullptr);
    KN_set_var_lobnds_all(knitroContextPtr, request.vlower.data());
    KN_set_var_upbnds_all(knitroContextPtr, request.vupper.data());
    KN_set_var_primal_init_values_all(knitroContextPtr, request.initialization.data());
    KN_add_cons(knitroContextPtr,  knitroProblem.mConstraints, nullptr);
    KN_set_con_lobnds_all(knitroContextPtr, request.glower.data());
    KN_set_con_upbnds_all(knitroContextPtr, request.gupper.data());

    CB_context_ptr callbackContext = nullptr;
    KN_add_eval_callback_all(knitroContextPtr, callbackFunctionsEvaluation, &callbackContext);

}

} // namespace knitro
} // namespace solver
} // namespace backend
} // namespace sea

