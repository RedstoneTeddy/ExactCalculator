#include "session.hpp"

#include "language_error.hpp"
#include "parser.hpp"

namespace lang {

    Evaluation Calculate_line(std::string_view input, const Variables& variables, const dNumber::Precision& precision,
                              const std::mt19937_64& random, const std::atomic<bool>* cancel) {
        std::shared_ptr<const dLanguage::Node> tree = Parse(input);
        if (tree->kind == dLanguage::Node_kind::DEFINE) {
            Evaluation evaluation{Value(), {}, {}, random};
            evaluation.defined = Make_user_function(input, std::move(tree));
            return evaluation;
        }
        return Evaluate(*tree, variables, precision, random, cancel);
    }

    Session::Session() : random((static_cast<std::uint64_t>(std::random_device{}()) << 32) | std::random_device{}()) {}

    Session::Session(std::uint64_t random_seed) : random(random_seed) {}

    Calculation_result Session::Calculate(std::string_view input, const dNumber::Precision& precision) {
        Evaluation evaluation = Calculate_line(input, *this->variables, precision, this->random);
        this->Commit(input, evaluation);
        return Calculation_result{std::move(evaluation.value), std::move(evaluation.losses), evaluation.defined.has_value()};
    }

    void Session::Commit(std::string_view input, const Evaluation& evaluation) {
        auto next = std::make_shared<Variables>(*this->variables);
        if (evaluation.defined) {
            const std::string& name = evaluation.defined->Get_name();
            next->values.erase(name);
            next->functions.insert_or_assign(name, *evaluation.defined);
            this->variables = std::move(next);
            return;
        }
        for (const auto& [name, value] : evaluation.assigned) {
            next->functions.erase(name);
            next->values.insert_or_assign(name, value);
        }
        next->ans = evaluation.value;
        this->variables = std::move(next);
        this->last_input = input;
        this->last_losses = evaluation.losses;
        this->random = evaluation.random;
    }

    bool Session::Set_variable(std::string_view name, const Value& value) {
        if (!this->variables->values.contains(name)) {
            return false;
        }
        auto next = std::make_shared<Variables>(*this->variables);
        next->values.insert_or_assign(std::string(name), value);
        this->variables = std::move(next);
        return true;
    }

    bool Session::Delete_name(std::string_view name) {
        const bool is_variable = this->variables->values.contains(name);
        if (!is_variable && !this->variables->functions.contains(name)) {
            return false;
        }
        auto next = std::make_shared<Variables>(*this->variables);
        if (is_variable) {
            next->values.erase(std::string(name));
        } else {
            next->functions.erase(std::string(name));
        }
        this->variables = std::move(next);
        return true;
    }

    void Session::Restore(Variables variables, std::string last_input, std::vector<dLanguage::Loss> last_losses) {
        this->variables = std::make_shared<const Variables>(std::move(variables));
        this->last_input = std::move(last_input);
        this->last_losses = std::move(last_losses);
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
            text += text.empty() ? "" : "\n";
            if (loss.function_name.empty()) {
                text += Mark_in_input(this->last_input, loss.span, loss.reason);
            } else {
                text += Mark_in_input(this->last_input, loss.span, "Rounded inside " + loss.function_name + ":") + "\n"
                      + Mark_in_input(loss.function_text, loss.function_span, loss.reason);
            }
        }
        if (text.empty()) {
            // Can not happen: a rounded result always has a place where it was rounded first
            return "The last result is rounded, but the place is not known";
        }
        return text;
    }
}
