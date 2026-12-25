#pragma once

#include <atomic>
#include <vector>

#include "../data_classes/data_number.hpp"
#include "../number/complex.hpp"

// Polynomials for Roots (docs/PLAN.md, section 5.8): the coefficients from the values at a few points, and all
// roots, also the complex ones.

namespace lang {

    // The coefficients c0, c1, ..., cd of the polynomial of degree d (at most) with these values at x = 0, 1, ..., d.
    // Exact when all values are exact.
    std::vector<num::Complex> Polynomial_from_values(const std::vector<num::Complex>& values, const dNumber::Precision& precision,
                                                     const std::atomic<bool>* cancel);

    // All roots of c0 + c1 x + ... + cd x^d, each as often as it counts: x^3 - x^2 gives [0, 0, 1]. The real roots
    // first, from small to big, then the complex ones by their real part, then their imaginary part.
    // A root is exact when it is a fraction (or a + bi with fractions) that makes the polynomial exactly 0. The others
    // are rounded to the digits of "precision". With exact coefficients a root that counts several times is as
    // precise as the others; with rounded coefficients it can have fewer correct digits.
    // Throws std::runtime_error when every x is a root (all c are 0) or a number is too big for the search.
    std::vector<num::Complex> Polynomial_roots(const std::vector<num::Complex>& coefficients, const dNumber::Precision& precision,
                                               const std::atomic<bool>* cancel);

    // The highest degree Roots works with: Aberth's method needs about d^2 steps per round
    constexpr int MAX_ROOTS_DEGREE = 200;
}
