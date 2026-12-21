#include "test_tools.hpp"

#include <cstdint>
#include <limits>
#include <random>
#include <string>
#include <vector>

// Tests for the test tools themselves. If these are wrong, every other test could pass by mistake.

// "Library-private" functions
namespace {

    void Test_check() {
        Check("True is accepted", true);
        Check_error("False is an error", "This is not true: one is two", [] { Check("one is two", false); });
    }

    void Test_check_equal() {
        Check_equal("Same numbers", 5, 5);
        Check_equal("Same texts", std::string("a"), std::string("a"));
        Check_error("Different numbers", "Count is 4, expected 5", [] { Check_equal("Count", 4, 5); });
        Check_error("Different texts", "Name is \"ab\", expected \"abc\"", [] { Check_text("Name", "ab", "abc"); });
    }

    void Test_check_near() {
        Check_near("Same value", 0.1 + 0.2, 0.3);
        Check_near("Zero and zero", 0.0, 0.0);
        Check_near("Big numbers", 1e300 * (1.0 + 1e-14), 1e300);
        Check_error("Too far apart", "is", [] { Check_near("Value", 1.0, 1.001); });
        Check_error("Wrong sign", "is", [] { Check_near("Value", -1.0, 1.0); });
        Check_error("NaN is never near", "is", [] { Check_near("Value", std::numeric_limits<double>::quiet_NaN(), 1.0); });
        Check_near("Custom tolerance", 1.0, 1.001, 1e-2);
    }

    void Test_check_error() {
        Check_error("No error is an error", "the error is \"\"", [] {
            Check_error("Inner", "anything", [] {});
        });
        Check_error("Wrong error text is an error", "expected \"other\"", [] {
            Check_error("Inner", "other", [] { throw std::runtime_error("something"); });
        });
        Check_text("Get_error without error", Get_error([] {}), "");
    }

    void Test_random_numbers(std::mt19937_64& random) {
        for (int i = 0; i < 100; i++) {
            const std::int64_t value = Random_int(random, -3, 3);
            Check("Random number is in the range", value >= -3 && value <= 3);
        }
    }

    void Test_same_seed_same_numbers(std::mt19937_64& random) {
        // Copying the generator must give the same numbers. main.cpp relies on that for "--seed".
        std::mt19937_64 copy = random;
        for (int i = 0; i < 10; i++) {
            Check_equal("Number from the copy", Random_int(copy, 0, 1000000), Random_int(random, 0, 1000000));
        }
    }
}


std::vector<Test> Get_framework_tests() {
    return {
        Make_test("Framework: Check", Test_check),
        Make_test("Framework: Check_equal and Check_text", Test_check_equal),
        Make_test("Framework: Check_near", Test_check_near),
        Make_test("Framework: Check_error", Test_check_error),
        Make_random_test("Framework: random numbers", Test_random_numbers),
        Make_random_test("Framework: same seed, same numbers", Test_same_seed_same_numbers),    };
}
