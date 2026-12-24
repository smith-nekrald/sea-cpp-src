// Step 5: like step 4, but only nonzero derivatives are computed and passed.
// Run:  ./step5_sparse        (n = 6, prints the nonzero positions)
//       ./step5_sparse 1000   (n = 1000)
#include "model_sparse.hpp"
#include <knitro.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

typedef std::vector<size_t> Indices;
typedef std::vector<double> Values;

struct Problem {
    size_t n, m;
    CppAD::ADFun<double> tape;                      // x -> (f, g0, g1, ...)

    // CppAD side. "pattern" = positions only; "nonzeros" = positions + values.
    CppAD::sparse_rc<Indices>          jac_pattern; // constraint rows of fg only
    CppAD::sparse_rcv<Indices, Values> jac_nonzeros;
    CppAD::sparse_jac_work             jac_work;    // reused between calls
    CppAD::sparse_rc<Indices>          hes_pattern; // full symmetric matrix
    CppAD::sparse_rcv<Indices, Values> hes_nonzeros;// upper triangle only
    CppAD::sparse_hes_work             hes_work;    // reused between calls

    // KNITRO side: the same positions, in the form KNITRO wants.
    std::vector<KNINT> jac_cons, jac_vars;          // constraints only, no f
    std::vector<KNINT> hes_rows, hes_cols;          // row <= column
};

void check(int error, const char* what) {
    if (error != 0) { std::printf("%s failed: %d\n", what, error); std::exit(1); }
}

// ---- Part A: find the nonzero positions (once, before the solve) -----------

void find_jacobian_positions(Problem& p) {
    // CppAD computes the pattern of J * R. With R = identity this is J itself.
    CppAD::sparse_rc<Indices> identity(p.n, p.n, p.n), all_rows;
    for (size_t j = 0; j < p.n; ++j) identity.set(j, j, j);
    p.tape.for_jac_sparsity(identity, false, false, false, all_rows);

    // Row 0 is the objective. Leave it out: it is usually full, and one full
    // row would stop CppAD from computing several columns in one sweep.
    // CppAD row i is KNITRO constraint i - 1.
    Indices rows, cols;
    for (size_t k = 0; k < all_rows.nnz(); ++k) {
        const size_t row = all_rows.row()[k], col = all_rows.col()[k];
        if (row == 0) continue;
        rows.push_back(row);
        cols.push_back(col);
        p.jac_cons.push_back(static_cast<KNINT>(row - 1));
        p.jac_vars.push_back(static_cast<KNINT>(col));
    }
    p.jac_pattern.resize(1 + p.m, p.n, rows.size());
    for (size_t k = 0; k < rows.size(); ++k) p.jac_pattern.set(k, rows[k], cols[k]);
    p.jac_nonzeros = CppAD::sparse_rcv<Indices, Values>(p.jac_pattern);
}

void find_hessian_positions(Problem& p) {
    // Positions that are nonzero in the Hessian of f or of any constraint.
    std::vector<bool> all_variables(p.n, true), all_functions(1 + p.m, true);
    p.tape.for_hes_sparsity(all_variables, all_functions, false, p.hes_pattern);

    // Keep the upper triangle.
    for (size_t k = 0; k < p.hes_pattern.nnz(); ++k) {
        const size_t row = p.hes_pattern.row()[k], col = p.hes_pattern.col()[k];
        if (row > col) continue;
        p.hes_rows.push_back(static_cast<KNINT>(row));
        p.hes_cols.push_back(static_cast<KNINT>(col));
    }
    CppAD::sparse_rc<Indices> upper(p.n, p.n, p.hes_rows.size());
    for (size_t k = 0; k < p.hes_rows.size(); ++k) upper.set(k, p.hes_rows[k], p.hes_cols[k]);
    p.hes_nonzeros = CppAD::sparse_rcv<Indices, Values>(upper);
}

// ---- Part B: callbacks (called many times during the solve) ----------------

int eval_functions(KN_context_ptr, CB_context_ptr,       // unchanged from step 4
                   KN_eval_request_ptr const in, KN_eval_result_ptr const out, void* const user) {
    Problem& p = *static_cast<Problem*>(user);
    Values x(in->x, in->x + p.n);
    Values fg = p.tape.Forward(0, x);
    out->obj[0] = fg[0];
    for (size_t i = 0; i < p.m; ++i) out->c[i] = fg[1 + i];
    return 0;
}

