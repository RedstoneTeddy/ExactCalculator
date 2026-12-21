#include "user_interface.hpp"

#include <algorithm>
#include <filesystem>

#include "imgui/imgui.h"
#include "imgui/imgui_impl_glfw.h"
#include "imgui/imgui_impl_opengl3.h"

#include "../language/commands.hpp"
#include "../language/settings.hpp"
#include "../utilities/file_handler.hpp"
#include "../utilities/log_handler.hpp"
#include "colors.hpp"
#include "settings_window.hpp"

// "Library-private" functions
namespace {
    const char* const SETTINGS_TITLE = "Settings";
    const char* const HELP_TITLE = "Help";

    std::filesystem::path Get_settings_path() {
        return util::Get_program_folder() / "settings.json";
    }

    // Colors and sizes. "dpi_scale" comes from the operating system, the rest from the settings.
    void Set_style(float dpi_scale, const dSettings::App_settings& settings) {
        ImGuiStyle& style = ImGui::GetStyle();
        style = ImGuiStyle(); // ScaleAllSizes multiplies, so always start from the normal sizes
        ImGui::StyleColorsDark(&style);
        style.FontSizeBase = static_cast<float>(settings.font_size);
        style.FrameRounding = 4.0f;
        style.TabRounding = 4.0f;
        style.Colors[ImGuiCol_WindowBg] = ui::COLOR_BACKGROUND;
        const float ui_scale = static_cast<float>(settings.ui_scale) / 100.0f;
        style.ScaleAllSizes(dpi_scale * ui_scale);
        style.FontScaleDpi = dpi_scale;
        style.FontScaleMain = ui_scale;
    }

    // The font and the connection to the window. Returns the scale of the operating system.
    float Set_up_imgui(GLFWwindow* window) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.IniFilename = nullptr; // The tabs are new at every start, so there is no layout to remember yet
        ImGui_ImplGlfw_InitForOpenGL(window, true); // Has to be before the scale is read, or it crashes on Linux
        const float scale = ImGui_ImplGlfw_GetContentScaleForWindow(window); // 1.5 if Windows is set to 150 %

        // A monospace font, so the "^" marks of errors and /why are exactly under the input
        const std::string font_file = util::Read_file(util::Get_asset_path("fonts/JetBrainsMono-Regular.ttf"));
        void* font_data = ImGui::MemAlloc(font_file.size()); // ImGui deletes this itself
        std::copy(font_file.begin(), font_file.end(), static_cast<char*>(font_data));
        io.Fonts->AddFontFromMemoryTTF(font_data, static_cast<int>(font_file.size()), 18.0f);

        ImGui_ImplOpenGL3_Init("#version 430 core");
        return scale;
    }
}

namespace ui {

    User_interface::User_interface(engine::Window& window) : window(window) {
        this->dpi_scale = Set_up_imgui(window.Get_window());
        std::vector<std::string> problems;
        this->settings = lang::Load_app_settings(Get_settings_path(), problems);
        for (const std::string& problem : problems) {
            util::Log_warning("ui/user_interface.cpp", problem);
        }
        this->saved_settings = this->settings;
        this->New_console();
    }

    User_interface::~User_interface() {
        this->Save_settings();
        this->tabs.clear(); // The workers stop before ImGui is gone
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }

    void User_interface::Draw_frame() {
        // Only between two frames, so the font size never changes in the middle of one
        if (!this->style_applied || this->applied_settings.font_size != this->settings.font_size
            || this->applied_settings.ui_scale != this->settings.ui_scale) {
            Set_style(this->dpi_scale, this->settings);
            this->applied_settings = this->settings;
            this->style_applied = true;
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        this->Handle_shortcuts();
        this->Draw_menu();
        const ImGuiID dock_id = ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_None);
        this->Draw_tabs(dock_id);
        this->Draw_settings_window();
        this->Draw_help_window();

        // Saved when nothing is being edited, so typing "500" does not write the file three times
        if (!ImGui::IsAnyItemActive()) {
            this->Save_settings();
        }

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }

