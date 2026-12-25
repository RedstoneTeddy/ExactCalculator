#include <algorithm>
#include <chrono>
#include <format>
#include <functional>
#include <iostream>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "../functions/real_math.hpp"
#include "../functions/trig_math.hpp"
#include "../number/big_int.hpp"
#include "../number/limb_math.hpp"
#include "../number/number.hpp"
#include "../number/number_text.hpp"

// Run with "make benchmark". Measures how fast the number core is with 100, 1000 and 10000 digits,
// so we see when a faster algorithm (like Karatsuba for *) is needed. The methods for * and / are also measured
// alone up to 100000 digits; this chose the limits in number/limb_math.hpp. It also compares the three ways to
// calculate x^(p/q) (functions/real_math.hpp), which decided when the calculator uses which one.

// "Library-private" functions
namespace {
    const double SECONDS_PER_RUN = 0.3;
    const int RUN_COUNT = 3; // The best run counts, because other programs can only make it slower

    // Runs the function again and again and prints how long one call takes
    void Measure(const std::string& name, const std::function<void()>& function) {
        double best_seconds_per_call = 1e300;
        for (int run = 0; run < RUN_COUNT; run++) {
            const auto start_time = std::chrono::steady_clock::now();
            long long calls = 0;
            double seconds = 0.0;
            while (seconds < SECONDS_PER_RUN) {
                function();
                calls++;
                seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
            }
            best_seconds_per_call = std::min(best_seconds_per_call, seconds / static_cast<double>(calls));
        }
        std::cout << std::format("{:<52}{:>14.3f} us", name, best_seconds_per_call * 1e6) << std::endl;
    }

    std::string Random_digits(std::mt19937_64& random, int count) {
        std::string text(static_cast<std::size_t>(count), '0');
        for (char& digit : text) {
            digit = static_cast<char>('0' + random() % 10);
        }
        text[0] = static_cast<char>('1' + random() % 9);
        return text;
    }

    void Measure_big_int(std::mt19937_64& random, int digits) {
        const num::BigInt a = num::BigInt::From_text(Random_digits(random, digits));
        const num::BigInt b = num::BigInt::From_text(Random_digits(random, digits));
        const num::BigInt product = a * b;
        const std::string size = std::format(" ({} digits)", digits);
        Measure("BigInt +" + size, [&] { (void)(a + b); });
        Measure("BigInt *" + size, [&] { (void)(a * b); });
        Measure("BigInt / (2n by n digits)" + size, [&] { (void)num::Divide(product, b); });
        Measure("BigInt gcd" + size, [&] { (void)num::Gcd(a, b); });
        Measure("BigInt to text" + size, [&] { (void)a.To_text(); });
    }

    // Each method for * and / alone; the slow ones only while they finish in reasonable time
    void Measure_methods(std::mt19937_64& random, int digits) {
        const num::Limbs a = num::BigInt::From_text(Random_digits(random, digits)).Get_limbs();
        const num::Limbs b = num::BigInt::From_text(Random_digits(random, digits)).Get_limbs();
        const num::Limbs product = num::Multiply_limbs(a, b);
        const std::string size = std::format(" ({} digits)", digits);
        if (digits <= 10000) {
            Measure("Multiply: school method" + size, [&] { (void)num::Multiply_school(a, b); });
        }
        Measure("Multiply: Karatsuba" + size, [&] { (void)num::Multiply_karatsuba(a, b); });
        Measure("Multiply: NTT" + size, [&] { (void)num::Multiply_ntt(a, b); });
        num::Limbs quotient;
        num::Limbs remainder;
        if (digits <= 10000) {
            Measure("Divide 2n by n: long division" + size, [&] { num::Divide_long(product, b, quotient, remainder); });
        }
        Measure("Divide 2n by n: Newton" + size, [&] { num::Divide_newton(product, b, quotient, remainder); });
    }

