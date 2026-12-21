#include <algorithm>
#include <chrono>
#include <format>
#include <functional>
#include <iostream>
#include <string>

// Run with "make benchmark". Measures how fast the number core is.
// Milestone 1 adds the measurements (BigInt and Number: +, -, *, / with 100, 1000 and 10000 digits).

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
        std::cout << std::format("{:<40}{:>14.3f} us", name, best_seconds_per_call * 1e6) << std::endl;
    }
}


int main() {
    std::cout << std::format("{:<40}{:>17}", "What", "Time per call") << std::endl;
    Measure("Empty function (overhead of Measure)", [] {});
    return 0;
}
