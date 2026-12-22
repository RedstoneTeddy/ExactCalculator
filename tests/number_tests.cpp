#include "test_tools.hpp"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "../number/number.hpp"
#include "../number/number_text.hpp"

// Tests for number/number: the Number type with fractions, decimals and the exact flag

using dNumber::Precision;
using num::BigInt;
using num::Number;

// "Library-private" functions
namespace {
    const Precision DEFAULT{};          // N = 100, G = 20
    const Precision SMALL{10, 5};       // 15 working digits, so fractions become decimals soon

    Number N(const std::string& text, const Precision& precision = DEFAULT) {
        return Number::From_text(text, precision);
    }

    // "3/4", "5", or "~1.234e5" for a decimal (with ~ when it is not exact)
    std::string Describe(const Number& value) {
        std::string text = value.Is_exact() ? "" : "~";
        if (value.Is_fraction()) {
            text += value.Get_fraction().numerator.To_text();
            if (!num::Is_integer(value.Get_fraction())) {
                text += "/" + value.Get_fraction().denominator.To_text();
            }
            return text;
        }
        return text + value.Get_decimal().mantissa.To_text() + "e" + std::to_string(value.Get_decimal().exponent) + " (decimal)";
    }

    void Test_from_text() {
        Check_text("12", Describe(N("12")), "12");
        Check_text("-3.25", Describe(N("-3.25")), "-13/4");
        Check_text("1.5e10", Describe(N("1.5e10")), "15000000000");
        Check_text("2E-3", Describe(N("2E-3")), "1/500");
        Check_text(".5", Describe(N(".5")), "1/2");
        Check_text("5.", Describe(N("5.")), "5");
        Check_text("+7", Describe(N("+7")), "7");
        Check_text("0.000", Describe(N("0.000")), "0");
        Check_text("1e+3", Describe(N("1e+3")), "1000");
        Check_text("0.1 is exactly 1/10", Describe(N("0.1")), "1/10");

        for (const std::string bad : {"", ".", "-", "e5", "1e", "1e+", "1e+-5", "1.2.3", "12a", "--1", "1 ", " 1", "1e5.5"}) {
            Check_error("Not a number: \"" + bad + "\"", "", [&bad] { N(bad); });
        }
        Check_text("0 with a huge exponent is still 0", Describe(N("0e99999999999999999999")), "0");
        Check_text("-0", Describe(N("-0")), "0");
        Check("-0 is not negative", N("-0.0").Sign() == 0);
        Check_text("Zeros at the end do not make it long", Describe(N("0.5" + std::string(200, '0'), SMALL)), "1/2");
        Check_text("Zeros in front do not make it long", Describe(N(std::string(200, '0') + "7", SMALL)), "7");
        Check_text("Many digits after the point", Describe(N("0." + std::string(30, '0') + "1")), "1/1" + std::string(31, '0'));
        Check_error("Huge exponent", "too big", [] { N("1e99999999999999999999"); });
        Check_error("Huge negative exponent", "too small", [] { N("1e-99999999999999999999"); });
        Check_error("Exponent beyond the limit", "too big", [] { N("1e2000000000000000"); });
    }