    bool User_interface::Is_calculating() const {
        return std::ranges::any_of(this->tabs, [](const std::unique_ptr<Console_tab>& tab) {
            return tab->Get_console().Is_busy();
        });
    }

    void User_interface::Save_settings() {
        if (this->settings == this->saved_settings) {
            return;
        }
        try {
            lang::Save_app_settings(this->settings, Get_settings_path());
            this->saved_settings = this->settings;
        } catch (const std::exception& e) {
            util::Log_error("ui/user_interface.cpp", std::string("Could not save the settings: ") + e.what());
            this->saved_settings = this->settings; // Do not try again every frame
        }
    }

    void User_interface::New_console() {
        this->tabs.push_back(std::make_unique<Console_tab>(this->next_tab_number));
        this->current_tab_number = this->next_tab_number;
        this->next_tab_number++;
    }

    Console_tab* User_interface::Get_current_tab() {
        for (const std::unique_ptr<Console_tab>& tab : this->tabs) {
            if (tab->Get_number() == this->current_tab_number) {
                return tab.get();
            }
        }
        return nullptr;
    }

    void User_interface::Handle_shortcuts() {
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_T, ImGuiInputFlags_RouteGlobal)) {
            this->New_console();
        }
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Comma, ImGuiInputFlags_RouteGlobal)) {
            this->show_settings = !this->show_settings;
        }
        if (ImGui::Shortcut(ImGuiKey_F1, ImGuiInputFlags_RouteGlobal)) {
            this->show_help = !this->show_help;
        }
    }

    void User_interface::Draw_menu() {
        if (!ImGui::BeginMainMenuBar()) {
            return;
        }
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New console", "Ctrl+T")) {
                this->New_console();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) {
                this->window.Close();
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Settings", "Ctrl+,")) {
            this->show_settings = !this->show_settings;
        }
        if (ImGui::MenuItem("Help", "F1")) {
            this->show_help = !this->show_help;
        }
        ImGui::EndMainMenuBar();
    }

    void User_interface::Draw_tabs(ImGuiID dock_id) {
        if (this->tabs.empty()) {
            // An empty window, so it is clear how to go on
            ImGui::SetNextWindowDockID(dock_id, ImGuiCond_Always);
            ImGui::Begin("Start###start");
            ImGui::TextUnformatted("All consoles are closed.");
            if (ImGui::Button("New console (Ctrl+T)")) {
                this->New_console();
            }
            ImGui::End();
            return;
        }
        std::erase_if(this->tabs, [&](std::unique_ptr<Console_tab>& tab) {
            const bool open = tab->Draw(this->settings.defaults, dock_id);
            if (tab->Is_focused()) {
                this->current_tab_number = tab->Get_number();
            }
            if (tab->Get_console().Wants_to_exit()) {
                this->window.Close();
            }
            return !open;
        });
    }

    void User_interface::Draw_settings_window() {
        if (!this->show_settings) {
            return;
        }
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34.0f, ImGui::GetFontSize() * 30.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(SETTINGS_TITLE, &this->show_settings)) {
            Console_tab* tab = this->Get_current_tab();
            Draw_settings(this->settings, tab == nullptr ? nullptr : &tab->Get_console().Get_settings(),
                          tab == nullptr ? "" : tab->Get_title());
        }
        ImGui::End();
    }

    void User_interface::Draw_help_window() {
        if (!this->show_help) {
            return;
        }
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 50.0f, ImGui::GetFontSize() * 30.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(HELP_TITLE, &this->show_help)) {
            ImGui::SeparatorText("What you can type");
            ImGui::TextUnformatted(lang::Get_syntax_text().c_str());
            ImGui::Separator(); // The help text starts with "Commands:" itself
            ImGui::TextUnformatted(lang::Get_help_text().c_str());
        }
        ImGui::End();
    }
}
