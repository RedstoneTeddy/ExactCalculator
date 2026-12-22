#include "console.hpp"

#include <algorithm>
#include <format>
#include <span>
#include <string_view>
#include <utility>

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "../utilities/file_handler.hpp"
#include "commands.hpp"
#include "language_error.hpp"
#include "settings.hpp"

// "Library-private" functions
namespace {
    // A calculation that takes longer than this also shows how long it took
    constexpr double SHOW_TIME_AFTER_SECONDS = 1.0;

    std::string Trim(const std::string& text) {
        const std::size_t start = text.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) {
            return "";
        }
        const std::size_t end = text.find_last_not_of(" \t\r\n");
        return text.substr(start, end - start + 1);
    }

    // "Defined f(x)", "Changed f(x)", with what it replaces or hides
    std::string Describe_definition(const lang::User_function& function, const lang::Variables& before) {
        const std::string& name = function.Get_name();
        std::string text = (before.functions.contains(name) ? "Changed " : "Defined ") + function.Get_head();
        if (before.values.contains(name)) {
            text += " (the variable " + name + " is deleted)";
        }
        if (const fn::Builtin* builtin = fn::Find_builtin(name)) {
            text += " (it hides the built-in " + std::string(builtin->name) + ")";
        } else if (const fn::Constant* constant = fn::Find_constant(name)) {
            text += " (it hides the constant " + std::string(constant->name) + ")";
        }
        return text;
    }
}

namespace lang {

    std::string Lines_to_text(std::span<const dConsole::Line> lines, std::size_t first, std::size_t last) {
        if (first > last) {
            std::swap(first, last);
        }
        if (first >= lines.size()) {
            return "";
        }
        last = std::min(last, lines.size() - 1);
        if (first == last) {
            return lines[first].text;
        }
        std::string text;
        for (std::size_t i = first; i <= last; i++) {
            text += (i == first ? "" : "\n") + std::string(lines[i].kind == dConsole::Line_kind::INPUT ? "> " : "  ") + lines[i].text;
        }
        return text;
    }

    std::filesystem::path Get_default_sessions_folder() {
        return util::Get_program_folder() / "sessions";
    }

    void Console::Set_name(std::string_view new_name) {
        std::string trimmed = Trim(std::string(new_name));
        if (trimmed.size() > MAX_TAB_NAME_LENGTH) {
            std::size_t end = MAX_TAB_NAME_LENGTH;
            while (end > 0 && (static_cast<unsigned char>(trimmed[end]) & 0xC0) == 0x80) {
                end--; // Not inside a character that has several bytes
            }
            trimmed = Trim(trimmed.substr(0, end));
        }
        this->name = std::move(trimmed);
    }

    dGraph::Graph* Console::Find_graph(int id) {
        const auto found = std::ranges::find(this->graphs, id, &dGraph::Graph::id);
        return found == this->graphs.end() ? nullptr : &*found;
    }

    int Console::Add_graph(std::vector<dGraph::Function> functions) {
        dGraph::Graph graph;
        graph.id = this->next_graph_id++;
        graph.functions = std::move(functions);
        this->graphs.push_back(std::move(graph));
        return this->graphs.back().id;
    }

    void Console::Remove_graph(int id) {
        std::erase_if(this->graphs, [&](const dGraph::Graph& graph) { return graph.id == id; });
    }

    bool Console::Is_empty() const {
        const Variables& variables = this->session.Get_variables();
        return this->lines.empty() && variables.values.empty() && variables.functions.empty() && !variables.ans && this->graphs.empty();
    }

    std::string Format_duration(double seconds) {
        if (seconds < 0.01) {
            return std::format("{:.3f} ms", seconds * 1000.0);
        }
        if (seconds < 1.0) {
            return std::format("{:.1f} ms", seconds * 1000.0);
        }
        if (seconds < 100.0) {
            return std::format("{:.2f} s", seconds);
        }
        return std::format("{:.0f} s", seconds);
    }

