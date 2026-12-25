#include "matrix.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "../functions/decimal_tools.hpp"
#include "../functions/function_tools.hpp"
#include "../number/cancel.hpp"

// "Library-private" functions
namespace {
    using dNumber::Precision;
    using fn::Argument_error;
    using lang::Value;
    using num::Complex;
    using num::Number;

    constexpr std::int64_t MAX_MATRIX_POWER = 1'000'000'000; // The n of Mpow(A, n)

    struct Matrix {
        std::size_t rows = 0;
        std::size_t columns = 0;
        std::vector<Complex> cells; // Row after row
        bool vector = false;        // Written as a list of numbers: one row

        Complex& At(std::size_t row, std::size_t column) { return this->cells[row * this->columns + column]; }
        const Complex& At(std::size_t row, std::size_t column) const { return this->cells[row * this->columns + column]; }
        bool Is_square() const { return this->rows == this->columns; }
    };

    std::string Size_text(const Matrix& matrix) {
        return std::to_string(matrix.rows) + " x " + std::to_string(matrix.columns);
    }

    Matrix Zero_matrix(std::size_t rows, std::size_t columns) {
        return Matrix{rows, columns, std::vector<Complex>(rows * columns), false};
    }

    Matrix Identity_matrix(std::size_t size) {
        Matrix identity = Zero_matrix(size, size);
        for (std::size_t i = 0; i < size; i++) {
            identity.At(i, i) = Complex(Number::From_int(1));
        }
        return identity;
    }

    // The numbers of a value: a list of rows, or with "vectors" also a list of numbers (one row)
    Matrix Read_matrix(const Value& value, std::size_t index, std::string_view function, bool vectors) {
        const std::string name(function);
        if (!value.Is_list()) {
            throw Argument_error(index, name + " needs a matrix, like [[1, 2], [3, 4]], not a number");
        }
        const std::vector<Value>& items = value.Get_items();
        if (items.empty()) {
            throw Argument_error(index, name + " needs a matrix, not an empty list");
        }
        Matrix matrix;
        if (std::ranges::none_of(items, [](const Value& item) { return item.Is_list(); })) {
            if (!vectors) {
                throw Argument_error(index, name + " needs a matrix, like [[1, 2], [3, 4]], not a list of numbers");
            }
            matrix.rows = 1;
            matrix.columns = items.size();
            matrix.vector = true;
            for (const Value& item : items) {
                matrix.cells.push_back(item.Get_complex());
            }
            return matrix;
        }
        matrix.rows = items.size();
        for (std::size_t row = 0; row < items.size(); row++) {
            if (!items[row].Is_list()) {
                throw Argument_error(index, "A matrix is a list of rows, but item " + std::to_string(row) + " is a number");
            }
            const std::vector<Value>& numbers = items[row].Get_items();
            if (row == 0) {
                matrix.columns = numbers.size();
            }
            if (numbers.empty()) {
                throw Argument_error(index, "A row of a matrix can not be empty");
            }
            if (numbers.size() != matrix.columns) {
                throw Argument_error(index, "The rows of a matrix must have the same length: " + std::to_string(matrix.columns)
                                            + " and " + std::to_string(numbers.size()) + " numbers");
            }
            for (const Value& number : numbers) {
                if (number.Is_list()) {
                    throw Argument_error(index, "A row of a matrix holds numbers, not lists");
                }
                matrix.cells.push_back(number.Get_complex());
            }
        }
        return matrix;
    }

    // A square matrix of at most MAX_MATRIX_SIZE rows
    Matrix Read_square(const Value& value, std::size_t index, std::string_view function) {
        Matrix matrix = Read_matrix(value, index, function, false);
        if (!matrix.Is_square()) {
            throw Argument_error(index, std::string(function) + " needs a square matrix, this one is " + Size_text(matrix));
        }
        if (matrix.rows > lang::MAX_MATRIX_SIZE) {
            throw Argument_error(index, std::string(function) + " works with at most " + std::to_string(lang::MAX_MATRIX_SIZE)
                                        + " rows");
        }
        return matrix;
    }

    Complex Rounded(const Complex& z, const Precision& precision) {
        return Complex(fn::Round_to_precision(z.Get_real(), precision), fn::Round_to_precision(z.Get_imaginary(), precision));
    }

