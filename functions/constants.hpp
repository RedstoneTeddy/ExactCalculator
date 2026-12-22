#pragma once

#include <atomic>
#include <span>
#include <string_view>

#include "../data_classes/data_number.hpp"
#include "../number/number.hpp"

// The built-in constants (docs/PLAN.md, section 5.4). Pi works in any case (pi, PI). The one-letter names E, G, C
// and U only work as capitals, so e, g, c and u stay free for variables. A variable with the same name hides a
// constant.

namespace fn {

    struct Constant {
        std::string_view name;        // How it is written in messages and the help: "Pi"
        bool any_case;                // Also found as "pi" or "PI"
        bool measured;                // Known only to some digits (G, U): never exact
        // The value with N + G digits. Pi and E are not fractions, so they are rounded and not exact. C is exact.
        num::Number (*value)(const dNumber::Precision& precision, const std::atomic<bool>* cancel);
        std::string_view shown;       // "3.14159265..." for the help
        std::string_view description;
    };

    // Null if there is none
    // Inf is in the list of constants, but it has no value: only Integral(x=0, Inf, f) and Limit(x=Inf, f) use it
    constexpr std::string_view INF_NAME = "Inf";
    constexpr std::string_view INF_MESSAGE = "Inf is no number. It can only be an end of Integral or the point of Limit: "
                                             "Integral(x=0, Inf, f), Limit(x=Inf, f)";

    const Constant* Find_constant(std::string_view name);
    std::span<const Constant> Get_constants();
}
