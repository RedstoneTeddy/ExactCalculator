#include "test_tools.hpp"

#include <string>
#include <vector>

#include "../number/number_text.hpp"

// Tests for number/number_text: how numbers are shown (docs/PLAN.md, section 4.4)

using dNumber::Notation;
using dNumber::Output_settings;
using dNumber::Precision;
using num::Number;

// "Library-private" functions
namespace {
    const std::string ELLIPSIS = num::ELLIPSIS;
    const Precision DEFAULT{};

    Number Calculate(const std::string& a, char operation, const std::string& b, const Precision& precision = DEFAULT) {
        const Number x = Number::From_text(a, precision);
        const Number y = Number::From_text(b, precision);
        switch (operation) {
            case '+': return num::Add(x, y, precision);
            case '/': return num::Divide(x, y, precision);
            default:  return num::Power(x, y, precision);
        }
    }

    std::string Show(const Number& value, const Output_settings& output = Output_settings{}, const Precision& precision = DEFAULT) {
        return num::To_text(value, output, precision);
    }

    void Test_examples_of_the_plan() {
        Check_text("2^10", Show(Calculate("2", '^', "10")), "1024");
        Check_text("2^100", Show(Calculate("2", '^', "100")), "1.267650600" + ELLIPSIS + "e+30");
        Check_text("1/8000000", Show(Calculate("1", '/', "8000000")), "0.000000125");
        Check_text("1/8000000000", Show(Calculate("1", '/', "8000000000")), "1.25e-10");
        Check_text("1/3", Show(Calculate("1", '/', "3")), "0.3333333333" + ELLIPSIS + " (1/3)");
        Check_text("0.1 + 0.2", Show(Calculate("0.1", '+', "0.2")), "0.3");
    }

