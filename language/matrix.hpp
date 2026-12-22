#pragma once

#include <atomic>
#include <string_view>

#include "list_builtins.hpp"
#include "value.hpp"

// Matrices and vectors (docs/PLAN.md, section 5.10). A matrix is a list of rows of the same length: [[1, 2], [3, 4]]
// has 2 rows and 2 columns. A vector is a list of numbers. The numbers can be complex. With exact numbers the
// results are exact: Gauss-Jordan elimination with fractions.

namespace lang {

    // A @ B: matrix times matrix, matrix times vector (a vector), vector times matrix (a vector), and vector times
    // vector (the dot product, a number). The columns of A must match the rows of B. Errors throw fn::Argument_error
    // with the index of the value that does not fit (0 for A, 1 for B).
    Value Matrix_multiply(const Value& a, const Value& b, const dNumber::Precision& precision, const std::atomic<bool>* cancel);

    // The built-in functions Det, Inv, Transpose, Trace, Rank, Rref, Linsolve, Identity, Mpow and Shape (kind VALUES).
    // Null for another name.
    List_function Find_matrix_function(std::string_view builtin_name);

    // The biggest matrix for Det, Inv, Rref, Linsolve and Mpow: they need about n^3 steps
    constexpr std::size_t MAX_MATRIX_SIZE = 1000;
}
