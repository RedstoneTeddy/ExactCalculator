#include "constants.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>

#include "function_tools.hpp"
#include "trig_math.hpp"

// "Library-private" functions
namespace {
    using dNumber::Precision;
    using num::BigInt;
    using num::Number;

    // Exact: Pi keeps its exact form, so Sin(Pi/6) = 1/2 and Pi/Pi = 1 (docs/PLAN.md, section 4.5)
    Number Pi_value(const Precision& precision, const std::atomic<bool>* cancel) {
        const num::Decimal digits = fn::Rounded_result(fn::Pi(precision.Working_digits() + 3, cancel), precision).Get_decimal();
        return Number::From_exact_form(num::Exact_form::Pi(), digits);
    }

    Number E_value(const Precision& precision, const std::atomic<bool>* cancel) {
        return fn::Rounded_result(fn::E(precision.Working_digits() + 3, cancel), precision);
    }

    // mantissa * 10^exponent, a measured value: not exact
    Number Measured(std::int64_t mantissa, std::int64_t exponent, const Precision& precision) {
        return Number::From_decimal(num::Make_decimal(BigInt(mantissa), exponent, precision.Working_digits()).value, false);
    }

    // Gravitational constant in m^3 / (kg s^2), CODATA 2018 and 2022
    Number G_value(const Precision& precision, const std::atomic<bool>*) {
        return Measured(667430, -16, precision); // 6.67430e-11
    }

    // Speed of light in m/s: exact, because the metre is defined by it
    Number C_value(const Precision& precision, const std::atomic<bool>*) {
        return Number::From_fraction(num::Fraction{BigInt(299'792'458)}, precision);
    }

    // Atomic mass constant in kg, CODATA 2022
    Number U_value(const Precision& precision, const std::atomic<bool>*) {
        return Measured(166'053'906'892, -38, precision); // 1.66053906892e-27
    }

    // Infinity is no number: only Integral and Limit know it, from how they are written
    [[noreturn]] Number Inf_value(const Precision&, const std::atomic<bool>*) {
        throw std::runtime_error(std::string(fn::INF_MESSAGE));
    }

    // i is a complex number: the evaluator makes it (lang::Value), a Number can not hold it
    [[noreturn]] Number I_value(const Precision&, const std::atomic<bool>*) {
        throw std::runtime_error("i is a complex number (a bug: the evaluator makes it)");
    }

    const std::array<fn::Constant, 7> CONSTANTS = {{
        {"Pi", true, false, Pi_value, "3.14159265...", "Half the way around a circle of radius 1. Also pi or PI. "
         "Exact: results keep Pi as a symbol, so Pi/Pi = 1 and Sin(Pi/6) = 1/2."},
        {"E", false, false, E_value, "2.71828182...", "Euler's number, the base of Ln: Ln(E) = 1. Only as a capital E."},
        {"G", false, true, G_value, "6.67430e-11", "Gravitational constant in m^3/(kg s^2). Measured, so never exact."},
        {"C", false, false, C_value, "299792458", "Speed of light in m/s. Exact (the metre is defined by it)."},
        {"U", false, true, U_value, "1.66053906892e-27", "Atomic mass constant in kg. Measured, so never exact."},
        {"i", false, false, I_value, "Sqrt(-1)",
         "The imaginary unit: i^2 = -1. Complex numbers are written like 3 + 4i or 3 + 4*i. Only as a small i."},
        {"Inf", true, false, Inf_value, "infinity",
         "Only as an end of Integral or the point of Limit: Integral(x=0, Inf, Exp(-x)) = 1. Also inf or INF."},
    }};

    bool Equal_ignoring_case(std::string_view a, std::string_view b) {
        return std::ranges::equal(a, b, [](char x, char y) {
            const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
            return lower(x) == lower(y);
        });
    }
}

namespace fn {

    const Constant* Find_constant(std::string_view name) {
        const auto found = std::ranges::find_if(CONSTANTS, [&](const Constant& constant) {
            return constant.any_case ? Equal_ignoring_case(constant.name, name) : constant.name == name;
        });
        return found == CONSTANTS.end() ? nullptr : &*found;
    }

    std::span<const Constant> Get_constants() {
        return CONSTANTS;
    }
}
