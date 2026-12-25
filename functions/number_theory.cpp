#include "number_theory.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "../number/cancel.hpp"
#include "../number/number_text.hpp"
#include "decimal_tools.hpp"
#include "real_math.hpp"

// "Library-private" functions
namespace {
    using dNumber::Precision;
    using num::BigInt;
    using num::Fraction;
    using num::Number;

    using U64 = std::uint64_t;
    __extension__ using U128 = unsigned __int128; // A g++ extension, on Windows and Linux

    // The Miller-Rabin test with the first 13 primes as bases is a proof below this number
    const BigInt& Proven_prime_limit() {
        static const BigInt limit = BigInt::From_text("3317044064679887385961981");
        return limit;
    }

    constexpr std::array<U64, 40> PRIME_BASES = {
        2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71,
        73, 79, 83, 89, 97, 101, 103, 107, 109, 113, 127, 131, 137, 139, 149, 151, 157, 163, 167, 173,
    };
    constexpr std::size_t PROVING_BASES = 13;
    constexpr U64 TRIAL_LIMIT = 1000; // Small factors are found by trying all numbers up to this first

    // ---- Numbers below 2^64 ----

    U64 Multiply_mod(U64 a, U64 b, U64 m) {
        return static_cast<U64>(static_cast<U128>(a) * b % m);
    }

    U64 Power_mod(U64 base, U64 exponent, U64 m) {
        U64 result = 1 % m;
        base %= m;
        while (exponent > 0) {
            if (exponent & 1) {
                result = Multiply_mod(result, base, m);
            }
            base = Multiply_mod(base, base, m);
            exponent >>= 1;
        }
        return result;
    }

    // Miller-Rabin with the first 12 primes as bases: a proof for every number below 2^64
    bool Is_prime_small(U64 n) {
        if (n < 2) {
            return false;
        }
        for (std::size_t i = 0; i < 12; i++) {
            if (n % PRIME_BASES[i] == 0) {
                return n == PRIME_BASES[i];
            }
        }
        U64 d = n - 1;
        int s = 0;
        while ((d & 1) == 0) {
            d >>= 1;
            s++;
        }
        for (std::size_t i = 0; i < 12; i++) {
            U64 x = Power_mod(PRIME_BASES[i], d, n);
            if (x == 1 || x == n - 1) {
                continue;
            }
            bool composite = true;
            for (int r = 1; r < s && composite; r++) {
                x = Multiply_mod(x, x, n);
                composite = x != n - 1;
            }
            if (composite) {
                return false;
            }
        }
        return true;
    }

    U64 Gcd_small(U64 a, U64 b) {
        while (b != 0) {
            a = std::exchange(b, a % b);
        }
        return a;
    }

    // Pollard's rho method (Brent's version): a factor of the composite odd n, not 1 and not n
    U64 Rho_small(U64 n, const std::atomic<bool>* cancel) {
        for (U64 c = 1;; c++) {
            const auto next = [&](U64 v) { return static_cast<U64>((static_cast<U128>(v) * v + c) % n); };
            U64 y = 2;
            U64 x = 2;
            U64 saved = 2;
            U64 g = 1;
            U64 q = 1;
            for (U64 r = 1; g == 1; r *= 2) {
                x = y;
                for (U64 i = 0; i < r; i++) {
                    y = next(y);
                }
                for (U64 k = 0; k < r && g == 1; k += 128) {
                    num::Check_cancel(cancel);
                    saved = y;
                    for (U64 i = 0; i < std::min<U64>(128, r - k); i++) {
                        y = next(y);
                        q = Multiply_mod(q, x > y ? x - y : y - x, n);
                    }
                    g = Gcd_small(q, n);
                }
            }
            if (g == n) {
                do { // The block went past the factor: one step at a time
                    saved = next(saved);
                    g = Gcd_small(x > saved ? x - saved : saved - x, n);
                } while (g == 1);
            }
            if (g != n) {
                return g;
            }
        }
    }

