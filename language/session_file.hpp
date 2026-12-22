#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "../data_classes/data_console.hpp"
#include "../data_classes/data_graph.hpp"
#include "../data_classes/data_language.hpp"
#include "../data_classes/data_settings.hpp"
#include "evaluator.hpp"

// Session files: /save and /load (docs/PLAN.md, section 9)

namespace lang {

    constexpr int SESSION_FILE_VERSION = 1;

    // Everything of a console tab that a session file keeps
    struct Session_state {
        Variables variables;                       // Values, functions and ans
        std::string last_input;                    // So /why still works after loading
        std::vector<dLanguage::Loss> last_losses;
        dSettings::Session_settings settings;      // Only the own settings of the tab, not the defaults
        std::vector<dConsole::Line> lines;         // What the console showed
        std::vector<std::string> inputs;           // For the up and down keys
        std::string name;                          // The name the user gave the tab, or empty
        std::vector<dGraph::Graph> graphs = {};    // Its graph tabs: functions, colors and the visible area
    };

    // JSON. Values keep every digit and their exact flag; functions are saved as their text.
    std::string Session_to_json(const Session_state& state);

    // Throws std::runtime_error when the text is no session file at all. A broken part (one variable, one
    // function, one setting) is left out, and "problems" says which; the rest is loaded.
    Session_state Session_from_json(std::string_view text, std::vector<std::string>& problems);

    // Where "/save name" writes: "test" -> <folder>/test.json, "old/a.json" -> <folder>/old/a.json.
    // A full path ("C:/x/test", "/home/x/test") is used as it is. ".json" is added when there is no extension.
    std::filesystem::path Get_session_path(const std::filesystem::path& folder, std::string_view name);

    // The names of the session files in the folder (without ".json"), sorted. Empty if the folder is missing.
    std::vector<std::string> List_session_files(const std::filesystem::path& folder);
}