    // Every number rounded to N + G digits; a vector stays a list of numbers
    Value To_value(const Matrix& matrix, const Precision& precision) {
        std::vector<Value> rows;
        for (std::size_t row = 0; row < matrix.rows; row++) {
            std::vector<Value> numbers;
            for (std::size_t column = 0; column < matrix.columns; column++) {
                numbers.emplace_back(Rounded(matrix.At(row, column), precision));
            }
            if (matrix.vector) {
                return Value::Make_list(std::move(numbers));
            }
            rows.push_back(Value::Make_list(std::move(numbers)));
        }
        return Value::Make_list(std::move(rows));
    }

    // About log10 |z|; very small for 0
    double Log10_size(const Complex& z) {
        double result = -std::numeric_limits<double>::infinity();
        for (const Number* part : {&z.Get_real(), &z.Get_imaginary()}) {
            if (!part->Is_zero()) {
                result = std::max(result, fn::Log10_abs(fn::To_decimal(*part, 20)));
            }
        }
        return result;
    }

    // a times b; the sums of the products get more digits, one per factor of 10 in their length
    Matrix Product(const Matrix& a, const Matrix& b, const Precision& precision, const std::atomic<bool>* cancel) {
        const Precision sums = fn::Loop_precision(precision, a.columns);
        Matrix result = Zero_matrix(a.rows, b.columns);
        for (std::size_t row = 0; row < a.rows; row++) {
            for (std::size_t column = 0; column < b.columns; column++) {
                num::Check_cancel(cancel);
                Complex sum;
                for (std::size_t k = 0; k < a.columns; k++) {
                    sum = num::Add(sum, num::Multiply(a.At(row, k), b.At(k, column), sums), sums);
                }
                result.At(row, column) = Rounded(sum, precision);
            }
        }
        return result;
    }

    // Gauss-Jordan elimination: what it found
    struct Elimination {
        std::vector<std::size_t> pivot_columns; // In the order of the rows
        Complex pivot_product = Complex(Number::From_int(1));
        bool swapped = false;                   // An odd number of row swaps: the determinant changes its sign
        bool noise = false;                     // A rounded number that is tiny against the others counted as 0
    };

    // Brings the first "columns" columns of the matrix into row echelon form: each pivot is the biggest number of its
    // column (fewer rounding errors). "reduce" also makes the pivots 1 and clears the numbers above them (Rref,
    // Inv): the columns after "columns" go along ([A | I]). A rounded number smaller than the biggest number of the
    // matrix times 10^-N is 0: its digits are only rounding errors.
    Elimination Eliminate(Matrix& matrix, std::size_t columns, bool reduce, const Precision& precision, const std::atomic<bool>* cancel) {
        double biggest = -std::numeric_limits<double>::infinity();
        for (const Complex& cell : matrix.cells) {
            biggest = std::max(biggest, Log10_size(cell));
        }
        const double noise_level = biggest - precision.significant_digits;
        Elimination result;
        const auto is_zero = [&](const Complex& z) {
            if (z.Is_zero()) {
                return true;
            }
            if (!z.Is_exact_value() && Log10_size(z) < noise_level) {
                result.noise = true;
                return true;
            }
            return false;
        };
        std::size_t row = 0;
        for (std::size_t column = 0; column < columns && row < matrix.rows; column++) {
            num::Check_cancel(cancel);
            std::optional<std::size_t> best;
            double best_size = -std::numeric_limits<double>::infinity();
            for (std::size_t candidate = row; candidate < matrix.rows; candidate++) {
                const Complex& z = matrix.At(candidate, column);
                if (!is_zero(z) && (!best || Log10_size(z) > best_size)) {
                    best = candidate;
                    best_size = Log10_size(z);
                }
            }
            if (!best) {
                continue;
            }
            if (*best != row) {
                for (std::size_t k = 0; k < matrix.columns; k++) {
                    std::swap(matrix.At(row, k), matrix.At(*best, k));
                }
                result.swapped = !result.swapped;
            }
            const Complex pivot = matrix.At(row, column);
            result.pivot_product = num::Multiply(result.pivot_product, pivot, precision);
            if (reduce) {
                for (std::size_t k = column; k < matrix.columns; k++) {
                    matrix.At(row, k) = num::Divide(matrix.At(row, k), pivot, precision);
                }
            }
            const Complex& top = matrix.At(row, column); // 1 after "reduce"
            for (std::size_t other = reduce ? 0 : row + 1; other < matrix.rows; other++) {
                if (other == row || matrix.At(other, column).Is_zero()) {
                    continue;
                }
                const Complex factor = num::Divide(matrix.At(other, column), top, precision);
                for (std::size_t k = column + 1; k < matrix.columns; k++) {
                    matrix.At(other, k) = num::Subtract(matrix.At(other, k), num::Multiply(factor, matrix.At(row, k), precision), precision);
                }
                // What is left in the pivot column is 0, only as exact as the factor
                matrix.At(other, column) = factor.Is_exact_value() ? Complex() : Complex(Number().Not_exact());
            }
            result.pivot_columns.push_back(column);
            row++;
        }
        // Rounding errors where there should be 0
        for (Complex& cell : matrix.cells) {
            if (!cell.Is_zero() && !cell.Is_exact_value() && Log10_size(cell) < noise_level) {
                cell = Complex(Number().Not_exact());
                result.noise = true;
            }
        }
        return result;
    }

