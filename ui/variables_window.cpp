#include "variables_window.hpp"

#include <string>

#include "imgui/imgui.h"

#include "../language/settings.hpp"
#include "colors.hpp"

namespace ui {

    void Variables_window::Draw(Console_tab* tab, const dSettings::Calculation_settings& defaults, bool& open) {
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26.0f, ImGui::GetFontSize() * 24.0f), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Variables###variables", &open)) {
            ImGui::End();
            return;
        }
        if (tab == nullptr) {
            ImGui::TextDisabled("No console is open.");
            ImGui::End();
            return;
        }
        const lang::Console& console = tab->Get_console();
        const std::shared_ptr<const lang::Variables> variables = console.Get_session().Get_variables_snapshot();
        const dNumber::Output_settings output = lang::Get_effective_settings(defaults, console.Get_settings()).output;
        if (variables != this->shown_variables || output != this->shown_output) {
            this->rows = lang::Get_variable_rows(*variables, output);
            this->shown_variables = variables; // Kept alive here, so a new copy never has the same address
            this->shown_output = output;
        }

        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("In %s. A click puts the name into the input line.", tab->Get_title().c_str());
        ImGui::PopStyleColor();
        if (this->rows.empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled("No variables yet. Try x = 5 or f(x) := x^2");
            ImGui::End();
            return;
        }
        const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable
                                      | ImGuiTableFlags_ScrollY;
        if (ImGui::BeginTable("variables", 2, flags)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();
            for (std::size_t i = 0; i < this->rows.size(); i++) {
                const lang::Variable_row& row = this->rows[i];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushID(static_cast<int>(i));
                const bool function = row.kind == lang::Completion_kind::USER_FUNCTION;
                if (function) {
                    ImGui::PushStyleColor(ImGuiCol_Text, Colors().builtin);
                }
                if (ImGui::Selectable(row.name.c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) {
                    tab->Insert_in_input(row.insert);
                    tab->Focus();
                }
                if (function) {
                    ImGui::PopStyleColor();
                }
                ImGui::SetItemTooltip("Click: put \"%s\" into the input line", row.insert.c_str());
                ImGui::PopID();
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(row.value.c_str());
            }
            ImGui::EndTable();
        }
        ImGui::End();
    }
}
