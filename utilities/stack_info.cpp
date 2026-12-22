#include "stack_info.hpp"

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0602
        #undef _WIN32_WINNT
        #define _WIN32_WINNT 0x0602 // Windows 8, for GetCurrentThreadStackLimits
    #endif
    #include <windows.h>
#else
    #include <pthread.h>
#endif

namespace util {

    std::uintptr_t Get_stack_limit() {
        #ifdef _WIN32
            ULONG_PTR low = 0;
            ULONG_PTR high = 0;
            GetCurrentThreadStackLimits(&low, &high); // Windows 8 and newer
            return static_cast<std::uintptr_t>(low);
        #else
            pthread_attr_t attributes;
            if (pthread_getattr_np(pthread_self(), &attributes) != 0) {
                return 0;
            }
            void* low = nullptr;
            std::size_t size = 0;
            const int error = pthread_attr_getstack(&attributes, &low, &size);
            pthread_attr_destroy(&attributes);
            return error == 0 ? reinterpret_cast<std::uintptr_t>(low) : 0;
        #endif
    }

    std::uintptr_t Get_stack_position() {
        #if defined(__GNUC__) || defined(__clang__)
            // The frame of this function is always on the real stack. A local variable is not: AddressSanitizer can
            // put it into a "fake stack" on the heap, and then the recursion guard of the evaluator never stopped.
            return reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0));
        #else
            volatile char here = 0;
            return reinterpret_cast<std::uintptr_t>(&here);
        #endif
    }
}
