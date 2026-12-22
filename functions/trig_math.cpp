#include "trig_math.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "../number/cancel.hpp"
#include "decimal_tools.hpp"
#include "real_math.hpp"

// "Library-private" functions
namespace {
    using namespace fn; // The tools of decimal_tools.hpp
    using num::BigInt;
    using num::Decimal;

    // atan(1/k) * 10^scale_digits, for k >= 2: 1/k - 1/(3k^3) + 1/(5k^5) - ... Only divisions by small numbers.
    // Every division rounds down, so the result is off by at most 2 per term.
    BigInt Atan_of_inverse(std::int64_t k, std::int64_t scale_digits, const std::atomic<bool>* cancel) {
        const BigInt k_squared(k * k);
        BigInt power = num::Divide(BigInt::Power_of_ten(static_cast<std::uint64_t>(scale_digits)), BigInt(k)).quotient;
        BigInt sum = power;
        bool subtract = true;
        for (std::int64_t i = 3; !power.Is_zero(); i += 2) {
            num::Check_cancel(cancel);
            power = num::Divide(power, k_squared).quotient;
            const BigInt term = num::Divide(power, BigInt(i)).quotient;
            if (subtract) {
                sum -= term;
            } else {
                sum += term;
            }
            subtract = !subtract;
        }
        return sum;
    }

    // How many halvings make a series short: about 0.9 * sqrt(digits), fewer when the value is small already
    std::int64_t Halvings(const Decimal& value, std::int64_t digits) {
        std::int64_t halvings = std::llround(0.9 * std::sqrt(static_cast<double>(digits)));
        const double size = Log10_abs(value);
        if (size < 0.0) {
            halvings -= static_cast<std::int64_t>(-size * 3.32);
        }
        return std::max<std::int64_t>(0, halvings);
    }

    // Sin and cos of a small r (|r| up to about 2). Works with m = cos - 1 instead of cos: close to 0 it keeps all
    // its digits, where cos itself would be 0.99999... and lose them.
    Sin_cos Sin_cos_small(const Decimal& r, std::int64_t digits, const std::atomic<bool>* cancel) {
        if (r.mantissa.Is_zero()) {
            return {Decimal{}, Whole(1)};
        }
        const std::int64_t halvings = Halvings(r, digits);
        const std::int64_t working = digits + Count_digits(static_cast<std::uint64_t>(halvings)) + 5;
        const Decimal t = halvings == 0 ? r // t = r / 2^h = r * 5^h / 10^h
            : Multiply_d(r, Decimal{num::Power(BigInt(5), static_cast<std::uint64_t>(halvings)), -halvings}, working);
        const Decimal t_squared = Multiply_d(t, t, working);

        // cos(t) - 1 = -t^2/2! + t^4/4! - ...
        Decimal term = num::Negate(Divide_d(t_squared, Whole(2), working));
        Decimal m = term;
        for (std::int64_t i = 4;; i += 2) {
            num::Check_cancel(cancel);
            term = num::Negate(Divide_d(Multiply_d(term, t_squared, working), Whole((i - 1) * i), working));
            if (term.mantissa.Is_zero() || num::Top_digit_position(term) < num::Top_digit_position(m) - working - 1) {
                break;
            }
            m = Add_d(m, term, working);
        }
        // cos(2a) - 1 = 2 * (cos(a) - 1) * (cos(a) + 1)
        const Decimal two = Whole(2);
        for (std::int64_t i = 0; i < halvings; i++) {
            num::Check_cancel(cancel);
            m = Multiply_d(Multiply_d(m, Add_d(m, two, working), working), two, working);
        }
        // sin(r)^2 = 1 - cos(r)^2 = -m * (2 + m), and sin(r) has the sign of r
        const Decimal square = num::Negate(Multiply_d(m, Add_d(m, two, working), working));
        Decimal sin = square.mantissa.Sign() > 0 ? Root_of_decimal(square, 2, digits, cancel) : Decimal{};
        if (r.mantissa.Is_negative()) {
            sin = num::Negate(sin);
        }
        return {sin, Add_d(Whole(1), m, digits)};
    }
}

