#pragma once

#include <cstdint>

namespace util {

    // The lowest address the stack of the calling thread can grow down to, or 0 when it is not known.
    // Stacks grow down on Windows and Linux (x86 and ARM). Recursive code can stop before it gets there,
    // instead of crashing.
    std::uintptr_t Get_stack_limit();

    // The address of a local variable: about where the stack is right now
    std::uintptr_t Get_stack_position();
}
