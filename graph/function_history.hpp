#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "../data_classes/data_graph.hpp"

// Undo and redo for the list of functions of a graph (docs/PLAN.md, section 8.7): every change of the list (a text,
// a color, a range, a function added or removed) is one step. While a text field is written in, nothing is taken, so
// a typed word is one step and not one per letter.

namespace graph {

    class Function_history {
    public:
        // Call every frame with the list as it is now. "editing": a field is being written in.
        void Observe(const std::vector<dGraph::Function>& functions, bool editing);
        bool Can_undo() const { return !this->undo_steps.empty(); }
        bool Can_redo() const { return !this->redo_steps.empty(); }
        // The list before the last change (to put in place of "current"), or nothing
        std::optional<std::vector<dGraph::Function>> Undo(const std::vector<dGraph::Function>& current);
        // The list the last Undo took back, or nothing. A new change ends the redo steps.
        std::optional<std::vector<dGraph::Function>> Redo(const std::vector<dGraph::Function>& current);

    private:
        std::optional<std::vector<dGraph::Function>> seen; // The list when it was last observed outside of editing
        std::vector<std::vector<dGraph::Function>> undo_steps;
        std::vector<std::vector<dGraph::Function>> redo_steps;
    };

    constexpr std::size_t MAX_UNDO_STEPS = 100;
}