    void Test_too_long_for_a_fraction() {
        // 15 working digits: longer numbers become decimals
        const Number long_number = N("123456789012345678", SMALL);
        Check_text("18 digits", Describe(long_number), "~123456789012346e3 (decimal)");
        Check_text("1e20 is still exact", Describe(N("1e20", SMALL)), "1e20 (decimal)");
        Check_text("10^10 * 10^10", Describe(num::Multiply(N("1e10", SMALL), N("1e10", SMALL), SMALL)), "1e20 (decimal)");
        Check_text("1/7^20", Describe(num::Divide(Number::From_int(1), num::Power(N("7"), N("20"), SMALL), SMALL)),
                   "~125325428941968e-31 (decimal)"); // From Python: 1 / (7^20 rounded to 15 digits)
        Check_text("1e20 + 1/2", Describe(num::Add(N("1e20", SMALL), N("0.5", SMALL), SMALL)), "~1e20 (decimal)");
        Check_text("Long fraction", Describe(Number::From_fraction(num::Make_fraction(BigInt(1), num::Power(BigInt(3), 40)), SMALL)),
                   "~822526333996996e-34 (decimal)"); // From Python
        Check_text("Exactly 15 digits stay a fraction", Describe(N("123456789012345", SMALL)), "123456789012345");
        Check_text("16 digits do not", Describe(N("1234567890123456", SMALL)), "~123456789012346e1 (decimal)");
        Check_text("1e20 * 1/3 is not exact", Describe(num::Multiply(N("1e20", SMALL), num::Divide(N("1"), N("3"), SMALL), SMALL)),
                   "~333333333333333e5 (decimal)");

        // A decimal that was not made by Make_decimal is normalized
        const Number one = Number::From_decimal(num::Decimal{BigInt(10), -1}, true);
        Check_text("Decimal{10, -1}", Describe(one), "1e0 (decimal)");
        Check("Decimal{10, -1} is a whole number", one.Is_integer());

        // Rounded values never turn back into fractions, also not through ^
        const Number decimal_one = num::Divide(N("1e20", SMALL), N("1e20", SMALL), SMALL);
        Check_text("1e20 / 1e20", Describe(decimal_one), "1e0 (decimal)");
        Check_text("Decimal 1 ^ 5", Describe(num::Power(decimal_one, N("5"), SMALL)), "1e0 (decimal)");
        Check_text("Decimal ^ 0", Describe(num::Power(N("1e20", SMALL), N("0"), SMALL)), "1e0 (decimal)");
        Check_text("(1e20)^2 is still exact", Describe(num::Power(N("1e20", SMALL), N("2"), SMALL)), "1e40 (decimal)");
    }

    void Test_limits() {
        Check_error("1e5000 % 7 needs too many digits", "too many digits", [] { num::Modulo(N("1e5000", SMALL), N("7", SMALL), SMALL); });
        Check("1e400 is too big for a double", std::isinf(N("1e400").To_double()) && N("1e400").To_double() > 0);
        Check("-1e400 too", std::isinf(N("-1e400").To_double()) && N("-1e400").To_double() < 0);
        Check("1e-400 is 0 as a double", N("1e-400").To_double() == 0.0);
        Check_near("1/3 as a double", num::Divide(N("1"), N("3"), DEFAULT).To_double(), 1.0 / 3.0, 1e-16);

        Check_error("N = 0", "must be from 1 to", [] { dNumber::Make_precision(0, 20); });
        Check_error("N too big", "must be from 1 to", [] { dNumber::Make_precision(dNumber::MAX_SIGNIFICANT_DIGITS + 1, 20); });
        Check_error("Negative guard digits", "guard digits", [] { dNumber::Make_precision(100, -1); });
        Check_error("Too many guard digits", "guard digits", [] { dNumber::Make_precision(100, dNumber::MAX_GUARD_PERCENT + 1); });
        Check_equal("G = 20 % of 1000", dNumber::Make_precision(1000, 20).guard_digits, 200);
        Check_equal("G is at least 5", dNumber::Make_precision(10, 20).guard_digits, dNumber::MINIMUM_GUARD_DIGITS);
        Check_equal("G = 0 % still gives 5", dNumber::Make_precision(100, 0).guard_digits, dNumber::MINIMUM_GUARD_DIGITS);
        Check_equal("Working digits", dNumber::Make_precision(100, 20).Working_digits(), 120);
    }

    void Test_exact_results() {
        const Number third = num::Divide(Number::From_int(1), Number::From_int(3), DEFAULT);
        const Number one = num::Multiply(third, Number::From_int(3), DEFAULT);
        Check_text("1/3 * 3", Describe(one), "1");
        Check_equal("1/3 * 3 == 1", num::Compare(one, Number::From_int(1)), 0);
        const Number sum = num::Add(N("0.1"), N("0.2"), DEFAULT);
        Check_equal("0.1 + 0.2 == 0.3", num::Compare(sum, N("0.3")), 0);
        Check("0.1 + 0.2 is exact", sum.Is_exact());
        Check_text("7 - 10", Describe(num::Subtract(N("7"), N("10"), DEFAULT)), "-3");
        Check_text("Negate", Describe(num::Negate(N("2.5"))), "-5/2");
        Check_text("Abs", Describe(num::Abs(N("-2.5"))), "5/2");
        Check_error("Division by zero", "Division by zero", [] { num::Divide(N("1"), N("0"), DEFAULT); });
        Check("Is_integer", N("12").Is_integer() && !N("1.5").Is_integer() && N("1e20", SMALL).Is_integer());
        Check_equal("Signs", N("-3").Sign() + 10 * N("0").Sign() + 100 * N("1e20", SMALL).Sign(), 99);

        // Not exact stays not exact
        const Number rounded = N("123456789012345678", SMALL);
        Check("Rounded + exact is not exact", !num::Add(rounded, N("1"), SMALL).Is_exact());
        Check("Exact decimal + exact decimal is exact", num::Add(N("1e20", SMALL), N("1e21", SMALL), SMALL).Is_exact());
        Check("Negate keeps the flag", !num::Negate(rounded).Is_exact());
    }

