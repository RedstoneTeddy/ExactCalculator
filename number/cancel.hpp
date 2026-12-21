#pragma once

#include <atomic>
#include <stdexcept>

namespace num {

    // The user pressed Cancel. Long loops check the flag and throw this; it has no place in the input.
    class Cancelled_error : public std::runtime_error {
    public:
        Cancelled_error() : std::runtime_error("Cancelled") {}
    };

    // "cancel" may be null (nothing can cancel). Set from another thread, so it is atomic.
    inline void Check_cancel(const std::atomic<bool>* cancel) {
        if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
            throw Cancelled_error();
        }
    }
}
