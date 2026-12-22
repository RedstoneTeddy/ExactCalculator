#pragma once

#include <chrono>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "../data_classes/data_console.hpp"
#include "../data_classes/data_graph.hpp"
#include "../data_classes/data_settings.hpp"
#include "session.hpp"
#include "worker.hpp"

namespace lang {

    // Older lines are removed beyond this, so a long session does not make every frame slow
    constexpr std::size_t MAX_CONSOLE_LINES = 20000;
    // The name of a tab is cut after this many bytes (never inside a UTF-8 character)
    constexpr std::size_t MAX_TAB_NAME_LENGTH = 60;

    // "0.052 ms", "12.3 ms", "2.50 s", "125 s"
    std::string Format_duration(double seconds);

    // The lines "first" to "last" (both included, in any order) for the clipboard. One line: only its text, so an
    // input can be pasted into the input field. Several lines: as on the screen, "> " before an input and two spaces
    // before the rest, so the "^" marks stay under the input. The notes (the time) are left out.
    std::string Lines_to_text(std::span<const dConsole::Line> lines, std::size_t first, std::size_t last);

    // "sessions" next to the program: where "/save name" writes
    std::filesystem::path Get_default_sessions_folder();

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

        // The name the user gave the tab (right-click on it), or empty. It is saved with /save and comes back with
        // /load. Set_name removes spaces at both ends and cuts it after MAX_TAB_NAME_LENGTH; "" takes it away.
        const std::string& Get_name() const { return this->name; }
        void Set_name(std::string_view new_name);

        // The graphs of this tab (/graph). The window shows a graph tab for each one and changes it there.
        // They are saved with /save; /load replaces them (with new ids).
        const std::vector<dGraph::Graph>& Get_graphs() const { return this->graphs; }
        dGraph::Graph* Find_graph(int id); // Null if there is none (any more)
        int Add_graph(std::vector<dGraph::Function> functions); // Returns its id
        void Remove_graph(int id);

        // /save and /load. The file is empty until the tab was saved or loaded once.
        const std::filesystem::path& Get_file() const { return this->file; }
        const std::filesystem::path& Get_sessions_folder() const { return this->sessions_folder; }
        void Set_sessions_folder(std::filesystem::path folder) { this->sessions_folder = std::move(folder); }
        // Nothing to lose: no lines and no variables. The menu loads into such a tab instead of opening a new one.
        bool Is_empty() const;

    private:
        Session session;
        dSettings::Session_settings settings;
        Worker worker;
        std::vector<dConsole::Line> lines;
        std::vector<std::string> inputs;
        bool exit_requested = false;
        std::filesystem::path file;
        std::string name;
        std::vector<dGraph::Graph> graphs;
        int next_graph_id = 1;
        std::filesystem::path sessions_folder = Get_default_sessions_folder();

        void Add_line(dConsole::Line_kind kind, std::string text);
        void Add_text_lines(dConsole::Line_kind kind, std::string_view text); // One line for each "\n" part; nothing for ""
        void Limit_lines();
    };
}
