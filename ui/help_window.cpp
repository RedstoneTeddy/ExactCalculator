#include "help_window.hpp"

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "../language/commands.hpp"
#include "colors.hpp"

// "Library-private" functions
namespace {
    constexpr ImGuiTableFlags TABLE_FLAGS = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit;

    const std::array<std::pair<const char*, const char*>, 9> KEYS = {{
        {"Enter", "Calculate the line"},
        {"Up, Down", "Older inputs"},
        {"Escape", "Clear the input line, or cancel a running calculation"},
        {"Double-click", "On an older input: use it again"},
        {"Right-click", "On a line: copy it"},
        {"Ctrl+T", "New console tab"},
        {"Ctrl+,", "Settings"},
        {"F1", "This help"},
        {"F2", "The functions"},
    }};

    void Dimmed_text(std::string_view text) {
        ImGui::PushStyleColor(ImGuiCol_Text, ui::COLOR_NOTE);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(text.data(), text.data() + text.size());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    // A table whose last column wraps. Every row has one text per column.
    void Draw_table(const char* id, const std::vector<std::vector<std::string_view>>& rows, int columns) {
        if (!ImGui::BeginTable(id, columns, TABLE_FLAGS)) {
            return;
        }
        for (int column = 0; column < columns; column++) {
            ImGui::TableSetupColumn("", column + 1 == columns ? ImGuiTableColumnFlags_WidthStretch : ImGuiTableColumnFlags_WidthFixed);
        }
        for (const std::vector<std::string_view>& row : rows) {
            ImGui::TableNextRow();
            for (int column = 0; column < columns; column++) {
                ImGui::TableSetColumnIndex(column);
                const std::string_view text = row[static_cast<std::size_t>(column)];
                if (column + 1 == columns) {
                    ImGui::PushTextWrapPos(0.0f);
                }
                ImGui::TextUnformatted(text.data(), text.data() + text.size());
                if (column + 1 == columns) {
                    ImGui::PopTextWrapPos();
                }
            }
        }
        ImGui::EndTable();
    }

    void Draw_basics() {
        ImGui::SeparatorText("What you can type");
        const std::vector<lang::Syntax_help> syntax = lang::Get_syntax_help();
        std::vector<std::vector<std::string_view>> rows;
        for (const lang::Syntax_help& row : syntax) {
            rows.push_back({row.what, row.example, row.note});
        }
        Draw_table("syntax", rows, 3);
        Dimmed_text(lang::RESULT_NOTE);

        ImGui::SeparatorText("Commands");
        const std::vector<lang::Command_help> commands = lang::Get_command_help();
        rows.clear();
        for (const lang::Command_help& command : commands) {
            rows.push_back({command.usage, command.description});
        }
        Draw_table("commands", rows, 2);
        Dimmed_text(lang::SETTINGS_NOTE);

        ImGui::SeparatorText("Keys");
        rows.clear();
        for (const auto& [key, what] : KEYS) {
            rows.push_back({key, what});
        }
        Draw_table("keys", rows, 2);
    }

    // A category of the Functions tab that can be opened and closed. False when the search left nothing in it.
    bool Draw_section(const ui::Help_state& state, std::string_view title, const std::vector<std::vector<std::string_view>>& rows,
                      int columns) {
        if (rows.empty()) {
            return false;
        }
        if (state.filter.IsActive()) {
            ImGui::SetNextItemOpen(true); // Show what was found
        } else if (state.open_all) {
            ImGui::SetNextItemOpen(*state.open_all);
        }
        const std::string name(title);
        if (ImGui::CollapsingHeader(name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            Draw_table(name.c_str(), rows, columns);
            ImGui::Spacing();
        }
        return true;
    }

    void Draw_functions(ui::Help_state& state) {
        state.filter.Draw("##search", ImGui::GetFontSize() * 14.0f);
        if (!state.filter.IsActive()) { // A hint in the empty field, like InputTextWithHint
            const ImVec2 field = ImGui::GetItemRectMin();
            ImGui::GetWindowDrawList()->AddText(ImVec2(field.x + ImGui::GetStyle().FramePadding.x, field.y + ImGui::GetStyle().FramePadding.y),
                                                ImGui::GetColorU32(ImGuiCol_TextDisabled), "Search");
        }
        ImGui::SameLine();
        if (ImGui::Button("Open all")) {
            state.open_all = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Close all")) {
            state.open_all = false;
        }
        Dimmed_text("Names work in any case: fac(5) = Fac(5). Click a category to open or close it.");
        ImGui::Spacing();

        bool any_shown = false;
        for (std::size_t category = 0; category < fn::FUNCTION_CATEGORY_NAMES.size(); category++) {
            std::vector<std::vector<std::string_view>> rows;
            for (const fn::Builtin& builtin : fn::Get_builtins()) {
                if (static_cast<std::size_t>(builtin.category) != category) {
                    continue;
                }
                const std::string searched = std::string(builtin.usage) + " " + std::string(builtin.description);
                if (state.filter.PassFilter(searched.c_str())) {
                    rows.push_back({builtin.usage, builtin.description});
                }
            }
            any_shown |= Draw_section(state, fn::FUNCTION_CATEGORY_NAMES[category], rows, 2);
        }
        std::vector<std::vector<std::string_view>> constants;
        for (const fn::Constant& constant : fn::Get_constants()) {
            const std::string searched = std::string(constant.name) + " " + std::string(constant.description);
            if (state.filter.PassFilter(searched.c_str())) {
                constants.push_back({constant.name, constant.shown, constant.description});
            }
        }
        if (Draw_section(state, "Constants", constants, 3)) {
            any_shown = true;
            Dimmed_text(lang::CONSTANTS_NOTE);
        }
        state.open_all.reset();
        if (!any_shown) {
            Dimmed_text("No function or constant matches the search.");
        }
        ImGui::Spacing();
        Dimmed_text(lang::LATER_NOTE);
    }

    ImGuiTabItemFlags Tab_flags(const ui::Help_state& state, ui::Help_page page) {
        return state.select == page ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
    }
}

namespace ui {

    void Draw_help(Help_state& state) {
        if (!ImGui::BeginTabBar("help_tabs")) {
            return;
        }
        if (ImGui::BeginTabItem("Basics", nullptr, Tab_flags(state, Help_page::BASICS))) {
            state.current = Help_page::BASICS;
            Draw_basics();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Functions", nullptr, Tab_flags(state, Help_page::FUNCTIONS))) {
            state.current = Help_page::FUNCTIONS;
            Draw_functions(state);
            ImGui::EndTabItem();
        }
        state.select.reset();
        ImGui::EndTabBar();
    }
}
