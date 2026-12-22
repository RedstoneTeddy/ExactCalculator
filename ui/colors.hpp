#pragma once

#include <array>

#include "imgui/imgui.h"

#include "../data_classes/data_graph.hpp"

// All colors of the program in one place (docs/PLAN.md, section 7: calm, few colors, no rainbow).
// Two themes: dark (the default) and light. Colors() gives the colors of the theme in use.

namespace ui {

    struct Palette {
        ImVec4 input;
        ImVec4 result;
        ImVec4 rounded;            // "≈": slightly dimmed
        ImVec4 error;
        ImVec4 info;
        ImVec4 note;               // The time behind a result: quiet
        ImVec4 active;             // The argument being typed, in the popup of a call
        // Syntax highlighting: calm, two soft colors, the rest normal text
        ImVec4 number;
        ImVec4 builtin;
        ImVec4 command;
        ImVec4 bracket;
        ImVec4 bracket_background;
        ImVec4 background;
        // Graphs: a quiet grid, and curve colors that are easy to tell apart on the background
        ImVec4 graph_background;
        ImVec4 grid;
        ImVec4 axis;
        ImVec4 axis_label;
        ImVec4 box_background;     // Behind text over the curves
        ImVec4 box_text;
        std::array<ImVec4, dGraph::COLOR_COUNT> curves;
    };

    inline const Palette DARK_COLORS{
        .input = ImVec4(0.92f, 0.92f, 0.92f, 1.0f),
        .result = ImVec4(0.92f, 0.92f, 0.92f, 1.0f),
        .rounded = ImVec4(0.72f, 0.72f, 0.72f, 1.0f),
        .error = ImVec4(0.95f, 0.42f, 0.42f, 1.0f),
        .info = ImVec4(0.60f, 0.65f, 0.72f, 1.0f),
        .note = ImVec4(0.48f, 0.48f, 0.50f, 1.0f),
        .active = ImVec4(0.55f, 0.78f, 1.0f, 1.0f),
        .number = ImVec4(0.82f, 0.74f, 0.56f, 1.0f),  // Soft sand
        .builtin = ImVec4(0.56f, 0.72f, 0.92f, 1.0f), // Soft blue
        .command = ImVec4(0.58f, 0.58f, 0.62f, 1.0f), // Dimmed
        .bracket = ImVec4(1.0f, 1.0f, 1.0f, 1.0f),
        .bracket_background = ImVec4(1.0f, 1.0f, 1.0f, 0.16f),
        .background = ImVec4(0.11f, 0.11f, 0.12f, 1.0f),
        .graph_background = ImVec4(0.08f, 0.08f, 0.09f, 1.0f),
        .grid = ImVec4(1.0f, 1.0f, 1.0f, 0.07f),
        .axis = ImVec4(1.0f, 1.0f, 1.0f, 0.45f),
        .axis_label = ImVec4(0.62f, 0.62f, 0.65f, 1.0f),
        .box_background = ImVec4(0.0f, 0.0f, 0.0f, 0.6f),
        .box_text = ImVec4(0.92f, 0.92f, 0.92f, 1.0f),
        .curves = {
            ImVec4(0.36f, 0.63f, 0.98f, 1.0f), // Blue
            ImVec4(0.98f, 0.55f, 0.25f, 1.0f), // Orange
            ImVec4(0.38f, 0.80f, 0.45f, 1.0f), // Green
            ImVec4(0.93f, 0.38f, 0.50f, 1.0f), // Pink
            ImVec4(0.70f, 0.52f, 0.95f, 1.0f), // Purple
            ImVec4(0.93f, 0.82f, 0.30f, 1.0f), // Yellow
            ImVec4(0.30f, 0.80f, 0.82f, 1.0f), // Teal
            ImVec4(0.80f, 0.80f, 0.80f, 1.0f), // Light gray
        },
    };

    // The same roles, darker and stronger, so they can be read on white
    inline const Palette LIGHT_COLORS{
        .input = ImVec4(0.10f, 0.10f, 0.12f, 1.0f),
        .result = ImVec4(0.10f, 0.10f, 0.12f, 1.0f),
        .rounded = ImVec4(0.32f, 0.32f, 0.35f, 1.0f),
        .error = ImVec4(0.78f, 0.13f, 0.13f, 1.0f),
        .info = ImVec4(0.24f, 0.34f, 0.50f, 1.0f),
        .note = ImVec4(0.50f, 0.50f, 0.53f, 1.0f),
        .active = ImVec4(0.05f, 0.38f, 0.80f, 1.0f),
        .number = ImVec4(0.58f, 0.38f, 0.02f, 1.0f),  // Brown
        .builtin = ImVec4(0.08f, 0.33f, 0.70f, 1.0f), // Blue
        .command = ImVec4(0.45f, 0.45f, 0.50f, 1.0f),
        .bracket = ImVec4(0.0f, 0.0f, 0.0f, 1.0f),
        .bracket_background = ImVec4(0.0f, 0.0f, 0.0f, 0.12f),
        .background = ImVec4(0.97f, 0.97f, 0.96f, 1.0f),
        .graph_background = ImVec4(1.0f, 1.0f, 1.0f, 1.0f),
        .grid = ImVec4(0.0f, 0.0f, 0.0f, 0.08f),
        .axis = ImVec4(0.0f, 0.0f, 0.0f, 0.55f),
        .axis_label = ImVec4(0.35f, 0.35f, 0.38f, 1.0f),
        .box_background = ImVec4(1.0f, 1.0f, 1.0f, 0.85f),
        .box_text = ImVec4(0.10f, 0.10f, 0.12f, 1.0f),
        .curves = {
            ImVec4(0.12f, 0.42f, 0.85f, 1.0f), // Blue
            ImVec4(0.90f, 0.45f, 0.08f, 1.0f), // Orange
            ImVec4(0.13f, 0.58f, 0.24f, 1.0f), // Green
            ImVec4(0.85f, 0.18f, 0.40f, 1.0f), // Pink
            ImVec4(0.50f, 0.28f, 0.80f, 1.0f), // Purple
            ImVec4(0.72f, 0.57f, 0.02f, 1.0f), // Dark yellow
            ImVec4(0.03f, 0.55f, 0.58f, 1.0f), // Teal
            ImVec4(0.40f, 0.40f, 0.42f, 1.0f), // Gray
        },
    };

    // The colors of the theme in use. They are kept in the ImGui context (its UserData), next to the style they
    // belong to, so there is no global variable. Before Set_colors: the dark ones.
    inline const Palette& Colors() {
        const void* data = ImGui::GetCurrentContext() != nullptr ? ImGui::GetIO().UserData : nullptr;
        return data != nullptr ? *static_cast<const Palette*>(data) : DARK_COLORS;
    }
    inline void Set_colors(const Palette& palette) {
        ImGui::GetIO().UserData = const_cast<Palette*>(&palette); // Only read again, through Colors()
    }
}
