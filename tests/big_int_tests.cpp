#include "test_tools.hpp"

#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "../number/big_int.hpp"
#include "../number/limb_math.hpp"

// Tests for number/big_int: the digit math that fractions and decimals are built on

using num::BigInt;

// "Library-private" functions
namespace {

    BigInt Big(const std::string& text) {
        return BigInt::From_text(text);
    }

    std::string Int128_text(__int128 value) {
        if (value == 0) {
            return "0";
        }
        const bool negative = value < 0;
        unsigned __int128 magnitude = negative ? 0 - static_cast<unsigned __int128>(value) : static_cast<unsigned __int128>(value);
        std::string text;
        while (magnitude != 0) {
            text.insert(text.begin(), static_cast<char>('0' + static_cast<int>(magnitude % 10)));
            magnitude /= 10;
        }
        return (negative ? "-" : "") + text;
    }

    // A random number with "limb_count" limbs. Special limbs (0, 1, 999999999, ...) are common on purpose, because
    // carries and the rare correction steps of the division happen with them.
    BigInt Random_big(std::mt19937_64& random, std::int64_t limb_count) {
        static constexpr std::array<std::uint32_t, 5> SPECIAL = {0, 1, BigInt::BASE - 1, BigInt::BASE / 2, BigInt::BASE / 2 - 1};
        std::vector<std::uint32_t> limbs;
        for (std::int64_t i = 0; i < limb_count; i++) {
            if (Random_int(random, 0, 2) == 0) {
                limbs.push_back(SPECIAL[static_cast<std::size_t>(Random_int(random, 0, SPECIAL.size() - 1))]);
            } else {
                limbs.push_back(static_cast<std::uint32_t>(Random_int(random, 0, BigInt::BASE - 1)));
            }
        }
        return BigInt::From_limbs(Random_int(random, 0, 1) == 1, std::move(limbs));
    }

    void Test_text() {
        Check_text("Zero", BigInt().To_text(), "0");
        Check_text("Small", BigInt(42).To_text(), "42");
        Check_text("Negative", BigInt(-42).To_text(), "-42");
        Check_text("Smallest int64", BigInt(std::numeric_limits<std::int64_t>::min()).To_text(), "-9223372036854775808");
        Check_text("Limb with zeros inside", Big("1000000000000000001").To_text(), "1000000000000000001");
        Check_text("Leading zeros are removed", Big("000123").To_text(), "123");
        Check_text("Plus sign", Big("+5").To_text(), "5");
        Check_text("Minus zero is zero", Big("-0").To_text(), "0");
        Check("Minus zero is not negative", !Big("-000").Is_negative());
        const std::string long_text = "-123456789012345678901234567890123456789012345678901234567890";
        Check_text("Long number", Big(long_text).To_text(), long_text);

        for (const std::string bad : {"", "-", "+", "12a", "1.5", " 5", "5 ", "--5", "1e5"}) {
            Check_error("Not a whole number: \"" + bad + "\"", "is not a whole number", [&] { Big(bad); });
        }
    }