    void Test_plain_numbers() {
        Check_text("Zero", Show(Number()), "0");
        Check_text("-7/2", Show(Calculate("-7", '/', "2")), "-3.5");
        Check_text("123456789", Show(Number::From_int(123456789)), "123456789");
        Check_text("10^9 is scientific", Show(Number::From_int(1'000'000'000)), "1e+9");
        Check_text("999999999.5 has exactly 10 digits", Show(Number::From_text("999999999.5", DEFAULT)), "999999999.5");
        Check_text("1e-9 is plain", Show(Number::From_text("1e-9", DEFAULT)), "0.000000001");
        Check_text("1e-10 is scientific", Show(Number::From_text("1e-10", DEFAULT)), "1e-10");
        Check_text("2/3 rounds up", Show(Calculate("2", '/', "3")), "0.6666666667" + ELLIPSIS + " (2/3)");
        Check_text("-2/3", Show(Calculate("-2", '/', "3")), "-0.6666666667" + ELLIPSIS + " (-2/3)");
        Check_text("1/7 shows 10 digits", Show(Calculate("1", '/', "7")), "0.1428571429" + ELLIPSIS + " (1/7)");
        Check_text("Negative small", Show(Number::From_text("-0.000000125", DEFAULT)), "-0.000000125");
        Check_text("Negative scientific", Show(Number::From_text("-1.25e-10", DEFAULT)), "-1.25e-10");
        Check_text("Negative big", Show(Calculate("-2", '^', "101")), "-2.535301200" + ELLIPSIS + "e+30");
        Check_text("Exactly 10 digits, not cut", Show(Number::From_int(1234567890)), "1.23456789e+9");
        Check_text("One digit", Show(Number::From_int(-7)), "-7");
        Check_text("Number between 0 and 1 with zeros cut", Show(Number::From_text("0.10000000001", DEFAULT)), "0.1000000000" + ELLIPSIS);
        // When digits were cut off, zeros up to D are real digits of the number and are shown
        Check_text("99999999.999 rounds up", Show(Number::From_text("99999999.999", DEFAULT)), "100000000.0" + ELLIPSIS);
        Check_text("10.0000000001", Show(Number::From_text("10.0000000001", DEFAULT)), "10.00000000" + ELLIPSIS);
        Check_text("10.000000000 is exactly 10", Show(Number::From_text("10.000000000", DEFAULT)), "10");
    }

    void Test_output_digits() {
        Output_settings hundred;
        hundred.output_digits = 100;
        Check_text("1/3 with 100 digits", Show(Calculate("1", '/', "3"), hundred), "0." + std::string(100, '3') + ELLIPSIS + " (1/3)");
        Check_text("1/4 with 100 digits: no fake zeros", Show(Calculate("1", '/', "4"), hundred), "0.25");

        // An exact fraction can show more than N digits
        const Precision small{5, 5};
        Check_text("1/3 with D = 100 and N = 5", Show(Calculate("1", '/', "3", small), hundred, small),
                   "0." + std::string(100, '3') + ELLIPSIS + " (1/3)");

        // A decimal never shows more than N digits: 1.234567890123 has 13 digits, more than the 10 working digits
        const Number decimal = Number::From_text("1.234567890123", small);
        Check("It is a rounded decimal", !decimal.Is_fraction() && !decimal.Is_exact());
        Check_text("Decimal with N = 5", Show(decimal, Output_settings{}, small), "1.2346" + ELLIPSIS);
        Check_text("Exact decimal with N = 5", Show(Number::From_text("1e20", small), Output_settings{}, small), "1e+20");
        // An exact decimal knows all its digits: it shows more than N of them (13 here, with N = 5 and 15 working digits)
        const Precision room{5, 10};
        const Number exact_decimal = Number::From_text("1234567890123e10", room);
        Check("It is an exact decimal", !exact_decimal.Is_fraction() && exact_decimal.Is_exact());
        Output_settings twenty;
        twenty.output_digits = 20;
        Check_text("Exact decimal with D = 20 and N = 5", Show(exact_decimal, twenty, room), "1.234567890123e+22");
        Check_text("Exact decimal with D = 10", Show(exact_decimal, Output_settings{}, room), "1.234567890" + ELLIPSIS + "e+22");
        const Number rounded_decimal = num::Divide(exact_decimal, Number::From_int(7), room);
        Check_text("Rounded decimal with D = 20 and N = 5", Show(rounded_decimal, twenty, room), "1.7637" + ELLIPSIS + "e+21");

        Output_settings three;
        three.output_digits = 3;
        Check_text("Pi-like with 3 digits", Show(Number::From_text("3.14159", DEFAULT), three), "3.14" + ELLIPSIS);
        Check_text("2.5 with 1 digit rounds away from zero", Show(Number::From_text("2.5", DEFAULT), Output_settings{1}), "3" + ELLIPSIS + " (5/2)");
        Check_error("0 digits", "must be from 1 to", [] { Show(Number::From_int(5), Output_settings{0}); });
        Check_error("Too many digits", "must be from 1 to", [] { Show(Number::From_int(5), Output_settings{dNumber::MAX_OUTPUT_DIGITS + 1}); });
    }

    void Test_notation() {
        Output_settings plain;
        plain.notation = Notation::PLAIN;
        plain.output_digits = 40;
        Check_text("2^100 plain", Show(Calculate("2", '^', "100"), plain), "1267650600228229401496703205376");
        Check_text("10^20 plain, exact zeros", Show(Number::From_text("1e20", DEFAULT), plain), "100000000000000000000");
        Check_text("1e-15 plain", Show(Number::From_text("1e-15", DEFAULT), plain), "0.000000000000001");
        plain.output_digits = 10;
        // Plain would need zeros that are not really there ("1267650600000…"), so this stays scientific
        Check_text("2^100 plain with 10 digits", Show(Calculate("2", '^', "100"), plain), "1.267650600" + ELLIPSIS + "e+30");

        Output_settings scientific;
        scientific.notation = Notation::SCIENTIFIC;
        Check_text("5", Show(Number::From_int(5), scientific), "5e+0");
        Check_text("0.25", Show(Number::From_text("0.25", DEFAULT), scientific), "2.5e-1");
        Check_text("-1234", Show(Number::From_int(-1234), scientific), "-1.234e+3");
        Check_text("1/3", Show(Calculate("1", '/', "3"), scientific), "3.333333333" + ELLIPSIS + "e-1 (1/3)");

        // Plain text gets at most 1000 zeros; beyond that it is scientific
        Output_settings plain_long = plain;
        plain_long.output_digits = 10;
        Check_text("1e999 plain", Show(Number::From_text("1e999", DEFAULT), plain_long), "1" + std::string(999, '0'));
        Check_text("1e5000 plain", Show(Number::From_text("1e5000", DEFAULT), plain_long), "1e+5000");
        Check_text("1e-5000 plain", Show(Number::From_text("1e-5000", DEFAULT), plain_long), "1e-5000");
        Check_text("1e1000000000000", Show(Number::From_text("1e1000000000000", DEFAULT), plain_long), "1e+1000000000000");

        Output_settings limits;
        limits.scientific_from = 3;
        limits.scientific_below = 2;
        Check_text("999 with a = 3", Show(Number::From_int(999), limits), "999");
        Check_text("1000 with a = 3", Show(Number::From_int(1000), limits), "1e+3");
        Check_text("0.01 with b = 2", Show(Number::From_text("0.01", DEFAULT), limits), "0.01");
        Check_text("0.001 with b = 2", Show(Number::From_text("0.001", DEFAULT), limits), "1e-3");
    }

    void Test_fraction_behind() {
        Output_settings without;
        without.show_fraction = false;
        Check_text("Switched off", Show(Calculate("1", '/', "3"), without), "0.3333333333" + ELLIPSIS);
        Check_text("Denominator longer than D", Show(Calculate("1", '/', "123456789012")), "8.100000073" + ELLIPSIS + "e-12"); // From Python
        Check_text("A short decimal needs no fraction", Show(Calculate("3", '/', "8")), "0.375");
        Check_text("Fraction text", num::To_text(num::Make_fraction(num::BigInt(-7), num::BigInt(2))), "-7/2");
        Check_text("Whole fraction text", num::To_text(num::Make_fraction(num::BigInt(5))), "5");
    }

    void Test_digit_groups() {
        const std::string thin = num::GROUP_SPACE;
        Check_text("Short numbers stay", num::Group_digits("1234.12345"), "1234.12345");
        Check_text("Whole part in threes", num::Group_digits("12345"), "12" + thin + "345");
        Check_text("Negative", num::Group_digits("-1234567"), "-1" + thin + "234" + thin + "567");
        Check_text("After the point in fives", num::Group_digits("3.14159265358979"), "3.14159" + thin + "26535" + thin + "8979");
        Check_text("Ellipsis and fraction", num::Group_digits("0.3333333333" + ELLIPSIS + " (12345/37036)"),
                   "0.33333" + thin + "33333" + ELLIPSIS + " (12" + thin + "345/37" + thin + "036)");
        Check_text("Not in the exponent", num::Group_digits("1.2345678e+12345"), "1.23456" + thin + "78e+12345");
        Check_text("Lists", num::Group_digits("[123456, 0.5]"), "[123" + thin + "456, 0.5]");
        Check_text("Removed again", num::Remove_digit_groups(num::Group_digits("-1234567.1234567 (1/3)")), "-1234567.1234567 (1/3)");

        Output_settings grouped;
        grouped.group_digits = true;
        Check_text("As a setting", Show(Calculate("1", '/', "3"), grouped), "0.33333" + thin + "33333" + ELLIPSIS + " (1/3)");
        Check_text("Off by default", Show(Calculate("1", '/', "3")), "0.3333333333" + ELLIPSIS + " (1/3)");
    }

    void Test_input_text() {
        const Precision twenty{20, 4};
        Check_text("Exact fraction", num::To_input_text(Calculate("1", '/', "3"), twenty), "1/3");
        Check_text("Negative fraction", num::To_input_text(Calculate("-7", '/', "2"), twenty), "-7/2");
        Check_text("Whole number, every digit", num::To_input_text(Calculate("2", '^', "100"), twenty), "1267650600228229401496703205376");
        Check_text("Exact decimal", num::To_input_text(Number::From_text("0.125", twenty), twenty), "1/8");
        Check_text("Zero", num::To_input_text(Number::From_text("0", twenty), twenty), "0");
        // A rounded value: all N digits, no "…", plain where that needs no made-up zeros
        const auto rounded = [&](const std::string& text) {
            const Number exact = Number::From_text(text, twenty);
            return exact.Is_fraction() ? Number::From_fraction(exact.Get_fraction(), twenty, false)
                                       : Number::From_decimal(exact.Get_decimal(), false);
        };
        Check_text("Rounded: N digits", num::To_input_text(rounded("1.41421356237309504880168872"), twenty), "1.4142135623730950488");
        Check_text("Rounded and big", num::To_input_text(rounded("1792747025144836028052899672.4e3"), twenty), "1.7927470251448360281e+30");
        Check_text("Rounded and small", num::To_input_text(rounded("0.000690533966002487844462"), twenty), "0.00069053396600248784446"); // 20 significant digits
        Check_text("Rounded, negative", num::To_input_text(rounded("-1.41421356237309504880168872"), twenty), "-1.4142135623730950488");
    }
}


std::vector<Test> Get_number_text_tests() {
    return {
        Make_test("Number text: examples of the plan", Test_examples_of_the_plan),
        Make_test("Number text: plain numbers", Test_plain_numbers),
        Make_test("Number text: output digits", Test_output_digits),
        Make_test("Number text: notation", Test_notation),
        Make_test("Number text: fraction behind the number", Test_fraction_behind),
        Make_test("Number text: digit groups", Test_digit_groups),
        Make_test("Number text: text that can be typed in again", Test_input_text),
    };
}
