#include "console.hpp"

#include <format>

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
}

namespace lang {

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
            Command_context context{this->session, this->settings, defaults};
            Command_result result = Run_command(line, context);
            if (result.clear_console) {
                this->lines.clear();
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
        if (result->evaluation) {
            this->session.Commit(result->input, *result->evaluation);
            const bool exact = result->evaluation->value.Is_exact();
            this->Add_line(exact ? dConsole::Line_kind::RESULT : dConsole::Line_kind::ROUNDED, std::move(result->result_text));
        } else if (result->error_span) {
            this->Add_line(dConsole::Line_kind::ERROR, Make_mark_line(result->input, *result->error_span, result->error));
        } else {
            this->Add_line(dConsole::Line_kind::ERROR, result->error);
        }
        if (result->seconds >= SHOW_TIME_AFTER_SECONDS) {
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
