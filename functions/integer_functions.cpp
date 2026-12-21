#include "integer_functions.hpp"

#include <cmath>
#include <limits>

#include "../number/cancel.hpp"

// "Library-private" functions
namespace {
    using num::BigInt;
    using num::Number;

    // The product start * (start+1) * ... in a loop with extra digits, rounded to N + G at the end.
    // Stays an exact fraction as long as it fits, then becomes a decimal by itself (Number does that).
    // "next" gives the factor of step i.
    template <typename Next_factor>
    Number Product_loop(std::uint64_t steps, bool exact, const fn::Call_context& context, Next_factor next) {
        const dNumber::Precision loop_precision = fn::Loop_precision(context.precision, steps);
        Number product = fn::With_exact(Number::From_int(1), exact, loop_precision);
        for (std::uint64_t i = 0; i < steps; i++) {
            num::Check_cancel(context.cancel);
            product = next(product, i, loop_precision);
        }
        return fn::Round_to_precision(product, context.precision);
    }

    // Choose and Perm: n >= 0 and k >= 0, whole numbers
    struct N_and_k {
        Number n;
        BigInt k;
        bool zero = false; // k > n
    };

    N_and_k Read_n_and_k(const fn::Arguments& arguments, std::string_view function, const dNumber::Precision& precision) {
        const BigInt n = fn::To_integer(arguments, 0, function, precision);
        const BigInt k = fn::To_integer(arguments, 1, function, precision);
        if (n.Is_negative()) {
            throw fn::Argument_error(0, std::string(function) + " needs n >= 0");
        }
        if (k.Is_negative()) {
            throw fn::Argument_error(1, std::string(function) + " needs k >= 0");
        }
        return N_and_k{arguments[0], k, k > n};
    }

    std::uint64_t Small_k(const BigInt& k, std::size_t index, std::string_view function) {
        if (!k.Fits_int64() || k.To_int64() > fn::MAX_CHOOSE_K) {
            throw fn::Argument_error(index, std::string(function) + " is only calculated up to k = "
                                     + std::to_string(fn::MAX_CHOOSE_K) + " for now");
        }
        return static_cast<std::uint64_t>(k.To_int64());
    }

    // An upper limit for the n-th prime: p(n) < n (ln n + ln ln n) for n >= 6 (Rosser's theorem)
    std::uint64_t Prime_limit(std::int64_t n) {
        if (n < 6) {
            return 13;
        }
        const double x = static_cast<double>(n);
        return static_cast<std::uint64_t>(x * (std::log(x) + std::log(std::log(x)))) + 1;
    }
}

namespace fn {

    num::Number Gcd(const Arguments& arguments, Call_context& context) {
        BigInt result = To_integer(arguments, 0, "Gcd", context.precision).Abs();
        for (std::size_t i = 1; i < arguments.size(); i++) {
            num::Check_cancel(context.cancel);
            result = num::Gcd(result, To_integer(arguments, i, "Gcd", context.precision));
        }
        return From_integer(result, context.precision, All_exact(arguments));
    }

    num::Number Lcm(const Arguments& arguments, Call_context& context) {
        BigInt result = To_integer(arguments, 0, "Lcm", context.precision).Abs();
        for (std::size_t i = 1; i < arguments.size(); i++) {
            num::Check_cancel(context.cancel);
            const BigInt next = To_integer(arguments, i, "Lcm", context.precision).Abs();
            if (result.Is_zero() || next.Is_zero()) {
                result = BigInt(0);
            } else {
                result = num::Divide(result, num::Gcd(result, next)).quotient * next;
            }
        }
        return From_integer(result, context.precision, All_exact(arguments));
    }

    num::Number Fac(const Arguments& arguments, Call_context& context) {
        const std::int64_t n = To_small_integer(arguments, 0, "Fac", 0, MAX_FACTORIAL, context.precision);
        return Product_loop(static_cast<std::uint64_t>(n), arguments[0].Is_exact(), context,
            [](const Number& product, std::uint64_t i, const dNumber::Precision& precision) {
                return num::Multiply(product, Number::From_int(static_cast<std::int64_t>(i) + 1), precision);
            });
    }

    num::Number Choose(const Arguments& arguments, Call_context& context) {
        const N_and_k input = Read_n_and_k(arguments, "Choose", context.precision);
        const bool exact = All_exact(arguments);
        if (input.zero) {
            return With_exact(Number::From_int(0), exact, context.precision);
        }
        // Choose(n, k) = Choose(n, n-k): the smaller one needs fewer steps
        const BigInt n = To_integer(arguments, 0, "Choose", context.precision);
        const BigInt other = n - input.k;
        const std::uint64_t k = Small_k(other < input.k ? other : input.k, 1, "Choose");
        // c = c * (n - i) / (i + 1) is a whole number after every step
        return Product_loop(k, exact, context, [&](const Number& product, std::uint64_t i, const dNumber::Precision& precision) {
            const Number factor = num::Subtract(input.n, Number::From_int(static_cast<std::int64_t>(i)), precision);
            const Number multiplied = num::Multiply(product, factor, precision);
            return num::Divide(multiplied, Number::From_int(static_cast<std::int64_t>(i) + 1), precision);
        });
    }

    num::Number Perm(const Arguments& arguments, Call_context& context) {
        const N_and_k input = Read_n_and_k(arguments, "Perm", context.precision);
        const bool exact = All_exact(arguments);
        if (input.zero) {
            return With_exact(Number::From_int(0), exact, context.precision);
        }
        const std::uint64_t k = Small_k(input.k, 1, "Perm");
        return Product_loop(k, exact, context, [&](const Number& product, std::uint64_t i, const dNumber::Precision& precision) {
            const Number factor = num::Subtract(input.n, Number::From_int(static_cast<std::int64_t>(i)), precision);
            return num::Multiply(product, factor, precision);
        });
    }

    num::Number Nthprime(const Arguments& arguments, Call_context& context) {
        const std::int64_t n = To_small_integer(arguments, 0, "Nthprime", 1, MAX_NTH_PRIME, context.precision);
        if (n == 1) {
            return With_exact(Number::From_int(2), arguments[0].Is_exact(), context.precision);
        }
        // Sieve of Eratosthenes over the odd numbers only: index i stands for 2i + 1
        const std::uint64_t limit = Prime_limit(n);
        std::vector<bool> composite(limit / 2 + 1, false);
        std::int64_t count = 1; // The 2
        for (std::uint64_t i = 1; i < composite.size(); i++) {
            if (composite[i]) {
                continue;
            }
            const std::uint64_t prime = 2 * i + 1;
            count++;
            if (count == n) {
                return With_exact(Number::From_int(static_cast<std::int64_t>(prime)), arguments[0].Is_exact(), context.precision);
            }
            if (i % 4096 == 0) {
                num::Check_cancel(context.cancel);
            }
            for (std::uint64_t multiple = prime * prime; multiple <= limit; multiple += 2 * prime) {
                composite[multiple / 2] = true;
            }
        }
        throw std::runtime_error("Nthprime did not find the prime (a bug)");
    }
}
