#include "big_int.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>

// "Library-private" functions
namespace {
    using Limbs = std::vector<std::uint32_t>;
    constexpr std::uint64_t BASE = num::BigInt::BASE;
    constexpr std::array<std::uint32_t, 10> POWERS_OF_TEN = {
        1, 10, 100, 1'000, 10'000, 100'000, 1'000'000, 10'000'000, 100'000'000, 1'000'000'000
    };

    void Trim(Limbs& limbs) {
        while (!limbs.empty() && limbs.back() == 0) {
            limbs.pop_back();
        }
    }

    int Digits_of_limb(std::uint32_t limb) {
        int digits = 1;
        while (digits < 9 && limb >= POWERS_OF_TEN[static_cast<std::size_t>(digits)]) {
            digits++;
        }
        return digits;
    }

    int Compare_magnitudes(const Limbs& a, const Limbs& b) {
        if (a.size() != b.size()) {
            return a.size() < b.size() ? -1 : 1;
        }
        for (std::size_t i = a.size(); i-- > 0;) {
            if (a[i] != b[i]) {
                return a[i] < b[i] ? -1 : 1;
            }
        }
        return 0;
    }

    Limbs Add_magnitudes(const Limbs& a, const Limbs& b) {
        const Limbs& longer = a.size() >= b.size() ? a : b;
        const Limbs& shorter = a.size() >= b.size() ? b : a;
        Limbs result;
        result.reserve(longer.size() + 1);
        std::uint64_t carry = 0;
        for (std::size_t i = 0; i < longer.size(); i++) {
            std::uint64_t sum = longer[i] + carry;
            if (i < shorter.size()) {
                sum += shorter[i];
            }
            carry = sum >= BASE ? 1 : 0;
            result.push_back(static_cast<std::uint32_t>(sum - carry * BASE));
        }
        if (carry != 0) {
            result.push_back(1);
        }
        return result;
    }

    // Needs |a| >= |b|
    Limbs Subtract_magnitudes(const Limbs& a, const Limbs& b) {
        Limbs result(a.size());
        std::int64_t borrow = 0;
        for (std::size_t i = 0; i < a.size(); i++) {
            std::int64_t difference = static_cast<std::int64_t>(a[i]) - borrow;
            if (i < b.size()) {
                difference -= b[i];
            }
            borrow = difference < 0 ? 1 : 0;
            result[i] = static_cast<std::uint32_t>(difference + borrow * static_cast<std::int64_t>(BASE));
        }
        Trim(result);
        return result;
    }

    // School method. A product of two limbs is below 10^18, so the sum with the carry still fits into 64 bits.
    Limbs Multiply_magnitudes(const Limbs& a, const Limbs& b) {
        if (a.empty() || b.empty()) {
            return {};
        }
        Limbs result(a.size() + b.size(), 0);
        for (std::size_t i = 0; i < a.size(); i++) {
            if (a[i] == 0) {
                continue;
            }
            std::uint64_t carry = 0;
            for (std::size_t j = 0; j < b.size(); j++) {
                const std::uint64_t current = result[i + j] + static_cast<std::uint64_t>(a[i]) * b[j] + carry;
                result[i + j] = static_cast<std::uint32_t>(current % BASE);
                carry = current / BASE;
            }
            for (std::size_t k = i + b.size(); carry != 0; k++) {
                const std::uint64_t current = result[k] + carry;
                result[k] = static_cast<std::uint32_t>(current % BASE);
                carry = current / BASE;
            }
        }
        Trim(result);
        return result;
    }

    Limbs Multiply_small(const Limbs& a, std::uint32_t factor) {
        Limbs result;
        result.reserve(a.size() + 1);
        std::uint64_t carry = 0;
        for (const std::uint32_t limb : a) {
            const std::uint64_t current = static_cast<std::uint64_t>(limb) * factor + carry;
            result.push_back(static_cast<std::uint32_t>(current % BASE));
            carry = current / BASE;
        }
        if (carry != 0) {
            result.push_back(static_cast<std::uint32_t>(carry));
        }
        Trim(result);
        return result;
    }

