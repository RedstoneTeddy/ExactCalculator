#include "random_functions.hpp"

#include <stdexcept>

namespace fn {

    num::BigInt Random_below(const num::BigInt& limit, std::mt19937_64& random) {
        if (limit.Sign() <= 0) {
            throw std::runtime_error("Random_below needs a positive limit");
        }
        // Random limbs (base 10^9) with as many digits as the limit, until one is below it.
        // The top limb only gets as many digits as the limit has there, so at least 1 of 10 tries fits.
        const std::uint64_t digits = limit.Digit_count();
        const std::size_t limb_count = static_cast<std::size_t>((digits + 8) / 9);
        std::uint32_t top_limit = 1;
        for (std::uint64_t i = 0; i < digits - 9 * (limb_count - 1); i++) {
            top_limit *= 10;
        }
        std::uniform_int_distribution<std::uint32_t> limb(0, 999'999'999);
        std::uniform_int_distribution<std::uint32_t> top(0, top_limit - 1);
        while (true) {
            std::vector<std::uint32_t> limbs(limb_count);
            for (std::size_t i = 0; i + 1 < limb_count; i++) {
                limbs[i] = limb(random);
            }
            limbs[limb_count - 1] = top(random);
            num::BigInt candidate = num::BigInt::From_limbs(false, std::move(limbs));
            if (candidate < limit) {
                return candidate;
            }
        }
    }

    num::Number Random_int(const Arguments& arguments, Call_context& context) {
        num::BigInt low(0);
        num::BigInt high = To_integer(arguments, 0, "RandomInt", context.precision);
        if (arguments.size() == 2) {
            low = high;
            high = To_integer(arguments, 1, "RandomInt", context.precision);
            if (high < low) {
                throw Argument_error(1, "RandomInt(a, b) needs a <= b");
            }
        } else if (high.Is_negative()) {
            throw Argument_error(0, "RandomInt(n) needs n >= 0");
        }
        const num::BigInt value = low + Random_below(high - low + num::BigInt(1), context.random);
        return From_integer(value, context.precision, All_exact(arguments));
    }

    num::Number Random(const Arguments&, Call_context& context) {
        // m / 10^N with a random m below 10^N: every digit is random, and the value is exact
        const auto digits = static_cast<std::uint64_t>(context.precision.significant_digits);
        const num::BigInt scale = num::BigInt::Power_of_ten(digits);
        const num::BigInt numerator = Random_below(scale, context.random);
        return num::Number::From_fraction(num::Make_fraction(numerator, scale), context.precision, true);
    }
}