namespace fn {

    num::Decimal Pi(std::int64_t digits, const std::atomic<bool>* cancel) {
        // Machin: pi = 16 * atan(1/5) - 4 * atan(1/239)
        const std::int64_t scale = Series_digits(digits);
        const BigInt sum = BigInt(16) * Atan_of_inverse(5, scale, cancel) - BigInt(4) * Atan_of_inverse(239, scale, cancel);
        return num::Make_decimal(sum, -scale, digits).value;
    }

    num::Decimal E(std::int64_t digits, const std::atomic<bool>* cancel) {
        // e = 1 + 1/1! + 1/2! + 1/3! + ...
        const std::int64_t scale = Series_digits(digits);
        BigInt term = BigInt::Power_of_ten(static_cast<std::uint64_t>(scale));
        BigInt sum = term;
        for (std::int64_t n = 1; !term.Is_zero(); n++) {
            num::Check_cancel(cancel);
            term = num::Divide(term, BigInt(n)).quotient;
            sum += term;
        }
        return num::Make_decimal(sum, -scale, digits).value;
    }

    Sin_cos Sin_cos_of_decimal(const num::Decimal& x, std::int64_t digits, const std::atomic<bool>* cancel) {
        if (x.mantissa.Is_zero()) {
            return {Decimal{}, Whole(1)};
        }
        const std::int64_t top = num::Top_digit_position(x);
        if (top >= MAX_TRIG_DIGITS_BEFORE_POINT) {
            throw std::runtime_error("This number is too big for Sin and Cos");
        }
        const std::int64_t target = digits + 5;
        if (Log10_abs(x) < -0.11) { // |x| < 0.77, less than pi/4: nothing to reduce
            const Sin_cos small = Sin_cos_small(x, target, cancel);
            return {Round_d(small.sin, digits), Round_d(small.cos, digits)};
        }

        // x = k * pi/2 + rest, with the whole number k closest to x / (pi/2). Pi needs as many more digits as x
        // has before the point. Close to a multiple of pi/2 the rest is small, and its first digits cancel out:
        // then it is calculated again with that many more digits.
        const std::int64_t before_point = std::max<std::int64_t>(0, top + 1);
        std::int64_t extra = 0;
        BigInt k;
        Decimal rest;
        for (int attempt = 0; attempt < 4; attempt++) {
            const std::int64_t pi_digits = target + before_point + extra + 5;
            const Decimal half_pi = Divide_d(Pi(pi_digits, cancel), Whole(2), pi_digits);
            const Decimal quotient = Divide_d(x, half_pi, before_point + 5);
            const num::Fraction exact_quotient = num::Decimal_to_fraction(quotient, 4 * before_point + 100);
            k = num::Floor(num::Add(exact_quotient, num::Make_fraction(BigInt(1), BigInt(2))));
            const Decimal multiple = Multiply_d(half_pi, num::Make_decimal(k, 0, static_cast<std::int64_t>(k.Digit_count()) + 1).value,
                                                pi_digits);
            rest = Subtract_d(x, multiple, pi_digits);
            const std::int64_t lost = rest.mantissa.Is_zero() ? pi_digits : std::max<std::int64_t>(0, -num::Top_digit_position(rest));
            if (lost <= extra) {
                break;
            }
            extra = lost + 5;
        }

        const Sin_cos small = Sin_cos_small(rest, target, cancel);
        const Decimal sin = Round_d(small.sin, digits);
        const Decimal cos = Round_d(small.cos, digits);
        // sin(r + pi/2) = cos(r), cos(r + pi/2) = -sin(r), and so on around the circle
        switch (num::Divide_floor(k, BigInt(4)).remainder.To_int64()) {
            case 0:  return {sin, cos};
            case 1:  return {cos, num::Negate(sin)};
            case 2:  return {num::Negate(sin), num::Negate(cos)};
            default: return {num::Negate(cos), sin};
        }
    }

