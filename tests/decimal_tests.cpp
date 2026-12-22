#include "test_tools.hpp"

#include <string>
#include <vector>

#include "../number/decimal.hpp"
#include "../number/fraction.hpp"

// Tests for number/fraction and number/decimal: the two number systems

using num::BigInt;
using num::Decimal;
using num::Fraction;

// "Library-private" functions
namespace {

    std::string Text(const Fraction& value) {
        return value.numerator.To_text() + "/" + value.denominator.To_text();
    }

    std::string Text(const Decimal& value) {
        return value.mantissa.To_text() + "e" + std::to_string(value.exponent);
    }

    Fraction F(std::int64_t numerator, std::int64_t denominator = 1) {
        return num::Make_fraction(BigInt(numerator), BigInt(denominator));
    }

    Decimal D(std::int64_t mantissa, std::int64_t exponent) {
        return num::Make_decimal(BigInt(mantissa), exponent, 1000).value;
    }

    // A random decimal with up to 15 digits. Digits 0, 5 and 9 are common, because rounding is hard with them.
    Decimal Random_decimal(std::mt19937_64& random, std::int64_t exponent_range) {
        static constexpr std::string_view DIGITS = "0123456789059059";
        std::string text = Random_int(random, 0, 1) == 1 ? "-" : "";
        const std::int64_t length = Random_int(random, 1, 15);
        for (std::int64_t i = 0; i < length; i++) {
            text += DIGITS[static_cast<std::size_t>(Random_int(random, 0, DIGITS.size() - 1))];
        }
        return num::Make_decimal(BigInt::From_text(text), Random_int(random, -exponent_range, exponent_range), 1000).value;
    }

    void Test_fractions() {
        Check_text("Reduced", Text(F(6, -4)), "-3/2");
        Check_text("Zero", Text(F(0, -5)), "0/1");
        Check_error("Zero denominator", "Division by zero", [] { F(1, 0); });
        Check_text("1/2 + 1/3", Text(num::Add(F(1, 2), F(1, 3))), "5/6");
        Check_text("1/2 - 1/2", Text(num::Subtract(F(1, 2), F(1, 2))), "0/1");
        Check_text("2/3 * 9/4", Text(num::Multiply(F(2, 3), F(9, 4))), "3/2");
        Check_text("0 * 5/7 is 0/1", Text(num::Multiply(F(0), F(5, 7))), "0/1");
        Check_text("-2/3 * 3/-2", Text(num::Multiply(F(-2, 3), F(3, -2))), "1/1");
        Check_text("(1/3) / (-2/9)", Text(num::Divide(F(1, 3), F(-2, 9))), "-3/2");
        Check_error("Divide by 0", "Division by zero", [] { num::Divide(F(1), F(0)); });
        Check_equal("1/3 < 1/2", num::Compare(F(1, 3), F(1, 2)), -1);
        Check_equal("-1/3 > -1/2", num::Compare(F(-1, 3), F(-1, 2)), 1);
        Check_equal("2/4 == 1/2", num::Compare(F(2, 4), F(1, 2)), 0);
        Check_text("Floor(7/2)", num::Floor(F(7, 2)).To_text(), "3");
        Check_text("Floor(-7/2)", num::Floor(F(-7, 2)).To_text(), "-4");
        Check_text("Floor(-4)", num::Floor(F(-4)).To_text(), "-4");
        Check("Is_integer", num::Is_integer(F(8, 4)) && !num::Is_integer(F(1, 2)));
    }

