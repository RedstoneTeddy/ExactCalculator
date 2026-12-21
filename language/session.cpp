#include "session.hpp"

#include "language_error.hpp"
#include "parser.hpp"

namespace lang {

    Calculation_result Session::Calculate(std::string_view input, const dNumber::Precision& precision) {
        const std::unique_ptr<dLanguage::Node> tree = Parse(input);
        Evaluation evaluation = Evaluate(*tree, this->variables, precision);

        // Only now, after everything worked, the session changes
        for (auto& [name, value] : evaluation.assigned) {
            this->variables.values.insert_or_assign(name, std::move(value));
        }
        this->variables.ans = evaluation.value;
        this->last_input = input;
        this->last_losses = evaluation.losses;
        return Calculation_result{std::move(evaluation.value), std::move(evaluation.losses)};
    }

    std::string Session::Explain_last_result() const {
        if (!this->variables.ans) {
            return "There is no result yet";
        }
        if (this->variables.ans->Is_exact()) {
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
