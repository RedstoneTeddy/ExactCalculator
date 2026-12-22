#pragma once

#include <span>
#include <string_view>

#include "../functions/function_tools.hpp"
#include "value.hpp"

// The built-in functions of kind VALUES (functions/builtins.hpp): they get the values as they are, lists in lists
// too, and can give a list or a number. Reverse, Unique, Count, Find, Slice, Concat, Dot, Norm, Cross, Quantile.
// Problems with an argument throw fn::Argument_error with its index.

namespace lang {

    using List_function = Value (*)(std::span<const Value> arguments, fn::Call_context& context);

    // The function of a built-in of kind VALUES, by its name as in the table ("Reverse"). Null if there is none.
    List_function Find_list_function(std::string_view builtin_name);
}
