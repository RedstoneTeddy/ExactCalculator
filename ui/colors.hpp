#pragma once

#include <array>

#include "imgui/imgui.h"

#include "../data_classes/data_graph.hpp"

// All colors of the console in one place (docs/PLAN.md, section 7: calm, few colors, no rainbow)

namespace ui {
    inline const ImVec4 COLOR_INPUT = ImVec4(0.92f, 0.92f, 0.92f, 1.0f);
    inline const ImVec4 COLOR_RESULT = ImVec4(0.92f, 0.92f, 0.92f, 1.0f);
    inline const ImVec4 COLOR_ROUNDED = ImVec4(0.72f, 0.72f, 0.72f, 1.0f); // "≈": slightly dimmed
    inline const ImVec4 COLOR_ERROR = ImVec4(0.95f, 0.42f, 0.42f, 1.0f);
    inline const ImVec4 COLOR_INFO = ImVec4(0.60f, 0.65f, 0.72f, 1.0f);
    inline const ImVec4 COLOR_NOTE = ImVec4(0.48f, 0.48f, 0.50f, 1.0f); // The time behind a result: quiet
    inline const ImVec4 COLOR_ACTIVE = ImVec4(0.55f, 0.78f, 1.0f, 1.0f);  // The argument being typed, in the popup of a call
    // Syntax highlighting: calm, two soft colors, the rest normal text
    inline const ImVec4 COLOR_NUMBER = ImVec4(0.82f, 0.74f, 0.56f, 1.0f);  // Soft sand
    inline const ImVec4 COLOR_BUILTIN = ImVec4(0.56f, 0.72f, 0.92f, 1.0f); // Soft blue
    inline const ImVec4 COLOR_COMMAND = ImVec4(0.58f, 0.58f, 0.62f, 1.0f); // Dimmed
    inline const ImVec4 COLOR_BRACKET = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    inline const ImVec4 COLOR_BRACKET_BACKGROUND = ImVec4(1.0f, 1.0f, 1.0f, 0.16f);
    inline const ImVec4 COLOR_BACKGROUND = ImVec4(0.11f, 0.11f, 0.12f, 1.0f);

    // Graphs: a quiet grid, and curve colors that are easy to tell apart on the dark background
    inline const ImVec4 COLOR_GRAPH_BACKGROUND = ImVec4(0.08f, 0.08f, 0.09f, 1.0f);
    inline const ImVec4 COLOR_GRID = ImVec4(1.0f, 1.0f, 1.0f, 0.07f);
    inline const ImVec4 COLOR_AXIS = ImVec4(1.0f, 1.0f, 1.0f, 0.45f);
    inline const ImVec4 COLOR_AXIS_LABEL = ImVec4(0.62f, 0.62f, 0.65f, 1.0f);
    inline const std::array<ImVec4, dGraph::COLOR_COUNT> CURVE_COLORS = {
        ImVec4(0.36f, 0.63f, 0.98f, 1.0f), // Blue
        ImVec4(0.98f, 0.55f, 0.25f, 1.0f), // Orange
        ImVec4(0.38f, 0.80f, 0.45f, 1.0f), // Green
        ImVec4(0.93f, 0.38f, 0.50f, 1.0f), // Pink
        ImVec4(0.70f, 0.52f, 0.95f, 1.0f), // Purple
        ImVec4(0.93f, 0.82f, 0.30f, 1.0f), // Yellow
        ImVec4(0.30f, 0.80f, 0.82f, 1.0f), // Teal
        ImVec4(0.80f, 0.80f, 0.80f, 1.0f), // Light gray
    };
}
