#include "test_tools.hpp"

#include <cstdlib>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include "../number/exact_form.hpp"
#include "calculation_tools.hpp"

// Tests for exact forms (number/exact_form): Sqrt(8) = 2*Sqrt(2), Sin(Pi/6) = 1/2, Sqrt(2)^2 = 2 (docs/PLAN.md, 4.5)

using namespace calculation_tests;
using num::BigInt;
using num::Exact_form;
using num::Fraction;

// "Library-private" functions
namespace {
    Exact_form Form(std::int64_t numerator, std::int64_t denominator = 1) {
        return Exact_form::From_fraction(num::Make_fraction(BigInt(numerator), BigInt(denominator)));
    }

    Exact_form Root_form(std::int64_t value, std::uint32_t n) {
        const std::optional<Exact_form> root = num::Root(Form(value), n);
        Check("Root " + std::to_string(n) + " of " + std::to_string(value), root.has_value());
        return root.value_or(Exact_form());
    }

    std::string Text(const std::optional<Exact_form>& form) {
        return form ? num::To_input_text(*form) : "(none)";
    }

    void Test_algebra() {
        const Exact_form two = Root_form(2, 2);
        const Exact_form three = Root_form(3, 2);
        Check_text("Sqrt(2)", Text(two), "Sqrt(2)");
        Check_text("Sqrt(8)", Text(num::Root(Form(8), 2)), "2*Sqrt(2)");
        Check_text("Sqrt(1/2)", Text(num::Root(Form(1, 2), 2)), "Sqrt(2)/2");
        Check_text("Sqrt(72/49)", Text(num::Root(Form(72, 49), 2)), "6*Sqrt(2)/7");
        Check_text("Product", Text(num::Multiply(two, three)), "Sqrt(6)");
        Check_text("Square", Text(num::Multiply(two, two)), "2");
        Check_text("Sum", Text(num::Add(two, num::Multiply(Form(3), two).value())), "4*Sqrt(2)");
        Check_text("Cancels", Text(num::Subtract(two, two)), "0");
        Check_text("Sum of two roots", Text(num::Add(two, three)), "Sqrt(2) + Sqrt(3)");
        Check_text("Rational first, then roots", Text(num::Subtract(two, Form(1))), "Sqrt(2) - 1");
        Check_text("All negative", Text(num::Negate(num::Add(Form(1, 4), num::Multiply(Form(1, 4), Root_form(5, 2)).value()).value())),
                   "-(1 + Sqrt(5))/4");
        Check_text("1 / Sqrt(2)", Text(num::Divide(Form(1), two)), "Sqrt(2)/2");
        Check_text("1 / (1 + Sqrt(2))", Text(num::Divide(Form(1), num::Add(Form(1), two).value())), "Sqrt(2) - 1");
        Check_text("Three roots below", Text(num::Divide(Form(1), num::Add(num::Add(two, three).value(), Root_form(5, 2)).value())),
                   "(3*Sqrt(2) + 2*Sqrt(3) - Sqrt(30))/12");
        Check_text("Cube roots", Text(num::Multiply(Root_form(2, 3), Root_form(4, 3))), "2");
        Check_text("Mixed roots", Text(num::Multiply(two, Root_form(3, 3))), "Root(6, 72)");
        Check_text("Root of a root", Text(num::Root(two, 2)), "Root(4, 2)");
        Check_text("Negative odd root", Text(num::Root(Form(-16), 3)), "-2*Cbrt(2)");
        Check("Negative even root: none", !num::Root(Form(-2), 2));
        Check_text("Power", Text(num::Power(num::Add(Form(1), two).value(), 5, 100)), "41 + 29*Sqrt(2)");
        Check_text("Negative power", Text(num::Power(two, -3, 100)), "Sqrt(2)/4");
        Check("Power too long: none", !num::Power(num::Add(Form(1), two).value(), 1000, 100));

        const Exact_form pi = Exact_form::Pi();
        Check_text("Pi", Text(pi), "Pi");
        Check_text("Pi^2/6", Text(num::Multiply(num::Multiply(pi, pi).value(), Form(1, 6))), "Pi^2/6");
        Check_text("1/(2*Pi)", Text(num::Divide(Form(1), num::Multiply(Form(2), pi).value())), "1/(2*Pi)");
        Check_text("Sqrt(3)*Pi/2", Text(num::Multiply(three, num::Multiply(pi, Form(1, 2)).value())), "Sqrt(3)*Pi/2");
        Check_text("Pi - 3", Text(num::Subtract(pi, Form(3))), "Pi - 3");
        Check_text("Sqrt(Pi^2)", Text(num::Root(num::Multiply(pi, pi).value(), 2)), "Pi");
        Check("Sqrt(Pi): none", !num::Root(pi, 2));
        Check("1/(1 + Pi): none", !num::Divide(Form(1), num::Add(Form(1), pi).value()));
        Check("1/(1 + Cbrt(2)): none", !num::Divide(Form(1), num::Add(Form(1), Root_form(2, 3)).value()));
        Check("Pi^1000 fits", num::Power(pi, 1000, 100).has_value());
        Check("Pi^1001: none", !num::Power(pi, 1001, 100));
        Check("Root above the limit: none", !num::Root(Form(2), num::MAX_ROOT_INDEX + 1));
        Check("Equal forms", *num::Multiply(two, three) == Root_form(6, 2));
    }