int eval_gradients(KN_context_ptr, CB_context_ptr,
                   KN_eval_request_ptr const in, KN_eval_result_ptr const out, void* const user) {
    Problem& p = *static_cast<Problem*>(user);
    Values x(in->x, in->x + p.n);

    // Objective gradient: one reverse sweep, whatever n is.
    Values w(1 + p.m, 0.0);
    w[0] = 1.0;
    p.tape.Forward(0, x);
    Values gradient = p.tape.Reverse(1, w);
    for (size_t j = 0; j < p.n; ++j) out->objGrad[j] = gradient[j];

    // Constraint Jacobian: nonzeros only, in the order declared to KNITRO.
    p.tape.sparse_jac_for(1, x, p.jac_nonzeros, p.jac_pattern, "cppad", p.jac_work);
    for (size_t k = 0; k < p.jac_nonzeros.nnz(); ++k) out->jac[k] = p.jac_nonzeros.val()[k];
    return 0;
}

int eval_hessian(KN_context_ptr, CB_context_ptr,
                 KN_eval_request_ptr const in, KN_eval_result_ptr const out, void* const user) {
    Problem& p = *static_cast<Problem*>(user);
    Values x(in->x, in->x + p.n), w(1 + p.m);
    w[0] = (in->type == KN_RC_EVALH_NO_F) ? 0.0 : in->sigma[0];
    for (size_t i = 0; i < p.m; ++i) w[1 + i] = in->lambda[i];
    p.tape.sparse_hes(x, w, p.hes_nonzeros, p.hes_pattern, "cppad.symmetric", p.hes_work);
    for (size_t k = 0; k < p.hes_nonzeros.nnz(); ++k) out->hess[k] = p.hes_nonzeros.val()[k];
    return 0;
}

// ---- Part C: self-check, no KNITRO license needed --------------------------
// Calls our callbacks the way KNITRO would, and compares with the dense
// Jacobian and Hessian of step 4. A forgotten nonzero also shows up here.

double largest_difference_from_dense(Problem& p) {
    Values x(p.n), lambda(p.m + p.n, 0.0), w(1 + p.m);
    const double sigma = 0.7;
    w[0] = sigma;
    for (size_t j = 0; j < p.n; ++j) x[j] = 0.5 + 0.3 * std::sin(1.0 + j);
    for (size_t i = 0; i < p.m; ++i) w[1 + i] = lambda[i] = std::cos(2.0 + i);

    Values gradient(p.n), jac(p.jac_cons.size()), hess(p.hes_rows.size());
    KN_eval_request in = {};
    KN_eval_result out = {};
    in.x = x.data(); in.lambda = lambda.data(); in.sigma = &sigma;
    out.objGrad = gradient.data(); out.jac = jac.data(); out.hess = hess.data();
    in.type = KN_RC_EVALGA; eval_gradients(nullptr, nullptr, &in, &out, &p);
    in.type = KN_RC_EVALH;  eval_hessian(nullptr, nullptr, &in, &out, &p);

    // Subtract the sparse values from the dense ones; everything must become 0.
    Values J = p.tape.Jacobian(x), H = p.tape.Hessian(x, w);
    for (size_t j = 0; j < p.n; ++j) J[j] -= gradient[j];
    for (size_t k = 0; k < jac.size(); ++k)  J[(1 + p.jac_cons[k]) * p.n + p.jac_vars[k]] -= jac[k];
    for (size_t k = 0; k < hess.size(); ++k) H[p.hes_rows[k] * p.n + p.hes_cols[k]] -= hess[k];
    double largest = 0.0;
    for (double value : J) largest = std::max(largest, std::fabs(value));
    for (size_t i = 0; i < p.n; ++i)
        for (size_t j = i; j < p.n; ++j) largest = std::max(largest, std::fabs(H[i * p.n + j]));
    return largest;
}

