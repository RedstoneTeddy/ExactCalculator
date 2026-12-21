#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include "../data_classes/data_language.hpp"

namespace lang {

    // Brackets, signs (- + !) and ^ inside each other. Every level costs a few stack frames while parsing.
    constexpr std::size_t MAX_NESTING = 200;
    // Levels of the tree. "1+1+1+...+1" with 1000 terms has 1000 levels. Limited, so evaluating and freeing a tree
    // can not overflow the stack (both are recursive).
    constexpr std::size_t MAX_TREE_DEPTH = 1000;

    // Reads one line of input into a tree (docs/PLAN.md, section 5.2). Throws a Language_error with the position.
    //   "x = 2 + 3 * f(4)"   ->  Assign(x, Add(2, Multiply(3, Call(f, 4))))
    //   "f(x, y) := x*y"     ->  Define(f, x, y, Multiply(x, y))
    std::unique_ptr<dLanguage::Node> Parse(std::string_view input);

    // The tree as text, like above. For tests and debugging.
    std::string Tree_to_text(const dLanguage::Node& node);
}
