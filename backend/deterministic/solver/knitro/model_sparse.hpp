// A model where each term uses only two neighbouring variables, so most
// derivatives are zero. Works for any n >= 2.
//
//   minimize    sum over j = 0..n-2 of
//                 (x[j]-2)^2 + (x[j+1]-2)^2 + (x[j+1]-x[j])^2
//   subject to  x[j]^2 + x[j]*x[j+1] + x[j+1]^2 <= 3,   j = 0..n-2
//
// Exact solution: every x[j] = 1, objective = 2*(n-1).
#pragma once
#include <cppad/cppad.hpp>

class FG_eval_sparse {
public:
    typedef CPPAD_TESTVECTOR(CppAD::AD<double>) ADvector;
    void operator()(ADvector& fg, const ADvector& x) {
        const size_t n = x.size();
        fg[0] = 0.0;
        for (size_t j = 0; j + 1 < n; ++j) {
            CppAD::AD<double> a = x[j], b = x[j + 1];
            fg[0] += (a - 2.0) * (a - 2.0) + (b - 2.0) * (b - 2.0) + (b - a) * (b - a);
            fg[1 + j] = a * a + a * b + b * b;
        }
    }
};
