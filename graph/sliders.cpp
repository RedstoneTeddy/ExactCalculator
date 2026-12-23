#include "sliders.hpp"

#include <algorithm>
#include <cmath>

namespace graph {

    std::pair<double, double> Default_slider_range(double value) {
        double limit = 10.0;
        while (limit <= std::fabs(value) && limit < 1e300) {
            limit *= 10.0;
        }
        return {-limit, limit};
    }

    Slider_motion Animate_slider(double value, int direction, double from, double to, double seconds) {
        if (!(from < to) || !std::isfinite(value)) {
            return Slider_motion{value, direction};
        }
        const double length = to - from;
        double moved = std::clamp(value, from, to) + (direction >= 0 ? 1.0 : -1.0) * length / SLIDER_SECONDS * std::max(seconds, 0.0);
        int new_direction = direction >= 0 ? 1 : -1;
        // Back from the ends (a long step can bounce more than once)
        for (int bounce = 0; bounce < 4 && (moved > to || moved < from); bounce++) {
            if (moved > to) {
                moved = to - (moved - to);
                new_direction = -1;
            } else {
                moved = from + (from - moved);
                new_direction = 1;
            }
        }
        return Slider_motion{std::clamp(moved, from, to), new_direction};
    }
}
