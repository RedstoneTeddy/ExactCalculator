#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../data_classes/data_settings.hpp"
#include "../engine/window.hpp"
#include "console_tab.hpp"
#include "graph_3d_tab.hpp"
#include "graph_tab.hpp"
#include "help_window.hpp"
#include "variables_window.hpp"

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
        std::vector<std::unique_ptr<Graph_window>> graph_tabs; // One for each graph of each console (2D or 3D)
        int next_tab_number = 1;
        int current_tab_number = 0; // The console that was focused last, for the settings window
        bool show_settings = false;
        bool show_help = false;
        bool show_variables = false;
        bool dock_variables = false; // Put the panel at the right side when it opens
        Variables_window variables_window;
        Help_state help;

        // The "Save session", "Load session" and "Export" dialogs of the File menu. They send /save, /load and
        // /export to the console.
        enum class File_dialog { NONE, SAVE, LOAD, EXPORT };
        File_dialog open_dialog = File_dialog::NONE; // Opened in this frame
        std::array<char, 512> dialog_name = {};      // The typed name
        std::vector<std::string> saved_sessions;     // For the load dialog, read when it opens
        bool export_latex = false;                   // The export dialog: LaTeX, else Markdown

        // Closing with unsaved work asks first: "Save", "Don't save" or "Cancel". Closing the window asks for
        // each such tab, one after the other (only when the tabs are not opened again at the next start).
        std::optional<int> closing_tab;      // The number of the tab the question is about
        bool open_close_question = false;    // Open the question in this frame
        bool quitting = false;               // The window closes when no tab with unsaved work is left
        std::optional<int> close_after_save; // The save dialog was opened by "Save": close this tab when it worked
        int dialog_tab = 0;                  // The tab the save and load dialogs work on

        // Closed tabs, the last one last: "Reopen closed tab" (Ctrl+Shift+T) opens them again
        struct Closed_tab {
            std::optional<lang::Session_state> console; // A console tab: all of it
            std::filesystem::path file;
            bool unsaved = false;
            std::optional<dGraph::Graph> graph;         // A graph tab: its graph
            int console_number = 0;                     // The console, or the console of the graph
        };
        std::vector<Closed_tab> closed_tabs;
        // The tab that had the keyboard last: a console, or a graph of it ("Close tab" in the File menu)
        struct Focused_tab {
            int console_number = 0;
            std::optional<int> graph_id;
        };
        std::optional<Focused_tab> focused_tab;

        Console_tab& New_console();
        Console_tab* Find_tab(int number);
        void Restore_tabs();         // The tabs of the last start, if the setting says so
        void Save_open_tabs();       // For the next start, or nothing (when the setting is off)
        void Ask_before_closing(int number);
        void Close_tab(int number);  // At once, without asking
        void Remember_closed(Closed_tab closed);
        void Remember_closed_console(Console_tab& tab);
        void Reopen_closed_tab();
        // The tab that had the keyboard last, or null
        Console_tab* Find_focused_console();
        Graph_window* Find_focused_graph();
        void Close_focused_tab();    // Like its x: a console with unsaved work asks first
        void Continue_quitting();    // Asks about the next tab with unsaved work, or closes the window
        void Draw_close_question();
        void Load_file(const std::string& path); // Into the current tab if it is empty, otherwise into a new one
        void Remember_files();       // Adds the files of /save and /load to the recent sessions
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
        void Toggle_variables();
        void Draw_variables_window(ImGuiID dock_id);
        // Opens the help on that page. If it is already shown on that page, it closes (F1 and F2 toggle).
        void Toggle_help(Help_page page);
        void Save_session();         // Into its file, or asks for a name
        void Open_file_dialog(File_dialog dialog, std::optional<int> tab = std::nullopt); // The current tab by default
        void Draw_file_dialogs();
        void Run_in_tab(Console_tab& tab, const std::string& command);
    };
}
