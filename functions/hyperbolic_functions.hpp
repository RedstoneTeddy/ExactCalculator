#pragma once

#include "function_tools.hpp"

// The hyperbolic functions and their inverse functions, from Exp and Ln. Only Sinh(0), Cosh(0), Tanh(0),
// Asinh(0), Acosh(1) and Atanh(0) are exact, all other results are rounded.
// Close to 0, e^x - e^-x loses its first digits, so then everything is calculated with that many more digits.

namespace fn {

    num::Number Sinh(const Arguments& arguments, Call_context& context);  // (e^x - e^-x) / 2
    num::Number Cosh(const Arguments& arguments, Call_context& context);  // (e^x + e^-x) / 2
    num::Number Tanh(const Arguments& arguments, Call_context& context);  // Sinh(x) / Cosh(x), from -1 to 1
    num::Number Asinh(const Arguments& arguments, Call_context& context); // Ln(x + Sqrt(x^2 + 1))
    num::Number Acosh(const Arguments& arguments, Call_context& context); // Ln(x + Sqrt(x^2 - 1)) for x >= 1
    num::Number Atanh(const Arguments& arguments, Call_context& context); // Ln((1 + x) / (1 - x)) / 2 for -1 < x < 1
}
