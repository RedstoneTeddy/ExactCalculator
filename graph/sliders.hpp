#pragma once

#include <utility>

// The sliders of a graph (docs/PLAN.md, section 8.3): a variable of the console that the functions use, changed by
// dragging, or played back and forth. Only the numbers here; ui/graph_tools.cpp draws them.

namespace graph {

    // The range of a new slider: -10 to 10, or a power of 10 more when the value is outside (100 gives -1000 to 1000)
    std::pair<double, double> Default_slider_range(double value);

    // Play: from one end to the other in this many seconds, then back
    constexpr double SLIDER_SECONDS = 4.0;
    struct Slider_motion {
        double value = 0.0;
        int direction = 1; // 1 up, -1 down
    };
    // The value after "seconds" of playing. A value outside the range starts from its end.
    Slider_motion Animate_slider(double value, int direction, double from, double to, double seconds);
}