    void Factor_small(U64 n, std::vector<BigInt>& primes, const std::atomic<bool>* cancel) {
        if (n == 1) {
            return;
        }
        if (Is_prime_small(n)) {
            primes.emplace_back(static_cast<std::int64_t>(n));
            return;
        }
        const U64 factor = Rho_small(n, cancel);
        Factor_small(factor, primes, cancel);
        Factor_small(n / factor, primes, cancel);
    }

    // ---- Bigger numbers ----

    BigInt Remainder(const BigInt& value, const BigInt& m) {
        return num::Divide_floor(value, m).remainder;
    }

    // The bits of e >= 0, lowest first
    std::vector<bool> Bits_of(const BigInt& e) {
        std::vector<std::uint32_t> limbs = e.Get_limbs(); // Base 10^9, lowest first
        std::vector<bool> bits;
        while (!limbs.empty()) {
            bits.push_back((limbs[0] & 1) != 0); // 10^9 is even, so the lowest limb decides
            std::uint64_t carry = 0;
            for (std::size_t i = limbs.size(); i > 0; i--) {
                const std::uint64_t current = carry * 1'000'000'000 + limbs[i - 1];
                limbs[i - 1] = static_cast<std::uint32_t>(current / 2);
                carry = current % 2;
            }
            while (!limbs.empty() && limbs.back() == 0) {
                limbs.pop_back();
            }
        }
        return bits;
    }

    BigInt Power_mod_big(const BigInt& base, const BigInt& exponent, const BigInt& m) {
        BigInt result(1);
        BigInt square = Remainder(base, m);
        for (const bool bit : Bits_of(exponent)) {
            if (bit) {
                result = Remainder(result * square, m);
            }
            square = Remainder(square * square, m);
        }
        return result;
    }

    // Miller-Rabin for an odd n > 2^63. Composite for sure when false.
    bool Is_probable_prime_big(const BigInt& n, const std::atomic<bool>* cancel) {
        const BigInt one(1);
        const BigInt n_minus_one = n - one;
        BigInt d = n_minus_one;
        int s = 0;
        while (d.Is_even()) {
            d = num::Divide(d, BigInt(2)).quotient;
            s++;
        }
        const std::size_t bases = n < Proven_prime_limit() ? PROVING_BASES : PRIME_BASES.size();
        for (std::size_t i = 0; i < bases; i++) {
            num::Check_cancel(cancel);
            BigInt x = Power_mod_big(BigInt(static_cast<std::int64_t>(PRIME_BASES[i])), d, n);
            if (x == one || x == n_minus_one) {
                continue;
            }
            bool composite = true;
            for (int r = 1; r < s && composite; r++) {
                x = Remainder(x * x, n);
                composite = x != n_minus_one;
            }
            if (composite) {
                return false;
            }
        }
        return true;
    }

    BigInt Rho_big(const BigInt& n, const std::atomic<bool>* cancel) {
        for (std::int64_t c = 1;; c++) {
            const BigInt add(c);
            const auto next = [&](const BigInt& v) { return Remainder(v * v + add, n); };
            BigInt y(2);
            BigInt x(2);
            BigInt saved(2);
            BigInt g(1);
            BigInt q(1);
            const BigInt one(1);
            for (std::int64_t r = 1; g == one; r *= 2) {
                x = y;
                for (std::int64_t i = 0; i < r; i++) {
                    y = next(y);
                }
                for (std::int64_t k = 0; k < r && g == one; k += 128) {
                    num::Check_cancel(cancel);
                    saved = y;
                    for (std::int64_t i = 0; i < std::min<std::int64_t>(128, r - k); i++) {
                        y = next(y);
                        q = Remainder(q * (x - y).Abs(), n);
                    }
                    g = num::Gcd(q, n);
                }
            }
            if (g == n) {
                do {
                    num::Check_cancel(cancel);
                    saved = next(saved);
                    g = num::Gcd((x - saved).Abs(), n);
                } while (g == one);
            }
            if (g != n) {
                return g;
            }
        }
    }

    struct Factorization {
        std::vector<BigInt> primes; // From small to big, each as often as it divides
        bool proven = true;         // False when a prime above the proven limit came from the probable prime test
    };

