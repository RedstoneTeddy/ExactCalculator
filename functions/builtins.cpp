#include "builtins.hpp"

#include <algorithm>
#include <array>

#include "basic_functions.hpp"
#include "integer_functions.hpp"
#include "random_functions.hpp"

// "Library-private" functions
namespace {
    using fn::Builtin_kind;

    const std::array<fn::Builtin, 17> BUILTINS = {{
        {"Abs", 1, 1, Builtin_kind::NORMAL, fn::Abs, "Abs(x)", "Distance from 0: Abs(-3) = 3"},
        {"Round", 1, 2, Builtin_kind::NORMAL, fn::Round, "Round(x), Round(x, d)",
         "Half away from 0: Round(2.5) = 3, Round(3.14159, 2) = 3.14"},
        {"Floor", 1, 1, Builtin_kind::NORMAL, fn::Floor, "Floor(x)", "Round down: Floor(-2.5) = -3"},
        {"Ceil", 1, 1, Builtin_kind::NORMAL, fn::Ceil, "Ceil(x)", "Round up: Ceil(2.1) = 3"},
        {"Min", 2, fn::ANY_COUNT, Builtin_kind::NORMAL, fn::Min, "Min(a, b, ...)", "The smallest number"},
        {"Max", 2, fn::ANY_COUNT, Builtin_kind::NORMAL, fn::Max, "Max(a, b, ...)", "The biggest number"},
        {"Gcd", 2, fn::ANY_COUNT, Builtin_kind::NORMAL, fn::Gcd, "Gcd(a, b, ...)", "Greatest common divisor: Gcd(48, 18) = 6"},
        {"Lcm", 2, fn::ANY_COUNT, Builtin_kind::NORMAL, fn::Lcm, "Lcm(a, b, ...)", "Least common multiple: Lcm(4, 6) = 12"},
        {"Fac", 1, 1, Builtin_kind::NORMAL, fn::Fac, "Fac(n)", "Factorial: Fac(5) = 120"},
        {"Choose", 2, 2, Builtin_kind::NORMAL, fn::Choose, "Choose(n, k)", "Ways to pick k of n: Choose(5, 2) = 10"},
        {"Perm", 2, 2, Builtin_kind::NORMAL, fn::Perm, "Perm(n, k)", "Ordered ways to pick k of n: Perm(5, 2) = 20"},
        {"Nthprime", 1, 1, Builtin_kind::NORMAL, fn::Nthprime, "Nthprime(n)", "The n-th prime: Nthprime(3) = 5"},
        {"RandomInt", 1, 2, Builtin_kind::NORMAL, fn::Random_int, "RandomInt(n), RandomInt(a, b)",
         "Random whole number from 0 to n, or from a to b"},
        {"Random", 0, 0, Builtin_kind::NORMAL, fn::Random, "Random()", "Random number from 0 to 1, with N digits"},
        {"If", 3, 3, Builtin_kind::IF, nullptr, "If(c, a, b)", "a if c is not 0, otherwise b"},
        {"Sum", 3, 3, Builtin_kind::SUM, nullptr, "Sum(i=a, b, f)", "f added up for i = a to b: Sum(i=1, 5, i^2) = 55"},
        {"Prod", 3, 3, Builtin_kind::PRODUCT, nullptr, "Prod(i=a, b, f)", "f multiplied for i = a to b: Prod(i=1, 5, i) = 120"},
    }};

    bool Equal_ignoring_case(std::string_view a, std::string_view b) {
        return std::ranges::equal(a, b, [](char x, char y) {
            const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
            return lower(x) == lower(y);
        });
    }

    std::string Arguments_text(int count) {
        return std::to_string(count) + (count == 1 ? " argument" : " arguments");
    }
}

namespace fn {

    const Builtin* Find_builtin(std::string_view name) {
        for (const Builtin& builtin : BUILTINS) {
            if (Equal_ignoring_case(name, builtin.name)) {
                return &builtin;
            }
        }
        return nullptr;
    }

    std::span<const Builtin> Get_builtins() {
        return BUILTINS;
    }

    bool Accepts_argument_count(const Builtin& builtin, std::size_t count) {
        const auto signed_count = static_cast<long long>(count);
        return signed_count >= builtin.minimum_arguments
            && (builtin.maximum_arguments == ANY_COUNT || signed_count <= builtin.maximum_arguments);
    }

    std::string Describe_argument_count(const Builtin& builtin) {
        const std::string start = std::string(builtin.name) + " needs ";
        if (builtin.maximum_arguments == ANY_COUNT) {
            return start + "at least " + Arguments_text(builtin.minimum_arguments);
        }
        if (builtin.maximum_arguments == 0) {
            return start + "no arguments";
        }
        if (builtin.minimum_arguments == builtin.maximum_arguments) {
            return start + Arguments_text(builtin.minimum_arguments);
        }
        return start + std::to_string(builtin.minimum_arguments) + " or " + Arguments_text(builtin.maximum_arguments);
    }
}