    void Test_modulo() {
        const auto check = [](const std::string& a, const std::string& b, const std::string& expected) {
            Check_text(a + " % " + b, Describe(num::Modulo(N(a), N(b), DEFAULT)), expected);
        };
        check("7", "3", "1");
        check("-7", "3", "2");     // Like Python: the sign of b
        check("7", "-3", "-2");
        check("-7", "-3", "-1");
        check("6", "3", "0");
        check("5.5", "2", "3/2");
        check("-0.5", "1", "1/2");
        check("3.5", "0.75", "1/2");
        Check_text("(7/2) % (1/3)", Describe(num::Modulo(num::Divide(N("7"), N("2"), DEFAULT), num::Divide(N("1"), N("3"), DEFAULT), DEFAULT)), "1/6");
        Check_error("Modulo by zero", "Division by zero", [] { num::Modulo(N("5"), N("0"), DEFAULT); });
        // 10^20 is a decimal with 15 working digits, but exact; 10^20 mod 7 = 2 (from Python)
        Check_text("1e20 % 7", Describe(num::Modulo(N("1e20", SMALL), N("7", SMALL), SMALL)), "2e0 (decimal)");
        Check_text("-1e20 % 7", Describe(num::Modulo(N("-1e20", SMALL), N("7", SMALL), SMALL)), "5e0 (decimal)");
        Check_text("1e20 % (1/3) is 0", Describe(num::Modulo(N("1e20", SMALL), num::Divide(N("1"), N("3"), SMALL), SMALL)), "0e0 (decimal)");
        Check_text("x % x", Describe(num::Modulo(N("2.5"), N("2.5"), DEFAULT)), "0");
        Check_text("0 % 7", Describe(num::Modulo(N("0"), N("7"), DEFAULT)), "0");
        Check_text("Small % big", Describe(num::Modulo(N("3"), N("1e10"), DEFAULT)), "3");
        Check_text("Negative small % big", Describe(num::Modulo(N("-3"), N("1e10"), DEFAULT)), "9999999997");
    }