int main(int argc, char** argv) {
    const int n = (argc > 1) ? std::atoi(argv[1]) : 6;
    if (n < 2) { std::printf("n must be at least 2\n"); return 1; }
    const int m = n - 1;
    Values x_start(n, 0.5), x_low(n, -10.0), x_up(n, 10.0);
    Values g_low(m, -KN_INFINITY), g_up(m, 3.0);

    // CppAD: record once (as in step 4), then find the positions (new).
    Problem problem;
    problem.n = n;
    problem.m = m;
    FG_eval_sparse::ADvector ax(n), afg(1 + m);
    for (int j = 0; j < n; ++j) ax[j] = x_start[j];
    CppAD::Independent(ax);
    FG_eval_sparse model;
    model(afg, ax);
    problem.tape.Dependent(ax, afg);
    find_jacobian_positions(problem);
    find_hessian_positions(problem);

    std::printf("Jacobian: %zu nonzeros, dense would be %zu\n", problem.jac_cons.size(), problem.m * problem.n);
    std::printf("Hessian:  %zu nonzeros, dense would be %zu\n", problem.hes_rows.size(), problem.n * (problem.n + 1) / 2);
    if (n <= 10) {
        std::printf("Jacobian (constraint,variable):");
        for (size_t k = 0; k < problem.jac_cons.size(); ++k) std::printf(" (%d,%d)", problem.jac_cons[k], problem.jac_vars[k]);
        std::printf("\nHessian (row,column):");
        for (size_t k = 0; k < problem.hes_rows.size(); ++k) std::printf(" (%d,%d)", problem.hes_rows[k], problem.hes_cols[k]);
        std::printf("\n");
    }
    if (n <= 200) {      // the dense matrices are expensive for large n
        const double difference = largest_difference_from_dense(problem);
        std::printf("largest difference from dense: %.1e\n", difference);
        if (difference > 1e-9) return 1;
    }

    // KNITRO: variables, constraints, bounds (as in step 4).
    KN_context_ptr kc = nullptr;
    check(KN_new(&kc), "KN_new");
    check(KN_add_vars(kc, n, nullptr), "KN_add_vars");
    check(KN_set_var_lobnds_all(kc, x_low.data()), "variable lower bounds");
    check(KN_set_var_upbnds_all(kc, x_up.data()), "variable upper bounds");
    check(KN_set_var_primal_init_values_all(kc, x_start.data()), "start point");
    check(KN_add_cons(kc, m, nullptr), "KN_add_cons");
    check(KN_set_con_lobnds_all(kc, g_low.data()), "constraint lower bounds");
    check(KN_set_con_upbnds_all(kc, g_up.data()), "constraint upper bounds");

    CB_context_ptr cb = nullptr;
    check(KN_add_eval_callback_all(kc, eval_functions, &cb), "function callback");
    check(KN_set_cb_user_params(kc, cb, &problem), "user params");
    // Changed from step 4: a count and two position lists replace KN_DENSE_ROWMAJOR.
    check(KN_set_cb_grad(kc, cb, KN_DENSE, nullptr,
                         static_cast<KNLONG>(problem.jac_cons.size()),
                         problem.jac_cons.data(), problem.jac_vars.data(),
                         eval_gradients), "gradient callback");
    check(KN_set_cb_hess(kc, cb, static_cast<KNLONG>(problem.hes_rows.size()),
                         problem.hes_rows.data(), problem.hes_cols.data(),
                         eval_hessian), "Hessian callback");
    check(KN_set_int_param(kc, KN_PARAM_GRADOPT, KN_GRADOPT_EXACT), "gradopt");
    check(KN_set_int_param(kc, KN_PARAM_HESSOPT, KN_HESSOPT_EXACT), "hessopt");
    check(KN_set_int_param(kc, KN_PARAM_CONCURRENT_EVALS, KN_CONCURRENT_EVALS_NO), "concurrent_evals");
    if (n <= 200)        // KNITRO's own derivative check; remove once it passes
        check(KN_set_int_param(kc, KN_PARAM_DERIVCHECK, KN_DERIVCHECK_ALL), "derivcheck");

    int status = KN_solve(kc);
    double f;
    Values x(n), lambda(m + n);
    check(KN_get_solution(kc, &status, &f, x.data(), lambda.data()), "KN_get_solution");
    double error = 0.0;
    for (double value : x) error = std::max(error, std::fabs(value - 1.0));
    std::printf("status %d, f = %.6f (exact %d), largest error in x = %.1e\n", status, f, 2 * (n - 1), error);
    KN_free(&kc);
    return status == 0 ? 0 : 1;
}
