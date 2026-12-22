#include "user_interface.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>

#include "imgui/imgui.h"
#include "imgui/imgui_impl_glfw.h"
#include "imgui/imgui_impl_opengl3.h"

#include "../language/session_file.hpp"
#include "../language/settings.hpp"
#include "../utilities/file_handler.hpp"
#include "../utilities/log_handler.hpp"
#include "colors.hpp"
#include "settings_window.hpp"

// "Library-private" functions
namespace {
    const char* const SETTINGS_TITLE = "Settings";
    const char* const HELP_TITLE = "Help";
    const char* const SAVE_TITLE = "Save session";
    const char* const LOAD_TITLE = "Load session";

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
        this->Draw_graph_tabs(dock_id);
        this->Change_font_size_with_wheel(); // After the graphs, which know if they used the wheel
        this->Draw_settings_window();
        this->Draw_help_window();
        this->Draw_file_dialogs();

        // Saved when nothing is being edited, so typing "500" does not write the file three times
        if (!ImGui::IsAnyItemActive()) {
            this->Save_settings();
        }

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        for (const std::unique_ptr<Graph_tab>& graph_tab : this->graph_tabs) {
            graph_tab->Save_picture(this->window); // "Export PNG": the pixels of the frame just drawn
        }
    }

    bool User_interface::Is_calculating() const {
        return std::ranges::any_of(this->tabs, [](const std::unique_ptr<Console_tab>& tab) {
            return tab->Get_console().Is_busy();
        }) || std::ranges::any_of(this->graph_tabs, [](const std::unique_ptr<Graph_tab>& tab) {
            return tab->Is_busy();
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
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal)) {
            this->Save_session();
        }
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, ImGuiInputFlags_RouteGlobal)) {
            this->Open_file_dialog(File_dialog::LOAD);
        }
        if (ImGui::Shortcut(ImGuiKey_F1, ImGuiInputFlags_RouteGlobal)) {
            this->Toggle_help(Help_page::BASICS);
        }
        if (ImGui::Shortcut(ImGuiKey_F2, ImGuiInputFlags_RouteGlobal)) {
            this->Toggle_help(Help_page::FUNCTIONS);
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
            const Console_tab* tab = this->Get_current_tab();
            const bool can_save = tab != nullptr && !tab->Get_console().Is_busy();
            if (ImGui::MenuItem("Save session", "Ctrl+S", false, can_save)) {
                this->Save_session();
            }
            if (ImGui::MenuItem("Save session as ...", nullptr, false, can_save)) {
                this->Open_file_dialog(File_dialog::SAVE);
            }
            if (ImGui::MenuItem("Load session ...", "Ctrl+O")) {
                this->Open_file_dialog(File_dialog::LOAD);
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
        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("Basics", "F1")) {
                this->Toggle_help(Help_page::BASICS);
            }
            if (ImGui::MenuItem("Functions", "F2")) {
                this->Toggle_help(Help_page::FUNCTIONS);
            }
            ImGui::EndMenu();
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

    void User_interface::Draw_graph_tabs(ImGuiID dock_id) {
        for (const std::unique_ptr<Console_tab>& tab : this->tabs) {
            for (const dGraph::Graph& graph : tab->Get_console().Get_graphs()) {
                const bool shown = std::ranges::any_of(this->graph_tabs, [&](const std::unique_ptr<Graph_tab>& graph_tab) {
                    return graph_tab->Get_console_number() == tab->Get_number() && graph_tab->Get_graph_id() == graph.id;
                });
                if (!shown) {
                    this->graph_tabs.push_back(std::make_unique<Graph_tab>(tab->Get_number(), graph.id));
                }
            }
        }
        std::erase_if(this->graph_tabs, [&](std::unique_ptr<Graph_tab>& graph_tab) {
            const auto owner = std::ranges::find_if(this->tabs, [&](const std::unique_ptr<Console_tab>& tab) {
                return tab->Get_number() == graph_tab->Get_console_number();
            });
            if (owner == this->tabs.end()) {
                return true; // Its console was closed
            }
            lang::Console& console = (*owner)->Get_console();
            if (!graph_tab->Draw(console, (*owner)->Get_title(), dock_id)) {
                console.Remove_graph(graph_tab->Get_graph_id()); // Closed by the user, or the graph is gone
                return true;
            }
            return false;
        });
    }

    void User_interface::Change_font_size_with_wheel() {
        const ImGuiIO& io = ImGui::GetIO();
        const bool graph_zoomed = std::ranges::any_of(this->graph_tabs, [](const std::unique_ptr<Graph_tab>& tab) {
            return tab->Used_wheel();
        });
        if (!io.KeyCtrl || io.MouseWheel == 0.0f || graph_zoomed) {
            return;
        }
        // The new size is used from the next frame on (Draw_frame), and saved like a change in the settings window
        this->settings.font_size = lang::Font_size_after_wheel(this->settings.font_size, io.MouseWheel, this->font_wheel_rest);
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
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 50.0f, ImGui::GetFontSize() * 34.0f), ImGuiCond_FirstUseEver);
        if (this->help.select) {
            ImGui::SetNextWindowFocus(); // Opened or switched: bring it to the front
        }
        if (ImGui::Begin(HELP_TITLE, &this->show_help)) {
            Draw_help(this->help);
        }
        ImGui::End();
    }

    void User_interface::Run_in_tab(Console_tab& tab, const std::string& command) {
        // Like typed, so the console shows what happened. Does nothing while the tab calculates.
        if (tab.Get_console().Submit(command, this->settings.defaults)) {
            tab.Focus();
        }
    }

    void User_interface::Save_session() {
        Console_tab* tab = this->Get_current_tab();
        if (tab == nullptr || tab->Get_console().Is_busy()) {
            return;
        }
        if (tab->Get_console().Get_file().empty()) {
            this->Open_file_dialog(File_dialog::SAVE);
        } else {
            this->Run_in_tab(*tab, "/save");
        }
    }

    void User_interface::Open_file_dialog(File_dialog dialog) {
        this->open_dialog = dialog;
        this->dialog_name.fill('\0');
        const Console_tab* tab = this->Get_current_tab();
        const std::filesystem::path folder = tab != nullptr ? tab->Get_console().Get_sessions_folder() : lang::Get_default_sessions_folder();
        this->saved_sessions = lang::List_session_files(folder);
        if (dialog == File_dialog::SAVE && tab != nullptr) {
            // The file of the tab, or else the name the user gave it
            const lang::Console& console = tab->Get_console();
            const std::string name = console.Get_file().empty() ? console.Get_name() : util::Path_to_text(console.Get_file().stem());
            std::strncpy(this->dialog_name.data(), name.c_str(), this->dialog_name.size() - 1);
        }
    }

    void User_interface::Draw_file_dialogs() {
        if (this->open_dialog == File_dialog::SAVE) {
            ImGui::OpenPopup(SAVE_TITLE);
        } else if (this->open_dialog == File_dialog::LOAD) {
            ImGui::OpenPopup(LOAD_TITLE);
        }
        const bool just_opened = this->open_dialog != File_dialog::NONE;
        this->open_dialog = File_dialog::NONE;
        const std::string folder = util::Path_to_text(lang::Get_default_sessions_folder());

        if (ImGui::BeginPopupModal(SAVE_TITLE, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Name of the session:");
            if (just_opened) {
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 25.0f);
            const bool enter = ImGui::InputText("##name", this->dialog_name.data(), this->dialog_name.size(),
                                                ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::TextDisabled("Saved in %s (a full path works too)", folder.c_str());
            const std::string name = this->dialog_name.data();
            if ((ImGui::Button("Save") || enter) && !name.empty()) {
                if (Console_tab* tab = this->Get_current_tab()) {
                    this->Run_in_tab(*tab, "/save " + name);
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        if (ImGui::BeginPopupModal(LOAD_TITLE, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            std::string load_name;
            if (this->saved_sessions.empty()) {
                ImGui::TextDisabled("No saved sessions in %s yet", folder.c_str());
            } else {
                ImGui::TextUnformatted("Saved sessions (double-click to load):");
                ImGui::BeginChild("sessions", ImVec2(ImGui::GetFontSize() * 25.0f, ImGui::GetFontSize() * 12.0f), ImGuiChildFlags_Borders);
                for (const std::string& session : this->saved_sessions) {
                    const bool selected = session == this->dialog_name.data();
                    if (ImGui::Selectable(session.c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick)) {
                        std::strncpy(this->dialog_name.data(), session.c_str(), this->dialog_name.size() - 1);
                        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                            load_name = session;
                        }
                    }
                }
                ImGui::EndChild();
            }
            ImGui::TextUnformatted("Name or full path:");
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 25.0f);
            if (ImGui::InputText("##name", this->dialog_name.data(), this->dialog_name.size(), ImGuiInputTextFlags_EnterReturnsTrue)) {
                load_name = this->dialog_name.data();
            }
            if (ImGui::Button("Load")) {
                load_name = this->dialog_name.data();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                ImGui::CloseCurrentPopup();
            }
            if (!load_name.empty()) {
                // Into the current tab when it has nothing to lose, otherwise into a new one
                Console_tab* tab = this->Get_current_tab();
                if (tab == nullptr || !tab->Get_console().Is_empty() || tab->Get_console().Is_busy()) {
                    this->New_console();
                    tab = this->Get_current_tab();
                }
                this->Run_in_tab(*tab, "/load " + load_name);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    void User_interface::Toggle_help(Help_page page) {
        if (this->show_help && this->help.current == page) {
            this->show_help = false;
            return;
        }
        this->show_help = true;
        this->help.select = page;
    }
}