    void Test_digits() {
        Check_equal("Digits of 0", BigInt().Digit_count(), 0u);
        Check_equal("Digits of 7", BigInt(7).Digit_count(), 1u);
        Check_equal("Digits of 999999999", BigInt(999'999'999).Digit_count(), 9u);
        Check_equal("Digits of 1000000000", BigInt(1'000'000'000).Digit_count(), 10u);
        Check_equal("Digits of -10^30", (-BigInt::Power_of_ten(30)).Digit_count(), 31u);
        Check_equal("Trailing zeros of 1200", BigInt(1200).Trailing_zero_digits(), 2u);
        Check_equal("Trailing zeros of 10^25", BigInt::Power_of_ten(25).Trailing_zero_digits(), 25u);
        Check_equal("Trailing zeros of 7", BigInt(7).Trailing_zero_digits(), 0u);
        Check_text("10^0", BigInt::Power_of_ten(0).To_text(), "1");
        Check_text("10^9", BigInt::Power_of_ten(9).To_text(), "1000000000");
        Check_text("10^20", BigInt::Power_of_ten(20).To_text(), "100000000000000000000");
        Check_text("5 * 10^12", BigInt(5).Multiply_pow10(12).To_text(), "5000000000000");
        Check_text("-123 * 10^7", BigInt(-123).Multiply_pow10(7).To_text(), "-1230000000");
        Check("Even", BigInt(10).Is_even() && BigInt(0).Is_even() && !BigInt(-7).Is_even());
        Check_equal("Sign", BigInt(-3).Sign() + 10 * BigInt(0).Sign() + 100 * BigInt(8).Sign(), 99);
    }

    void Test_cut_low_digits() {
        num::Cut_result cut = Big("123456789012").Cut_low_digits(3);
        Check_text("123456789012 without 3 digits", cut.kept.To_text(), "123456789");
        Check_equal("First cut digit of 012", cut.first_cut_digit, 0);
        Check("012 is not zero", cut.cut_nonzero);

        cut = Big("1999999999500000000").Cut_low_digits(9); // Exactly one whole limb
        Check_text("Kept, whole limb", cut.kept.To_text(), "1999999999");
        Check_equal("First cut digit, whole limb", cut.first_cut_digit, 5);

        cut = Big("123000").Cut_low_digits(3);
        Check("Only zeros cut", !cut.cut_nonzero && cut.first_cut_digit == 0);

        cut = Big("-98765").Cut_low_digits(5); // Everything
        Check_text("Everything cut", cut.kept.To_text(), "0");
        Check_equal("First cut digit is the first digit", cut.first_cut_digit, 9);

        cut = BigInt(98765).Cut_low_digits(6); // More than everything: the first cut digit is a 0 in front
        Check("More than all digits", cut.kept.Is_zero() && cut.first_cut_digit == 0 && cut.cut_nonzero);

        cut = Big("-1000000000000000000000000000001").Cut_low_digits(20);
        Check_text("Negative number keeps its sign", cut.kept.To_text(), "-10000000000");
        Check("Low 1 is noticed", cut.cut_nonzero && cut.first_cut_digit == 0);

        cut = Big("999999999").Cut_low_digits(9); // Exactly all digits of one full limb
        Check("Whole limb cut", cut.kept.Is_zero() && cut.first_cut_digit == 9 && cut.cut_nonzero);
        cut = Big("5000000000000000000").Cut_low_digits(18); // Two zero limbs
        Check("Two zero limbs cut", cut.kept == BigInt(5) && cut.first_cut_digit == 0 && !cut.cut_nonzero);
        cut = Big("123").Cut_low_digits(0);
        Check("Nothing cut", cut.kept == BigInt(123) && !cut.cut_nonzero);
        cut = BigInt().Cut_low_digits(5);
        Check("Zero cut", cut.kept.Is_zero() && !cut.cut_nonzero);
    }

    void Test_from_limbs() {
        Check_text("Zero limbs on top are removed", BigInt::From_limbs(false, {5, 0, 0}).To_text(), "5");
        Check("No limbs is zero, not negative", !BigInt::From_limbs(true, {}).Is_negative());
        Check("Only zero limbs is zero, not negative", !BigInt::From_limbs(true, {0, 0}).Is_negative());
        Check_equal("Limbs are lowest first", BigInt::From_limbs(false, {1, 2}).Get_limbs().size(), 2u);
        Check_text("Lowest first", BigInt::From_limbs(false, {1, 2}).To_text(), "2000000001");
        Check_text("Times 10^0", BigInt(-77).Multiply_pow10(0).To_text(), "-77");
        Check_text("Zero times 10^20", BigInt().Multiply_pow10(20).To_text(), "0");
        Check_text("0^0", num::Power(BigInt(), 0).To_text(), "1");
        Check_text("0^5", num::Power(BigInt(), 5).To_text(), "0");
        Check_text("(10^9)^2", num::Power(BigInt::Power_of_ten(9), 2).To_text(), "1" + std::string(18, '0'));
    }

    void Test_add_and_subtract() {
        Check_text("Carry into a new limb", (BigInt(999'999'999) + BigInt(1)).To_text(), "1000000000");
        Check_text("Borrow from a limb", (BigInt(1'000'000'000) - BigInt(1)).To_text(), "999999999");
        const BigInt nines = BigInt::Power_of_ten(90) - BigInt(1);
        Check_text("10^90 - 1", nines.To_text(), std::string(90, '9'));
        Check_text("(10^90 - 1) + 1", (nines + BigInt(1)).To_text(), "1" + std::string(90, '0'));
        Check_text("Different signs", (BigInt(5) + BigInt(-8)).To_text(), "-3");
        Check_text("Equal numbers give 0", (Big("123456789123456789") - Big("123456789123456789")).To_text(), "0");
        Check("x - x is not negative zero", !(BigInt(-5) - BigInt(-5)).Is_negative());
        BigInt counter(10);
        counter += BigInt(5);
        counter -= BigInt(20);
        Check_text("+= and -=", counter.To_text(), "-5");
    }

    void Test_multiply() {
        Check_text("Known product", (Big("12345678901234567890") * Big("98765432109876543210")).To_text(),
                   "1219326311370217952237463801111263526900");
        Check_text("Times zero", (Big("123456789123456789") * BigInt()).To_text(), "0");
        Check("Negative times zero is not negative", !(BigInt(-5) * BigInt()).Is_negative());
        Check_text("Signs", (BigInt(-4) * BigInt(5)).To_text(), "-20");
        Check_text("Biggest limbs", (BigInt(999'999'999) * BigInt(999'999'999)).To_text(), "999999998000000001");

        BigInt factorial(1);
        for (int i = 2; i <= 25; i++) {
            factorial *= BigInt(i);
        }
        Check_text("25!", factorial.To_text(), "15511210043330985984000000");
        Check_text("2^200", num::Power(BigInt(2), 200).To_text(),
                   "1606938044258990275541962092341162602522202993782792835301376");
        Check_text("x^0", num::Power(BigInt(-7), 0).To_text(), "1");
        Check_text("(-3)^3", num::Power(BigInt(-3), 3).To_text(), "-27");
    }

    void Test_divide() {
        // Rounding toward zero, like C++
        const auto check = [](std::int64_t a, std::int64_t b, std::int64_t quotient, std::int64_t remainder) {
            const num::Division_result result = num::Divide(BigInt(a), BigInt(b));
            const std::string name = std::to_string(a) + " / " + std::to_string(b);
            Check_text(name + ", quotient", result.quotient.To_text(), std::to_string(quotient));
            Check_text(name + ", remainder", result.remainder.To_text(), std::to_string(remainder));
        };
        check(7, 2, 3, 1);
        check(-7, 2, -3, -1);
        check(7, -2, -3, 1);
        check(-7, -2, 3, -1);
        check(6, 3, 2, 0);
        check(2, 7, 0, 2);

        // Rounding down, like Python
        const auto check_floor = [](std::int64_t a, std::int64_t b, std::int64_t quotient, std::int64_t remainder) {
            const num::Division_result result = num::Divide_floor(BigInt(a), BigInt(b));
            const std::string name = std::to_string(a) + " // " + std::to_string(b);
            Check_text(name + ", quotient", result.quotient.To_text(), std::to_string(quotient));
            Check_text(name + ", remainder", result.remainder.To_text(), std::to_string(remainder));
        };
        check_floor(7, 2, 3, 1);
        check_floor(-7, 2, -4, 1);
        check_floor(7, -2, -4, -1);
        check_floor(-7, -2, 3, -1);
        check_floor(-6, 3, -2, 0);

        check(-3, 5, 0, -3); // Smaller than the divisor: the dividend is the remainder
        check_floor(-3, 5, -1, 2);
        check_floor(3, -5, -1, -2);
        check_floor(0, -5, 0, 0);

        Check_error("Division by zero", "Division by zero", [] { num::Divide(BigInt(5), BigInt()); });
        Check_error("Floor division by zero", "Division by zero", [] { num::Divide_floor(BigInt(5), BigInt()); });
        Check_text("Quotient with zero limbs inside", num::Divide(BigInt::Power_of_ten(27) + BigInt(5), BigInt::Power_of_ten(9)).quotient.To_text(),
                   "1000000000000000000");
        const num::Division_result same_length = num::Divide(Big("2000000000000000003"), Big("1000000000000000001"));
        Check_text("Same number of limbs, quotient", same_length.quotient.To_text(), "2");
        Check_text("Same number of limbs, remainder", same_length.remainder.To_text(), "1");

        // The rare correction step of Knuth's algorithm, where the guessed quotient limb was 1 too big.
        // Found by searching with a counter in that branch; the results are checked with Python.
        const auto check_big = [](const std::string& u, const std::string& v, const std::string& quotient, const std::string& remainder) {
            const num::Division_result result = num::Divide(Big(u), Big(v));
            Check_text(u + " / " + v + ", quotient", result.quotient.To_text(), quotient);
            Check_text(u + " / " + v + ", remainder", result.remainder.To_text(), remainder);
        };
        check_big("500000000999999999560238926166759100", "500000000999999999938638544", "999999999", "500000000621600382105397644");
        check_big("500000000500000000499999999017821657", "500000000500000000906888085", "999999999", "500000000093111914924709742");
        check_big("499999999500000001500000000266643398", "499999999500000001610515416", "999999999", "499999999389484585877158814");
        check_big("-500000000999999999560238926166759100", "500000000999999999938638544", "-999999999", "-500000000621600382105397644");
        Check_text("Long division", num::Divide(num::Power(BigInt(10), 40), Big("12345678901234567")).quotient.To_text(),
                   "810000007290000124740001"); // From Python
        Check_text("Same length", num::Divide(Big("999999999999999999"), Big("500000000000000000")).quotient.To_text(), "1");
    }

    void Test_gcd() {
        Check_text("Gcd(12, 18)", num::Gcd(BigInt(12), BigInt(18)).To_text(), "6");
        Check_text("Gcd(-12, 18)", num::Gcd(BigInt(-12), BigInt(18)).To_text(), "6");
        Check_text("Gcd(0, 5)", num::Gcd(BigInt(), BigInt(5)).To_text(), "5");
        Check_text("Gcd(0, 0)", num::Gcd(BigInt(), BigInt()).To_text(), "0");
        Check_text("Gcd of big numbers", num::Gcd(num::Power(BigInt(6), 50), num::Power(BigInt(15), 40)).To_text(),
                   num::Power(BigInt(3), 40).To_text());
    }

    void Test_compare() {
        Check("-5 < 3", BigInt(-5) < BigInt(3));
        Check("-5 < -3", BigInt(-5) < BigInt(-3));
        Check("10^20 > 10^19", BigInt::Power_of_ten(20) > BigInt::Power_of_ten(19));
        Check("-10^20 < -10^19", -BigInt::Power_of_ten(20) < -BigInt::Power_of_ten(19));
        Check("Equal", Big("123456789123456789") == Big("123456789123456789"));
        Check("0 == -0", BigInt() == Big("-0"));
    }

    void Test_conversions() {
        Check_near("To_double", Big("123456789012345678901234567890").To_double(), 1.2345678901234568e29);
        Check_near("Negative to double", BigInt(-42).To_double(), -42.0);
        Check("Too big for a double", std::isinf(num::Power(BigInt(10), 400).To_double()));
        Check_near("Log10 of 1000", BigInt(1000).Log10_abs(), 3.0);
        Check_near("Log10 of 10^100", BigInt::Power_of_ten(100).Log10_abs(), 100.0);
        Check("Log10 of 0", std::isinf(BigInt().Log10_abs()));

        Check("Largest int64 fits", BigInt(std::numeric_limits<std::int64_t>::max()).Fits_int64());
        Check("Smallest int64 fits", BigInt(std::numeric_limits<std::int64_t>::min()).Fits_int64());
        Check("One more does not fit", !(BigInt(std::numeric_limits<std::int64_t>::max()) + BigInt(1)).Fits_int64());
        Check("One less does not fit", !(BigInt(std::numeric_limits<std::int64_t>::min()) - BigInt(1)).Fits_int64());
        Check_equal("To_int64", BigInt(std::numeric_limits<std::int64_t>::min()).To_int64(), std::numeric_limits<std::int64_t>::min());
        Check_error("To_int64 of a big number", "too big", [] { BigInt::Power_of_ten(30).To_int64(); });
    }

    // Small numbers, checked against __int128
    void Test_random_against_int128(std::mt19937_64& random) {
        for (int i = 0; i < 2000; i++) {
            const std::int64_t limit = std::int64_t{1} << Random_int(random, 1, 62);
            const std::int64_t a = Random_int(random, -limit, limit);
            const std::int64_t b = Random_int(random, -limit, limit);
            const std::string name = std::to_string(a) + " and " + std::to_string(b);
            Check_text(name + ", +", (BigInt(a) + BigInt(b)).To_text(), Int128_text(static_cast<__int128>(a) + b));
            Check_text(name + ", -", (BigInt(a) - BigInt(b)).To_text(), Int128_text(static_cast<__int128>(a) - b));
            Check_text(name + ", *", (BigInt(a) * BigInt(b)).To_text(), Int128_text(static_cast<__int128>(a) * b));
            Check_equal(name + ", <", BigInt(a) < BigInt(b), a < b);
            if (b != 0) {
                const num::Division_result result = num::Divide(BigInt(a), BigInt(b));
                Check_text(name + ", /", result.quotient.To_text(), std::to_string(a / b));
                Check_text(name + ", %", result.remainder.To_text(), std::to_string(a % b));
            }
        }
    }

    // Big numbers, checked with rules that must always hold
    void Test_random_big_numbers(std::mt19937_64& random) {
        for (int i = 0; i < 500; i++) {
            const BigInt a = Random_big(random, Random_int(random, 0, 12));
            const BigInt b = Random_big(random, Random_int(random, 0, 8));
            const std::string name = a.To_text() + " and " + b.To_text();

            Check_text(name + ": (a + b) - b", ((a + b) - b).To_text(), a.To_text());
            Check_text(name + ": a * b = b * a", (a * b).To_text(), (b * a).To_text());
            Check_text(name + ": text and back", BigInt::From_text(a.To_text()).To_text(), a.To_text());
            if (b.Is_zero()) {
                continue;
            }
            const num::Division_result result = num::Divide(a, b);
            Check_text(name + ": q * b + r", (result.quotient * b + result.remainder).To_text(), a.To_text());
            Check(name + ": |r| < |b|", result.remainder.Abs() < b.Abs());
            Check(name + ": r has the sign of a", result.remainder.Is_zero() || result.remainder.Is_negative() == a.Is_negative());
            Check_text(name + ": (a * b) / b", num::Divide(a * b, b).quotient.To_text(), a.To_text());

            const num::Division_result floor = num::Divide_floor(a, b);
            Check_text(name + ": floor q * b + r", (floor.quotient * b + floor.remainder).To_text(), a.To_text());
            Check(name + ": floor r has the sign of b", floor.remainder.Is_zero() || floor.remainder.Is_negative() == b.Is_negative());
        }
    }
}


namespace {
    // Fast multiplication and division (number/limb_math.hpp) against the school method and long division
    num::Limbs Random_limbs(std::mt19937_64& random, std::size_t count, bool all_nines) {
        num::Limbs limbs(count);
        for (std::uint32_t& limb : limbs) {
            limb = all_nines ? 999'999'999u : static_cast<std::uint32_t>(random() % 1'000'000'000u);
        }
        while (!limbs.empty() && limbs.back() == 0) {
            limbs.back() = 1;
        }
        return limbs;
    }

    void Test_random_fast_multiply(std::mt19937_64& random) {
        const std::vector<std::size_t> sizes{1, 2, 17, 18, 19, 50, 127, 128, 129, 300, 777, 1499, 1500, 1501};
        for (int round = 0; round < 40; round++) {
            const std::size_t size_a = sizes[random() % sizes.size()];
            const std::size_t size_b = round % 4 == 0 ? sizes[random() % sizes.size()] / 3 + 1 : sizes[random() % sizes.size()];
            const bool nines = round % 5 == 0;
            const num::Limbs a = Random_limbs(random, size_a, nines);
            const num::Limbs b = Random_limbs(random, size_b, nines);
            const num::Limbs school = num::Multiply_school(a, b);
            const std::string name = std::to_string(size_a) + " x " + std::to_string(size_b) + (nines ? " (all 999999999)" : "");
            Check(name + ": Karatsuba", num::Multiply_karatsuba(a, b) == school);
            Check(name + ": NTT", num::Multiply_ntt(a, b) == school);
            Check(name + ": the best one", num::Multiply_limbs(a, b) == school);
        }
        Check("Zero", num::Multiply_ntt({}, {5}).empty() && num::Multiply_karatsuba({}, Random_limbs(random, 40, false)).empty());
    }

    void Test_random_fast_divide(std::mt19937_64& random) {
        const std::vector<std::size_t> sizes{2, 3, 20, 119, 120, 121, 150, 400, 1200, 2000};
        for (int round = 0; round < 40; round++) {
            const std::size_t size_v = sizes[random() % sizes.size()];
            const std::size_t size_q = sizes[random() % sizes.size()];
            const bool nines = round % 5 == 0;
            const num::Limbs v = Random_limbs(random, size_v, nines);
            // u = q v + r with a known q and r < v
            const num::Limbs q = Random_limbs(random, size_q, nines);
            num::Limbs r = Random_limbs(random, size_v, false);
            num::Limbs ignored;
            num::Limbs smaller;
            num::Divide_limbs(r, v, ignored, smaller); // r mod v
            r = smaller;
            BigInt u = BigInt::From_limbs(false, num::Multiply_limbs(q, v)) + BigInt::From_limbs(false, r);
            if (round % 7 == 0) {
                r.clear(); // An exact division
                u = BigInt::From_limbs(false, num::Multiply_limbs(q, v));
            }
            const std::string name = std::to_string(u.Get_limbs().size()) + " / " + std::to_string(size_v) + (nines ? " (all 999999999)" : "");
            num::Limbs quotient;
            num::Limbs remainder;
            num::Divide_newton(u.Get_limbs(), v, quotient, remainder);
            Check(name + ": Newton", quotient == q && remainder == r);
            num::Divide_long(u.Get_limbs(), v, quotient, remainder);
            Check(name + ": long division", quotient == q && remainder == r);
            num::Divide_limbs(u.Get_limbs(), v, quotient, remainder);
            Check(name + ": the best one", quotient == q && remainder == r);
        }
        num::Limbs quotient;
        num::Limbs remainder;
        num::Divide_newton({5, 1}, Random_limbs(random, 100, false), quotient, remainder);
        Check("Smaller than the divisor", quotient.empty() && remainder == num::Limbs{5, 1});
    }
}

namespace {
    // The digit helpers against plain division by powers of ten and against the text
    void Test_random_digit_helpers(std::mt19937_64& random) {
        for (int i = 0; i < 1000; i++) {
            const BigInt value = Random_big(random, Random_int(random, 0, 6));
            const std::string text = value.Abs().To_text();
            const std::string name = value.To_text();

            Check_equal(name + ": digit count", value.Digit_count(), value.Is_zero() ? 0u : text.size());
            const std::size_t last_nonzero = text.find_last_not_of('0');
            Check_equal(name + ": trailing zeros", value.Trailing_zero_digits(), value.Is_zero() ? 0u : text.size() - 1 - last_nonzero);

            const auto count = static_cast<std::uint64_t>(Random_int(random, 0, 60));
            const num::Cut_result cut = value.Cut_low_digits(count);
            const num::Division_result division = num::Divide(value, BigInt::Power_of_ten(count));
            Check_text(name + ": cut " + std::to_string(count) + ", kept", cut.kept.To_text(), division.quotient.To_text());
            Check_equal(name + ": cut " + std::to_string(count) + ", nonzero", cut.cut_nonzero, !division.remainder.Is_zero());
            const int first = count == 0 ? 0 : static_cast<int>(num::Divide(division.remainder.Abs(), BigInt::Power_of_ten(count - 1)).quotient.To_int64() % 10);
            Check_equal(name + ": cut " + std::to_string(count) + ", first cut digit", cut.first_cut_digit, first);

            Check_text(name + ": times 10^" + std::to_string(count), value.Multiply_pow10(count).To_text(), (value * BigInt::Power_of_ten(count)).To_text());
        }
    }

    void Test_random_order_and_gcd(std::mt19937_64& random) {
        for (int i = 0; i < 300; i++) {
            const BigInt a = Random_big(random, Random_int(random, 0, 5));
            const BigInt b = Random_big(random, Random_int(random, 0, 5));
            const std::string name = a.To_text() + " and " + b.To_text();
            Check_equal(name + ": order matches the sign of a - b", (a <=> b) == 0 ? 0 : ((a < b) ? -1 : 1), (a - b).Sign());
            Check_equal(name + ": a == b", a == b, (a - b).Is_zero());

            const BigInt divisor = num::Gcd(a, b);
            Check(name + ": gcd is not negative", !divisor.Is_negative());
            if (divisor.Is_zero()) {
                Check(name + ": gcd 0 only for 0 and 0", a.Is_zero() && b.Is_zero());
                continue;
            }
            const num::Division_result x = num::Divide(a, divisor);
            const num::Division_result y = num::Divide(b, divisor);
            Check(name + ": gcd divides both", x.remainder.Is_zero() && y.remainder.Is_zero());
            Check_text(name + ": nothing more in common", num::Gcd(x.quotient, y.quotient).To_text(), "1");
        }
    }

    void Test_random_power(std::mt19937_64& random) {
        for (int i = 0; i < 200; i++) {
            const BigInt base = Random_big(random, Random_int(random, 0, 2));
            const auto exponent = static_cast<std::uint64_t>(Random_int(random, 0, 12));
            BigInt expected(1);
            for (std::uint64_t k = 0; k < exponent; k++) {
                expected *= base;
            }
            Check_text(base.To_text() + " ^ " + std::to_string(exponent), num::Power(base, exponent).To_text(), expected.To_text());
        }
    }
}


std::vector<Test> Get_big_int_tests() {
    return {
        Make_test("BigInt: text", Test_text),
        Make_test("BigInt: digits and powers of ten", Test_digits),
        Make_test("BigInt: cut low digits", Test_cut_low_digits),
        Make_test("BigInt: from limbs, powers", Test_from_limbs),
        Make_test("BigInt: add and subtract", Test_add_and_subtract),
        Make_test("BigInt: multiply", Test_multiply),
        Make_test("BigInt: divide", Test_divide),
        Make_test("BigInt: gcd", Test_gcd),
        Make_test("BigInt: compare", Test_compare),
        Make_test("BigInt: conversions", Test_conversions),
        Make_random_test("BigInt: random, against __int128", Test_random_against_int128),
        Make_random_test("BigInt: random big numbers", Test_random_big_numbers),
        Make_random_test("BigInt: random digit helpers against division", Test_random_digit_helpers),
        Make_random_test("BigInt: random order and gcd", Test_random_order_and_gcd),
        Make_random_test("BigInt: random powers against multiplying", Test_random_power),
        Make_random_test("BigInt: Karatsuba and NTT against the school method", Test_random_fast_multiply),
        Make_random_test("BigInt: Newton division against long division", Test_random_fast_divide),
    };
}
