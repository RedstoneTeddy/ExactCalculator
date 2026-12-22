#pragma once

#include <string_view>
#include <vector>

#include "../number/complex.hpp"
#include "function_tools.hpp"

// The built-in functions for complex numbers (docs/PLAN.md, section 5.9). They use the real functions for the parts,
// so a result is exact where the math allows it: Sqrt(-4) = 2i, Sqrt(3 + 4i) = 2 + i, (1 + i)^2 = 2i. The
// multi-valued functions give their principal value, with the branch cuts of DLMF (dlmf.nist.gov, chapter 4):
// Ln(z) has its angle in (-Pi, Pi], Sqrt(z) a real part >= 0, Asin(2) = Pi/2 - 1.3169...i, Atanh(2) = 0.5493... + Pi/2 i,
// Atan(2i) = Pi/2 + 0.5493...i.

namespace fn {

    using Complex_arguments = std::vector<num::Complex>;

    // The complex version of a built-in function of kind NORMAL
    struct Complex_version {
        std::string_view name; // As in the table of builtins: "Sqrt"
        num::Complex (*function)(const Complex_arguments& arguments, Call_context& context);
        // Real numbers that have no real result, but a complex one: Sqrt(-4), Ln(-1), Asin(2). They only use the
        // complex version when complex results are on (dNumber::Precision::complex_results). Null: always real.
        bool (*needs_complex)(const Arguments& arguments);
    };

    // Null when the function only works with real numbers (Floor, Gcd, ...)
    const Complex_version* Find_complex_version(std::string_view builtin_name);

    // The operator ^ with a complex base or exponent. A whole exponent multiplies (exact), otherwise
    // Exp(exponent * Ln(base)), the principal value: (-8)^(1/3) = 1 + 1.7320508075...i.
    num::Complex Complex_power(const num::Complex& base, const num::Complex& exponent, Call_context& context);
    // A negative base with an exponent that is not whole: complex with complex results on
    bool Power_needs_complex(const num::Number& base, const num::Number& exponent);

    // The real versions of the complex functions Re, Im, Conj and Arg
    num::Number Re(const Arguments& arguments, Call_context& context);   // x
    num::Number Im(const Arguments& arguments, Call_context& context);   // 0
    num::Number Conj(const Arguments& arguments, Call_context& context); // x
    num::Number Arg(const Arguments& arguments, Call_context& context);  // 0 for x >= 0, Pi for x < 0
}
