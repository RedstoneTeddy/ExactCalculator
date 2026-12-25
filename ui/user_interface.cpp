#include "user_interface.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "imgui/imgui_impl_glfw.h"
#include "imgui/imgui_impl_opengl3.h"

#include "../language/console_export.hpp"
#include "../language/open_tabs.hpp"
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
    const char* const EXPORT_TITLE = "Export";
    const char* const CLOSE_TITLE = "Unsaved changes";
    constexpr std::size_t MAX_CLOSED_TABS = 20; // "Reopen closed tab" goes back this far

    std::filesystem::path Get_settings_path() {
        return util::Get_program_folder() / "settings.json";
    }

    // Colors and sizes. "dpi_scale" comes from the operating system, the rest from the settings.
    void Set_style(float dpi_scale, const dSettings::App_settings& settings) {
        ImGuiStyle& style = ImGui::GetStyle();
        style = ImGuiStyle(); // ScaleAllSizes multiplies, so always start from the normal sizes
        if (settings.light_theme) {
            ImGui::StyleColorsLight(&style);
            ui::Set_colors(ui::LIGHT_COLORS);
        } else {
            ImGui::StyleColorsDark(&style);
            ui::Set_colors(ui::DARK_COLORS);
        }
        style.FontSizeBase = static_cast<float>(settings.font_size);
        style.FrameRounding = 4.0f;
        style.TabRounding = 4.0f;
        style.Colors[ImGuiCol_WindowBg] = ui::Colors().background;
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
        this->Restore_tabs();
        if (this->tabs.empty()) {
            this->New_console();
        }
    }

    User_interface::~User_interface() {
        this->Save_open_tabs();
        this->Remember_files();
        this->Save_settings();
        this->tabs.clear(); // The workers stop before ImGui is gone
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }

    void User_interface::Draw_frame() {
        // Only between two frames, so the font size never changes in the middle of one
        if (!this->style_applied || this->applied_settings.font_size != this->settings.font_size
            || this->applied_settings.ui_scale != this->settings.ui_scale
            || this->applied_settings.light_theme != this->settings.light_theme) {
            Set_style(this->dpi_scale, this->settings);
            this->applied_settings = this->settings;
            this->style_applied = true;
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // The window close button (or Exit, or /exit). With "restore_tabs" everything is kept for the next start.
        if (this->window.Should_close() && !this->settings.restore_tabs) {
            this->quitting = true;
        }
        if (this->quitting) {
            this->Continue_quitting();
        }
        for (const std::string& path : this->window.Take_dropped_files()) {
            this->Load_file(path);
        }

        this->Handle_shortcuts();
        this->Draw_menu();
        const ImGuiID dock_id = ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_None);
        this->Draw_tabs(dock_id);
        this->Remember_files();
        this->Draw_graph_tabs(dock_id);
        this->Change_font_size_with_wheel(); // After the graphs, which know if they used the wheel
        this->Draw_settings_window();
        this->Draw_help_window();
        this->Draw_variables_window(dock_id);
        this->Draw_close_question(); // Before the file dialogs: its "Save" may open the save dialog
        this->Draw_file_dialogs();

        // Saved when nothing is being edited, so typing "500" does not write the file three times
        if (!ImGui::IsAnyItemActive()) {
            this->Save_settings();
        }

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        for (const std::unique_ptr<Graph_window>& graph_tab : this->graph_tabs) {
            graph_tab->Save_picture(this->window); // "Export PNG": the pixels of the frame just drawn
        }
    }

    bool User_interface::Is_calculating() const {
        return std::ranges::any_of(this->tabs, [](const std::unique_ptr<Console_tab>& tab) {
            return tab->Get_console().Is_busy();
        }) || std::ranges::any_of(this->graph_tabs, [](const std::unique_ptr<Graph_window>& tab) {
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

    Console_tab& User_interface::New_console() {
        this->tabs.push_back(std::make_unique<Console_tab>(this->next_tab_number));
        this->current_tab_number = this->next_tab_number;
        this->next_tab_number++;
        return *this->tabs.back();
    }

    Console_tab* User_interface::Find_tab(int number) {
        for (const std::unique_ptr<Console_tab>& tab : this->tabs) {
            if (tab->Get_number() == number) {
                return tab.get();
            }
        }
        return nullptr;
    }

    void User_interface::Restore_tabs() {
        if (!this->settings.restore_tabs) {
            return;
        }
        std::vector<std::string> problems;
        std::size_t focused = 0;
        std::vector<lang::Restored_tab> restored = lang::Load_open_tabs(lang::Get_default_open_tabs_folder(), focused, problems);
        for (const std::string& problem : problems) {
            util::Log_warning("ui/user_interface.cpp", problem);
        }
        int focused_number = 0;
        for (std::size_t i = 0; i < restored.size(); i++) {
            Console_tab& tab = this->New_console();
            tab.Get_console().Restore_state(std::move(restored[i].state), std::move(restored[i].file), restored[i].unsaved);
            tab.Take_file_change(); // Already in the recent sessions
            tab.Focus(false);
            if (i == focused) {
                focused_number = tab.Get_number();
            }
        }
        if (Console_tab* tab = this->Find_tab(focused_number)) {
            tab->Focus();
            this->current_tab_number = focused_number;
        }
    }

    void User_interface::Save_open_tabs() {
        const std::filesystem::path folder = lang::Get_default_open_tabs_folder();
        std::error_code ignored;
        if (!this->settings.restore_tabs && !std::filesystem::exists(folder, ignored)) {
            return; // Never used: no folder for nothing
        }
        // Off: an empty list, so turning it on later does not bring back old tabs
        std::vector<const lang::Console*> consoles;
        std::size_t focused = 0;
        if (this->settings.restore_tabs) {
            for (const std::unique_ptr<Console_tab>& tab : this->tabs) {
                if (tab->Get_number() == this->current_tab_number) {
                    focused = consoles.size();
                }
                consoles.push_back(&tab->Get_console());
            }
        }
        try {
            lang::Save_open_tabs(folder, consoles, focused);
        } catch (const std::exception& e) {
            util::Log_error("ui/user_interface.cpp", std::string("Could not keep the tabs for the next start: ") + e.what());
        }
    }

    void User_interface::Close_tab(int number) {
        this->Remember_files(); // It may have been saved in this frame
        if (Console_tab* tab = this->Find_tab(number)) {
            this->Remember_closed_console(*tab);
        }
        std::erase_if(this->tabs, [&](const std::unique_ptr<Console_tab>& tab) { return tab->Get_number() == number; });
    }

    void User_interface::Remember_closed(Closed_tab closed) {
        this->closed_tabs.push_back(std::move(closed));
        if (this->closed_tabs.size() > MAX_CLOSED_TABS) {
            this->closed_tabs.erase(this->closed_tabs.begin());
        }
    }

    void User_interface::Remember_closed_console(Console_tab& tab) {
        const lang::Console& console = tab.Get_console();
        if (console.Is_empty() && console.Get_file().empty()) {
            return; // Nothing to bring back
        }
        Closed_tab closed;
        closed.console = console.Get_state();
        closed.file = console.Get_file();
        closed.unsaved = console.Has_unsaved_changes();
        closed.console_number = tab.Get_number();
        this->Remember_closed(std::move(closed));
    }

    void User_interface::Reopen_closed_tab() {
        while (!this->closed_tabs.empty()) {
            Closed_tab closed = std::move(this->closed_tabs.back());
            this->closed_tabs.pop_back();
            if (closed.console) {
                Console_tab& tab = this->New_console();
                tab.Get_console().Restore_state(std::move(*closed.console), closed.file, closed.unsaved);
                tab.Take_file_change(); // Already in the recent sessions
                tab.Focus();
                // Graphs closed before it belong to it now
                for (Closed_tab& other : this->closed_tabs) {
                    if (other.graph && other.console_number == closed.console_number) {
                        other.console_number = tab.Get_number();
                    }
                }
                return;
            }
            if (Console_tab* tab = this->Find_tab(closed.console_number); tab != nullptr && closed.graph) {
                tab->Get_console().Restore_graph(std::move(*closed.graph)); // Its tab opens in Draw_graph_tabs
                return;
            }
            // The console of the graph is gone: the tab before it
        }
    }

    Console_tab* User_interface::Find_focused_console() {
        if (!this->focused_tab || this->focused_tab->graph_id) {
            return nullptr;
        }
        return this->Find_tab(this->focused_tab->console_number);
    }

    Graph_window* User_interface::Find_focused_graph() {
        if (!this->focused_tab || !this->focused_tab->graph_id) {
            return nullptr;
        }
        for (const std::unique_ptr<Graph_window>& graph_tab : this->graph_tabs) {
            if (graph_tab->Get_console_number() == this->focused_tab->console_number && graph_tab->Get_graph_id() == *this->focused_tab->graph_id) {
                return graph_tab.get();
            }
        }
        return nullptr;
    }

    void User_interface::Close_focused_tab() {
        if (Graph_window* graph_tab = this->Find_focused_graph()) {
            graph_tab->Request_close();
        } else if (Console_tab* tab = this->Find_focused_console()) {
            tab->Request_close();
        }
    }

    void User_interface::Continue_quitting() {
        if (this->close_after_save) {
            this->window.Keep_open(); // The save dialog of a tab is open
            return;
        }
        for (const std::unique_ptr<Console_tab>& tab : this->tabs) {
            if (tab->Get_console().Has_unsaved_changes()) {
                if (this->closing_tab != tab->Get_number()) {
                    this->closing_tab = tab->Get_number();
                    this->open_close_question = true;
                    tab->Focus();
                }
                this->window.Keep_open();
                return;
            }
        }
        this->quitting = false;
        this->window.Close();
    }

    void User_interface::Draw_close_question() {
        if (this->open_close_question) {
            ImGui::OpenPopup(CLOSE_TITLE);
            this->open_close_question = false;
        }
        if (!ImGui::BeginPopupModal(CLOSE_TITLE, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }
        Console_tab* tab = this->closing_tab ? this->Find_tab(*this->closing_tab) : nullptr;
        if (tab == nullptr) {
            this->closing_tab.reset();
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }
        const int number = tab->Get_number();
        lang::Console& console = tab->Get_console();
        ImGui::Text("\"%s\" has changes that are not saved.", tab->Get_title().c_str());
        ImGui::TextDisabled("Its variables, functions, graphs and settings would be lost.");
        ImGui::Spacing();
        const bool busy = console.Is_busy();
        ImGui::BeginDisabled(busy);
        const bool save = ImGui::Button("Save");
        ImGui::EndDisabled();
        if (busy) {
            ImGui::SetItemTooltip("Wait until the calculation is done, or cancel it");
        }
        ImGui::SameLine();
        const bool discard = ImGui::Button("Don't save");
        ImGui::SameLine();
        const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
        if (save || discard || cancel) {
            this->closing_tab.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();

        if (cancel) {
            this->quitting = false;
        } else if (discard) {
            this->Close_tab(number);
        } else if (save && console.Get_file().empty()) {
            this->close_after_save = number;
            this->Open_file_dialog(File_dialog::SAVE, number);
        } else if (save) {
            this->Run_in_tab(*tab, "/save");
            if (console.Has_unsaved_changes()) {
                this->quitting = false; // It could not save: the error is in the console
            } else {
                this->Close_tab(number);
            }
        }
    }

    void User_interface::Load_file(const std::string& path) {
        // Into the current tab when it has nothing to lose, otherwise into a new one
        Console_tab* tab = this->Get_current_tab();
        if (tab == nullptr || !tab->Get_console().Is_empty() || tab->Get_console().Is_busy()) {
            tab = &this->New_console();
        }
        this->Run_in_tab(*tab, "/load " + path);
    }

    void User_interface::Remember_files() {
        for (const std::unique_ptr<Console_tab>& tab : this->tabs) {
            if (tab->Take_file_change() && !tab->Get_console().Get_file().empty()) {
                lang::Add_recent(this->settings.recent_sessions, util::Path_to_text(tab->Get_console().Get_file()));
            }
        }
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
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_T, ImGuiInputFlags_RouteGlobal)) {
            this->Reopen_closed_tab();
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
        if (ImGui::Shortcut(ImGuiKey_F3, ImGuiInputFlags_RouteGlobal)) {
            this->Toggle_variables();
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
            const bool can_close = this->Find_focused_graph() != nullptr || this->Find_focused_console() != nullptr;
            if (ImGui::MenuItem("Close tab", "Ctrl+W", false, can_close)) {
                this->Close_focused_tab();
            }
            if (ImGui::MenuItem("Reopen closed tab", "Ctrl+Shift+T", false, !this->closed_tabs.empty())) {
                this->Reopen_closed_tab();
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
            if (ImGui::MenuItem("Export as Markdown or LaTeX ...", nullptr, false, can_save)) {
                this->Open_file_dialog(File_dialog::EXPORT);
            }
            ImGui::SetItemTooltip("The lines of this console as a document, with the results as formulas (/export)");
            if (ImGui::BeginMenu("Recent sessions", !this->settings.recent_sessions.empty())) {
                std::optional<std::string> chosen;
                for (std::size_t i = 0; i < this->settings.recent_sessions.size(); i++) {
                    const std::string& path = this->settings.recent_sessions[i];
                    const std::filesystem::path file = util::Text_to_path(path);
                    std::error_code ignored;
                    ImGui::PushID(static_cast<int>(i));
                    // The name, and its folder where a shortcut would be. Greyed out when the file is gone.
                    if (ImGui::MenuItem(util::Path_to_text(file.stem()).c_str(), util::Path_to_text(file.parent_path()).c_str(),
                                        false, std::filesystem::exists(file, ignored))) {
                        chosen = path;
                    }
                    ImGui::PopID();
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Clear this list")) {
                    this->settings.recent_sessions.clear();
                }
                ImGui::EndMenu();
                if (chosen) {
                    this->Load_file(*chosen);
                }
            }
            ImGui::TextDisabled("Or drop a session file onto the window");
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) {
                this->window.Close();
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Settings", "Ctrl+,")) {
            this->show_settings = !this->show_settings;
        }
        if (ImGui::MenuItem("Variables", "F3", this->show_variables)) {
            this->Toggle_variables();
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
            const bool open = tab->Draw(this->settings.defaults, dock_id, this->settings.textbook_math);
            if (tab->Is_focused()) {
                this->current_tab_number = tab->Get_number();
                this->focused_tab = Focused_tab{tab->Get_number(), std::nullopt};
            }
            if (tab->Get_console().Wants_to_exit()) {
                this->window.Close();
            }
            if (open) {
                return false;
            }
            if (!tab->Get_console().Has_unsaved_changes()) {
                this->Remember_closed_console(*tab);
                return true;
            }
            this->closing_tab = tab->Get_number(); // Ask first
            this->open_close_question = true;
            return false;
        });
    }

    void User_interface::Draw_graph_tabs(ImGuiID dock_id) {
        for (const std::unique_ptr<Console_tab>& tab : this->tabs) {
            for (const dGraph::Graph& graph : tab->Get_console().Get_graphs()) {
                const bool shown = std::ranges::any_of(this->graph_tabs, [&](const std::unique_ptr<Graph_window>& graph_tab) {
                    return graph_tab->Get_console_number() == tab->Get_number() && graph_tab->Get_graph_id() == graph.id;
                });
                if (!shown) {
                    if (graph.three_d) {
                        this->graph_tabs.push_back(std::make_unique<Graph_3d_tab>(tab->Get_number(), graph.id));
                    } else {
                        this->graph_tabs.push_back(std::make_unique<Graph_tab>(tab->Get_number(), graph.id));
                    }
                }
            }
        }
        std::erase_if(this->graph_tabs, [&](std::unique_ptr<Graph_window>& graph_tab) {
            const auto owner = std::ranges::find_if(this->tabs, [&](const std::unique_ptr<Console_tab>& tab) {
                return tab->Get_number() == graph_tab->Get_console_number();
            });
            if (owner == this->tabs.end()) {
                return true; // Its console was closed
            }
            lang::Console& console = (*owner)->Get_console();
            const bool open = graph_tab->Draw(console, (*owner)->Get_title(), dock_id);
            if (const std::optional<std::string> command = graph_tab->Take_console_command()) {
                this->Run_in_tab(**owner, *command);
            }
            if (graph_tab->Is_focused()) {
                this->focused_tab = Focused_tab{graph_tab->Get_console_number(), graph_tab->Get_graph_id()};
            }
            if (!open) {
                // Closed by the user (then it can come back), or the graph is gone
                if (const dGraph::Graph* graph = console.Find_graph(graph_tab->Get_graph_id())) {
                    this->Remember_closed(Closed_tab{std::nullopt, {}, false, *graph, graph_tab->Get_console_number()});
                }
                console.Remove_graph(graph_tab->Get_graph_id());
                return true;
            }
            return false;
        });
    }

    void User_interface::Change_font_size_with_wheel() {
        const ImGuiIO& io = ImGui::GetIO();
        const bool graph_zoomed = std::ranges::any_of(this->graph_tabs, [](const std::unique_ptr<Graph_window>& tab) {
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

    void User_interface::Toggle_variables() {
        this->show_variables = !this->show_variables;
        this->dock_variables = this->show_variables;
    }

    void User_interface::Draw_variables_window(ImGuiID dock_id) {
        if (!this->show_variables) {
            return;
        }
        if (this->dock_variables) {
            // At the right side of the consoles, unless the user moved it somewhere else before
            const ImGuiWindow* window = ImGui::FindWindowByName("Variables###variables");
            if (window == nullptr || window->DockNode == nullptr) {
                ImGuiID consoles_id = dock_id;
                if (const ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(dock_id)) {
                    consoles_id = central->ID;
                }
                const ImGuiID right_id = ImGui::DockBuilderSplitNode(consoles_id, ImGuiDir_Right, 0.25f, nullptr, nullptr);
                ImGui::SetNextWindowDockID(right_id, ImGuiCond_Always);
            }
            this->dock_variables = false;
        }
        this->variables_window.Draw(this->Get_current_tab(), this->settings.defaults, this->show_variables);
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

    void User_interface::Open_file_dialog(File_dialog dialog, std::optional<int> tab_number) {
        this->open_dialog = dialog;
        this->dialog_tab = tab_number.value_or(this->current_tab_number);
        this->dialog_name.fill('\0');
        const Console_tab* tab = this->Find_tab(this->dialog_tab);
        const std::filesystem::path folder = tab != nullptr ? tab->Get_console().Get_sessions_folder() : lang::Get_default_sessions_folder();
        this->saved_sessions = lang::List_session_files(folder);
        if ((dialog == File_dialog::SAVE || dialog == File_dialog::EXPORT) && tab != nullptr) {
            // The file of the tab, or else the name the user gave it
            const lang::Console& console = tab->Get_console();
            std::string name = console.Get_file().empty() ? console.Get_name() : util::Path_to_text(console.Get_file().stem());
            if (name.empty() && dialog == File_dialog::EXPORT) {
                name = tab->Get_title(); // "Console 1"
            }
            std::strncpy(this->dialog_name.data(), name.c_str(), this->dialog_name.size() - 1);
        }
    }

    void User_interface::Draw_file_dialogs() {
        if (this->open_dialog == File_dialog::SAVE) {
            ImGui::OpenPopup(SAVE_TITLE);
        } else if (this->open_dialog == File_dialog::LOAD) {
            ImGui::OpenPopup(LOAD_TITLE);
        } else if (this->open_dialog == File_dialog::EXPORT) {
            ImGui::OpenPopup(EXPORT_TITLE);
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
                Console_tab* tab = this->Find_tab(this->dialog_tab);
                if (tab != nullptr) {
                    this->Run_in_tab(*tab, "/save " + name);
                }
                if (this->close_after_save) {
                    // "Save" of the question before closing: close it when the save worked
                    if (tab != nullptr && !tab->Get_console().Has_unsaved_changes()) {
                        this->Close_tab(*this->close_after_save);
                    } else {
                        this->quitting = false;
                    }
                    this->close_after_save.reset();
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                if (this->close_after_save) {
                    this->close_after_save.reset();
                    this->quitting = false;
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        if (ImGui::BeginPopupModal(EXPORT_TITLE, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Name of the document:");
            if (just_opened) {
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 25.0f);
            const bool enter = ImGui::InputText("##name", this->dialog_name.data(), this->dialog_name.size(),
                                                ImGuiInputTextFlags_EnterReturnsTrue);
            if (ImGui::RadioButton("Markdown (.md)", !this->export_latex)) {
                this->export_latex = false;
            }
            ImGui::SameLine();
            if (ImGui::RadioButton("LaTeX (.tex)", this->export_latex)) {
                this->export_latex = true;
            }
            ImGui::TextDisabled("Saved in %s (a full path works too)", folder.c_str());
            ImGui::TextDisabled("Inputs stay text, results become formulas: 2*Sqrt(2) is 2\\sqrt{2}.");
            std::string name = this->dialog_name.data();
            if ((ImGui::Button("Export") || enter) && !name.empty()) {
                const std::filesystem::path path = util::Text_to_path(name);
                if (!path.has_extension() || !lang::Export_format_of(path)) {
                    name += this->export_latex ? ".tex" : ".md";
                }
                if (Console_tab* tab = this->Find_tab(this->dialog_tab); tab != nullptr) {
                    this->Run_in_tab(*tab, "/export " + name);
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
                this->Load_file(load_name);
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
        if (!this->show_help) {
            this->help.open_all = false; // There are many functions: every category starts closed
        }
        this->show_help = true;
        this->help.select = page;
    }
}