    void Test_power() {
        const auto check = [](const std::string& base, const std::string& exponent, const std::string& expected) {
            Check_text(base + " ^ " + exponent, Describe(num::Power(N(base), N(exponent), DEFAULT)), expected);
        };
        check("2", "10", "1024");
        check("2", "-2", "1/4");
        Check_text("(2/3) ^ 3", Describe(num::Power(num::Divide(N("2"), N("3"), DEFAULT), N("3"), DEFAULT)), "8/27");
        Check_text("(2/3) ^ -2", Describe(num::Power(num::Divide(N("2"), N("3"), DEFAULT), N("-2"), DEFAULT)), "9/4");
        check("-2", "3", "-8");
        check("-2", "-3", "-1/8");
        check("-2", "2", "4");
        check("0", "0", "1");
        check("7.5", "0", "1");
        check("0", "5", "0");
        check("1", "1e30", "1");
        check("-1", "1e30", "1");
        check("-1", "1000000000000000000000000000001", "-1");
        check("1.5", "2", "9/4");
        Check_error("0 ^ -1", "Division by zero", [] { num::Power(N("0"), N("-1"), DEFAULT); });
        Check_error("Not a whole exponent", "not supported yet", [] { num::Power(N("7"), N("0.5"), DEFAULT); });
        Check_error("2 ^ 10^20", "too big", [] { num::Power(N("2"), N("1e20"), DEFAULT); });
        Check_error("0.5 ^ 10^20", "too small", [] { num::Power(N("0.5"), N("1e20"), DEFAULT); });
        Check_error("0.5 ^ -10^20", "too big", [] { num::Power(N("0.5"), N("-1e20"), DEFAULT); });
        Check_error("2 ^ 10^17 with a decimal exponent", "too big", [] { num::Power(N("2"), N("1e18", SMALL), SMALL); });

        // 2^1000 has 302 digits: exact with enough digits, a rounded decimal with fewer
        const std::string two_to_1000 =
            "10715086071862673209484250490600018105614048117055336074437503883703510511249361224931983788156958581275946729175531468251871"
            "45285692314043598457757469857480393456777482423098542107460506237114187795418215304647498358194126739876755916554394607706"
            "2914571196477686542167660429831652624386837205668069376";
        const Precision large{400, 20};
        Check_text("2^1000, exact", Describe(num::Power(N("2"), N("1000"), large)), two_to_1000);
        const Number rounded = num::Power(N("2"), N("1000"), DEFAULT);
        Check("2^1000 with 120 digits is a decimal", !rounded.Is_fraction() && !rounded.Is_exact());
        Check_equal("2^1000 has the right first 120 digits", num::Compare(rounded,
            Number::From_decimal(num::Make_decimal(BigInt::From_text(two_to_1000), 0, 120).value, false)), 0);

        // 3^200 with 15 working digits: the result must be correctly rounded (from Python)
        const Number power = num::Power(N("3"), N("200"), SMALL);
        Check_text("3^200 with 15 digits", Describe(power), "~265613988875875e81 (decimal)");
        Check_text("3^-200 with 15 digits", Describe(num::Power(N("3"), N("-200"), SMALL)), "~376486194959903e-110 (decimal)");
        const Number odd = num::Power(N("-2"), N("1001"), SMALL);
        Check("(-2)^1001 is negative", odd.Sign() < 0 && !odd.Is_fraction());
        Check("(-2)^1000 is positive", num::Power(N("-2"), N("1000"), SMALL).Sign() > 0);
        Check("2^-1000 is a small positive decimal", num::Power(N("2"), N("-1000"), SMALL).Sign() > 0);
        Check_text("Exponent as an exact decimal", Describe(num::Power(N("2"), N("1e1", SMALL), SMALL)), "1024");
        // A rounded exponent: 1234567890123456789 with 15 digits is about 1.2e18, beyond the limit of 10^17
        Check_error("Rounded huge exponent", "too big", [] { num::Power(N("2"), N("1234567890123456789", SMALL), SMALL); });
        const Number rounded_exponent = num::Power(N("1"), N("1234567890123456789", SMALL), SMALL);
        Check("1 ^ rounded exponent is 1, but not exact", num::Compare(rounded_exponent, N("1")) == 0 && !rounded_exponent.Is_exact());
    }

    void Test_compare_mixed() {
        const Number third = num::Divide(N("1"), N("3"), SMALL);              // Fraction 1/3
        const Number third_decimal = num::Divide(N("1e20", SMALL), N("3e20", SMALL), SMALL); // Decimal 0.333333333333333
        Check("1/3 is a fraction, the other one a decimal", third.Is_fraction() && !third_decimal.Is_fraction());
        Check_equal("1/3 > 0.333333333333333", num::Compare(third, third_decimal), 1);
        Check_equal("0.333333333333333 < 1/3", num::Compare(third_decimal, third), -1);
        Check_equal("-1/3 < -0.333333333333333", num::Compare(num::Negate(third), num::Negate(third_decimal)), -1);
        Check_equal("10^20 as fraction == 1e20 as decimal", num::Compare(N("100000000000000000000"), N("1e20", SMALL)), 0);
        Check_equal("1/7 > 1e-50", num::Compare(num::Divide(N("1"), N("7"), SMALL), N("1e-50", SMALL)), 1);
        Check_equal("1/7 < 1e50", num::Compare(num::Divide(N("1"), N("7"), SMALL), N("1e50", SMALL)), -1);
        Check_equal("-1/7 > -1e50", num::Compare(num::Divide(N("-1"), N("7"), SMALL), N("-1e50", SMALL)), 1);
        Check_equal("0 < 1e-50", num::Compare(N("0"), N("1e-50", SMALL)), -1);
        Check_equal("1/1000 == 1e-3 decimal", num::Compare(num::Divide(N("1"), N("1000"), SMALL),
            Number::From_decimal(num::Make_decimal(BigInt(1), -3, 15).value, true)), 0);
    }

    // A random number as text, so it can be read both by Number and by strtod
    std::string Random_number_text(std::mt19937_64& random) {
        std::string text = Random_int(random, 0, 1) == 1 ? "-" : "";
        text += std::to_string(Random_int(random, 1, 999'999'999'999'999));
        text += "e" + std::to_string(Random_int(random, -20, 20));
        return text;
    }