    void Test_rounding() {
        const auto check = [](std::int64_t mantissa, std::int64_t digits, const std::string& expected, bool lost) {
            const num::Rounded_decimal result = num::Make_decimal(BigInt(mantissa), 0, digits);
            const std::string name = std::to_string(mantissa) + " with " + std::to_string(digits) + " digits";
            Check_text(name, Text(result.value), expected);
            Check_equal(name + ", lost", result.lost, lost);
        };
        check(12345, 3, "123e2", true);
        check(12350, 3, "124e2", true);  // Exactly half: away from zero
        check(1235, 3, "124e1", true);
        check(-1235, 3, "-124e1", true);
        check(1234, 3, "123e1", true);
        check(9995, 3, "1e4", true);     // Rounding up adds a digit in front
        check(-9995, 3, "-1e4", true);
        check(1200, 10, "12e2", false);  // Zeros at the end are removed
        check(1201, 3, "12e2", true);
        check(5, 1, "5e0", false);
        check(0, 3, "0e0", false);
        check(99, 1, "1e2", true);

        check(999'999'999'999, 5, "1e12", true); // Carry through a whole limb
        check(-25, 1, "-3e1", true);     // -25 to 1 digit: half away from zero gives -30
        check(-5, 1, "-5e0", false);
        check(1'000'000'001, 9, "1e9", true);   // The 1 at the end is lost, the zeros are removed
        check(1'000'000'005, 9, "100000001e1", true);

        Check_equal("Lost before", num::Make_decimal(BigInt(5), 0, 10, true).lost, true);
        Check_equal("Zero with lost before", num::Make_decimal(BigInt(), 0, 10, true).lost, true);
        Check_text("Exactly at the largest exponent", Text(num::Make_decimal(BigInt(1), num::MAX_DECIMAL_EXPONENT, 5).value), "1e1000000000000000");
        Check_text("Exactly at the smallest exponent", Text(num::Make_decimal(BigInt(1), -num::MAX_DECIMAL_EXPONENT, 5).value), "1e-1000000000000000");
        Check_error("Rounding up beyond the largest exponent", "too big", [] {
            num::Make_decimal(BigInt(99), num::MAX_DECIMAL_EXPONENT - 1, 1); // 9.9e(MAX) rounds to 1e(MAX + 1)
        });
        Check_error("No digits", "at least 1 digit", [] { num::Make_decimal(BigInt(5), 0, 0); });
        Check_error("Too big", "too big", [] { num::Make_decimal(BigInt(1), num::MAX_DECIMAL_EXPONENT + 1, 5); });
        Check_error("Too small", "too small", [] { num::Make_decimal(BigInt(1), -num::MAX_DECIMAL_EXPONENT - 1, 5); });
        Check_error("Too big after multiplying", "too big", [] {
            const Decimal huge = D(1, num::MAX_DECIMAL_EXPONENT);
            num::Multiply(huge, huge, 10);
        });
    }

    void Test_decimal_basics() {
        Check_equal("Top digit of 123", num::Top_digit_position(D(123, 0)), 2);
        Check_equal("Top digit of 0.05", num::Top_digit_position(D(5, -2)), -2);
        Check_equal("Top digit of 1200", num::Top_digit_position(D(12, 2)), 3);

        Check_text("1/3 with 5 digits", Text(num::Fraction_to_decimal(F(1, 3), 5).value), "33333e-5");
        Check_text("2/3 with 5 digits", Text(num::Fraction_to_decimal(F(2, 3), 5).value), "66667e-5");
        Check_text("-2/3 with 5 digits", Text(num::Fraction_to_decimal(F(-2, 3), 5).value), "-66667e-5");
        Check("1/8 is not lost", !num::Fraction_to_decimal(F(1, 8), 10).lost);
        Check("1/3 is lost", num::Fraction_to_decimal(F(1, 3), 10).lost);
        Check_text("10/4", Text(num::Fraction_to_decimal(F(10, 4), 10).value), "25e-1");

        Check_text("0.125 as fraction", Text(num::Decimal_to_fraction(D(125, -3), 100)), "1/8");
        Check_text("12e3 as fraction", Text(num::Decimal_to_fraction(D(12, 3), 100)), "12000/1");
        Check_error("1e-200 with at most 100 digits", "too big or too small", [] { num::Decimal_to_fraction(D(1, -200), 100); });

        Check_equal("1.5 > 1.25", num::Compare(D(15, -1), D(125, -2)), 1);
        Check_equal("-1.5 < -1.25", num::Compare(D(-15, -1), D(-125, -2)), -1);
        Check_equal("1000 > 999", num::Compare(D(1, 3), D(999, 0)), 1);
        Check_equal("-1000 < -999", num::Compare(D(-1, 3), D(-999, 0)), -1);
        Check_equal("0 > -5", num::Compare(D(0, 0), D(-5, 0)), 1);
        Check_equal("Equal", num::Compare(D(25, -1), D(25, -1)), 0);
        Check("Is_integer", num::Is_integer(D(12, 3)) && !num::Is_integer(D(25, -1)));

        Check_error("Divide by 0", "Division by zero", [] { num::Divide(D(1, 0), D(0, 0), 10); });
        Check_text("1 / 3", Text(num::Divide(D(1, 0), D(3, 0), 4).value), "3333e-4");
        Check_text("0 / 3", Text(num::Divide(D(0, 0), D(3, 0), 4).value), "0e0");
    }

    void Test_far_apart() {
        // 1e1000 + 1e-1000 must not need 2000 digits, and must still round right
        const num::Rounded_decimal sum = num::Add(D(1, 1000), D(1, -1000), 10);
        Check_text("1e1000 + 1e-1000", Text(sum.value), "1e1000");
        Check("Something was lost", sum.lost);
        const num::Rounded_decimal difference = num::Subtract(D(1, 1000), D(1, -1000), 10);
        Check_text("1e1000 - 1e-1000", Text(difference.value), "1e1000"); // 9.999...9 rounds back up to 10
        // 1.5 + tiny, rounded to 1 digit: exactly half before, so the tiny part decides
        Check_text("1.5 + tiny", Text(num::Add(D(15, -1), D(1, -500), 1).value), "2e0");
        Check_text("1.5 - tiny", Text(num::Add(D(15, -1), D(-1, -500), 1).value), "1e0");
        Check_text("-1.5 + tiny", Text(num::Add(D(-15, -1), D(1, -500), 1).value), "-1e0");
        Check_text("Tiny + big (other order)", Text(num::Add(D(1, -500), D(15, -1), 1).value), "2e0");

        // Cancellation: the result is much smaller than the inputs, and still exact
        const num::Rounded_decimal small = num::Subtract(D(1000001, -6), D(1, 0), 3);
        Check_text("1.000001 - 1", Text(small.value), "1e-6");
        Check("1.000001 - 1 is exact", !small.lost);
        const num::Rounded_decimal zero = num::Subtract(D(123456789, -50), D(123456789, -50), 3);
        Check("x - x is an exact 0", zero.value.mantissa.Is_zero() && zero.value.exponent == 0 && !zero.lost);
        Check_text("0 + x keeps x, rounded", Text(num::Add(D(0, 0), D(123456, 0), 3).value), "123e3");
    }

    // Compare against the exact values as fractions
    void Test_random_compare(std::mt19937_64& random) {
        for (int i = 0; i < 2000; i++) {
            const Decimal a = Random_decimal(random, Random_int(random, 0, 3));
            // Often close to a, so the digit by digit part is tested, not only the signs and lengths
            const Decimal b = Random_int(random, 0, 1) == 0 ? Random_decimal(random, 3)
                : num::Add(a, Random_decimal(random, 3), Random_int(random, 1, 20)).value;
            const int expected = num::Compare(num::Decimal_to_fraction(a, 1000), num::Decimal_to_fraction(b, 1000));
            Check_equal(Text(a) + " compared with " + Text(b), num::Compare(a, b), expected);
            Check_equal(Text(b) + " compared with " + Text(a), num::Compare(b, a), -expected);
        }
    }

    // Rounds the exact decimal a op b; a and b are exact, so the exact result of + and * is a finite decimal
    Decimal Exact_sum(const Decimal& a, const Decimal& b) {
        const std::int64_t exponent = std::min(a.exponent, b.exponent);
        const BigInt sum = a.mantissa.Multiply_pow10(static_cast<std::uint64_t>(a.exponent - exponent))
                         + b.mantissa.Multiply_pow10(static_cast<std::uint64_t>(b.exponent - exponent));
        return Decimal{sum, exponent};
    }

    void Test_random_add_and_multiply(std::mt19937_64& random) {
        for (int i = 0; i < 3000; i++) {
            const std::int64_t digits = Random_int(random, 1, 12);
            // Sometimes far apart, to test the shortcut of Add
            const std::int64_t range = Random_int(random, 0, 3) == 0 ? 60 : 8;
            const Decimal a = Random_decimal(random, range);
            const Decimal b = Random_decimal(random, range);
            const std::string name = Text(a) + " and " + Text(b) + " with " + std::to_string(digits) + " digits";

            const Decimal sum = Exact_sum(a, b);
            const num::Rounded_decimal expected_sum = num::Make_decimal(sum.mantissa, sum.exponent, digits);
            const num::Rounded_decimal actual_sum = num::Add(a, b, digits);
            Check_text(name + ", +", Text(actual_sum.value), Text(expected_sum.value));
            Check_equal(name + ", + lost", actual_sum.lost, expected_sum.lost);

            const num::Rounded_decimal expected_product = num::Make_decimal(a.mantissa * b.mantissa, a.exponent + b.exponent, digits);
            const num::Rounded_decimal actual_product = num::Multiply(a, b, digits);
            Check_text(name + ", *", Text(actual_product.value), Text(expected_product.value));
            Check_equal(name + ", * lost", actual_product.lost, expected_product.lost);
        }
    }

    // Division: the result must be at most half a unit of its last digit away from the exact quotient
    void Test_random_divide(std::mt19937_64& random) {
        for (int i = 0; i < 2000; i++) {
            const std::int64_t digits = Random_int(random, 1, 12);
            const Decimal a = Random_decimal(random, 8);
            const Decimal b = Random_decimal(random, 8);
            if (b.mantissa.Is_zero()) {
                continue;
            }
            const std::string name = Text(a) + " / " + Text(b) + " with " + std::to_string(digits) + " digits";
            const num::Rounded_decimal result = num::Divide(a, b, digits);
            const Fraction exact = num::Divide(num::Decimal_to_fraction(a, 1000), num::Decimal_to_fraction(b, 1000));
            const Fraction shown = num::Decimal_to_fraction(result.value, 1000);
            const Fraction error = num::Subtract(shown, exact);

            Check(name + ": at most " + std::to_string(digits) + " digits", result.value.mantissa.Digit_count() <= static_cast<std::uint64_t>(digits));
            Check_equal(name + ": lost", result.lost, num::Compare(error, Fraction{}) != 0);
            const std::int64_t last_digit = num::Top_digit_position(result.value) - digits + 1;
            const Fraction half_unit = last_digit >= 0
                ? num::Make_fraction(BigInt(5).Multiply_pow10(static_cast<std::uint64_t>(last_digit)), BigInt(10))
                : num::Make_fraction(BigInt(5), BigInt::Power_of_ten(static_cast<std::uint64_t>(1 - last_digit)));
            const Fraction distance = error.numerator.Is_negative() ? num::Negate(error) : error;
            const int compared = num::Compare(distance, half_unit);
            Check(name + ": rounded to the nearest", compared <= 0);
            if (compared == 0) { // Exactly half: must be away from zero
                Check(name + ": half away from zero", num::Compare(num::Decimal_to_fraction(Decimal{result.value.mantissa.Abs(), result.value.exponent}, 1000),
                                                                   exact.numerator.Is_negative() ? num::Negate(exact) : exact) > 0);
            }
        }
    }
}


std::vector<Test> Get_decimal_tests() {
    return {
        Make_test("Fraction: arithmetic", Test_fractions),
        Make_test("Decimal: rounding", Test_rounding),
        Make_test("Decimal: basics", Test_decimal_basics),
        Make_test("Decimal: numbers far apart", Test_far_apart),
        Make_random_test("Decimal: random + and *, against exact results", Test_random_add_and_multiply),
        Make_random_test("Decimal: random /, against exact fractions", Test_random_divide),
        Make_random_test("Decimal: random compare, against exact fractions", Test_random_compare),
    };
}