    // The digits for an elimination of an n x n matrix: one more per factor of 10 in its n^3 steps
    Precision Elimination_precision(const Precision& precision, std::size_t size) {
        const auto steps = static_cast<std::uint64_t>(size) * size * size;
        return fn::Loop_precision(precision, steps);
    }

    Value Det(std::span<const Value> arguments, fn::Call_context& context) {
        Matrix matrix = Read_square(arguments[0], 0, "Det");
        const Precision inner = Elimination_precision(context.precision, matrix.rows);
        const Elimination found = Eliminate(matrix, matrix.columns, false, inner, context.cancel);
        if (found.pivot_columns.size() < matrix.rows) {
            const bool exact = !found.noise && std::ranges::all_of(matrix.cells, [](const Complex& z) { return z.Is_exact_value(); });
            return Value(exact ? Number() : Number().Not_exact());
        }
        const Complex determinant = found.swapped ? num::Negate(found.pivot_product) : found.pivot_product;
        return Value(Rounded(determinant, context.precision));
    }

    // The inverse, or an error at the argument "index"
    Matrix Inverse(const Matrix& matrix, std::size_t index, const Precision& precision, const std::atomic<bool>* cancel) {
        const std::size_t size = matrix.rows;
        Matrix both = Zero_matrix(size, 2 * size); // [A | I]
        for (std::size_t row = 0; row < size; row++) {
            for (std::size_t column = 0; column < size; column++) {
                both.At(row, column) = matrix.At(row, column);
            }
            both.At(row, size + row) = Complex(Number::From_int(1));
        }
        const Precision inner = Elimination_precision(precision, size);
        if (Eliminate(both, size, true, inner, cancel).pivot_columns.size() < size) {
            throw Argument_error(index, "This matrix has no inverse: its determinant is 0");
        }
        Matrix inverse = Zero_matrix(size, size);
        for (std::size_t row = 0; row < size; row++) {
            for (std::size_t column = 0; column < size; column++) {
                inverse.At(row, column) = both.At(row, size + column);
            }
        }
        return inverse;
    }

    Value Inv(std::span<const Value> arguments, fn::Call_context& context) {
        return To_value(Inverse(Read_square(arguments[0], 0, "Inv"), 0, context.precision, context.cancel), context.precision);
    }

    Value Transpose(std::span<const Value> arguments, fn::Call_context& context) {
        const Matrix matrix = Read_matrix(arguments[0], 0, "Transpose", true);
        Matrix result = Zero_matrix(matrix.columns, matrix.rows); // A vector becomes a column
        for (std::size_t row = 0; row < matrix.rows; row++) {
            for (std::size_t column = 0; column < matrix.columns; column++) {
                result.At(column, row) = matrix.At(row, column);
            }
        }
        return To_value(result, context.precision);
    }

    Value Trace(std::span<const Value> arguments, fn::Call_context& context) {
        const Matrix matrix = Read_square(arguments[0], 0, "Trace");
        const Precision sums = fn::Loop_precision(context.precision, matrix.rows);
        Complex sum;
        for (std::size_t i = 0; i < matrix.rows; i++) {
            sum = num::Add(sum, matrix.At(i, i), sums);
        }
        return Value(Rounded(sum, context.precision));
    }

