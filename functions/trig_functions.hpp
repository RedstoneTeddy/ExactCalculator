#pragma once

#include "function_tools.hpp"

// Sin, Cos, Tan, Sec, Csc, Cot and the inverse functions (docs/PLAN.md, section 5.4). Angles are in radians: Sin(Pi/2) = 1.
// Only Sin(0), Cos(0), Tan(0), Sec(0), Asin(0), Acos(1) and Atan(0) are exact, all other results are rounded.
//
// A rounded x, like Pi, is only known to N + G digits. Sin(Pi) then is about 10^-(N + G) instead of 0: noise from
// the rounding of Pi. So a result that is smaller than |x| * 10^-N becomes 0 (not exact), and Tan, whose Cos is 0
// that way, has no value.

namespace fn {

    num::Number Sin(const Arguments& arguments, Call_context& context);
    num::Number Cos(const Arguments& arguments, Call_context& context);
    num::Number Tan(const Arguments& arguments, Call_context& context);
    num::Number Sec(const Arguments& arguments, Call_context& context); // 1 / Cos(x)
    num::Number Csc(const Arguments& arguments, Call_context& context); // 1 / Sin(x)
    num::Number Cot(const Arguments& arguments, Call_context& context); // Cos(x) / Sin(x)
    num::Number Asin(const Arguments& arguments, Call_context& context); // -1 <= x <= 1, result from -Pi/2 to Pi/2
    num::Number Acos(const Arguments& arguments, Call_context& context); // -1 <= x <= 1, result from 0 to Pi
    num::Number Atan(const Arguments& arguments, Call_context& context); // Result from -Pi/2 to Pi/2
    // Atan2(y, x): the angle of the point (x, y), from -Pi to Pi. Atan2(0, 0) = 0, like in C.
    num::Number Atan2(const Arguments& arguments, Call_context& context);
    num::Number Deg(const Arguments& arguments, Call_context& context); // Radians to degrees: Deg(Pi) = 180
    num::Number Rad(const Arguments& arguments, Call_context& context); // Degrees to radians: Rad(180) = Pi
}
