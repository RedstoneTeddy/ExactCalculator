#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "../data_classes/data_number.hpp"
#include "../number/number.hpp"

namespace fn {

    // A problem with one argument. The evaluator marks that argument in the input:
    //   Fac(2.5)
    //       ^^^ Fac needs a whole number
    class Argument_error : public std::runtime_error {
    public:
        Argument_error(std::size_t index, const std::string& message) : std::runtime_error(message), index(index) {}
        std::size_t Get_index() const { return this->index; }

    private:
        std::size_t index;
    };

    // What a built-in function may use besides its arguments
    struct Call_context {
        dNumber::Precision precision;
        std::mt19937_64& random;               // The generator of the session (Random, RandomInt)
        const std::atomic<bool>* cancel;       // Long loops check it; may be null
        // A function may set it when its result is rounded for another reason than "too many digits", like
        // "This square root is not a fraction". /why shows it.
        std::string loss_reason = {};
    };

    using Arguments = std::vector<num::Number>;

    // The whole number in arguments[index]. Throws an Argument_error "<function> needs a whole number" otherwise,
    // or when it is too big to be written out (like 1e1000000000000).
    num::BigInt To_integer(const Arguments& arguments, std::size_t index, std::string_view function,
                           const dNumber::Precision& precision);
    // The same, but it also has to be from minimum to maximum
    std::int64_t To_small_integer(const Arguments& arguments, std::size_t index, std::string_view function,
                                  std::int64_t minimum, std::int64_t maximum, const dNumber::Precision& precision);

    // A whole number as a Number: a fraction while it has at most N + G digits, otherwise a rounded decimal
    num::Number From_integer(const num::BigInt& value, const dNumber::Precision& precision, bool exact);
    // The same value with another exact flag
    num::Number With_exact(const num::Number& value, bool exact, const dNumber::Precision& precision);
    // Rounds a value that was calculated with more digits (see Loop_precision) to N + G digits
    num::Number Round_to_precision(const num::Number& value, const dNumber::Precision& precision);
    bool All_exact(const Arguments& arguments);
    // Exact values, also exact forms like Sqrt(2). Only for results that are one of the arguments or are decided
    // exactly (num::Compare is exact for forms); digits calculated from a form are rounded.
    bool All_exact_values(const Arguments& arguments);

    // The result of a function that is no fraction (Sqrt(2), Sin(1)): rounded to N + G digits, not exact
    num::Number Rounded_result(const num::Decimal& value, const dNumber::Precision& precision);
    // "<what> is not a fraction, so it was rounded to 120 (N + G) digits", for /why
    std::string Not_a_fraction_reason(std::string_view what, const dNumber::Precision& precision);
    // "<what> can not be written with fractions, roots and Pi, so it was rounded to 120 (N + G) digits", for /why
    std::string No_exact_form_reason(std::string_view what, const dNumber::Precision& precision);

    // A loop of many steps rounds in every step, and the small errors add up. With this many more guard digits
    // they stay far away from the N digits: one more digit for every factor of 10 in the number of steps.
    dNumber::Precision Loop_precision(const dNumber::Precision& precision, std::uint64_t steps);
}