    // Like the plan says: random numbers, calculated with our numbers and with double
    void Test_random_against_double(std::mt19937_64& random) {
        for (const Precision& precision : {DEFAULT, SMALL}) {
            for (int i = 0; i < 300; i++) {
                const std::string text_a = Random_number_text(random);
                const std::string text_b = Random_number_text(random);
                const double a = std::strtod(text_a.c_str(), nullptr);
                const double b = std::strtod(text_b.c_str(), nullptr);
                const Number x = Number::From_text(text_a, precision);
                const Number y = Number::From_text(text_b, precision);
                const std::string name = text_a + " and " + text_b;

                // + and - can cancel: the error of a double is relative to the inputs, not to the result
                const double scale = std::abs(a) + std::abs(b);
                const double sum = num::Add(x, y, precision).To_double();
                const double difference = num::Subtract(x, y, precision).To_double();
                Check(name + ", +", std::abs(sum - (a + b)) <= 1e-12 * scale);
                Check(name + ", -", std::abs(difference - (a - b)) <= 1e-12 * scale);
                Check_near(name + ", *", num::Multiply(x, y, precision).To_double(), a * b);
                Check_near(name + ", /", num::Divide(x, y, precision).To_double(), a / b);
                Check_equal(name + ", compare", num::Compare(x, y), (a < b) ? -1 : ((a > b) ? 1 : 0));
            }
        }
    }

    void Test_random_power_against_double(std::mt19937_64& random) {
        for (const Precision& precision : {DEFAULT, SMALL}) {
            for (int i = 0; i < 300; i++) {
                const std::string base_text = std::to_string(Random_int(random, -999, 999)) + "e" + std::to_string(Random_int(random, -3, 0));
                const std::int64_t exponent = Random_int(random, -12, 12);
                const double base = std::strtod(base_text.c_str(), nullptr);
                if (base == 0.0 && exponent < 0) {
                    continue;
                }
                const Number result = num::Power(Number::From_text(base_text, precision), Number::From_int(exponent), precision);
                Check_near(base_text + " ^ " + std::to_string(exponent), result.To_double(), std::pow(base, static_cast<double>(exponent)));
            }
        }
    }

    // Modulo of whole numbers, against the Python rule written with int64
    void Test_random_modulo(std::mt19937_64& random) {
        for (int i = 0; i < 1000; i++) {
            const std::int64_t a = Random_int(random, -1000, 1000);
            const std::int64_t b = Random_int(random, -50, 50);
            if (b == 0) {
                continue;
            }
            std::int64_t expected = a % b;
            if (expected != 0 && (expected < 0) != (b < 0)) {
                expected += b;
            }
            const Number result = num::Modulo(Number::From_int(a), Number::From_int(b), DEFAULT);
            Check_text(std::to_string(a) + " % " + std::to_string(b), Describe(result), std::to_string(expected));
        }
    }
}


namespace {
    // A random short fraction, like -17/6
    Number Random_fraction(std::mt19937_64& random) {
        const std::int64_t numerator = Random_int(random, -200, 200);
        const std::int64_t denominator = Random_int(random, 1, 30);
        return Number::From_fraction(num::Make_fraction(BigInt(numerator), BigInt(denominator)), DEFAULT);
    }

    // Rules that must hold for every pair of exact fractions
    void Test_random_fraction_rules(std::mt19937_64& random) {
        for (int i = 0; i < 1000; i++) {
            const Number x = Random_fraction(random);
            const Number y = Random_fraction(random);
            const std::string name = Describe(x) + " and " + Describe(y);
            Check_equal(name + ": (x + y) - y == x", num::Compare(num::Subtract(num::Add(x, y, DEFAULT), y, DEFAULT), x), 0);
            Check_equal(name + ": x - y == -(y - x)", num::Compare(num::Subtract(x, y, DEFAULT), num::Negate(num::Subtract(y, x, DEFAULT))), 0);
            Check_equal(name + ": compare is the sign of x - y", num::Compare(x, y), num::Subtract(x, y, DEFAULT).Sign());
            if (y.Is_zero()) {
                continue;
            }
            Check_equal(name + ": (x * y) / y == x", num::Compare(num::Divide(num::Multiply(x, y, DEFAULT), y, DEFAULT), x), 0);

            // Modulo: 0 <= r < |y| with the sign of y, and (x - r) / y is a whole number
            const Number r = num::Modulo(x, y, DEFAULT);
            Check(name + ": r has the sign of y", r.Sign() == 0 || r.Sign() == y.Sign());
            Check(name + ": |r| < |y|", num::Compare(num::Abs(r), num::Abs(y)) < 0);
            Check(name + ": (x - r) / y is whole", num::Divide(num::Subtract(x, r, DEFAULT), y, DEFAULT).Is_integer());
        }
    }

