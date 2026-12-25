#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

// A new empty folder in the temp folder of the system, deleted again at the end of the test
class Temporary_folder {
public:
    Temporary_folder() {
        const auto number = std::random_device{}();
        this->path = std::filesystem::temp_directory_path() / ("exact_calculator_test_" + std::to_string(number));
        std::filesystem::create_directories(this->path);
    }
    ~Temporary_folder() {
        std::error_code ignored;
        std::filesystem::remove_all(this->path, ignored);
    }
    Temporary_folder(const Temporary_folder&) = delete;
    Temporary_folder& operator=(const Temporary_folder&) = delete;

    const std::filesystem::path& Get() const { return this->path; }

private:
    std::filesystem::path path;
};

// A test is a function that throws an exception if something is wrong.
// Random tests get a random generator instead. main.cpp seeds it and prints the seed when the test fails,
// so the same numbers can be tested again with "--seed".
struct Test {
    std::string name;
    std::function<void()> function;
    std::function<void(std::mt19937_64& random)> random_function;
};

inline Test Make_test(const std::string& name, std::function<void()> function) {
    return Test{name, std::move(function), nullptr};
}

inline Test Make_random_test(const std::string& name, std::function<void(std::mt19937_64& random)> function) {
    return Test{name, nullptr, std::move(function)};
}

std::vector<Test> Get_framework_tests(); // See framework_tests.cpp
std::vector<Test> Get_big_int_tests();   // See big_int_tests.cpp
std::vector<Test> Get_decimal_tests();   // See decimal_tests.cpp (also fractions)
std::vector<Test> Get_number_tests();    // See number_tests.cpp
std::vector<Test> Get_number_text_tests(); // See number_text_tests.cpp
std::vector<Test> Get_tokenizer_tests();   // See tokenizer_tests.cpp
std::vector<Test> Get_parser_tests();      // See parser_tests.cpp
std::vector<Test> Get_evaluator_tests();   // See evaluator_tests.cpp (also the session)
std::vector<Test> Get_console_tests();     // See console_tests.cpp (also settings, commands and the worker)
std::vector<Test> Get_functions_tests();   // See functions_tests.cpp (also If, Sum and Prod)
std::vector<Test> Get_power_tests();       // See power_tests.cpp (^, Sqrt, Root, Exp, Ln, Log)
std::vector<Test> Get_user_function_tests(); // See user_function_tests.cpp (f(x) := ...)
std::vector<Test> Get_session_file_tests();  // See session_file_tests.cpp (/save and /load)
std::vector<Test> Get_trig_tests();        // See trig_tests.cpp (Sin, Cos, Tan, Asin, Acos, Atan and the constants)
std::vector<Test> Get_input_help_tests();    // See input_help_tests.cpp (/func Name and the help while typing)
std::vector<Test> Get_list_tests();          // See list_tests.cpp ([...], indexing, item by item math, list functions)
std::vector<Test> Get_graph_tests();         // See graph_tests.cpp (the view, the points, /graph, saving, PNG)
std::vector<Test> Get_highlight_tests();     // See highlight_tests.cpp (colors of the input)
std::vector<Test> Get_more_functions_tests(); // See more_functions_tests.cpp (milestone 11: parts, hyperbolic, primes, statistics, lists)
std::vector<Test> Get_calculus_tests();        // See calculus_tests.cpp (Derivative, Integral, Solve)
std::vector<Test> Get_complex_tests();         // See complex_tests.cpp (4i, the math, the functions, the setting)
std::vector<Test> Get_matrix_tests();          // See matrix_tests.cpp (@, Det, Inv, Rref, Linsolve, ...)
std::vector<Test> Get_exact_form_tests();      // See exact_form_tests.cpp (Sqrt(8) = 2*Sqrt(2), Sin(Pi/6) = 1/2)
std::vector<Test> Get_math_layout_tests();     // See math_layout_tests.cpp (fractions, powers and roots like in a textbook)
std::vector<Test> Get_console_export_tests();  // See console_export_tests.cpp (/export as Markdown and LaTeX, Copy as LaTeX)
std::vector<Test> Get_graph_3d_tests();        // See graph_3d_tests.cpp (/graph3d, surfaces, space curves, the 3D view)
std::vector<Test> Get_ux_tests();            // See ux_tests.cpp (helpers of the user interface: all digits, ans, ...)
std::vector<Test> Get_random_tests();          // See random_tests.cpp (random calculations against answers found another way)

inline void Check(const std::string& what, bool is_true) {
    if (!is_true) {
        throw std::runtime_error("This is not true: " + what);
    }
}

// For whole numbers, bools and texts: everything std::format can print.
// Two types, so that "Check_equal("Count", some_int64, 5)" works without a cast.
template <typename Actual, typename Expected>
    requires std::equality_comparable_with<Actual, Expected>
void Check_equal(const std::string& what, const Actual& actual, const Expected& expected) {
    if (!(actual == expected)) {
        throw std::runtime_error(std::format("{} is {}, expected {}", what, actual, expected));
    }
}

inline void Check_text(const std::string& what, const std::string& actual, const std::string& expected) {
    if (actual != expected) {
        throw std::runtime_error(what + " is \"" + actual + "\", expected \"" + expected + "\"");
    }
}

// For comparing with double results. relative_error = how far apart they may be, relative to the bigger one.
// A double has about 16 digits, so 1e-12 leaves room for the rounding of a few operations.
inline void Check_near(const std::string& what, double actual, double expected, double relative_error = 1e-12) {
    const double allowed = relative_error * std::max(std::abs(actual), std::abs(expected));
    if (!(std::abs(actual - expected) <= allowed)) { // "!(<=)" so that NaN fails too
        throw std::runtime_error(std::format("{} is {:.17g}, expected {:.17g}", what, actual, expected));
    }
}

// Returns the error message, or an empty string if there was no error
inline std::string Get_error(const std::function<void()>& function) {
    try {
        function();
    } catch (const std::exception& e) {
        return e.what();
    }
    return "";
}

// The function has to throw an exception with this text in its message
inline void Check_error(const std::string& what, const std::string& expected_text, const std::function<void()>& function) {
    const std::string error = Get_error(function);
    if (error.empty() || !error.contains(expected_text)) {
        throw std::runtime_error(what + ": the error is \"" + error + "\", expected \"" + expected_text + "\"");
    }
}

// Random whole number from minimum to maximum (both included)
inline std::int64_t Random_int(std::mt19937_64& random, std::int64_t minimum, std::int64_t maximum) {
    return std::uniform_int_distribution<std::int64_t>(minimum, maximum)(random);
}
