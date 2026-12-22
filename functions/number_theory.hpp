#pragma once

#include <vector>

#include "function_tools.hpp"

// Parts of fractions, prime numbers and Fibonacci numbers

namespace fn {

    // The numerator and denominator of a fraction: Num(6/4) = 3, Den(6/4) = 2. A whole number has Den 1.
    // A rounded decimal has no exact fraction, that is an error (Fraction finds a close one).
    num::Number Num(const Arguments& arguments, Call_context& context);
    num::Number Den(const Arguments& arguments, Call_context& context);

    // The fraction closest to "value" with a denominator of at most "max_denominator" (>= 1), from the continued
    // fraction of value (like Python's Fraction.limit_denominator)
    num::Fraction Best_fraction(const num::Fraction& value, const num::BigInt& max_denominator);
    // Fraction(x), Fraction(x, max_denominator): Best_fraction with at most DEFAULT_MAX_DENOMINATOR.
    // The result is exact when x is exact, or when every value within the N digits of x has the same answer.
    num::Number Fraction_of(const Arguments& arguments, Call_context& context);
    constexpr std::int64_t DEFAULT_MAX_DENOMINATOR = 1'000'000;

    // 1 if n is a prime number, otherwise 0. Proven up to PROVEN_PRIME_LIMIT; above it the test can in theory be
    // wrong (with a chance far below 10^-30), so then the result is not exact.
    num::Number Isprime(const Arguments& arguments, Call_context& context);
    // The prime factors from small to big, each as often as it divides: Factor(12) = [2, 2, 3]. A negative n gets
    // the factor -1 first, 1 gives []. n = 0 is an error. Can take very long for a product of two big primes, but
    // it can be cancelled.
    std::vector<num::Number> Factor(const Arguments& arguments, Call_context& context);
    // All divisors of |n| from small to big: Divisors(12) = [1, 2, 3, 4, 6, 12]
    std::vector<num::Number> Divisors(const Arguments& arguments, Call_context& context);
    // Euler's totient: how many of 1 to n have no common factor with n. Phi(12) = 4.
    num::Number Phi(const Arguments& arguments, Call_context& context);
    // The Fibonacci numbers: Fib(0) = 0, Fib(1) = 1, Fib(n) = Fib(n-1) + Fib(n-2), also for negative n
    num::Number Fib(const Arguments& arguments, Call_context& context);

    inline const char* const PROVEN_PRIME_LIMIT_TEXT = "3.3 * 10^24";
    constexpr std::size_t MAX_DIVISORS = 1'000'000; // As long as a list can be
    constexpr std::int64_t MAX_EXACT_FIB = 100'000;  // Above, Fib is calculated from Phi^n / Sqrt(5), rounded
    constexpr std::int64_t MAX_FIB = 1'000'000'000'000'000;
}