    // Divides in place and returns the remainder
    std::uint32_t Divide_small(Limbs& a, std::uint32_t divisor) {
        std::uint64_t remainder = 0;
        for (std::size_t i = a.size(); i-- > 0;) {
            const std::uint64_t current = remainder * BASE + a[i];
            a[i] = static_cast<std::uint32_t>(current / divisor);
            remainder = current % divisor;
        }
        Trim(a);
        return static_cast<std::uint32_t>(remainder);
    }

    // Long division of magnitudes, Knuth's algorithm D (The Art of Computer Programming, 4.3.1).
    // Needs v.size() >= 2 and |u| >= |v|.
    void Divide_magnitudes(const Limbs& u, const Limbs& v, Limbs& quotient, Limbs& remainder) {
        const std::size_t n = v.size();
        const std::size_t m = u.size() - n;

        // Scale both, so the highest limb of the divisor is at least BASE / 2. Then the guess of every quotient
        // limb is at most 2 too big.
        const auto scale = static_cast<std::uint32_t>(BASE / (static_cast<std::uint64_t>(v.back()) + 1));
        Limbs un = Multiply_small(u, scale);
        un.resize(u.size() + 1, 0);
        const Limbs vn = Multiply_small(v, scale);

        quotient.assign(m + 1, 0);
        for (std::size_t j = m + 1; j-- > 0;) {
            // Guess the quotient limb from the two highest limbs, then correct it with the third
            const std::uint64_t top = static_cast<std::uint64_t>(un[j + n]) * BASE + un[j + n - 1];
            std::uint64_t guess = top / vn[n - 1];
            std::uint64_t rest = top % vn[n - 1];
            while (guess >= BASE || guess * vn[n - 2] > rest * BASE + un[j + n - 2]) {
                guess--;
                rest += vn[n - 1];
                if (rest >= BASE) {
                    break;
                }
            }

            // un -= guess * vn, shifted by j limbs
            std::int64_t borrow = 0;
            std::uint64_t carry = 0;
            for (std::size_t i = 0; i < n; i++) {
                const std::uint64_t product = guess * vn[i] + carry;
                carry = product / BASE;
                std::int64_t difference = static_cast<std::int64_t>(un[i + j]) - static_cast<std::int64_t>(product % BASE) - borrow;
                borrow = difference < 0 ? 1 : 0;
                difference += borrow * static_cast<std::int64_t>(BASE);
                un[i + j] = static_cast<std::uint32_t>(difference);
            }
            std::int64_t highest = static_cast<std::int64_t>(un[j + n]) - static_cast<std::int64_t>(carry) - borrow;

            if (highest < 0) { // Rare: the guess was still 1 too big, so add the divisor back once
                guess--;
                std::uint64_t add_carry = 0;
                for (std::size_t i = 0; i < n; i++) {
                    std::uint64_t sum = static_cast<std::uint64_t>(un[i + j]) + vn[i] + add_carry;
                    add_carry = sum >= BASE ? 1 : 0;
                    sum -= add_carry * BASE;
                    un[i + j] = static_cast<std::uint32_t>(sum);
                }
                highest += static_cast<std::int64_t>(add_carry);
            }
            un[j + n] = static_cast<std::uint32_t>(highest);
            quotient[j] = static_cast<std::uint32_t>(guess);
        }
        Trim(quotient);

        un.resize(n);
        Trim(un);
        Divide_small(un, scale); // Undo the scaling; it divides without a remainder
        remainder = std::move(un);
    }

    // The highest (up to) 3 limbs as text with an exponent, for strtod. 3 limbs are 19 to 27 digits, more than
    // a double can hold.
    std::string Top_as_scientific_text(const Limbs& limbs) {
        const std::size_t used = std::min<std::size_t>(3, limbs.size());
        std::string text = std::to_string(limbs[limbs.size() - 1]);
        for (std::size_t i = 2; i <= used; i++) {
            std::string part = std::to_string(limbs[limbs.size() - i]);
            text += std::string(9 - part.size(), '0') + part;
        }
        return text + "e" + std::to_string((limbs.size() - used) * 9);
    }
}