    void Measure_number(int significant_digits) {
        const dNumber::Precision precision = dNumber::Make_precision(significant_digits, 20);
        const num::Number one = num::Number::From_int(1);
        const num::Number seven = num::Number::From_int(7);
        const num::Number third = num::Divide(one, num::Number::From_int(3), precision);
        // 1/7 as a decimal with all working digits, made by dividing two decimals
        const num::Number big = num::Number::From_text("1e" + std::to_string(2 * precision.Working_digits()), precision);
        const num::Number decimal = num::Divide(num::Divide(big, seven, precision), big, precision);
        const std::string size = std::format(" (N = {})", significant_digits);

        Measure("Number: 1/3 + 1/7 (fractions)" + size, [&] { (void)num::Add(third, num::Divide(one, seven, precision), precision); });
        Measure("Number: decimal + decimal" + size, [&] { (void)num::Add(decimal, decimal, precision); });
        Measure("Number: decimal * decimal" + size, [&] { (void)num::Multiply(decimal, decimal, precision); });
        Measure("Number: decimal / decimal" + size, [&] { (void)num::Divide(one, decimal, precision); });
        Measure("Number: decimal ^ 100" + size, [&] { (void)num::Power(decimal, num::Number::From_int(100), precision); });
        Measure("Number: to text, 10 digits" + size, [&] { (void)num::To_text(decimal, dNumber::Output_settings{}, precision); });
    }

    void Measure_functions(int digits) {
        const num::Decimal two{num::BigInt(2), 0};
        const std::string size = std::format(" ({} digits)", digits);
        Measure("Sqrt(2)" + size, [&] { (void)fn::Root_of_decimal(two, 2, digits, nullptr); });
        Measure("Exp(2)" + size, [&] { (void)fn::Exp_of_decimal(two, digits, nullptr); });
        Measure("Ln(2)" + size, [&] { (void)fn::Ln_of_decimal(two, digits, nullptr); });
        Measure("Ln(10), the constant" + size, [&] { (void)fn::Ln10(digits, nullptr); });
        Measure("Pi" + size, [&] { (void)fn::Pi(digits, nullptr); });
        Measure("E" + size, [&] { (void)fn::E(digits, nullptr); });
        Measure("Sin(2) and Cos(2)" + size, [&] { (void)fn::Sin_cos_of_decimal(two, digits, nullptr); });
        const num::Decimal small{num::BigInt(3), -1};
        Measure("Sin(0.3) and Cos(0.3)" + size, [&] { (void)fn::Sin_cos_of_decimal(small, digits, nullptr); });
        const num::Decimal big = num::Make_decimal(num::BigInt(1), 50, 1).value;
        Measure("Sin(10^50) and Cos(10^50)" + size, [&] { (void)fn::Sin_cos_of_decimal(big, digits, nullptr); });
        Measure("Atan(2)" + size, [&] { (void)fn::Atan_of_decimal(two, digits, nullptr); });
        Measure("Asin(0.3)" + size, [&] { (void)fn::Asin_of_decimal(small, digits, nullptr); });
    }

    // x^(p/q) in the three ways. The bit method is only measured up to 1000 digits: it gets slow.
    void Measure_powers(int digits) {
        const num::Decimal five{num::BigInt(5), 0};
        for (const auto& [p, q] : std::vector<std::pair<std::int64_t, std::int64_t>>{{1, 3}, {539, 250}, {1, 7919}, {999'999, 1000}}) {
            const num::Fraction exponent = num::Make_fraction(num::BigInt(p), num::BigInt(q));
            const num::Decimal exponent_decimal = num::Fraction_to_decimal(exponent, digits + 30).value;
            const std::string what = std::format("5^({}/{}) ({} digits) ", p, q, digits);
            Measure(what + "by root", [&] { (void)fn::Power_by_root(five, p, static_cast<std::uint64_t>(q), digits, nullptr); });
            Measure(what + "by Exp, Ln", [&] { (void)fn::Power_by_exp_ln(five, exponent_decimal, digits, nullptr); });
            if (digits <= 1000) {
                Measure(what + "by square roots", [&] { (void)fn::Power_by_square_roots(five, exponent, digits, nullptr); });
            }
        }
    }
}


int main() {
    std::mt19937_64 random(12345); // Fixed, so every run measures the same numbers
    std::cout << std::format("{:<52}{:>17}", "What", "Time per call") << std::endl;
    for (const int digits : {100, 1000, 10000}) {
        Measure_big_int(random, digits);
    }
    for (const int digits : {1000, 10000, 100000}) {
        Measure_methods(random, digits);
    }
    for (const int digits : {100, 1000, 10000}) {
        Measure_number(digits);
    }
    for (const int digits : {100, 1000, 10000}) {
        Measure_functions(digits);
    }
    for (const int digits : {100, 1000, 10000}) {
        Measure_powers(digits);
    }
    return 0;
}
