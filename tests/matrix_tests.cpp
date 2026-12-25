#include "test_tools.hpp"

#include <format>
#include <string>
#include <vector>

#include "calculation_tools.hpp"

// Tests for matrices and vectors: @ and the functions Det, Inv, Transpose, Trace, Rank, Rref, Linsolve, Identity,
// Mpow and Shape. With exact numbers every result is exact, so most checks compare the whole text.

using namespace calculation_tests;

// "Library-private" functions
namespace {
    void Test_multiply() {
        Check_text("Matrix @ matrix", Result("[[1, 2], [3, 4]] @ [[5, 6], [7, 8]]"), "= [[19, 22], [43, 50]]");
        Check_text("* is item by item", Result("[[1, 2], [3, 4]] * [[5, 6], [7, 8]]"), "= [[5, 12], [21, 32]]");
        Check_text("Matrix @ vector", Result("[[1, 2], [3, 4]] @ [1, 1]"), "= [3, 7]");
        Check_text("Vector @ matrix", Result("[1, 1] @ [[1, 2], [3, 4]]"), "= [4, 6]");
        Check_text("Dot product", Result("[1, 2, 3] @ [4, 5, 6]"), "= 32");
        Check_text("Not square", Result("[[1, 2, 3]] @ [[1], [2], [3]]"), "= [[14]]");
        Check_text("Fractions", Result("[[1/2, 0], [0, 1/3]] @ [[2, 0], [0, 3]]"), "= [[1, 0], [0, 1]]");
        Check_text("Complex", Result("[[i, 0], [0, 1]] @ [[i, 0], [0, 1]]"), "= [[-1, 0], [0, 1]]");
        Check_text("Same strength as *", Result("2 * [[1, 0], [0, 1]] @ [1, 2] + 1"), "= [3, 5]");
        Check_text("Variables", Result("A = [[1, 1], [1, 0]]"), "= [[1, 1], [1, 0]]");
        Check_text("Exact forms", Result("[[Sqrt(2), 0], [0, 1]] @ [Sqrt(2), 1]"), "= [2, 1]");
        Check_text("Rounded", Result("[[E, 0], [0, 1]] @ [1/E, 1]"), APPROX + "[1.000000000\xE2\x80\xA6, 1]");
        Check_text("Numbers", Marked_error("2 @ [1, 2]"), "2 @ [1, 2]\n^ @ multiplies matrices and vectors, for numbers use *");
        Check_text("Sizes", Marked_error("[[1, 2], [3, 4]] @ [[1, 2, 3]]"),
                   "[[1, 2], [3, 4]] @ [[1, 2, 3]]\n                   ^^^^^^^^^^^ The matrices do not fit: 2 x 2 and 1 x 3 (the columns "
                   "of the first must match the rows of the second)");
        Check_text("Vector lengths", Marked_error("[1, 2] @ [1, 2, 3]"),
                   "[1, 2] @ [1, 2, 3]\n         ^^^^^^^^^ The vectors do not have the same length: 2 and 3 numbers");
        Check_text("Uneven rows", Marked_error("[[1, 2], [3]] @ [1, 2]"),
                   "[[1, 2], [3]] @ [1, 2]\n^^^^^^^^^^^^^ The rows of a matrix must have the same length: 2 and 1 numbers");
    }