    num::Decimal Atan_of_decimal(const num::Decimal& x, std::int64_t digits, const std::atomic<bool>* cancel) {
        if (x.mantissa.Is_zero()) {
            return Decimal{};
        }
        const Decimal one = Whole(1);
        const bool negative = x.mantissa.Is_negative();
        Decimal a = negative ? num::Negate(x) : x;
        // atan(a) = pi/2 - atan(1/a), so only a <= 1 is left
        const bool inverted = num::Compare(a, one) > 0;
        if (inverted) {
            a = Divide_d(one, a, digits + 10);
        }
        // atan(a) = 2 * atan(a / (1 + sqrt(1 + a^2))): every halving of the angle makes the series shorter
        const std::int64_t halvings = Halvings(a, digits);
        const std::int64_t working = digits + Count_digits(static_cast<std::uint64_t>(halvings)) + 6;
        for (std::int64_t i = 0; i < halvings; i++) {
            num::Check_cancel(cancel);
            const Decimal root = Root_of_decimal(Add_d(one, Multiply_d(a, a, working), working), 2, working, cancel);
            a = Divide_d(a, Add_d(one, root, working), working);
        }
        // atan(t) = t - t^3/3 + t^5/5 - ...
        const Decimal t_squared = Multiply_d(a, a, working);
        Decimal power = a;
        Decimal sum = a;
        for (std::int64_t i = 3;; i += 2) {
            num::Check_cancel(cancel);
            power = num::Negate(Multiply_d(power, t_squared, working));
            const Decimal term = Divide_d(power, Whole(i), working);
            if (term.mantissa.Is_zero() || num::Top_digit_position(term) < num::Top_digit_position(sum) - working - 1) {
                break;
            }
            sum = Add_d(sum, term, working);
        }
        if (halvings > 0) {
            sum = Multiply_d(sum, Decimal{num::Power(BigInt(2), static_cast<std::uint64_t>(halvings)), 0}, working);
        }
        if (inverted) {
            sum = Subtract_d(Divide_d(Pi(working, cancel), Whole(2), working), sum, working);
        }
        return Round_d(negative ? num::Negate(sum) : sum, digits);
    }

    num::Decimal Asin_of_decimal(const num::Decimal& x, std::int64_t digits, const std::atomic<bool>* cancel) {
        if (x.mantissa.Is_zero()) {
            return Decimal{};
        }
        const std::int64_t working = digits + 5;
        const Decimal one = Whole(1);
        // 1 - x^2 = (1 - x) * (1 + x): close to 1 this keeps the digits that 1 - x*x would lose
        const Decimal rest = Multiply_d(Subtract_d(one, x, working), Add_d(one, x, working), working);
        if (rest.mantissa.Is_negative()) {
            throw std::runtime_error("Asin needs a number from -1 to 1");
        }
        const Decimal root = rest.mantissa.Is_zero() ? Decimal{} : Root_of_decimal(rest, 2, working, cancel);
        // asin(x) = 2 * atan(x / (1 + sqrt(1 - x^2))), which works up to x = 1 itself
        const Decimal angle = Atan_of_decimal(Divide_d(x, Add_d(one, root, working), working), working, cancel);
        return Round_d(Multiply_d(Whole(2), angle, working), digits);
    }

    num::Decimal Acos_of_decimal(const num::Decimal& x, std::int64_t digits, const std::atomic<bool>* cancel) {
        const std::int64_t working = digits + 5;
        const Decimal one = Whole(1);
        const Decimal below = Subtract_d(one, x, working); // 1 - x
        const Decimal above = Add_d(one, x, working);      // 1 + x
        if (below.mantissa.Is_negative() || above.mantissa.Is_negative()) {
            throw std::runtime_error("Acos needs a number from -1 to 1");
        }
        if (above.mantissa.Is_zero()) {
            return Round_d(Pi(working, cancel), digits); // acos(-1) = pi
        }
        if (below.mantissa.Is_zero()) {
            return Decimal{};
        }
        // acos(x) = 2 * atan(sqrt((1 - x) / (1 + x))): no cancelling digits anywhere from -1 to 1
        const Decimal root = Root_of_decimal(Divide_d(below, above, working), 2, working, cancel);
        return Round_d(Multiply_d(Whole(2), Atan_of_decimal(root, working, cancel), working), digits);
    }
}
