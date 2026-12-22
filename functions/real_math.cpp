#include "real_math.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

#include "../number/cancel.hpp"
#include "../number/number.hpp"
#include "decimal_tools.hpp"

// "Library-private" functions
namespace {
    using namespace fn; // The tools of decimal_tools.hpp
    using num::BigInt;
    using num::Decimal;

    constexpr double LN10_DOUBLE = std::numbers::ln10;

    // e^x is beyond the largest decimal exponent (10^18) a bit after this
    constexpr double LARGEST_EXP_ARGUMENT = 2.0e18;

    // atanh(1/k) * 10^scale_digits, for k >= 2: 1/k + 1/(3k^3) + 1/(5k^5) + ... Only divisions by small
    // numbers, so this is fast. Every division rounds down, so the result is too small by at most 2 per term.
    BigInt Atanh_of_inverse(std::int64_t k, std::int64_t scale_digits, const std::atomic<bool>* cancel) {
        const BigInt k_squared(k * k);
        BigInt power = num::Divide(BigInt::Power_of_ten(static_cast<std::uint64_t>(scale_digits)), BigInt(k)).quotient;
        BigInt sum = power;
        for (std::int64_t i = 3; !power.Is_zero(); i += 2) {
            num::Check_cancel(cancel);
            power = num::Divide(power, k_squared).quotient;
            sum += num::Divide(power, BigInt(i)).quotient;
        }
        return sum;
    }
}


namespace fn {

    num::BigInt Integer_root(const num::BigInt& value, std::uint64_t n) {
        if (value.Is_negative()) {
            throw std::runtime_error("Integer_root needs a number >= 0 (a bug)");
        }
        if (n == 1 || value.Is_zero() || value == BigInt(1)) {
            return value;
        }
        const double log10_value = value.Log10_abs();
        if (log10_value < static_cast<double>(n) * std::log10(2.0) - 0.001) {
            return BigInt(1); // Clearly value < 2^n. Close cases go on below, where the check is exact.
        }
        const auto result_digits = static_cast<std::uint64_t>(std::floor(log10_value / static_cast<double>(n))) + 1;
        if (result_digits <= 12) {
            // A double is good enough for a guess; then correct it by single steps
            BigInt root(static_cast<std::int64_t>(std::pow(10.0, log10_value / static_cast<double>(n))));
            while (root > BigInt(0) && num::Power(root, n) > value) {
                root -= BigInt(1);
            }
            while (num::Power(root + BigInt(1), n) <= value) {
                root += BigInt(1);
            }
            return root;
        }
        // The first half of the digits from the root of the first digits of value. (top + 1) * 10^k is bigger
        // than the root, and from above Newton's method gets smaller in every step until it reaches the root.
        const std::uint64_t k = result_digits / 2;
        const BigInt top = Integer_root(value.Cut_low_digits(n * k).kept, n);
        BigInt root = (top + BigInt(1)).Multiply_pow10(k);
        const BigInt n_big(static_cast<std::int64_t>(n));
        const BigInt n_minus_one(static_cast<std::int64_t>(n - 1));
        while (true) {
            const BigInt quotient = num::Divide(value, num::Power(root, n - 1)).quotient;
            const BigInt next = num::Divide(n_minus_one * root + quotient, n_big).quotient;
            if (next >= root) {
                return root;
            }
            root = next;
        }
    }