namespace num {

    BigInt::BigInt(std::int64_t value) {
        this->negative = value < 0;
        // "0 - x" in unsigned also works for the smallest int64, where "-x" would overflow
        std::uint64_t magnitude = value < 0 ? 0 - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
        while (magnitude != 0) {
            this->limbs.push_back(static_cast<std::uint32_t>(magnitude % BASE));
            magnitude /= BASE;
        }
    }

    BigInt BigInt::From_text(std::string_view text) {
        bool is_negative = false;
        if (!text.empty() && (text[0] == '-' || text[0] == '+')) {
            is_negative = text[0] == '-';
            text.remove_prefix(1);
        }
        if (text.empty() || !std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; })) {
            throw std::runtime_error("\"" + std::string(text) + "\" is not a whole number");
        }

        Limbs limbs;
        limbs.reserve(text.size() / DIGITS_PER_LIMB + 1);
        for (std::size_t end = text.size(); end > 0;) {
            const std::size_t start = end >= DIGITS_PER_LIMB ? end - DIGITS_PER_LIMB : 0;
            std::uint32_t limb = 0;
            for (std::size_t i = start; i < end; i++) {
                limb = limb * 10 + static_cast<std::uint32_t>(text[i] - '0');
            }
            limbs.push_back(limb);
            end = start;
        }
        return From_limbs(is_negative, std::move(limbs));
    }

    BigInt BigInt::Power_of_ten(std::uint64_t exponent) {
        Limbs limbs(exponent / DIGITS_PER_LIMB, 0);
        limbs.push_back(POWERS_OF_TEN[exponent % DIGITS_PER_LIMB]);
        return From_limbs(false, std::move(limbs));
    }

    BigInt BigInt::From_limbs(bool is_negative, std::vector<std::uint32_t> new_limbs) {
        BigInt result;
        result.negative = is_negative;
        result.limbs = std::move(new_limbs);
        result.Normalize();
        return result;
    }

    void BigInt::Normalize() {
        Trim(this->limbs);
        if (this->limbs.empty()) {
            this->negative = false;
        }
    }

    std::string BigInt::To_text() const {
        if (this->Is_zero()) {
            return "0";
        }
        std::string text = this->negative ? "-" : "";
        text += std::to_string(this->limbs.back());
        for (std::size_t i = this->limbs.size() - 1; i-- > 0;) {
            const std::string part = std::to_string(this->limbs[i]);
            text += std::string(DIGITS_PER_LIMB - part.size(), '0') + part;
        }
        return text;
    }

    double BigInt::To_double() const {
        if (this->Is_zero()) {
            return 0.0;
        }
        const double magnitude = std::strtod(Top_as_scientific_text(this->limbs).c_str(), nullptr);
        return this->negative ? -magnitude : magnitude;
    }

    double BigInt::Log10_abs() const {
        if (this->Is_zero()) {
            return -std::numeric_limits<double>::infinity();
        }
        // The top limbs as a number from 1 to 10^27, and the rest as a power of ten, so nothing overflows
        const std::size_t used = std::min<std::size_t>(3, this->limbs.size());
        double top = 0.0;
        for (std::size_t i = 1; i <= used; i++) {
            top = top * static_cast<double>(BASE) + this->limbs[this->limbs.size() - i];
        }
        return std::log10(top) + static_cast<double>((this->limbs.size() - used) * DIGITS_PER_LIMB);
    }

    bool BigInt::Fits_int64() const {
        if (this->limbs.size() > 3) {
            return false;
        }
        unsigned __int128 magnitude = 0;
        for (std::size_t i = this->limbs.size(); i-- > 0;) {
            magnitude = magnitude * BASE + this->limbs[i];
        }
        const auto largest = static_cast<unsigned __int128>(std::numeric_limits<std::int64_t>::max());
        return magnitude <= largest + (this->negative ? 1 : 0);
    }

    std::int64_t BigInt::To_int64() const {
        if (!this->Fits_int64()) {
            throw std::runtime_error("The number " + this->To_text() + " is too big here");
        }
        std::uint64_t magnitude = 0;
        for (std::size_t i = this->limbs.size(); i-- > 0;) {
            magnitude = magnitude * BASE + this->limbs[i];
        }
        return this->negative ? static_cast<std::int64_t>(0 - magnitude) : static_cast<std::int64_t>(magnitude);
    }

    int BigInt::Sign() const {
        if (this->Is_zero()) {
            return 0;
        }
        return this->negative ? -1 : 1;
    }

    std::uint64_t BigInt::Digit_count() const {
        if (this->Is_zero()) {
            return 0;
        }
        return (this->limbs.size() - 1) * DIGITS_PER_LIMB + static_cast<std::uint64_t>(Digits_of_limb(this->limbs.back()));
    }

    std::uint64_t BigInt::Trailing_zero_digits() const {
        std::uint64_t count = 0;
        for (const std::uint32_t limb : this->limbs) {
            if (limb == 0) {
                count += DIGITS_PER_LIMB;
                continue;
            }
            for (std::uint32_t rest = limb; rest % 10 == 0; rest /= 10) {
                count++;
            }
            return count;
        }
        return 0; // Zero
    }

    BigInt BigInt::Abs() const {
        BigInt result = *this;
        result.negative = false;
        return result;
    }

    BigInt BigInt::operator-() const {
        BigInt result = *this;
        result.negative = !this->negative;
        result.Normalize();
        return result;
    }

    BigInt BigInt::Multiply_pow10(std::uint64_t count) const {
        if (this->Is_zero() || count == 0) {
            return *this;
        }
        Limbs shifted(count / DIGITS_PER_LIMB, 0);
        const Limbs multiplied = Multiply_small(this->limbs, POWERS_OF_TEN[count % DIGITS_PER_LIMB]);
        shifted.insert(shifted.end(), multiplied.begin(), multiplied.end());
        return From_limbs(this->negative, std::move(shifted));
    }

    Cut_result BigInt::Cut_low_digits(std::uint64_t count) const {
        Cut_result result;
        if (count == 0 || this->Is_zero()) {
            result.kept = *this;
            return result;
        }
        const std::uint64_t digits = this->Digit_count();
        if (count > digits) { // Everything is removed, and the highest removed digit is a 0 in front of the number
            result.cut_nonzero = true;
            return result;
        }

        // The removed part is "whole" limbs plus "part" digits of the next limb
        const auto whole = static_cast<std::size_t>(count / DIGITS_PER_LIMB);
        const auto part = static_cast<std::size_t>(count % DIGITS_PER_LIMB);
        bool rest_nonzero = false; // Removed digits below the highest removed digit
        std::size_t fully_below = whole; // Limbs that are completely below the highest removed digit
        if (part > 0) {
            result.first_cut_digit = static_cast<int>(this->limbs[whole] / POWERS_OF_TEN[part - 1] % 10);
            rest_nonzero = this->limbs[whole] % POWERS_OF_TEN[part - 1] != 0;
        } else {
            result.first_cut_digit = static_cast<int>(this->limbs[whole - 1] / POWERS_OF_TEN[8]);
            rest_nonzero = this->limbs[whole - 1] % POWERS_OF_TEN[8] != 0;
            fully_below = whole - 1;
        }
        for (std::size_t i = 0; i < fully_below && !rest_nonzero; i++) {
            rest_nonzero = this->limbs[i] != 0;
        }
        result.cut_nonzero = result.first_cut_digit != 0 || rest_nonzero;

        Limbs kept;
        if (part == 0) {
            kept.assign(this->limbs.begin() + static_cast<std::ptrdiff_t>(whole), this->limbs.end());
        } else {
            const std::uint32_t divisor = POWERS_OF_TEN[part];
            const std::uint32_t upper_factor = POWERS_OF_TEN[DIGITS_PER_LIMB - part];
            for (std::size_t i = whole; i < this->limbs.size(); i++) {
                const std::uint32_t upper = i + 1 < this->limbs.size() ? this->limbs[i + 1] % divisor : 0;
                kept.push_back(this->limbs[i] / divisor + upper * upper_factor);
            }
        }
        result.kept = From_limbs(this->negative, std::move(kept));
        return result;
    }

    BigInt operator+(const BigInt& a, const BigInt& b) {
        if (a.negative == b.negative) {
            return BigInt::From_limbs(a.negative, Add_magnitudes(a.limbs, b.limbs));
        }
        if (Compare_magnitudes(a.limbs, b.limbs) >= 0) {
            return BigInt::From_limbs(a.negative, Subtract_magnitudes(a.limbs, b.limbs));
        }
        return BigInt::From_limbs(b.negative, Subtract_magnitudes(b.limbs, a.limbs));
    }

    BigInt operator-(const BigInt& a, const BigInt& b) {
        return a + (-b);
    }

    BigInt operator*(const BigInt& a, const BigInt& b) {
        return BigInt::From_limbs(a.negative != b.negative, Multiply_magnitudes(a.limbs, b.limbs));
    }

    BigInt& BigInt::operator+=(const BigInt& other) {
        *this = *this + other;
        return *this;
    }

    BigInt& BigInt::operator-=(const BigInt& other) {
        *this = *this - other;
        return *this;
    }

    BigInt& BigInt::operator*=(const BigInt& other) {
        *this = *this * other;
        return *this;
    }

    std::strong_ordering operator<=>(const BigInt& a, const BigInt& b) {
        if (a.negative != b.negative) {
            return a.negative ? std::strong_ordering::less : std::strong_ordering::greater;
        }
        int magnitude = Compare_magnitudes(a.limbs, b.limbs);
        if (a.negative) {
            magnitude = -magnitude;
        }
        return magnitude <=> 0;
    }

    Division_result Divide(const BigInt& dividend, const BigInt& divisor) {
        if (divisor.Is_zero()) {
            throw std::runtime_error("Division by zero");
        }
        const Limbs& u = dividend.Get_limbs();
        const Limbs& v = divisor.Get_limbs();
        if (Compare_magnitudes(u, v) < 0) {
            return Division_result{BigInt(), dividend};
        }

        Limbs quotient;
        Limbs remainder;
        if (v.size() == 1) {
            quotient = u;
            const std::uint32_t small_remainder = Divide_small(quotient, v[0]);
            if (small_remainder != 0) {
                remainder.push_back(small_remainder);
            }
        } else {
            Divide_magnitudes(u, v, quotient, remainder);
        }
        return Division_result{
            BigInt::From_limbs(dividend.Is_negative() != divisor.Is_negative(), std::move(quotient)),
            BigInt::From_limbs(dividend.Is_negative(), std::move(remainder))
        };
    }

    Division_result Divide_floor(const BigInt& dividend, const BigInt& divisor) {
        Division_result result = Divide(dividend, divisor);
        // Rounding toward zero went up instead of down when the remainder has the other sign than the divisor
        if (!result.remainder.Is_zero() && result.remainder.Is_negative() != divisor.Is_negative()) {
            result.quotient -= BigInt(1);
            result.remainder += divisor;
        }
        return result;
    }

    BigInt Gcd(const BigInt& a, const BigInt& b) {
        BigInt x = a.Abs();
        BigInt y = b.Abs();
        while (!y.Is_zero()) {
            BigInt rest = Divide(x, y).remainder;
            x = std::move(y);
            y = std::move(rest);
        }
        return x;
    }

    BigInt Power(const BigInt& base, std::uint64_t exponent) {
        BigInt result(1);
        BigInt square = base;
        while (exponent != 0) {
            if (exponent % 2 == 1) {
                result *= square;
            }
            exponent /= 2;
            if (exponent != 0) {
                square *= square;
            }
        }
        return result;
    }
}