    void Split(const BigInt& n, Factorization& result, const std::atomic<bool>* cancel) {
        if (n == BigInt(1)) {
            return;
        }
        if (n.Fits_int64()) {
            Factor_small(static_cast<U64>(n.To_int64()), result.primes, cancel);
            return;
        }
        if (Is_probable_prime_big(n, cancel)) {
            result.primes.push_back(n);
            result.proven = result.proven && n < Proven_prime_limit();
            return;
        }
        const BigInt factor = Rho_big(n, cancel);
        Split(factor, result, cancel);
        Split(num::Divide(n, factor).quotient, result, cancel);
    }

    // The prime factors of n > 0
    Factorization Factorize(BigInt n, const std::atomic<bool>* cancel) {
        Factorization result;
        for (U64 p = 2; p <= TRIAL_LIMIT; p += (p == 2 ? 1 : 2)) {
            const BigInt prime(static_cast<std::int64_t>(p));
            while (true) {
                num::Division_result division = num::Divide(n, prime);
                if (!division.remainder.Is_zero()) {
                    break;
                }
                result.primes.push_back(prime); // Only primes get here: their own factors were divided out before
                n = std::move(division.quotient);
            }
        }
        Split(n, result, cancel);
        std::ranges::sort(result.primes);
        return result;
    }

    // Each prime once, with how often it divides
    std::vector<std::pair<BigInt, std::uint64_t>> Group(const std::vector<BigInt>& primes) {
        std::vector<std::pair<BigInt, std::uint64_t>> groups;
        for (const BigInt& prime : primes) {
            if (!groups.empty() && groups.back().first == prime) {
                groups.back().second++;
            } else {
                groups.emplace_back(prime, 1);
            }
        }
        return groups;
    }

    // n != 0 for Factor, Divisors and Phi
    BigInt Nonzero_integer(const fn::Arguments& arguments, std::string_view function, const Precision& precision) {
        const BigInt n = fn::To_integer(arguments, 0, function, precision);
        if (n.Is_zero()) {
            throw fn::Argument_error(0, std::string(function) + " needs a whole number that is not 0");
        }
        return n;
    }

    std::string Not_proven_reason() {
        return std::string("Above ") + fn::PROVEN_PRIME_LIMIT_TEXT + " the prime test is no proof (it is wrong with a chance "
               "below 10^-24), so the result is not marked as exact";
    }

    // The exact fraction of x. A rounded decimal has none, unless "allow_rounded".
    Fraction Exact_fraction(const Number& x, std::string_view function, bool allow_rounded, const Precision& precision) {
        if (x.Is_fraction()) {
            return x.Get_fraction();
        }
        if (x.Has_exact_form() && !allow_rounded) {
            throw fn::Argument_error(0, std::string(function) + " needs a fraction, but " + num::To_input_text(x.Get_exact_form())
                                        + " is not one. Fraction(x) finds a fraction close to it.");
        }
        if (!x.Is_exact() && !allow_rounded && !x.Is_integer()) {
            throw fn::Argument_error(0, std::string(function) + " needs a fraction, but this number is a rounded decimal. "
                                        "Fraction(x) finds a fraction close to it.");
        }
        try {
            return num::Decimal_to_fraction(x.Get_decimal(), 4 * precision.Working_digits() + 1000);
        } catch (const std::runtime_error&) {
            throw fn::Argument_error(0, "This number is too big or too small for " + std::string(function));
        }
    }

    // Fib(n) and Fib(n + 1) for n >= 0, by "fast doubling"
    std::pair<BigInt, BigInt> Fib_pair(std::uint64_t n, const std::atomic<bool>* cancel) {
        BigInt a(0); // Fib(k)
        BigInt b(1); // Fib(k + 1)
        for (int bit = 63; bit >= 0; bit--) {
            num::Check_cancel(cancel);
            // Fib(2k) = Fib(k) * (2 Fib(k+1) - Fib(k)), Fib(2k+1) = Fib(k)^2 + Fib(k+1)^2
            BigInt even = a * (b + b - a);
            BigInt odd = a * a + b * b;
            if (((n >> bit) & 1) != 0) {
                a = std::move(odd);
                b = even + a;
            } else {
                a = std::move(even);
                b = std::move(odd);
            }
        }
        return {a, b};
    }
}