    Matrix Reduced(const Value& value, std::string_view function, fn::Call_context& context, Elimination& found) {
        Matrix matrix = Read_matrix(value, 0, function, false);
        if (std::max(matrix.rows, matrix.columns) > lang::MAX_MATRIX_SIZE) {
            throw Argument_error(0, std::string(function) + " works with at most " + std::to_string(lang::MAX_MATRIX_SIZE)
                                    + " rows and columns");
        }
        found = Eliminate(matrix, matrix.columns, true, Elimination_precision(context.precision, std::max(matrix.rows, matrix.columns)),
                          context.cancel);
        return matrix;
    }

    Value Rref(std::span<const Value> arguments, fn::Call_context& context) {
        Elimination found;
        return To_value(Reduced(arguments[0], "Rref", context, found), context.precision);
    }

    Value Rank(std::span<const Value> arguments, fn::Call_context& context) {
        Elimination found;
        const Matrix reduced = Reduced(arguments[0], "Rank", context, found);
        const bool exact = !found.noise && std::ranges::all_of(reduced.cells, [](const Complex& z) { return z.Is_exact_value(); });
        const Number rank = Number::From_int(static_cast<std::int64_t>(found.pivot_columns.size()));
        return Value(exact ? rank : rank.Not_exact());
    }

    // The x with A @ x = b, for a square A without determinant 0. b is a vector or a matrix (several right sides).
    Value Linsolve(std::span<const Value> arguments, fn::Call_context& context) {
        const Matrix a = Read_square(arguments[0], 0, "Linsolve");
        const Matrix b = Read_matrix(arguments[1], 1, "Linsolve", true);
        const std::size_t size = a.rows;
        const std::size_t sides = b.vector ? 1 : b.columns;
        if ((b.vector ? b.columns : b.rows) != size) {
            throw Argument_error(1, "b needs " + std::to_string(size) + " numbers (one per row of A), it has "
                                    + std::to_string(b.vector ? b.columns : b.rows));
        }
        Matrix both = Zero_matrix(size, size + sides); // [A | b]
        for (std::size_t row = 0; row < size; row++) {
            for (std::size_t column = 0; column < size; column++) {
                both.At(row, column) = a.At(row, column);
            }
            for (std::size_t side = 0; side < sides; side++) {
                both.At(row, size + side) = b.vector ? b.At(0, row) : b.At(row, side);
            }
        }
        if (Eliminate(both, size, true, Elimination_precision(context.precision, size), context.cancel).pivot_columns.size() < size) {
            throw Argument_error(0, "This system has no single solution: the determinant of A is 0");
        }
        Matrix x = Zero_matrix(b.vector ? 1 : size, b.vector ? size : sides);
        x.vector = b.vector;
        for (std::size_t row = 0; row < size; row++) {
            for (std::size_t side = 0; side < sides; side++) {
                (b.vector ? x.At(0, row) : x.At(row, side)) = both.At(row, size + side);
            }
        }
        return To_value(x, context.precision);
    }

    Value Identity(std::span<const Value> arguments, fn::Call_context& context) {
        if (arguments[0].Is_list()) {
            throw Argument_error(0, "Identity needs a number n, not a list");
        }
        const std::int64_t size = fn::To_small_integer(fn::Arguments{arguments[0].Get_number()}, 0, "Identity", 1,
                                                       static_cast<std::int64_t>(lang::MAX_MATRIX_SIZE), context.precision);
        return To_value(Identity_matrix(static_cast<std::size_t>(size)), context.precision);
    }