    void Test_determinant_and_inverse() {
        Check_text("Det 2 x 2", Result("Det([[1, 2], [3, 4]])"), "= -2");
        Check_text("Det 3 x 3", Result("Det([[2, 0, 1], [1, 3, 2], [1, 1, 1]])"), "= 0");
        Check_text("Det of a swap", Result("Det([[0, 1], [1, 0]])"), "= -1");
        Check_text("Det of fractions", Result("Det([[1/2, 1/3], [1/4, 1/5]])"), "= 0.01666666667\xE2\x80\xA6 (1/60)");
        Check_text("Det of 1 x 1", Result("Det([[7]])"), "= 7");
        Check_text("Det complex", Result("Det([[1, i], [i, 1]])"), "= 2");
        Check_text("Det Hilbert", Result("Det([[1, 1/2, 1/3], [1/2, 1/3, 1/4], [1/3, 1/4, 1/5]])"),
                   "= 0.0004629629630\xE2\x80\xA6 (1/2160)");
        Check_text("Inv", Result("Inv([[1, 2], [3, 4]])"), "= [[-2, 1], [1.5, -0.5]]");
        Check_text("Inv times A", Result("Inv([[2, 1, 1], [1, 3, 2], [1, 0, 0]]) @ [[2, 1, 1], [1, 3, 2], [1, 0, 0]]"),
                   "= [[1, 0, 0], [0, 1, 0], [0, 0, 1]]");
        Check_text("Inv complex", Result("Inv([[i, 0], [0, 2]])"), "= [[-i, 0], [0, 0.5]]");
        Check_text("Exact det", Result("Det([[Sqrt(2), 1], [1, Sqrt(2)]])"), "= 1");
        Check_text("Rounded det", Result("Det([[E, 1], [1, 1/E]])"), APPROX + "0");
        Check_text("No inverse", Marked_error("Inv([[1, 2], [2, 4]])"),
                   "Inv([[1, 2], [2, 4]])\n    ^^^^^^^^^^^^^^^^ This matrix has no inverse: its determinant is 0");
        Check_text("Not square", Marked_error("Det([[1, 2, 3], [4, 5, 6]])"),
                   "Det([[1, 2, 3], [4, 5, 6]])\n    ^^^^^^^^^^^^^^^^^^^^^^ Det needs a square matrix, this one is 2 x 3");
        Check_text("A number", Marked_error("Det(5)"), "Det(5)\n    ^ Det needs a matrix, like [[1, 2], [3, 4]], not a number");
        // A rounded matrix that should have no inverse: the rounding errors are noise
        Check_text("Rounded singular", Result("Det([[E, 2*E], [1, 2]])"), APPROX + "0");
        // Roots stay exact through the elimination
        Check_text("Singular with roots", Result("Det([[Sqrt(2), Sqrt(8)], [1, 2]])"), "= 0");
        Check_text("Det with roots", Result("Det([[Sqrt(2), 1], [1, Sqrt(3)]])"), "= 1.449489743\xE2\x80\xA6 (Sqrt(6) - 1)");
        Check_text("Inv with roots", Result("Inv([[Sqrt(2), 1], [1, Sqrt(2)]])"),
                   "= [[1.414213562\xE2\x80\xA6 (Sqrt(2)), -1], [-1, 1.414213562\xE2\x80\xA6 (Sqrt(2))]]");
    }

    void Test_other_functions() {
        Check_text("Transpose", Result("Transpose([[1, 2, 3], [4, 5, 6]])"), "= [[1, 4], [2, 5], [3, 6]]");
        Check_text("Transpose of a vector", Result("Transpose([1, 2])"), "= [[1], [2]]");
        Check_text("Trace", Result("Trace([[1, 2], [3, 4]])"), "= 5");
        Check_text("Rank", Result("Rank([[1, 2], [2, 4]])"), "= 1");
        Check_text("Rank full", Result("Rank([[1, 2, 3], [4, 5, 6], [7, 8, 10]])"), "= 3");
        Check_text("Rank zero", Result("Rank([[0, 0], [0, 0]])"), "= 0");
        Check_text("Rref", Result("Rref([[1, 2, 3], [4, 5, 6]])"), "= [[1, 0, -1], [0, 1, 2]]");
        Check_text("Linsolve", Result("Linsolve([[2, 1], [1, 3]], [3, 5])"), "= [0.8, 1.4]");
        Check_text("Linsolve exact", Result("Linsolve([[2, 1], [1, 3]], [3, 5]) == [4/5, 7/5]"), "= [1, 1]");
        Check_text("Linsolve matrix", Result("Linsolve([[1, 0], [0, 2]], [[1, 2], [4, 6]])"), "= [[1, 2], [2, 3]]");
        Check_text("Identity", Result("Identity(3)"), "= [[1, 0, 0], [0, 1, 0], [0, 0, 1]]");
        Check_text("Mpow Fibonacci", Result("Mpow([[1, 1], [1, 0]], 10)"), "= [[89, 55], [55, 34]]");
        Check_text("Mpow 0", Result("Mpow([[1, 1], [1, 0]], 0)"), "= [[1, 0], [0, 1]]");
        Check_text("Mpow -1", Result("Mpow([[1, 1], [1, 0]], -1)"), "= [[0, 1], [1, -1]]");
        Check_text("Mpow big", Result("Mpow([[1, 1], [1, 0]], 300)[0][1] == Fib(300)"), "= 1");
        Check_text("Shape", Result("Shape([[1, 2, 3], [4, 5, 6]])"), "= [2, 3]");
        Check_text("Shape of a vector", Result("Shape([1, 2, 3])"), "= [3]");
        Check_text("Dot", Result("Dot([1, i], [1, i])"), "= 0");
        Check_text("Linsolve no solution", Marked_error("Linsolve([[1, 2], [2, 4]], [1, 2])"),
                   "Linsolve([[1, 2], [2, 4]], [1, 2])\n         ^^^^^^^^^^^^^^^^ This system has no single solution: the determinant of A is 0");
        Check_text("Linsolve b", Marked_error("Linsolve([[1, 0], [0, 1]], [1, 2, 3])"),
                   "Linsolve([[1, 0], [0, 1]], [1, 2, 3])\n                           ^^^^^^^^^ b needs 2 numbers (one per row of A), it has 3");
        Check_text("Identity of a list", Marked_error("Identity([2])"), "Identity([2])\n         ^^^ Identity needs a number n, not a list");
    }

