#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../data_classes/data_settings.hpp"
#include "../engine/window.hpp"
#include "console_tab.hpp"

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

        std::vector<std::unique_ptr<Console_tab>> tabs;
        int next_tab_number = 1;
        int current_tab_number = 0; // The console that was focused last, for the settings window
        bool show_settings = false;
        bool show_help = false;

        void New_console();
        Console_tab* Get_current_tab();
        void Handle_shortcuts();
        void Draw_menu();
        void Draw_tabs(ImGuiID dock_id);
        void Draw_settings_window();
        void Draw_help_window();
    };
}
