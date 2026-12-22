#pragma once

#include <random>

#include "function_tools.hpp"

// Random numbers from the generator of the session. The results are exact: a random number is a known number.

namespace fn {

    num::Number Random_int(const Arguments& arguments, Call_context& context); // RandomInt(n): 0 to n, RandomInt(a, b): a to b
    num::Number Random(const Arguments& arguments, Call_context& context);     // From 0 (included) to 1 (not), with N digits

    // Uniform from 0 to limit - 1, also for limits with thousands of digits. limit must be positive.
    num::BigInt Random_below(const num::BigInt& limit, std::mt19937_64& random);
}
