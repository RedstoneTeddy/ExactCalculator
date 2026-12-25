#include "function_history.hpp"

#include <utility>

namespace graph {

    void Function_history::Observe(const std::vector<dGraph::Function>& functions, bool editing) {
        if (editing) {
            return;
        }
        if (!this->seen) {
            this->seen = functions;
            return;
        }
        if (functions == *this->seen) {
            return;
        }
        this->undo_steps.push_back(std::move(*this->seen));
        if (this->undo_steps.size() > MAX_UNDO_STEPS) {
            this->undo_steps.erase(this->undo_steps.begin());
        }
        this->redo_steps.clear();
        this->seen = functions;
    }

    std::optional<std::vector<dGraph::Function>> Function_history::Undo(const std::vector<dGraph::Function>& current) {
        if (this->undo_steps.empty()) {
            return std::nullopt;
        }
        this->redo_steps.push_back(current);
        std::vector<dGraph::Function> before = std::move(this->undo_steps.back());
        this->undo_steps.pop_back();
        this->seen = before;
        return before;
    }

    std::optional<std::vector<dGraph::Function>> Function_history::Redo(const std::vector<dGraph::Function>& current) {
        if (this->redo_steps.empty()) {
            return std::nullopt;
        }
        this->undo_steps.push_back(current);
        std::vector<dGraph::Function> after = std::move(this->redo_steps.back());
        this->redo_steps.pop_back();
        this->seen = after;
        return after;
    }
}