    num::Decimal Root_of_decimal(const num::Decimal& value, std::uint64_t n, std::int64_t digits, const std::atomic<bool>* cancel) {
        if (value.mantissa.Sign() <= 0 || n == 0 || n > MAX_ROOT_DEGREE) {
            throw std::runtime_error("Root_of_decimal needs a number > 0 and n from 1 to the limit (a bug)");
        }
        if (n == 1) {
            return Round_d(value, digits);
        }
        // value = m * 10^e = (m * 10^r) * 10^(n * shift) with r from 0 to n - 1. The root is root(m * 10^r) * 10^shift,
        // so the start guess only needs the logarithm of a small number, and a double gets it exactly enough.
        const auto n_signed = static_cast<std::int64_t>(n);
        std::int64_t remainder = value.exponent % n_signed;
        if (remainder < 0) {
            remainder += n_signed;
        }
        const std::int64_t shift = (value.exponent - remainder) / n_signed;
        const Decimal reduced{value.mantissa, remainder};
        Decimal root = From_log10((value.mantissa.Log10_abs() + static_cast<double>(remainder)) / static_cast<double>(n));

        // root <- ((n - 1) * root + reduced / root^(n - 1)) / n
        const std::int64_t n_digits = Count_digits(n);
        const Decimal n_decimal = Whole(n_signed);
        const Decimal n_minus_one = Whole(n_signed - 1);
        for (const std::int64_t step_digits : Newton_steps(digits + n_digits + 5, 8, n_digits)) {
            num::Check_cancel(cancel);
            const dNumber::Precision precision{static_cast<std::int32_t>(step_digits), 0};
            const Decimal power = n == 2 ? root
                : num::Power(num::Number::From_decimal(root, false), num::Number::From_int(n_signed - 1), precision).Get_decimal();
            const Decimal sum = Add_d(Multiply_d(root, n_minus_one, step_digits), Divide_d(reduced, power, step_digits), step_digits);
            root = Divide_d(sum, n_decimal, step_digits);
        }
        return num::Make_decimal(root.mantissa, root.exponent + shift, digits).value;
    }

    num::Decimal Exp_of_decimal(const num::Decimal& value, std::int64_t digits, const std::atomic<bool>* cancel) {
        if (value.mantissa.Is_zero()) {
            return Whole(1);
        }
        if (Log10_abs(value) > std::log10(LARGEST_EXP_ARGUMENT)) {
            throw std::runtime_error(value.mantissa.Is_negative() ? num::TOO_SMALL_MESSAGE : num::TOO_BIG_MESSAGE);
        }
        // e^x = 10^k * e^r with r = x - k * ln(10) from about -1.15 to 1.15. 10^k only changes the exponent.
        const auto k = static_cast<std::int64_t>(std::llround(To_double(value) / LN10_DOUBLE));
        Decimal rest = value;
        if (k != 0) {
            const std::int64_t reduce_digits = digits + Count_digits(Magnitude(k)) + 5;
            rest = Subtract_d(value, Multiply_d(Ln10(reduce_digits, cancel), Whole(k), reduce_digits), reduce_digits);
        }

        // e^r = (e^(r / 2^h))^(2^h): the series for the small r / 2^h needs few terms, and h squarings bring it
        // back. About 1.8 * sqrt(digits) halvings make both parts about equally long. Every squaring doubles
        // the error, so the series uses about 0.3 more digits per halving.
        std::int64_t halvings = std::llround(1.8 * std::sqrt(static_cast<double>(digits)));
        if (!rest.mantissa.Is_zero() && Log10_abs(rest) < 0.0) {
            halvings = std::max<std::int64_t>(0, halvings - static_cast<std::int64_t>(-Log10_abs(rest) * 3.32));
        }
        const std::int64_t working = digits + halvings * 31 / 100 + 6;
        Decimal small = rest;
        if (halvings > 0) { // r / 2^h = r * 5^h / 10^h
            small = Multiply_d(rest, Decimal{num::Power(BigInt(5), static_cast<std::uint64_t>(halvings)), -halvings}, working);
        }

        // 1 + t + t^2/2! + t^3/3! + ...
        Decimal sum = Add_d(Whole(1), small, working);
        Decimal term = small;
        for (std::int64_t i = 2; !term.mantissa.Is_zero(); i++) {
            num::Check_cancel(cancel);
            term = Divide_d(Multiply_d(term, small, working), Whole(i), working);
            if (term.mantissa.Is_zero() || num::Top_digit_position(term) < -working - 1) {
                break;
            }
            sum = Add_d(sum, term, working);
        }
        for (std::int64_t i = 0; i < halvings; i++) {
            num::Check_cancel(cancel);
            sum = Multiply_d(sum, sum, working);
        }
        return num::Make_decimal(sum.mantissa, sum.exponent + k, digits).value;
    }

