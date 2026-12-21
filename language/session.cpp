#include "session.hpp"

#include "language_error.hpp"
#include "parser.hpp"

namespace lang {

    Evaluation Calculate_line(std::string_view input, const Variables& variables, const dNumber::Precision& precision,
                              const std::mt19937_64& random, const std::atomic<bool>* cancel) {
        const std::unique_ptr<dLanguage::Node> tree = Parse(input);
        return Evaluate(*tree, variables, precision, random, cancel);
    }

    Session::Session() : random((static_cast<std::uint64_t>(std::random_device{}()) << 32) | std::random_device{}()) {}

    Session::Session(std::uint64_t random_seed) : random(random_seed) {}

    Calculation_result Session::Calculate(std::string_view input, const dNumber::Precision& precision) {
        Evaluation evaluation = Calculate_line(input, *this->variables, precision, this->random);
        this->Commit(input, evaluation);
        return Calculation_result{std::move(evaluation.value), std::move(evaluation.losses)};
    }

    void Session::Commit(std::string_view input, const Evaluation& evaluation) {
        auto next = std::make_shared<Variables>(*this->variables);
        for (const auto& [name, value] : evaluation.assigned) {
            next->values.insert_or_assign(name, value);
        }
        next->ans = evaluation.value;
        this->variables = std::move(next);
        this->last_input = input;
        this->last_losses = evaluation.losses;
        this->random = evaluation.random;
    }

    bool Session::Delete_variable(std::string_view name) {
        const auto found = this->variables->values.find(name);
        if (found == this->variables->values.end()) {
            return false;
        }
        auto next = std::make_shared<Variables>(*this->variables);
        next->values.erase(std::string(name));
        this->variables = std::move(next);
        return true;
    }

    void Session::Delete_all() {
        this->variables = std::make_shared<const Variables>();
        this->last_input.clear();
        this->last_losses.clear();
    }

    std::string Session::Explain_last_result() const {
        if (!this->variables->ans) {
            return "There is no result yet";
        }
        if (this->variables->ans->Is_exact()) {
            return "The last result is exact";
        }
        std::string text;
        for (const dLanguage::Loss& loss : this->last_losses) {
            text += (text.empty() ? "" : "\n") + Mark_in_input(this->last_input, loss.span, loss.reason);
        }
        if (text.empty()) {
            // Can not happen: a rounded result always has a place where it was rounded first
            return "The last result is rounded, but the place is not known";
        }
        return text;
    }
}