    // Exact results against rounded ones: a 6 x 6 matrix of random whole numbers
    void Test_random(std::mt19937_64& random) {
        for (int round = 0; round < 10; round++) {
            std::string matrix = "[";
            for (int row = 0; row < 6; row++) {
                matrix += row == 0 ? "[" : ", [";
                for (int column = 0; column < 6; column++) {
                    matrix += (column == 0 ? "" : ", ") + std::to_string(Random_int(random, -9, 9));
                }
                matrix += "]";
            }
            matrix += "]";
            const std::string det = Exact("Det(" + matrix + ")");
            if (det == "0") {
                continue;
            }
            // The same with each number times Sqrt(2)^2 (rounded): Det has the same digits
            const std::string rounded = std::format("Det({} * Sqrt(2)^2) / 2^6", matrix);
            Check("Det of " + matrix, Same_digits(To_decimal(Value("Det(" + matrix + ")"), 100), To_decimal(Value(rounded), 100)) >= 95);
            Check_text("Inv of " + matrix, Result(std::format("Inv({0}) @ {0} == Identity(6)", matrix)),
                       "= [[1, 1, 1, 1, 1, 1], [1, 1, 1, 1, 1, 1], [1, 1, 1, 1, 1, 1], [1, 1, 1, 1, 1, 1], [1, 1, 1, 1, 1, 1], [1, 1, 1, 1, 1, 1]]");
            const std::string b = std::format("[{}, {}, {}, {}, {}, {}]", Random_int(random, -9, 9), Random_int(random, -9, 9),
                                              Random_int(random, -9, 9), Random_int(random, -9, 9), Random_int(random, -9, 9),
                                              Random_int(random, -9, 9));
            Check_text("Linsolve of " + matrix, Result(std::format("{0} @ Linsolve({0}, {1}) == {1}", matrix, b)),
                       "= [1, 1, 1, 1, 1, 1]");
        }
    }

    void Test_derivative() {
        Check_text("Derivative through @", Result("Derivative(x=2, [[x, 1], [0, x]] @ [x, 1])"), "= [4, 1]");
        Check_text("Not through Det", Marked_error("Derivative(x=1, Det([[x, 1], [1, x]]))"),
                   "Derivative(x=1, Det([[x, 1], [1, x]]))\n                ^^^^^^^^^^^^^^^^^^^^^ A derivative can not go through Det when it depends on x");
        Check_text("Derivative of Trace", Result("Derivative(x=3, Trace([[x^2, 1], [1, x]]))"), "= 7");
    }
}

std::vector<Test> Get_matrix_tests() {
    return {
        Make_test("Matrices: @", Test_multiply),
        Make_test("Matrices: Det and Inv", Test_determinant_and_inverse),
        Make_test("Matrices: the other functions", Test_other_functions),
        Make_test("Matrices: derivatives", Test_derivative),
        Make_random_test("Matrices: random exact and rounded", Test_random),
    };
}