    bool Console::Submit(const std::string& input, const dSettings::Calculation_settings& defaults) {
        if (this->worker.Is_busy()) {
            return false;
        }
        const std::string line = Trim(input);
        if (line.empty()) {
            return true;
        }
        if (this->inputs.empty() || this->inputs.back() != line) {
            this->inputs.push_back(line);
        }
        this->Add_line(dConsole::Line_kind::INPUT, line);

        if (line.starts_with('/')) {
            // Without the line of this command: a saved file should not end with "> /save"
            const std::span<const dConsole::Line> before(this->lines.data(), this->lines.size() - 1);
            Command_context context{this->session, this->settings, defaults, before, this->inputs, &this->file, this->sessions_folder,
                                    &this->name, this->graphs};
            Command_result result = Run_command(line, context);
            if (result.clear_console) {
                this->lines.clear();
            }
            if (result.loaded_lines) {
                // The loaded lines, then this command and what it says
                dConsole::Line command_line = std::move(this->lines.back());
                this->lines = std::move(*result.loaded_lines);
                this->lines.push_back(std::move(command_line));
            }
            if (result.loaded_graphs) {
                this->graphs.clear();
                for (dGraph::Graph& graph : *result.loaded_graphs) {
                    const int id = this->Add_graph(std::move(graph.functions));
                    this->Find_graph(id)->view = graph.view;
                }
            }
            if (result.new_graph) {
                this->Add_graph(std::move(*result.new_graph));
            }
            if (result.loaded_inputs) {
                this->inputs = std::move(*result.loaded_inputs);
                this->inputs.push_back(line);
            }
            this->exit_requested = this->exit_requested || result.exit;
            for (dConsole::Line& output : result.lines) {
                this->lines.push_back(std::move(output));
            }
            this->Limit_lines();
            return true;
        }
        this->worker.Start(line, this->session.Get_variables_snapshot(), this->session.Get_random(),
                           Get_effective_settings(defaults, this->settings));
        return true;
    }

    void Console::Update() {
        std::optional<Job_result> result = this->worker.Take_result();
        if (!result) {
            return;
        }
        const bool show_time = result->evaluation && result->settings.show_time;
        if (result->evaluation && result->evaluation->defined) {
            const std::string text = Describe_definition(*result->evaluation->defined, this->session.Get_variables());
            this->session.Commit(result->input, *result->evaluation);
            this->Add_line(dConsole::Line_kind::INFO, text);
        } else if (result->evaluation) {
            this->session.Commit(result->input, *result->evaluation);
            const bool exact = result->evaluation->value.Is_exact();
            this->Add_line(exact ? dConsole::Line_kind::RESULT : dConsole::Line_kind::ROUNDED, std::move(result->result_text));
            if (show_time) {
                this->lines.back().note = "(" + Format_duration(result->calculation_seconds) + ")";
            }
        } else if (result->error_span) {
            this->Add_line(dConsole::Line_kind::ERROR, Make_mark_line(result->input, *result->error_span, result->error));
            this->Add_text_lines(dConsole::Line_kind::ERROR, result->error_detail);
        } else {
            this->Add_line(dConsole::Line_kind::ERROR, result->error);
        }
        if (!show_time && result->seconds >= SHOW_TIME_AFTER_SECONDS) {
            this->Add_line(dConsole::Line_kind::INFO, std::format("(took {:.1f} s)", result->seconds));
        }
    }

    void Console::Cancel() {
        if (!this->worker.Is_busy()) {
            return;
        }
        this->worker.Cancel();
        this->Add_line(dConsole::Line_kind::ERROR, "Cancelled");
    }

    bool Console::Wait(std::chrono::milliseconds timeout) {
        const bool done = this->worker.Wait(timeout);
        this->Update();
        return done;
    }

    void Console::Add_text_lines(dConsole::Line_kind kind, std::string_view text) {
        std::size_t start = 0;
        while (start < text.size()) {
            const std::size_t end = std::min(text.find('\n', start), text.size());
            this->Add_line(kind, std::string(text.substr(start, end - start)));
            start = end + 1;
        }
    }

    void Console::Add_line(dConsole::Line_kind kind, std::string text) {
        this->lines.push_back(dConsole::Line{kind, std::move(text)});
        this->Limit_lines();
    }

    void Console::Limit_lines() {
        if (this->lines.size() > MAX_CONSOLE_LINES) {
            // Remove a tenth at once, so this does not move all lines for every new one
            const std::size_t remove = this->lines.size() - MAX_CONSOLE_LINES + MAX_CONSOLE_LINES / 10;
            this->lines.erase(this->lines.begin(), this->lines.begin() + static_cast<std::ptrdiff_t>(remove));
        }
    }
}