    void Test_random_power_rules(std::mt19937_64& random) {
        for (int i = 0; i < 300; i++) {
            const Number x = Random_fraction(random);
            const std::int64_t exponent = Random_int(random, -6, 6);
            if (x.Is_zero() && exponent < 0) {
                continue;
            }
            Number expected = Number::From_int(1);
            for (std::int64_t k = 0; k < (exponent < 0 ? -exponent : exponent); k++) {
                expected = num::Multiply(expected, x, DEFAULT);
            }
            if (exponent < 0) {
                expected = num::Divide(Number::From_int(1), expected, DEFAULT);
            }
            const Number result = num::Power(x, Number::From_int(exponent), DEFAULT);
            Check_text(Describe(x) + " ^ " + std::to_string(exponent), Describe(result), Describe(expected));
        }
    }

    // Compare between fractions and decimals: when the difference can be calculated exactly, its sign must match
    void Test_random_compare_mixed(std::mt19937_64& random) {
        for (int i = 0; i < 1000; i++) {
            const Number x = Random_fraction(random);
            // An exact decimal, often close to x, so the exact comparison at the end is needed
            const std::int64_t exponent = Random_int(random, -6, 2);
            const Number near_x = num::Multiply(x, Number::From_int(Random_int(random, 1, 1'000'000)), DEFAULT);
            const BigInt mantissa = Random_int(random, 0, 1) == 0
                ? BigInt(Random_int(random, -999'999'999'999'999, 999'999'999'999'999))
                : num::Floor(near_x.Get_fraction()) + BigInt(Random_int(random, -1, 1));
            const Number y = Number::From_decimal(num::Decimal{mantissa, exponent}, true);
            const std::string name = Describe(x) + " and " + Describe(y);

            const int order = num::Compare(x, y);
            Check_equal(name + ": compare both ways", num::Compare(y, x), -order);
            const Number difference = num::Subtract(x, y, DEFAULT);
            if (difference.Is_exact()) {
                Check_equal(name + ": sign of the exact difference", difference.Sign(), order);
            }
            // To_double keeps the order (rounding never swaps two numbers), so different doubles decide
            if (x.To_double() < y.To_double()) {
                Check(name + ": smaller as double", order < 0);
            }
            if (x.To_double() > y.To_double()) {
                Check(name + ": bigger as double", order > 0);
            }
        }
    }

    // Text and back gives the same number. All have at most 15 digits, so 40 shown digits show them completely.
    void Test_random_text_round_trip(std::mt19937_64& random) {
        for (const dNumber::Notation notation : {dNumber::Notation::PLAIN, dNumber::Notation::SCIENTIFIC, dNumber::Notation::AUTO}) {
            dNumber::Output_settings output;
            output.output_digits = 40;
            output.notation = notation;
            output.show_fraction = false;
            for (int i = 0; i < 300; i++) {
                const std::string text = Random_number_text(random);
                const Number value = Number::From_text(text, DEFAULT);
                const std::string shown = num::To_text(value, output, DEFAULT);
                Check(text + " shown as " + shown + " is not cut", !shown.contains(num::ELLIPSIS));
                Check_equal(text + " shown as " + shown + " and read again", num::Compare(Number::From_text(shown, DEFAULT), value), 0);
            }
        }
    }
}


std::vector<Test> Get_number_tests() {
    return {
        Make_test("Number: from text", Test_from_text),
        Make_test("Number: too long for a fraction", Test_too_long_for_a_fraction),
        Make_test("Number: exact results", Test_exact_results),
        Make_test("Number: modulo", Test_modulo),
        Make_test("Number: power", Test_power),
        Make_test("Number: compare fraction and decimal", Test_compare_mixed),
        Make_random_test("Number: random + - * / against double", Test_random_against_double),
        Make_random_test("Number: random powers against double", Test_random_power_against_double),
        Make_random_test("Number: random modulo of whole numbers", Test_random_modulo),
        Make_test("Number: limits", Test_limits),
        Make_random_test("Number: random rules of fractions", Test_random_fraction_rules),
        Make_random_test("Number: random powers against multiplying", Test_random_power_rules),
        Make_random_test("Number: random compare of fraction and decimal", Test_random_compare_mixed),
        Make_random_test("Number: random text and back", Test_random_text_round_trip),
    };
}