    num::Decimal Ln_of_decimal(const num::Decimal& value, std::int64_t digits, const std::atomic<bool>* cancel) {
        if (value.mantissa.Sign() <= 0) {
            throw std::runtime_error("Ln needs a number > 0");
        }
        // value = y * 10^power with y from about 0.32 to 3.16, so ln(value) = ln(y) + power * ln(10).
        // Not from 1 to 10: then 0.9999 would be 9.999 * 10^-1, and ln(9.999) - ln(10) would cancel out digits.
        const auto mantissa_digits = static_cast<std::int64_t>(value.mantissa.Digit_count());
        std::int64_t power = value.exponent + mantissa_digits - 1;
        Decimal y{value.mantissa, -(mantissa_digits - 1)};
        if (num::Compare(y, Decimal{BigInt(3'162'277'660'168'379), -15}) > 0) { // sqrt(10)
            y.exponent -= 1;
            power += 1;
        }

        Decimal ln_y;
        const Decimal difference = Subtract_d(y, Whole(1), mantissa_digits + 2); // Exact
        if (!difference.mantissa.Is_zero()) {
            // Close to 1 the result is close to 0, and every 0 after the point needs one more digit
            const std::int64_t near_one = std::max<std::int64_t>(0, -num::Top_digit_position(difference) - 1);
            const std::int64_t target = digits + near_one + 5;
            // Newton: L <- L + y * e^-L - 1. The error of a step is about half the square of the error before.
            ln_y = From_double(std::log1p(To_double(difference)));
            for (const std::int64_t step_digits : Newton_steps(target, 14, 0)) {
                const Decimal correction = Subtract_d(Multiply_d(y, Exp_of_decimal(num::Negate(ln_y), step_digits, cancel), step_digits),
                                                    Whole(1), step_digits);
                ln_y = Add_d(ln_y, correction, step_digits);
            }
        }
        if (power == 0) {
            return Round_d(ln_y, digits);
        }
        const std::int64_t sum_digits = digits + Count_digits(Magnitude(power)) + 5;
        return Round_d(Add_d(Multiply_d(Ln10(sum_digits, cancel), Whole(power), sum_digits), ln_y, sum_digits), digits);
    }

    num::Decimal Ln2(std::int64_t digits, const std::atomic<bool>* cancel) {
        // ln(2) = 2 * atanh(1/3), because atanh(z) = ln((1 + z) / (1 - z)) / 2
        const std::int64_t scale = Series_digits(digits);
        return num::Make_decimal(BigInt(2) * Atanh_of_inverse(3, scale, cancel), -scale, digits).value;
    }

    num::Decimal Ln10(std::int64_t digits, const std::atomic<bool>* cancel) {
        // ln(10) = 3 * ln(2) + ln(5/4) = 6 * atanh(1/3) + 2 * atanh(1/9)
        const std::int64_t scale = Series_digits(digits);
        const BigInt sum = BigInt(6) * Atanh_of_inverse(3, scale, cancel) + BigInt(2) * Atanh_of_inverse(9, scale, cancel);
        return num::Make_decimal(sum, -scale, digits).value;
    }

    num::Decimal Power_by_root(const num::Decimal& value, std::int64_t p, std::uint64_t q, std::int64_t digits,
                               const std::atomic<bool>* cancel) {
        // The power multiplies the error of the root by |p|
        const std::int64_t root_digits = digits + Count_digits(Magnitude(p)) + 3;
        const Decimal root = Root_of_decimal(value, q, root_digits, cancel);
        const dNumber::Precision precision{static_cast<std::int32_t>(root_digits), 0};
        const num::Number power = num::Power(num::Number::From_decimal(root, false), num::Number::From_int(p), precision);
        return Round_d(power.Get_decimal(), digits);
    }

    num::Decimal Power_by_exp_ln(const num::Decimal& value, const num::Decimal& exponent, std::int64_t digits,
                                 const std::atomic<bool>* cancel) {
        if (exponent.mantissa.Is_zero()) {
            return Whole(1);
        }
        // The size of y * ln(x) as log10, so a y beyond 10^308 still works. Close to 1, ln(x) is about x - 1
        // (a double would lose that: 1 + 10^-20 is 1), so (1 + 10^-500)^(10^500) is about E.
        const double log10_x = Log10_abs(value);
        double log10_size = 0.0;
        bool positive = true; // y * ln(x) > 0
        if (std::fabs(log10_x) < 0.2) {
            const Decimal difference = Subtract_d(value, Whole(1), 20);
            if (difference.mantissa.Is_zero()) {
                return Whole(1);
            }
            log10_size = Log10_abs(exponent) + Log10_abs(difference);
            positive = difference.mantissa.Is_negative() == exponent.mantissa.Is_negative();
        } else {
            log10_size = Log10_abs(exponent) + std::log10(std::fabs(log10_x) * LN10_DOUBLE);
            positive = (log10_x < 0.0) == exponent.mantissa.Is_negative();
        }
        if (log10_size > std::log10(LARGEST_EXP_ARGUMENT)) {
            throw std::runtime_error(positive ? num::TOO_BIG_MESSAGE : num::TOO_SMALL_MESSAGE);
        }
        // The error of y * ln(x) becomes the relative error of the result. For a big y * ln(x) its digits
        // before the point do not count, so they need more digits.
        const std::int64_t extra = log10_size < 0.0 ? 0 : static_cast<std::int64_t>(log10_size) + 1;
        const std::int64_t working = digits + extra + 5;
        const Decimal product = Multiply_d(exponent, Ln_of_decimal(value, working, cancel), working);
        return Exp_of_decimal(product, digits, cancel);
    }

    num::Decimal Power_by_square_roots(const num::Decimal& value, const num::Fraction& exponent, std::int64_t digits,
                                       const std::atomic<bool>* cancel) {
        if (exponent.numerator.Is_negative() || value.mantissa.Sign() <= 0) {
            throw std::runtime_error("Power_by_square_roots needs a number > 0 and an exponent >= 0 (a bug)");
        }
        const BigInt whole = num::Floor(exponent);
        num::Fraction rest = num::Subtract(exponent, num::Make_fraction(whole));

        // Cutting the binary digits of the exponent after the bit b changes the result by about ln(x) / 2^b
        const double size = std::max(1.0, std::fabs(Log10_abs(value) * LN10_DOUBLE));
        const auto bits = static_cast<std::int64_t>(3.33 * (static_cast<double>(digits) + std::log10(size) + 3.0));
        const std::int64_t working = digits + Count_digits(static_cast<std::uint64_t>(bits)) + 5;

        const dNumber::Precision precision{static_cast<std::int32_t>(working), 0};
        Decimal result = Whole(1);
        if (!whole.Is_zero()) {
            const num::Number power = num::Power(num::Number::From_decimal(value, false),
                                                 num::Number::From_fraction(num::Make_fraction(whole), precision), precision);
            result = power.Is_fraction() ? num::Fraction_to_decimal(power.Get_fraction(), working).value : power.Get_decimal();
        }
        Decimal root = value;
        const num::Fraction one = num::Make_fraction(BigInt(1));
        for (std::int64_t bit = 0; bit < bits && !rest.numerator.Is_zero(); bit++) {
            num::Check_cancel(cancel);
            root = Root_of_decimal(root, 2, working, cancel); // value^(1/2^(bit + 1))
            rest = num::Add(rest, rest);
            if (num::Compare(rest, one) >= 0) {
                result = Multiply_d(result, root, working);
                rest = num::Subtract(rest, one);
            }
        }
        return Round_d(result, digits);
    }
}
