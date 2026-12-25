#include <charconv>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#include "test_tools.hpp"

// Run with "make tests". test_tools.hpp lists all files with tests.
//   ./build/tests Bigint             only runs the tests with "Bigint" in their name
//   ./build/tests --seed 12345       random tests use this seed instead of a new one

// "Library-private" functions
namespace {
    struct Options {
        std::string name_filter;
        std::uint64_t seed = 0;
        bool has_seed = false;
    };

    Options Read_options(int argc, char** argv) {
        Options options;
        for (int i = 1; i < argc; i++) {
            const std::string argument = argv[i];
            if (argument == "--seed" && i + 1 < argc) {
                const std::string text = argv[++i];
                const auto result = std::from_chars(text.data(), text.data() + text.size(), options.seed);
                if (result.ec != std::errc() || result.ptr != text.data() + text.size()) {
                    throw std::runtime_error("The seed \"" + text + "\" is not a whole number");
                }
                options.has_seed = true;
            } else {
                options.name_filter = argument;
            }
        }
        return options;
    }

    // Every random test gets its own seed, made from the main seed and its name. So a test gets the
    // same numbers again with the same main seed, also when other tests are added or filtered out.
    std::uint64_t Seed_of_test(std::uint64_t main_seed, const std::string& name) {
        return main_seed ^ static_cast<std::uint64_t>(std::hash<std::string>{}(name));
    }
}


int main(int argc, char** argv) {
    Options options;
    try {
        options = Read_options(argc, argv);
    } catch (const std::exception& e) {
        std::cout << e.what() << std::endl;
        return 1;
    }
    if (!options.has_seed) {
        options.seed = (static_cast<std::uint64_t>(std::random_device{}()) << 32) | std::random_device{}();
    }

    std::vector<Test> tests;
    for (const std::vector<Test>& more_tests : {
        Get_framework_tests(), Get_big_int_tests(), Get_decimal_tests(), Get_number_tests(), Get_number_text_tests(),
        Get_tokenizer_tests(), Get_parser_tests(), Get_evaluator_tests(), Get_console_tests(),
        Get_functions_tests(), Get_power_tests(), Get_trig_tests(), Get_user_function_tests(), Get_session_file_tests(),
        Get_input_help_tests(), Get_list_tests(), Get_graph_tests(), Get_highlight_tests(), Get_ux_tests(),
        Get_more_functions_tests(), Get_calculus_tests(), Get_complex_tests(), Get_matrix_tests(), Get_exact_form_tests(), Get_math_layout_tests(), Get_console_export_tests(), Get_graph_3d_tests(), Get_random_tests()
    }) {
        tests.insert(tests.end(), more_tests.begin(), more_tests.end());
    }

    if (!options.name_filter.empty()) {
        std::erase_if(tests, [&](const Test& test) { return !test.name.contains(options.name_filter); });
        if (tests.empty()) {
            std::cout << "There is no test with \"" << options.name_filter << "\" in its name" << std::endl;
            return 1;
        }
    }

    int failed_count = 0;
    bool random_test_failed = false;
    for (const Test& test : tests) {
        try {
            if (test.random_function) {
                std::mt19937_64 random(Seed_of_test(options.seed, test.name));
                test.random_function(random);
            } else {
                test.function();
            }
            std::cout << "[ok]     " << test.name << std::endl;
        } catch (const std::exception& e) {
            failed_count++;
            random_test_failed = random_test_failed || static_cast<bool>(test.random_function);
            std::cout << "[FAILED] " << test.name << ": " << e.what() << std::endl;
        }
    }
    std::cout << tests.size() - static_cast<std::size_t>(failed_count) << " of " << tests.size() << " tests passed" << std::endl;
    if (random_test_failed) {
        std::cout << "A random test failed. Repeat it with: --seed " << options.seed << std::endl;
    }
    return failed_count == 0 ? 0 : 1;
}
