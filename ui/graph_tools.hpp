#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "imgui/imgui.h"

#include "../data_classes/data_graph.hpp"
#include "../engine/window.hpp"
#include "../graph/evaluation.hpp"
#include "../graph/function_history.hpp"
#include "../graph/graph_view.hpp"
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
        // Points are being calculated, a picture waits to be saved, or a key moves the view: the next frame comes at once
        virtual bool Is_busy() const = 0;
        virtual bool Used_wheel() const = 0;  // The mouse wheel zoomed the graph in this frame

        // The tab had the keyboard when it was drawn last
        bool Is_focused() const { return this->focused; }
        // It closes at its next Draw, like with its x (File menu, "Close tab")
        void Request_close() { this->close_requested = true; }
        // A line the tab wants to run in its console ("Calculate exactly in the console"), once
        std::optional<std::string> Take_console_command() {
            std::optional<std::string> command = std::move(this->console_command);
            this->console_command.reset();
            return command;
        }

    protected:
        bool focused = false;
        bool close_requested = false;
        graph::Function_history history;
        std::optional<std::string> console_command;

        // Right after ImGui::Begin of the tab: notes whether it has the keyboard. True when it should close now
        // (Ctrl+W while it has the keyboard, or Request_close).
        bool Check_close();
        // Every frame after the list was drawn: Ctrl+Z and Ctrl+Y (or Ctrl+Shift+Z) while the tab has the keyboard
        // and no field is written in, and the next step of the history
        void Update_history(dGraph::Graph& graph);
        // "Undo" and "Redo" next to "+ Add function"
        void Draw_undo_buttons(dGraph::Graph& graph);
    };

    // The keys held over the graph window that is drawn now (docs/PLAN.md, section 8.2). Nothing while the window does
    // not have the keyboard, while a text field is written in, or with Ctrl or Alt (shortcuts of the program).
    // "three_d": W A S D turn, and Shift changes E, Q, Up and Down. In 2D Shift does not matter.
    graph::Key_motion Read_graph_keys(bool three_d);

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

    // What the sidebar shows below the "Area" row of a function: its integral, or an error
    struct Area_text {
        std::string text;
        bool error = false;
    };

    // The list of functions in the sidebar, with "+ Add function". "errors": of each function, from the plotter.
    // "three_d": curves have three parts. "focus_function": a new function gets the keyboard.
    // "areas" (2D): a function of x gets the row "Area from ... to ...", with this text of each function below it.
    // "notes": of each function, shown grey when it has no error.
    void Draw_function_list(dGraph::Graph& graph, const lang::Variables& variables, const std::vector<std::string>& errors,
                            bool three_d, std::optional<std::size_t>& focus_function, const std::vector<Area_text>* areas = nullptr,
                            const std::vector<graph::Function_note>* notes = nullptr);

    // The fields "x from ... to ..." and "y from ... to ..." of a graph tab. They show the visible area; a field that
    // is written in keeps its text, and gives the new range when it is left after a change. Calculations work, like
    // in the z fields.
    class Range_fields {
    public:
        struct Change {
            bool y_axis = false;
            double from = 0.0;
            double to = 1.0;
        };
        // "ends": x from, x to, y from, y to as they are now
        std::optional<Change> Draw(const std::array<double, 4>& ends, const lang::Variables& variables);

    private:
        std::array<std::string, 4> texts;
        std::optional<std::size_t> editing;
        std::string error;
        std::array<double, 4> error_ends{}; // The error is shown until the area changes
    };

    // The sliders of the variables the functions use (docs/PLAN.md, section 8.3). Dragging one sets the variable in
    // the console, like typing "a = 2.5"; the play button moves it back and forth. The range of each slider can be
    // written in below it.
    class Slider_panel {
    public:
        // "names": the plotter's Get_slider_names. "ready": the graph shows the last value completely, so playing
        // goes on (a slow graph plays slower, but every step is a whole picture).
        void Draw(dGraph::Graph& graph, lang::Console& console, const std::vector<std::string>& names, bool ready);
        bool Is_playing() const { return this->playing.has_value(); }

    private:
        std::optional<std::string> playing; // The name of the variable that plays
        int direction = 1;
        double waited = 0.0;                // Seconds since the last step of playing
        std::map<std::string, std::array<std::string, 2>, std::less<>> range_texts; // "from" and "to" of each slider
        std::optional<std::pair<std::string, std::size_t>> editing;               // The range field written in
        std::string error;
        std::string error_name;
    };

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
