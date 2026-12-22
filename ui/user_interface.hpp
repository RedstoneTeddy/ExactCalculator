#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "../data_classes/data_settings.hpp"
#include "../engine/window.hpp"
#include "console_tab.hpp"
#include "graph_tab.hpp"
#include "help_window.hpp"

namespace ui {

    // The whole window: menu bar, console tabs, settings and help
    class User_interface {
    public:
        explicit User_interface(engine::Window& window);
        ~User_interface();
        User_interface(const User_interface&) = delete;
        User_interface& operator=(const User_interface&) = delete;

        void Draw_frame();
        bool Is_calculating() const; // Then the window draws all the time, so the timer and the result appear
        void Save_settings();        // Only if something changed

    private:
        engine::Window& window;
        float dpi_scale = 1.0f;
        dSettings::App_settings settings;
        dSettings::App_settings saved_settings;
        dSettings::App_settings applied_settings; // The font size and scale of the current style
        bool style_applied = false;
        float font_wheel_rest = 0.0f; // Ctrl + wheel: the part of a step a touchpad gave so far

        std::vector<std::unique_ptr<Console_tab>> tabs;
        std::vector<std::unique_ptr<Graph_tab>> graph_tabs; // One for each graph of each console
        int next_tab_number = 1;
        int current_tab_number = 0; // The console that was focused last, for the settings window
        bool show_settings = false;
        bool show_help = false;
        Help_state help;

        // The "Save session" and "Load session" dialogs of the File menu. They send /save and /load to the console.
        enum class File_dialog { NONE, SAVE, LOAD };
        File_dialog open_dialog = File_dialog::NONE; // Opened in this frame
        std::array<char, 512> dialog_name = {};      // The typed name
        std::vector<std::string> saved_sessions;     // For the load dialog, read when it opens

        void New_console();
        Console_tab* Get_current_tab();
        void Handle_shortcuts();
        void Draw_menu();
        void Draw_tabs(ImGuiID dock_id);
        // Opens a tab for each new graph of a console, and removes the tabs of graphs that are gone
        void Draw_graph_tabs(ImGuiID dock_id);
        // Ctrl + mouse wheel changes the font size, except over a graph (there it zooms y)
        void Change_font_size_with_wheel();
        void Draw_settings_window();
        void Draw_help_window();
        // Opens the help on that page. If it is already shown on that page, it closes (F1 and F2 toggle).
        void Toggle_help(Help_page page);
        void Save_session();         // Into its file, or asks for a name
        void Open_file_dialog(File_dialog dialog);
        void Draw_file_dialogs();
        void Run_in_tab(Console_tab& tab, const std::string& command);
    };
}
