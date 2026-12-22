#pragma once

#include <atomic>
#include <cstdint>

#include "../number/decimal.hpp"

// Pi, e and the trigonometric functions of decimals with any number of digits (docs/PLAN.md, section 5.4).
// Angles are in radians. Like real_math.hpp: "digits" significant digits, the last one can be off by one.

namespace fn {

    // Sin and Cos need Pi with as many more digits as x has before the point, so x has a limit
    constexpr std::int64_t MAX_TRIG_DIGITS_BEFORE_POINT = 100'000;

    num::Decimal Pi(std::int64_t digits, const std::atomic<bool>* cancel);
    num::Decimal E(std::int64_t digits, const std::atomic<bool>* cancel);

    struct Sin_cos {
        num::Decimal sin;
        num::Decimal cos;
    };
    // Both at once, because they share the work. |x| must be below 10^MAX_TRIG_DIGITS_BEFORE_POINT.
    Sin_cos Sin_cos_of_decimal(const num::Decimal& x, std::int64_t digits, const std::atomic<bool>* cancel);

    num::Decimal Atan_of_decimal(const num::Decimal& x, std::int64_t digits, const std::atomic<bool>* cancel);
    num::Decimal Asin_of_decimal(const num::Decimal& x, std::int64_t digits, const std::atomic<bool>* cancel); // -1 <= x <= 1
    num::Decimal Acos_of_decimal(const num::Decimal& x, std::int64_t digits, const std::atomic<bool>* cancel); // -1 <= x <= 1
}
