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

    // Parses and calculates one line. A definition "f(x) := ..." is only checked; Evaluation::defined has it.
    // Changes nothing, so it can run in another thread with a copy of the variables.
    // Throws a Language_error with the position, or a Cancelled_error.
    Evaluation Calculate_line(std::string_view input, const Variables& variables, const dNumber::Precision& precision,
                              const std::mt19937_64& random, const std::atomic<bool>* cancel = nullptr);

    struct Calculation_result {
        Value value;
        std::vector<dLanguage::Loss> losses; // Where exactness was lost (for /why)
        bool defined = false;                // The line defined a function
    };

    // The variables, functions and ans of one console tab, and what /why needs
    class Session {
    public:
        Session();                                  // The random generator gets a random seed
        explicit Session(std::uint64_t random_seed); // For tests: always the same random numbers

        // Calculate_line and Commit together, in this thread
        Calculation_result Calculate(std::string_view input, const dNumber::Precision& precision);

        // Stores the assignments of a finished line, and its result as ans. Or the function it defined (then ans
        // and /why stay as they were). A variable replaces a function with the same name, and the other way round.
        void Commit(std::string_view input, const Evaluation& evaluation);

        const Variables& Get_variables() const { return *this->variables; }
        // The variables can not change under a calculation in another thread: a change makes a new copy
        std::shared_ptr<const Variables> Get_variables_snapshot() const { return this->variables; }
        const std::mt19937_64& Get_random() const { return this->random; }

        bool Delete_name(std::string_view name); // A variable or a function. False if there is none.
        // A new value for a variable that is there (a slider of a graph). False for a function or a name that is not
        // a variable.
        bool Set_variable(std::string_view name, const Value& value);
        void Delete_all();                       // All variables, functions, ans and the /why data

        // For saving and loading (session_file.hpp)
        const std::string& Get_last_input() const { return this->last_input; }
        const std::vector<dLanguage::Loss>& Get_last_losses() const { return this->last_losses; }
        void Restore(Variables variables, std::string last_input, std::vector<dLanguage::Loss> last_losses);

        // The text of /why for the last result:
        //   5 + 2^1000
        //       ^^^^^^ The exact result has more than 120 (N + G) digits, so it was rounded
        // A place inside a user function gets two more lines with the function (see dLanguage::Loss).
        std::string Explain_last_result() const;

    private:
        std::shared_ptr<const Variables> variables = std::make_shared<const Variables>();
        std::string last_input;
        std::vector<dLanguage::Loss> last_losses;
        std::mt19937_64 random;
    };
}