namespace fn {

    num::Number Num(const Arguments& arguments, Call_context& context) {
        const Fraction value = Exact_fraction(arguments[0], "Num", false, context.precision);
        return From_integer(value.numerator, context.precision, arguments[0].Is_exact());
    }

    num::Number Den(const Arguments& arguments, Call_context& context) {
        const Fraction value = Exact_fraction(arguments[0], "Den", false, context.precision);
        return From_integer(value.denominator, context.precision, arguments[0].Is_exact());
    }

    num::Fraction Best_fraction(const num::Fraction& value, const num::BigInt& max_denominator) {
        if (value.denominator <= max_denominator) {
            return value;
        }
        // The convergents p1/q1 of the continued fraction, until the next denominator is too big
        BigInt p0(0);
        BigInt q0(1);
        BigInt p1(1);
        BigInt q1(0);
        BigInt n = value.numerator;
        BigInt d = value.denominator;
        while (true) {
            num::Division_result division = num::Divide_floor(n, d);
            const BigInt q2 = q0 + division.quotient * q1;
            if (q2 > max_denominator) {
                break;
            }
            BigInt p2 = p0 + division.quotient * p1;
            p0 = std::exchange(p1, std::move(p2));
            q0 = std::exchange(q1, q2);
            n = std::exchange(d, std::move(division.remainder));
        }
        // The last convergent, or the best "semiconvergent" between the last two
        const BigInt k = num::Divide_floor(max_denominator - q0, q1).quotient;
        const BigInt q_semi = q0 + k * q1;
        if (BigInt(2) * d * q_semi <= value.denominator) {
            return Fraction{p1, q1};
        }
        return num::Make_fraction(p0 + k * p1, q_semi);
    }

    num::Number Fraction_of(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        BigInt max_denominator(DEFAULT_MAX_DENOMINATOR);
        if (arguments.size() > 1) {
            max_denominator = To_integer(arguments, 1, "Fraction", context.precision);
            if (max_denominator < BigInt(1)) {
                throw Argument_error(1, "Fraction needs a biggest denominator >= 1");
            }
        }
        const Fraction value = Exact_fraction(x, "Fraction", true, context.precision);
        const Fraction best = Best_fraction(value, max_denominator);
        bool exact = All_exact(arguments);
        if (!x.Is_exact() && (arguments.size() < 2 || arguments[1].Is_exact())) {
            // Every value within the N trusted digits of x has the same answer: then it is the answer for the true x
            const Fraction size = value.numerator.Is_negative() ? num::Negate(value) : value;
            const Fraction margin = num::Divide(size, num::Make_fraction(BigInt::Power_of_ten(
                static_cast<std::uint64_t>(context.precision.significant_digits))));
            exact = Best_fraction(num::Subtract(value, margin), max_denominator) == best
                 && Best_fraction(num::Add(value, margin), max_denominator) == best;
        }
        return Number::From_fraction(best, context.precision, exact);
    }

    num::Number Isprime(const Arguments& arguments, Call_context& context) {
        const BigInt n = To_integer(arguments, 0, "Isprime", context.precision);
        const bool exact = arguments[0].Is_exact();
        bool prime = false;
        bool proven = true;
        if (n < BigInt(2)) {
            prime = false;
        } else if (n.Fits_int64()) {
            prime = Is_prime_small(static_cast<U64>(n.To_int64()));
        } else {
            prime = !n.Is_even() && Is_probable_prime_big(n, context.cancel);
            for (U64 p = 3; prime && p <= TRIAL_LIMIT; p += 2) {
                prime = !num::Divide(n, BigInt(static_cast<std::int64_t>(p))).remainder.Is_zero();
            }
            proven = !prime || n < Proven_prime_limit(); // A found factor is always a proof
        }
        if (!proven && exact) {
            context.loss_reason = Not_proven_reason();
        }
        return With_exact(Number::From_int(prime ? 1 : 0), exact && proven, context.precision);
    }

