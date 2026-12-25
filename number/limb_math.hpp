#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// The math of BigInt magnitudes: limbs of 9 decimal digits (base 10^9), lowest first, the highest never 0 (an empty
// list is 0). docs/PLAN.md, section 4.3: the school method for small numbers, Karatsuba for medium ones and a
// number-theoretic transform (NTT, an FFT with whole numbers modulo primes, so nothing is rounded) for big ones.
// Division uses long division, or for big divisors a reciprocal from Newton's method, which needs only
// multiplications.

namespace num {

    using Limbs = std::vector<std::uint32_t>;

    // From these sizes (limbs of the shorter factor) on, the faster method is used. The NTT also needs the result to
    // fit its transform (at most MAX_NTT_LIMBS); bigger products are split by Karatsuba first.
    constexpr std::size_t KARATSUBA_LIMBS = 128;
    constexpr std::size_t NTT_LIMBS = 1500;
    constexpr std::size_t MAX_NTT_LIMBS = std::size_t{1} << 23;
    // Division by Newton's method when the divisor and the quotient both have at least this many limbs
    constexpr std::size_t NEWTON_DIVISION_LIMBS = 120;

    // a * b with the best method for the size
    Limbs Multiply_limbs(const Limbs& a, const Limbs& b);
    // Each method alone, for tests and the benchmark
    Limbs Multiply_school(const Limbs& a, const Limbs& b);
    Limbs Multiply_karatsuba(const Limbs& a, const Limbs& b);
    Limbs Multiply_ntt(const Limbs& a, const Limbs& b); // Needs a.size() + b.size() <= MAX_NTT_LIMBS

    // u / v with the best method: quotient and remainder. Needs v not 0.
    void Divide_limbs(const Limbs& u, const Limbs& v, Limbs& quotient, Limbs& remainder);
    // Each method alone. Long division needs v.size() >= 2 and u >= v.
    void Divide_long(const Limbs& u, const Limbs& v, Limbs& quotient, Limbs& remainder);
    void Divide_newton(const Limbs& u, const Limbs& v, Limbs& quotient, Limbs& remainder);
}
