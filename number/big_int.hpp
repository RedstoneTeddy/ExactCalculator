#pragma once

#include <compare>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace num {

    // Whole number of any size. Stored as sign and magnitude in base 10^9 (9 decimal digits per limb), lowest limb
    // first. Base 10^9 keeps it decimal, so digits can be cut off and printed without any conversion.
    class BigInt {
    public:
        static constexpr std::uint32_t BASE = 1'000'000'000;
        static constexpr std::uint64_t DIGITS_PER_LIMB = 9;

        BigInt() = default; // Zero
        explicit BigInt(std::int64_t value);

        static BigInt From_text(std::string_view text); // "-123", "+5", "007". Throws if it is not a whole number.
        static BigInt Power_of_ten(std::uint64_t exponent);
        static BigInt From_limbs(bool negative, std::vector<std::uint32_t> limbs); // Every limb < BASE; lowest first

        std::string To_text() const;
        double To_double() const;     // About the nearest double (from the first 19 to 27 digits); infinity when too big
        double Log10_abs() const;     // About log10(|this|); -infinity for zero
        bool Fits_int64() const;
        std::int64_t To_int64() const; // Throws if it does not fit

        bool Is_zero() const { return this->limbs.empty(); }
        bool Is_negative() const { return this->negative; }
        int Sign() const;
        bool Is_even() const { return this->limbs.empty() || this->limbs[0] % 2 == 0; }
        std::uint64_t Digit_count() const;         // Decimal digits of |this|; 0 for zero
        std::uint64_t Trailing_zero_digits() const; // 1200 has 2; 0 for zero
        const std::vector<std::uint32_t>& Get_limbs() const { return this->limbs; }

        BigInt Abs() const;
        BigInt operator-() const;
        BigInt Multiply_pow10(std::uint64_t count) const; // this * 10^count

        // Removes the lowest "count" digits, rounding toward zero. Rounding needs to know what was removed.
        struct Cut_result Cut_low_digits(std::uint64_t count) const;

        friend BigInt operator+(const BigInt& a, const BigInt& b);
        friend BigInt operator-(const BigInt& a, const BigInt& b);
        friend BigInt operator*(const BigInt& a, const BigInt& b);
        BigInt& operator+=(const BigInt& other);
        BigInt& operator-=(const BigInt& other);
        BigInt& operator*=(const BigInt& other);

        friend bool operator==(const BigInt& a, const BigInt& b) = default; // Works because the form is always normalized
        friend std::strong_ordering operator<=>(const BigInt& a, const BigInt& b);

    private:
        bool negative = false;             // Never true for zero
        std::vector<std::uint32_t> limbs;  // Empty for zero; the highest limb is never 0

        void Normalize();
    };

    struct Cut_result {
        BigInt kept;
        int first_cut_digit = 0;  // The highest removed digit (0 to 9)
        bool cut_nonzero = false; // Was any removed digit not 0?
    };

    struct Division_result {
        BigInt quotient;
        BigInt remainder;
    };

    // Rounds toward zero, like C++: the remainder has the sign of the dividend. Throws on division by zero.
    Division_result Divide(const BigInt& dividend, const BigInt& divisor);
    // Rounds down, like Python: the remainder has the sign of the divisor
    Division_result Divide_floor(const BigInt& dividend, const BigInt& divisor);

    BigInt Gcd(const BigInt& a, const BigInt& b); // Never negative; Gcd(0, 0) = 0
    BigInt Power(const BigInt& base, std::uint64_t exponent);
}
