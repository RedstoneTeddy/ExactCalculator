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

    // A curve with a parameter t is written like a point: "(Cos(t), Sin(t))", also without "()". Its two parts, and where each starts
    // in the text. Nothing for anything else, like a function of x (that has no "," outside of calls and lists).
    struct Curve_parts {
        std::string_view x;
        std::size_t x_start = 0;
        std::string_view y;
        std::size_t y_start = 0;
    };
    std::optional<Curve_parts> Split_curve(std::string_view text);

    // The parts of any point, "(Cos(t), Sin(t), t/5)": the text of each part and where it starts. The "()" can be
    // left out: "[1, 2, 3], [2, 4, 5]" are the points of two lists. Nothing when the text is no point with at least
    // two parts.
    struct Point_part {
        std::string_view text;
        std::size_t start = 0;
    };
    std::optional<std::vector<Point_part>> Split_point(std::string_view text);

    // The trees of a function in a graph. 2D: "y" for a function of x, "x" and "y" for a curve (x(t), y(t)).
    // 3D ("three_d"): "z" for a surface z = f(x, y), "x", "y" and "z" for a curve (x(t), y(t), z(t)) or a parametric
    // surface (x(u, v), y(u, v), z(u, v)): a point of three parts that uses u or v. Throws a
    // Language_error with its place in the whole text, also for a point with the wrong number of parts. A definition
    // (f(x) := ...) is parsed, the caller rejects it.
    struct Graph_trees {
        std::shared_ptr<const dLanguage::Node> x; // Only for a curve
        std::shared_ptr<const dLanguage::Node> y; // 2D, and the y of a curve in 3D
        std::shared_ptr<const dLanguage::Node> z; // Only in 3D
        bool Is_curve() const { return this->x != nullptr; }
        bool Is_space_curve() const { return this->x != nullptr && this->z != nullptr && !this->Is_parametric_surface(); }
        // Three parts that read u or v (not as the variable of a Sum or Integral), but not t: a point that reads t
        // is a curve, its u and v are variables of the console
        bool Is_parametric_surface() const;
        bool Has_definition() const;
    };
    Graph_trees Parse_graph_function(std::string_view text, bool three_d = false);
    // Whether the text of a 3D function is a parametric surface. False for a text with an error.
    bool Is_parametric_surface_text(std::string_view text);
    inline const std::string SURFACE_U = "u";
    inline const std::string SURFACE_V = "v";
    inline const std::string CURVE_T = "t";

    // A part of a function of a graph: its tree, and where its text starts in the whole text (its spans start there)
    struct Graph_part {
        const dLanguage::Node* tree = nullptr;
        std::size_t start = 0;
    };
    // The error of the first name (from the left) that a function of a graph reads but nothing defines, marked in
    // "text": "\"w\" is not defined" and "hint" behind it. Defined are "graph_names" (x, t, u ...), the variables and
    // functions of the console, ans, constants, built-in functions, and names the function binds itself (the k of
    // Sum(k=1, 10, k^2)). "" when every name has a value. Without it, such a function shows no point and no word why.
    std::string Undefined_name_error(std::string_view text, const std::vector<Graph_part>& parts, const Variables& variables,
                                     const std::vector<std::string>& graph_names, std::string_view hint = "");
    // Behind the error of a parametric surface, whose w was probably meant to be u or v
    constexpr std::string_view PARAMETRIC_HINT = ". A parametric surface uses u and v, define other names in the console first";
    // Behind the error of a curve in 3D that reads u or v: (Cos(t)*Sin(u), ...) was probably meant to be a surface
    constexpr std::string_view CURVE_UV_HINT = ". A curve uses t; for a surface use u and v instead of t";
    // Which of "candidates" the parts read (not as the variable of a Sum or Integral), in the order of "candidates"
    std::vector<std::string> Read_names(const std::vector<Graph_part>& parts, const std::vector<std::string>& candidates);

    enum class Relation_kind { EQUAL, LESS, LESS_EQUAL, GREATER, GREATER_EQUAL };

    struct Relation {
        std::string left;
        std::size_t left_start = 0;  // Where it starts in the text
        std::string right;
        std::size_t right_start = 0;
        Relation_kind kind = Relation_kind::EQUAL;

        // "y = f(x)": an ordinary function of x after all (its right side)
        bool Is_function_of_x() const;
        // "z = f(x, y)" in a 3D graph: an ordinary surface after all (its right side). Other equations in 3D are
        // implicit surfaces, like x^2 + y^2 + z^2 = 1 (section 8.9).
        bool Is_function_of_xy() const;
        // The text of the surface whose zeros are the curve: "(left) - (right)"
        std::string Difference() const;
    };

    // A function of a graph that is a relation (docs/PLAN.md, sections 8.5 and 8.9): exactly one =, ==, <, <=, > or >= outside of all brackets, with
    // something on both sides. Nothing for other texts, and for a text the tokenizer refuses.
    std::optional<Relation> Split_relation(std::string_view text);
    // The error of each side, marked in the whole text, or "". In 3D ("three_d") also for <, <=, > and >=: only
    // equations are drawn there.
    // With "variables" also a name that nothing defines (Undefined_name_error): x and y are defined, and z in 3D.
    std::string Relation_error(std::string_view text, const Relation& relation, bool three_d = false, const Variables* variables = nullptr);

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
