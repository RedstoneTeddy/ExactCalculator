#pragma once

#include "function_tools.hpp"

// Functions of whole numbers. Results with more than N + G digits are rounded, like everywhere.

namespace fn {

    num::Number Gcd(const Arguments& arguments, Call_context& context); // Two or more numbers; never negative
    num::Number Lcm(const Arguments& arguments, Call_context& context); // Two or more numbers; never negative
    num::Number Fac(const Arguments& arguments, Call_context& context); // n! for n >= 0
    num::Number Choose(const Arguments& arguments, Call_context& context); // n over k; 0 when k > n
    num::Number Perm(const Arguments& arguments, Call_context& context);   // n! / (n-k)!; 0 when k > n
    num::Number Nthprime(const Arguments& arguments, Call_context& context); // Nthprime(1) = 2

    // One multiplication per step, so these limits keep a calculation below about a minute.
    // Bigger factorials need the Gamma function, which comes with the hard functions (milestone 5).
    constexpr std::int64_t MAX_FACTORIAL = 10'000'000;
    constexpr std::int64_t MAX_CHOOSE_K = 10'000'000; // The smaller of k and n-k
    // The sieve for the 10 millionth prime (179424673) needs about 11 MB
    constexpr std::int64_t MAX_NTH_PRIME = 10'000'000;
}