    std::vector<num::Number> Factor(const Arguments& arguments, Call_context& context) {
        const BigInt n = Nonzero_integer(arguments, "Factor", context.precision);
        const Factorization factorization = Factorize(n.Abs(), context.cancel);
        const bool exact = arguments[0].Is_exact() && factorization.proven;
        if (!factorization.proven && arguments[0].Is_exact()) {
            context.loss_reason = Not_proven_reason();
        }
        std::vector<Number> factors;
        if (n.Is_negative()) {
            factors.push_back(With_exact(Number::From_int(-1), exact, context.precision));
        }
        for (const BigInt& prime : factorization.primes) {
            factors.push_back(From_integer(prime, context.precision, exact));
        }
        return factors;
    }

    std::vector<num::Number> Divisors(const Arguments& arguments, Call_context& context) {
        const BigInt n = Nonzero_integer(arguments, "Divisors", context.precision);
        const Factorization factorization = Factorize(n.Abs(), context.cancel);
        std::vector<BigInt> divisors{BigInt(1)};
        for (const auto& [prime, count] : Group(factorization.primes)) {
            const std::size_t before = divisors.size();
            if (before * (count + 1) > MAX_DIVISORS) {
                throw Argument_error(0, "This number has more than " + std::to_string(MAX_DIVISORS) + " divisors");
            }
            BigInt power(1);
            for (std::uint64_t i = 0; i < count; i++) {
                num::Check_cancel(context.cancel);
                power *= prime;
                for (std::size_t j = 0; j < before; j++) {
                    divisors.push_back(divisors[j] * power);
                }
            }
        }
        std::ranges::sort(divisors);
        // Every divisor of n divides n, also when a big factor was only a probable prime
        std::vector<Number> result;
        result.reserve(divisors.size());
        for (const BigInt& divisor : divisors) {
            result.push_back(From_integer(divisor, context.precision, arguments[0].Is_exact()));
        }
        return result;
    }

    num::Number Phi(const Arguments& arguments, Call_context& context) {
        const BigInt n = To_integer(arguments, 0, "Phi", context.precision);
        if (n < BigInt(1)) {
            throw Argument_error(0, "Phi needs a whole number >= 1");
        }
        const Factorization factorization = Factorize(n, context.cancel);
        // p^k contributes p^(k-1) * (p - 1)
        BigInt result(1);
        for (const auto& [prime, count] : Group(factorization.primes)) {
            result *= num::Power(prime, count - 1) * (prime - BigInt(1));
        }
        const bool exact = arguments[0].Is_exact() && factorization.proven;
        if (!factorization.proven && arguments[0].Is_exact()) {
            context.loss_reason = Not_proven_reason();
        }
        return From_integer(result, context.precision, exact);
    }

    num::Number Fib(const Arguments& arguments, Call_context& context) {
        const std::int64_t n = To_small_integer(arguments, 0, "Fib", -MAX_FIB, MAX_FIB, context.precision);
        const U64 size = Magnitude(n);
        // Fib(-n) = (-1)^(n+1) Fib(n)
        const bool negative = n < 0 && size % 2 == 0;
        if (size <= static_cast<U64>(MAX_EXACT_FIB)) {
            const BigInt value = Fib_pair(size, context.cancel).first;
            return From_integer(negative ? -value : value, context.precision, arguments[0].Is_exact());
        }
        // Fib(n) is the whole number closest to Phi^n / Sqrt(5), and here it has far more than N + G digits.
        // An error in Phi becomes n times bigger, so Phi needs the digits of n more.
        const std::int64_t digits = context.precision.Working_digits() + 5;
        const std::int64_t more = digits + Count_digits(size) + 5;
        const num::Decimal root5 = Root_of_decimal(Whole(5), 2, more, context.cancel);
        const num::Decimal phi = Divide_d(Add_d(Whole(1), root5, more), Whole(2), more);
        const num::Decimal power = Power_by_exp_ln(phi, num::Make_decimal(BigInt(static_cast<std::int64_t>(size)), 0, 30).value, digits, context.cancel);
        const num::Decimal value = Divide_d(power, root5, digits);
        return With_exact(Rounded_result(negative ? num::Negate(value) : value, context.precision), false, context.precision);
    }
}
