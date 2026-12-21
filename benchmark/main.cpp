#include <algorithm>
#include <chrono>
#include <format>
#include <functional>
#include <iostream>
#include <random>
#include <string>

#include "../number/big_int.hpp"
#include "../number/number.hpp"
#include "../number/number_text.hpp"

// Run with "make benchmark". Measures how fast the number core is with 100, 1000 and 10000 digits,
// so we see when a faster algorithm (like Karatsuba for *) is needed.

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
        std::cout << std::format("{:<44}{:>14.3f} us", name, best_seconds_per_call * 1e6) << std::endl;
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
}


int main() {
    std::mt19937_64 random(12345); // Fixed, so every run measures the same numbers
    std::cout << std::format("{:<44}{:>17}", "What", "Time per call") << std::endl;
    for (const int digits : {100, 1000, 10000}) {
        Measure_big_int(random, digits);
    }
    for (const int digits : {100, 1000, 10000}) {
        Measure_number(digits);
    }
    return 0;
}