    // A^n by squaring; Inv(A)^|n| for n < 0
    Value Mpow(std::span<const Value> arguments, fn::Call_context& context) {
        Matrix matrix = Read_square(arguments[0], 0, "Mpow");
        if (arguments[1].Is_list()) {
            throw Argument_error(1, "Mpow needs a whole number n here, not a list");
        }
        const std::int64_t n = fn::To_small_integer(fn::Arguments{Number(), arguments[1].Get_number()}, 1, "Mpow",
                                                    -MAX_MATRIX_POWER, MAX_MATRIX_POWER, context.precision);
        const std::uint64_t steps = static_cast<std::uint64_t>(n < 0 ? -n : n);
        const Precision inner = fn::Loop_precision(context.precision, steps * matrix.rows);
        if (n < 0) {
            matrix = Inverse(matrix, 0, inner, context.cancel);
        }
        Matrix result = Identity_matrix(matrix.rows);
        Matrix square = matrix;
        for (std::uint64_t rest = steps; rest > 0; rest /= 2) {
            if (rest % 2 == 1) {
                result = Product(result, square, inner, context.cancel);
            }
            if (rest > 1) {
                square = Product(square, square, inner, context.cancel);
            }
        }
        const Value value = To_value(result, context.precision);
        if (arguments[1].Is_exact()) {
            return value;
        }
        // A rounded n could be another whole number
        return lang::Element_wise(value, [](const Number& number) { return number.Not_exact(); },
                                  [](const Complex& z) { return Complex(z.Get_real().Not_exact(), z.Get_imaginary().Not_exact()); });
    }

    Value Shape(std::span<const Value> arguments, fn::Call_context&) {
        const Matrix matrix = Read_matrix(arguments[0], 0, "Shape", true);
        if (matrix.vector) {
            return Value::Make_list({Value(Number::From_int(static_cast<std::int64_t>(matrix.columns)))});
        }
        return Value::Make_list({Value(Number::From_int(static_cast<std::int64_t>(matrix.rows))),
                                 Value(Number::From_int(static_cast<std::int64_t>(matrix.columns)))});
    }

    constexpr std::array<std::pair<std::string_view, lang::List_function>, 10> MATRIX_FUNCTIONS = {{
        {"Det", Det}, {"Inv", Inv}, {"Transpose", Transpose}, {"Trace", Trace}, {"Rank", Rank}, {"Rref", Rref},
        {"Linsolve", Linsolve}, {"Identity", Identity}, {"Mpow", Mpow}, {"Shape", Shape},
    }};
}

namespace lang {

    Value Matrix_multiply(const Value& a, const Value& b, const dNumber::Precision& precision, const std::atomic<bool>* cancel) {
        for (std::size_t i = 0; i < 2; i++) {
            if (!(i == 0 ? a : b).Is_list()) {
                throw Argument_error(i, "@ multiplies matrices and vectors, for numbers use *");
            }
        }
        const Matrix left = Read_matrix(a, 0, "@", true);
        const Matrix right = Read_matrix(b, 1, "@", true);
        if (left.vector && right.vector) { // The dot product
            if (left.columns != right.columns) {
                throw Argument_error(1, "The vectors do not have the same length: " + std::to_string(left.columns) + " and "
                                        + std::to_string(right.columns) + " numbers");
            }
            Matrix column = right;
            column.rows = right.columns;
            column.columns = 1;
            return Value(Product(left, column, precision, cancel).At(0, 0));
        }
        if (right.vector) { // Matrix times vector: the vector is a column
            Matrix column = right;
            column.rows = right.columns;
            column.columns = 1;
            column.vector = false;
            if (left.columns != column.rows) {
                throw Argument_error(1, "The vector needs " + std::to_string(left.columns) + " numbers (one per column of the "
                                        "matrix), it has " + std::to_string(column.rows));
            }
            Matrix result = Product(left, column, precision, cancel);
            result.columns = result.rows; // Back to a list of numbers
            result.rows = 1;
            result.vector = true;
            return To_value(result, precision);
        }
        if (left.columns != right.rows) {
            throw Argument_error(1, left.vector ? "The vector has " + std::to_string(left.columns) + " numbers, the matrix "
                                                  + std::to_string(right.rows) + " rows: they must be the same"
                                                : "The matrices do not fit: " + Size_text(left) + " and " + Size_text(right)
                                                  + " (the columns of the first must match the rows of the second)");
        }
        Matrix result = Product(left, right, precision, cancel);
        result.vector = left.vector; // Vector times matrix: a vector
        return To_value(result, precision);
    }

    List_function Find_matrix_function(std::string_view builtin_name) {
        const auto found = std::ranges::find(MATRIX_FUNCTIONS, builtin_name, &std::pair<std::string_view, List_function>::first);
        return found == MATRIX_FUNCTIONS.end() ? nullptr : found->second;
    }
}
