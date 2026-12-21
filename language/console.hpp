#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "../data_classes/data_console.hpp"
#include "../data_classes/data_settings.hpp"
#include "session.hpp"
#include "worker.hpp"

namespace lang {

    // Older lines are removed beyond this, so a long session does not make every frame slow
    constexpr std::size_t MAX_CONSOLE_LINES = 20000;

    // Everything of one console tab without the window: the session, its own settings, the lines it shows,
    // the inputs for the up and down keys, and the worker thread.
    class Console {
    public:
        // A line from the input field. A command runs at once, a calculation starts in the worker thread.
        // Returns false and does nothing while a calculation runs.
        bool Submit(const std::string& input, const dSettings::Calculation_settings& defaults);
        // Shows the result of a finished calculation. Call it often (every frame).
        void Update();
        bool Is_busy() const { return this->worker.Is_busy(); }
        double Get_running_seconds() const { return this->worker.Get_running_seconds(); }
        void Cancel();
        // Waits until the calculation is done and shows it. For tests; the window never waits.
        bool Wait(std::chrono::milliseconds timeout);

        const std::vector<dConsole::Line>& Get_lines() const { return this->lines; }
        void Clear() { this->lines.clear(); }
        const std::vector<std::string>& Get_inputs() const { return this->inputs; } // Oldest first

        dSettings::Session_settings& Get_settings() { return this->settings; }
        const dSettings::Session_settings& Get_settings() const { return this->settings; }
        const Session& Get_session() const { return this->session; }

        bool Wants_to_exit() const { return this->exit_requested; } // After /exit

    private:
        Session session;
        dSettings::Session_settings settings;
        Worker worker;
        std::vector<dConsole::Line> lines;
        std::vector<std::string> inputs;
        bool exit_requested = false;

        void Add_line(dConsole::Line_kind kind, std::string text);
        void Limit_lines();
    };
}
