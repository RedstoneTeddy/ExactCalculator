#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "evaluator.hpp"

namespace lang {

    // Parses and calculates one line. Changes nothing, so it can run in another thread with a copy of the variables.
    // Throws a Language_error with the position, or a Cancelled_error.
    Evaluation Calculate_line(std::string_view input, const Variables& variables, const dNumber::Precision& precision,
                              const std::mt19937_64& random, const std::atomic<bool>* cancel = nullptr);

    struct Calculation_result {
        Value value;
        std::vector<dLanguage::Loss> losses; // Where exactness was lost (for /why)
    };

    // The variables and ans of one console tab, and what /why needs
    class Session {
    public:
        Session();                                  // The random generator gets a random seed
        explicit Session(std::uint64_t random_seed); // For tests: always the same random numbers

        // Calculate_line and Commit together, in this thread
        Calculation_result Calculate(std::string_view input, const dNumber::Precision& precision);

        // Stores the assignments of a finished line, and its result as ans
        void Commit(std::string_view input, const Evaluation& evaluation);

        const Variables& Get_variables() const { return *this->variables; }
        // The variables can not change under a calculation in another thread: a change makes a new copy
        std::shared_ptr<const Variables> Get_variables_snapshot() const { return this->variables; }
        const std::mt19937_64& Get_random() const { return this->random; }

        bool Delete_variable(std::string_view name); // False if there is no such variable
        void Delete_all();                           // All variables, ans and the /why data

        // The text of /why for the last result:
        //   5 + 2^1000
        //       ^^^^^^ The exact result has more than 120 (N + G) digits, so it was rounded
        std::string Explain_last_result() const;

    private:
        std::shared_ptr<const Variables> variables = std::make_shared<const Variables>();
        std::string last_input;
        std::vector<dLanguage::Loss> last_losses;
        std::mt19937_64 random;
    };
}