    void Test_primes() {
        // The numbers under a root are split into primes, also big ones (Pollard's rho, below 2^63)
        Check_text("Big square", Text(num::Root(Form(1'000'000'007LL * 1'000'000'007LL * 3), 2)), "1000000007*Sqrt(3)");
        Check_text("Two big primes", Text(num::Root(Form(999'983LL * 999'983LL * 1'000'003LL), 2)), "999983*Sqrt(1000003)");
        Check_text("Big cube", Text(num::Root(Form(99'991LL * 99'991LL * 99'991LL * 5), 3)), "99991*Cbrt(5)");
        Check_text("Fraction", Text(num::Root(Form(27, 1'000'000'007), 3)), "3*Cbrt(1000000014000000049)/1000000007");
        Check("2^63 - 1 fits", num::Root(Exact_form::From_fraction(num::Make_fraction(BigInt::From_text("9223372036854775807"))), 2).has_value());
        Check("2^63: none", !num::Root(Exact_form::From_fraction(num::Make_fraction(BigInt::From_text("9223372036854775808"))), 3));
    }

    void Test_digits() {
        // Evaluate gives every digit, also when the terms almost cancel out
        // 10^6 * Sqrt(2) - 1414214 is about -0.44: the first 7 digits cancel
        const Exact_form close = *num::Subtract(*num::Multiply(Form(1'000'000), Root_form(2, 2)), Form(1'414'214));
        const Decimal many = num::Subtract(num::Multiply(num::Evaluate(Root_form(2, 2), 100), Decimal{BigInt(1'000'000), 0}, 100).value,
                                           Decimal{BigInt(1'414'214), 0}, 100).value;
        Check("Cancelling terms", Same_digits(num::Evaluate(close, 50), many) >= 49);
        // (1 + Sqrt(2))^40 is almost a whole number: with its small partner (1 - Sqrt(2))^40 it is one
        const Exact_form big = *num::Power(*num::Add(Form(1), Root_form(2, 2)), 40, 100);
        const Exact_form small = *num::Power(*num::Subtract(Form(1), Root_form(2, 2)), 40, 100);
        const std::optional<Fraction> whole = num::Add(big, small)->To_fraction();
        Check("Partners add to a whole number", whole && num::Is_integer(*whole));
        // Pi from the form against Pi from the series
        Check("Pi", Same_digits(num::Evaluate(Exact_form::Pi(), 500), To_decimal(Value("Pi", Precision{520, 20}), 500)) >= 499);
    }

    // The text of a form, typed in again, gives the same form
    void Check_round_trip(const std::string& input) {
        Session session(SEED);
        const Number value = session.Calculate(input, DEFAULT).value.Get_number();
        Check(input + " has a form", value.Has_exact_form());
        if (!value.Has_exact_form()) {
            return;
        }
        const std::string text = num::To_input_text(value.Get_exact_form());
        const Number again = session.Calculate(text, DEFAULT).value.Get_number();
        Check(input + " -> " + text + " -> same form", again.Has_exact_form() && again.Get_exact_form() == value.Get_exact_form());
    }

    void Test_in_the_calculator() {
        for (const std::string input : {"Sqrt(8)", "(Sqrt(6) - Sqrt(2))/4", "-(1 + Sqrt(5))/4", "Pi^2/6", "1/(2*Pi)",
                                        "Root(6, 72)", "Cbrt(4)*Pi^3", "Sqrt(3)*Pi/2 - 1", "2^(1/3) + 3^(1/5)", "-Pi"}) {
            Check_round_trip(input);
        }
        Check_text("Result", Result("Sqrt(8)"), "= 2.828427125\xE2\x80\xA6 (2*Sqrt(2))");
        Check_text("Exact equal", Result("Sqrt(2) * Sqrt(3) == Sqrt(6)"), "= 1");
        Check_text("Exact less", Result("Sqrt(2) < 99/70"), "= 1");
        Check_text("Exact not less", Result("Sqrt(2) < 140/99"), "= 0");
        Check_text("Close, but exact", Result("Pi > 314159265358979323846264338327950288419716939937510/10^50"), "= 1");
        Check_text("Min", Result("Min(Sqrt(3), Pi/2)"), "= 1.570796327\xE2\x80\xA6 (Pi/2)");
        Check_text("Abs", Exact("Abs(1 - Sqrt(2))"), "Sqrt(2) - 1 (form)");
        Check_text("Floor", Exact("Floor(1000 * Sqrt(2))"), "1414");
        Session session(SEED);
        session.Calculate("a = Sqrt(2)", DEFAULT);
        Check_text("Variable", lang::Result_to_text(session.Calculate("a^2 + a", DEFAULT).value, {}, DEFAULT),
                   "= 3.414213562\xE2\x80\xA6 (2 + Sqrt(2))");
        Check_text("A list", Result("Sqrt([2, 4, 8])"), "= [1.414213562\xE2\x80\xA6 (Sqrt(2)), 2, 2.828427125\xE2\x80\xA6 (2*Sqrt(2))]");
        Check_text("Too long: rounded", Exact("Sqrt(12345678901234567891)").substr(0, 1), "~"); // Above 2^63
        Check_text("Pi^1001: rounded", Exact("Pi^1001").substr(0, 1), "~");
        // Digits of a form against more digits
        for (const std::string input : {"Sqrt(2)", "(1 + Sqrt(5))/2", "Pi^3/7", "Cbrt(2) - 1", "Cos(Pi/12)", "(1 - Sqrt(2))^40",
                                        "10^20*Sqrt(2) - 141421356237309504880", "Root(7, 3)^5"}) {
            const Decimal normal = To_decimal(Value(input), 120);
            const Decimal many = To_decimal(Value(input, Precision{300, 20}), 120);
            Check(input + ": digits", Same_digits(normal, many) >= 118);
        }
        // Complex numbers keep forms in their parts
        Precision complex = DEFAULT;
        complex.complex_results = true;
        Check_text("Sqrt(-8)", Result("Sqrt(-8)", complex), "= 2.828427125\xE2\x80\xA6i (2*Sqrt(2)*i)");
        Check_text("Mixed", Result("Sqrt(2) + i/2"), "= 1.414213562\xE2\x80\xA6 + 0.5i (Sqrt(2) + i/2)");
    }

    // Random sums of roots and powers of Pi: the math against the digits
    Exact_form Random_form(std::mt19937_64& random) {
        Exact_form form;
        const int terms = 1 + static_cast<int>(random() % 3);
        for (int i = 0; i < terms; i++) {
            const std::int64_t top = static_cast<std::int64_t>(random() % 19) - 9;
            const std::int64_t bottom = 1 + static_cast<std::int64_t>(random() % 6);
            Exact_form term = Form(top == 0 ? 1 : top, bottom);
            const std::int64_t root_of = 2 + static_cast<std::int64_t>(random() % 11);
            if (random() % 3 != 0) {
                term = *num::Multiply(term, Root_form(root_of, random() % 4 == 0 ? 3 : 2));
            }
            const int pi_power = static_cast<int>(random() % 4) - 1;
            for (int k = 0; k < std::abs(pi_power); k++) {
                term = pi_power > 0 ? *num::Multiply(term, Exact_form::Pi()) : *num::Divide(term, Exact_form::Pi());
            }
            form = *num::Add(form, term);
        }
        return form;
    }

    void Test_random(std::mt19937_64& random) {
        for (int round = 0; round < 60; round++) {
            const Exact_form a = Random_form(random);
            const Exact_form b = Random_form(random);
            const std::string what = std::format("a = {}, b = {}", num::To_input_text(a), num::To_input_text(b));
            Check(what + ": (a + b) - b", num::Subtract(*num::Add(a, b), b) == a);
            const std::optional<Exact_form> product = num::Multiply(a, b);
            if (!product || b.Is_zero() || a.Is_zero()) {
                continue;
            }
            const Decimal expected = num::Multiply(num::Evaluate(a, 80), num::Evaluate(b, 80), 80).value;
            Check(what + ": a * b digits", Same_digits(num::Evaluate(*product, 60), expected) >= 58);
            if (const std::optional<Exact_form> quotient = num::Divide(*product, b)) {
                Check(what + ": (a * b) / b", *quotient == a);
            }
            if (const std::optional<Exact_form> sum = num::Add(a, b); sum && !sum->Is_zero()) {
                const Decimal sum_expected = num::Add(num::Evaluate(a, 200), num::Evaluate(b, 200), 200).value;
                Check(what + ": a + b digits", Same_digits(num::Evaluate(*sum, 60), sum_expected) >= 58);
            }
        }
    }
}

std::vector<Test> Get_exact_form_tests() {
    return {
        Make_test("Exact forms: the math", Test_algebra),
        Make_test("Exact forms: splitting into primes", Test_primes),
        Make_test("Exact forms: digits, also when terms cancel", Test_digits),
        Make_test("Exact forms: in the calculator", Test_in_the_calculator),
        Make_random_test("Exact forms: random math against the digits", Test_random),
    };
}
