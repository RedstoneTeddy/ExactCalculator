#include "help_window.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "../functions/function_help.hpp"
#include "../language/commands.hpp"
#include "colors.hpp"

// "Library-private" functions
namespace {
    constexpr ImGuiTableFlags TABLE_FLAGS = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit;

    const std::array<std::pair<const char*, const char*>, 31> KEYS = {{
        {"Enter", "Calculate the line"},
        {"Tab", "Complete a name or command (a list when several fit: Up, Down, Enter)"},
        {"* + ^ % first", "Typed into an empty line, they start with ans: * 2 is ans * 2"},
        {"Up, Down", "Older inputs"},
        {"Escape", "Clear the input line and the selected lines, or cancel a running calculation"},
        {"Click, drag", "Select older lines (Shift+click: up to this line)"},
        {"Ctrl+C", "Copy the selected lines, or the selected text of the input line"},
        {"Ctrl+V", "Paste into the input line"},
        {"Double-click", "On an older input: use it again. On a result: put it into the input line."},
        {"Right-click", "On a line: copy it, or the selected lines. On a result: all its digits."},
        {"Right-click a tab", "Give the console a name"},
        {"Drag a graph", "Move the visible area"},
        {"Wheel on a graph", "Zoom at the mouse (with Shift only x, with Ctrl only y)"},
        {"Arrows, E, Q", "On a graph: move, zoom (the graph tab must have the keyboard: click it)"},
        {"Mouse on a graph", "The y of every curve. On a mark: the exact zero or crossing."},
        {"Right-click a graph", "On a curve: its tangent. On a mark: calculate it with all digits in the console."},
        {"Drag a 3D graph", "Turn it (with Shift: move the x-y area)"},
        {"Wheel on a 3D graph", "Show more or less of x and y (with Ctrl: a bigger picture)"},
        {"W A S D", "Turn a 3D graph"},
        {"E, Q on a 3D graph", "Show less or more of x and y (with Shift: a bigger or smaller picture)"},
        {"Arrows on a 3D graph", "Move along x (Left, Right) and y (Up, Down); Shift+Up, Down: along z"},
        {"Drop a file", "Load a session file into a tab"},
        {"Ctrl+T", "New console tab"},
        {"Ctrl+W", "Close the tab (console or graph)"},
        {"Ctrl+Shift+T", "Open the last closed tab again"},
        {"Ctrl+Z, Ctrl+Y on a graph", "Undo or redo a change of its functions"},
        {"Ctrl+,", "Settings"},
        {"Ctrl+wheel", "Font size (over a graph: zoom only y, or the 3D picture)"},
        {"F1", "This help"},
        {"F2", "The functions"},
        {"F3", "The variables of the console"},
    }};

    void Dimmed_text(std::string_view text) {
        ImGui::PushStyleColor(ImGuiCol_Text, ui::Colors().note);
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
        if (ImGui::CollapsingHeader(name.c_str())) {
            Draw_table(name.c_str(), rows, columns);
            ImGui::Spacing();
        }
        return true;
    }

    // The longer help of one function, under its row: the paragraphs, then the parameters
    void Draw_function_details(const fn::Function_help& help) {
        ImGui::PushTextWrapPos(0.0f);
        std::string_view details = help.details;
        while (!details.empty()) {
            const std::size_t end = std::min(details.find('\n'), details.size());
            const std::string_view paragraph = details.substr(0, end);
            ImGui::TextUnformatted(paragraph.data(), paragraph.data() + paragraph.size());
            details.remove_prefix(std::min(end + 1, details.size()));
        }
        ImGui::PopTextWrapPos();
        const std::vector<fn::Parameter_help> parameters = fn::Get_all_parameters(help);
        if (!parameters.empty() && ImGui::BeginTable("parameters", 2, ImGuiTableFlags_SizingFixedFit)) {
            for (const fn::Parameter_help& parameter : parameters) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushStyleColor(ImGuiCol_Text, ui::Colors().note);
                ImGui::TextUnformatted(parameter.name.data(), parameter.name.data() + parameter.name.size());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(parameter.description.data(), parameter.description.data() + parameter.description.size());
                ImGui::PopStyleColor();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
    }

    // The functions of one category: a row per function that opens to show its details.
    // "open_found": the search matched only the details, so they are opened to show why the row is there.
    struct Function_row {
        const fn::Builtin* builtin;
        const fn::Function_help* help;
        bool open_found;
    };

    void Draw_function_rows(const std::string& id, const std::vector<Function_row>& rows) {
        if (!ImGui::BeginTable(id.c_str(), 2, TABLE_FLAGS)) {
            return;
        }
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
        for (const Function_row& row : rows) {
            ImGui::PushID(row.builtin->name.data(), row.builtin->name.data() + row.builtin->name.size());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (row.open_found) {
                ImGui::SetNextItemOpen(true);
            }
            const std::string usage(row.builtin->usage);
            const bool open = ImGui::TreeNodeEx("##function", ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_NoTreePushOnOpen,
                                                "%s", usage.c_str());
            ImGui::SetItemTooltip("Click to show the details");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(row.builtin->description.data(), row.builtin->description.data() + row.builtin->description.size());
            ImGui::PopTextWrapPos();
            if (open && row.help != nullptr) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(1);
                Draw_function_details(*row.help);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // Like Draw_section, for the functions
    bool Draw_function_section(const ui::Help_state& state, std::string_view title, const std::vector<Function_row>& rows) {
        if (rows.empty()) {
            return false;
        }
        if (state.filter.IsActive()) {
            ImGui::SetNextItemOpen(true);
        } else if (state.open_all) {
            ImGui::SetNextItemOpen(*state.open_all);
        }
        const std::string name(title);
        if (ImGui::CollapsingHeader(name.c_str())) {
            Draw_function_rows(name, rows);
            ImGui::Spacing();
        }
        return true;
    }

    void Draw_functions(ui::Help_state& state) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        state.filter.DrawWithHint("##search", "Search");
        if (state.was_searching && !state.filter.IsActive() && !state.open_all) {
            state.open_all = false; // The search opened what it found; without it, all closed again
        }
        state.was_searching = state.filter.IsActive();
        ImGui::SameLine();
        if (ImGui::Button("Open all")) {
            state.open_all = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Close all")) {
            state.open_all = false;
        }
        Dimmed_text("Names work in any case: fac(5) = Fac(5). Click a category to open or close it, and a function to see "
                    "its details. While you type a call, a small popup shows its arguments.");
        ImGui::Spacing();

        bool any_shown = false;
        for (std::size_t category = 0; category < fn::FUNCTION_CATEGORY_NAMES.size(); category++) {
            std::vector<Function_row> rows;
            for (const fn::Builtin& builtin : fn::Get_builtins()) {
                if (static_cast<std::size_t>(builtin.category) != category) {
                    continue;
                }
                const fn::Function_help* help = fn::Find_function_help(builtin.name);
                const std::string short_text = std::string(builtin.usage) + " " + std::string(builtin.description);
                const std::string details = help == nullptr ? "" : std::string(help->details);
                const bool short_found = state.filter.PassFilter(short_text.c_str());
                const bool details_found = !details.empty() && state.filter.PassFilter(details.c_str());
                if (short_found || details_found) {
                    rows.push_back({&builtin, help, state.filter.IsActive() && !short_found});
                }
            }
            any_shown |= Draw_function_section(state, fn::FUNCTION_CATEGORY_NAMES[category], rows);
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
