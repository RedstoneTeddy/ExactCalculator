#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "imgui/imgui.h"

#include "../data_classes/data_graph.hpp"
#include "../engine/window.hpp"
#include "../language/console.hpp"
#include "colors.hpp"

// What the 2D and the 3D graph tab both use: colors of the functions, text boxes over the graph, and "Export PNG"

namespace ui {

    // A tab of a graph (2D or 3D). The graph itself belongs to a console; the tab shows it and changes it there.
    class Graph_window {
    public:
        virtual ~Graph_window() = default;
        // Returns false when the user closed the tab. "console" must still have the graph.
        // "dock_id": where a new tab appears.
        virtual bool Draw(lang::Console& console, const std::string& console_title, ImGuiID dock_id) = 0;
        // After ImGui rendered the frame, before it is shown: saves the picture if this frame was drawn for it
        virtual void Save_picture(const engine::Window& window) = 0;
        virtual int Get_console_number() const = 0;
        virtual int Get_graph_id() const = 0;
        virtual bool Is_busy() const = 0;     // Points are being calculated, or a picture waits to be saved
        virtual bool Used_wheel() const = 0;  // The mouse wheel zoomed the graph in this frame
    };

    // For Highlighted_input and ImGui::InputText: "user_data" is the std::string of the field, which grows with it
    int Resize_string_callback(ImGuiInputTextCallbackData* data);

    // The first color no function uses yet, so a new curve looks different
    int Free_color(const std::vector<dGraph::Function>& functions);
    ImVec4 Curve_color(int color);

    struct Box_text {
        std::string text;
        ImVec4 color = Colors().box_text;
        bool swatch = false; // A short line in the color before the text (the legend)
    };
    // Lines of text with a dark box behind them, so they can be read over the curves. "corner" is the top left
    // corner of the text, or its top right corner when "right" is true.
    void Draw_box_lines(ImDrawList* draw_list, ImVec2 corner, const std::vector<Box_text>& lines, bool right = false);
    void Draw_box_text(ImDrawList* draw_list, ImVec2 position, const std::string& text);
    // The legend at the top right: the visible functions and their colors
    void Draw_legend(ImDrawList* draw_list, ImVec2 top_right, const std::vector<dGraph::Function>& functions);

    // The text of a function for the legend and the trace: without spaces at the ends, cut after about 30 letters.
    // "item": the item of a list, shown as "[1]" when the function gives more than one curve.
    std::string Function_label(const std::string& text, std::optional<std::size_t> item = std::nullopt);

    // The list of functions in the sidebar, with "+ Add function". "errors": of each function, from the plotter.
    // "three_d": curves have three parts. "focus_function": a new function gets the keyboard.
    void Draw_function_list(dGraph::Graph& graph, const lang::Variables& variables, const std::vector<std::string>& errors,
                            bool three_d, std::optional<std::size_t>& focus_function);

    // "Export PNG": the dialog, then a frame without the mouse coordinates, then the pixels of that frame
    class Picture_export {
    public:
        Picture_export();
        void Open() { this->open_dialog = true; }
        // The dialog and, in the list of functions, what happened
        void Draw_dialog();
        void Draw_status();
        // In the graph, every frame: "ready" when nothing is calculated any more. Returns true when this frame is the
        // picture (then no mouse coordinates and progress are drawn).
        bool Is_picture_frame(bool ready, ImVec2 min, ImVec2 max);
        // The tab is not shown in this frame: wait until it is
        void Not_drawn();
        bool Is_busy() const { return this->step != Step::NONE; }
        // After ImGui rendered the frame, before it is shown
        void Save(const engine::Window& window);

    private:
        enum class Step { NONE, WAITING, CAPTURE };
        Step step = Step::NONE;
        bool open_dialog = false;
        std::array<char, 512> name = {};
        std::filesystem::path path;
        int frame = 0; // The picture is taken from this frame on
        ImVec2 capture_min;
        ImVec2 capture_max;
        std::string message;
        bool failed = false;
    };
}
