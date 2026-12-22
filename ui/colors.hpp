#pragma once

#include "imgui/imgui.h"

// All colors of the console in one place (docs/PLAN.md, section 7: calm, few colors, no rainbow)

namespace ui {
    inline const ImVec4 COLOR_INPUT = ImVec4(0.92f, 0.92f, 0.92f, 1.0f);
    inline const ImVec4 COLOR_RESULT = ImVec4(0.92f, 0.92f, 0.92f, 1.0f);
    inline const ImVec4 COLOR_ROUNDED = ImVec4(0.72f, 0.72f, 0.72f, 1.0f); // "≈": slightly dimmed
    inline const ImVec4 COLOR_ERROR = ImVec4(0.95f, 0.42f, 0.42f, 1.0f);
    inline const ImVec4 COLOR_INFO = ImVec4(0.60f, 0.65f, 0.72f, 1.0f);
    inline const ImVec4 COLOR_NOTE = ImVec4(0.48f, 0.48f, 0.50f, 1.0f); // The time behind a result: quiet
    inline const ImVec4 COLOR_ACTIVE = ImVec4(0.55f, 0.78f, 1.0f, 1.0f);  // The argument being typed, in the popup of a call
    inline const ImVec4 COLOR_BACKGROUND = ImVec4(0.11f, 0.11f, 0.12f, 1.0f);
}
