#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "../data_classes/data_console.hpp"
#include "../data_classes/data_graph.hpp"
#include "../data_classes/data_settings.hpp"
#include "session.hpp"

namespace lang {

    // What a command may read and change
    struct Command_context {
        Session& session;
        dSettings::Session_settings& session_settings;
        const dSettings::Calculation_settings& defaults;
        // For /save and /load. Without a file, they give an error.
        std::span<const dConsole::Line> lines = {};      // The console lines before this command
        std::span<const std::string> inputs = {};        // The older inputs, with this command
        std::filesystem::path* file = nullptr;           // The session file of the tab; empty when it has none
        std::filesystem::path sessions_folder = {};      // Where "/save name" writes
        std::string* tab_name = nullptr;                 // The name the user gave the tab: saved, and set by /load
        std::span<const dGraph::Graph> graphs = {};      // The graphs of the tab, for /save
    };

    struct Command_result {
        std::vector<dConsole::Line> lines;
        bool clear_console = false; // /clear
        bool exit = false;          // /exit
        bool saved_or_loaded = false; // A /save or /load that worked: the tab has no unsaved changes now
        bool undo = false;            // /undo: the console brings back what it kept
        // /load: these replace the console lines before the command and the older inputs
        std::optional<std::vector<dConsole::Line>> loaded_lines = {};
        std::optional<std::vector<std::string>> loaded_inputs = {};
        std::optional<std::vector<dGraph::Graph>> loaded_graphs = {}; // /load: these replace the graphs of the tab
        std::optional<std::vector<dGraph::Function>> new_graph = {};  // /graph: a new graph with these functions
        bool new_graph_3d = false;                                    // /graph3d: new_graph is a 3D graph
    };

    // "x^2; Sin(x)" -> {"x^2", "Sin(x)"}: split at ";", without spaces at both ends and without empty parts
    std::vector<std::string> Split_functions(std::string_view text);

    // A curve with a parameter t is written like a point: "(Cos(t), Sin(t))". Its two parts, and where each starts
    // in the text. Nothing for anything else, like a function of x (that has no "," outside of calls and lists).
    struct Curve_parts {
        std::string_view x;
        std::size_t x_start = 0;
        std::string_view y;
        std::size_t y_start = 0;
    };
    std::optional<Curve_parts> Split_curve(std::string_view text);

    // The parts of any point, "(Cos(t), Sin(t), t/5)": the text of each part and where it starts. Nothing when the
    // text is no point with at least two parts.
    struct Point_part {
        std::string_view text;
        std::size_t start = 0;
    };
    std::optional<std::vector<Point_part>> Split_point(std::string_view text);

    // The trees of a function in a graph. 2D: "y" for a function of x, "x" and "y" for a curve (x(t), y(t)).
    // 3D ("three_d"): "z" for a surface z = f(x, y), "x", "y" and "z" for a curve (x(t), y(t), z(t)). Throws a
    // Language_error with its place in the whole text, also for a point with the wrong number of parts. A definition
    // (f(x) := ...) is parsed, the caller rejects it.
    struct Graph_trees {
        std::shared_ptr<const dLanguage::Node> x; // Only for a curve
        std::shared_ptr<const dLanguage::Node> y; // 2D, and the y of a curve in 3D
        std::shared_ptr<const dLanguage::Node> z; // Only in 3D
        bool Is_curve() const { return this->x != nullptr; }
        bool Is_space_curve() const { return this->x != nullptr && this->z != nullptr; }
        bool Has_definition() const;
    };
    Graph_trees Parse_graph_function(std::string_view text, bool three_d = false);

    // "/graph", "/graph3d" or "/graph3" (any case): the commands whose arguments are functions to calculate
    bool Is_graph_command(std::string_view name);

    // A line that starts with "/": "/func Round", "/why", ... Never throws; errors are ERROR lines.
    Command_result Run_command(std::string_view line, Command_context& context);

    // "/clear", "/reset" or "/delete" for a line with one of these commands (also "/del x"), so the console can keep
    // what it takes away for /undo. Nothing for other lines.
    std::optional<std::string> Get_undoable_command(std::string_view line);

    // The help: /help (commands), /syntax (what you can type) and /func (functions by category).
    // The Help window shows the same, from the lists below.
    std::string Get_help_text();
    std::string Get_syntax_text();
    std::string Get_functions_text();
    // "/func Round": the forms, the details and the parameters of a built-in function, or a constant.
    // Nothing for another name.
    std::optional<std::string> Get_function_details(std::string_view name);

    struct Command_help {
        std::string usage;       // "/func [name]", "/vars (/get_all)"
        std::string description;
    };
    std::vector<Command_help> Get_command_help();

    struct Syntax_help {
        std::string what;        // "Operators"
        std::string example;     // "+ - * / % ^"
        std::string note;        // "2^3^2 = 2^9, ..."
    };
    std::vector<Syntax_help> Get_syntax_help();

    constexpr std::string_view SETTINGS_NOTE = "Change the settings in the settings window (Ctrl+,): \"Default\" for all tabs, "
                                               "or the tab of one console for only that console.";
    constexpr std::string_view RESULT_NOTE = "\"=\" means exact, \"\xE2\x89\x88\" means rounded (see /why). "
                                             "\"\xE2\x80\xA6\" means more digits follow.";
    constexpr std::string_view CONSTANTS_NOTE = "Pi works in any case. E, G, C and U only as capitals, so e, g, c and u "
                                                "stay free for variables. A variable with the same name hides a constant.";
}
