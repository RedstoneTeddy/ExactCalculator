#include "test_tools.hpp"

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "../language/console.hpp"
#include "../language/input_help.hpp"
#include "../language/open_tabs.hpp"
#include "../language/session.hpp"
#include "../language/session_file.hpp"
#include "../language/settings.hpp"
#include "../number/number_text.hpp"

// Tests for the helpers of the user interface: all digits of a result, inserting results, ans for an operator, ...

// "Library-private" functions
namespace {
    using dConsole::Line_kind;
    constexpr auto TIMEOUT = std::chrono::seconds(20); // Only reached when something is broken
    const std::string THIN = num::GROUP_SPACE;
    const std::string ELLIPSIS = num::ELLIPSIS;

    // Runs one line and returns its last line
    dConsole::Line Last_line(lang::Console& console, const std::string& input, const dSettings::Calculation_settings& defaults) {
        Check("Submit " + input, console.Submit(input, defaults));
        Check("Done in time: " + input, console.Wait(TIMEOUT));
        return console.Get_lines().back();
    }

    void Test_all_digits() {
        lang::Console console;
        dSettings::Calculation_settings defaults;
        defaults.significant_digits = 20;

        const dConsole::Line third = Last_line(console, "1/3", defaults);
        Check_text("Shown", third.text, "= 0.3333333333" + ELLIPSIS + " (1/3)");
        Check_text("All digits", third.full_text, "= 0.33333333333333333333" + ELLIPSIS + " (1/3)");
        Check_text("Copied exactly", third.copy_text, "1/3");

        const dConsole::Line rounded = Last_line(console, "E", defaults);
        Check_text("Rounded: N digits", rounded.full_text, "\xE2\x89\x88 2.7182818284590452354" + ELLIPSIS);
        Check_text("Rounded copy", rounded.copy_text, "2.7182818284590452354");

        const dConsole::Line root = Last_line(console, "Sqrt(8)", defaults);
        Check_text("Exact form: shown", root.text, "= 2.828427125" + ELLIPSIS + " (2*Sqrt(2))");
        Check_text("Exact form: N digits", root.full_text, "= 2.8284271247461900976" + ELLIPSIS + " (2*Sqrt(2))");
        Check_text("Exact form: copied as the form", root.copy_text, "2*Sqrt(2)");

        const dConsole::Line seven = Last_line(console, "7", defaults);
        Check_text("Nothing more to show", seven.full_text, "");
        Check_text("Copy of a short one", seven.copy_text, "7");
        Check_text("A list", Last_line(console, "[1/3, -2]", defaults).copy_text, "[1/3, -2]");
        const dConsole::Line defined = Last_line(console, "f(x) := x", defaults);
        Check("A definition has no value", defined.copy_text.empty() && defined.full_text.empty());
        Check("An error has no value", Last_line(console, "1/0", defaults).copy_text.empty());

        // What is shown: the full text after "Show all digits"
        dConsole::Line shown = third;
        Check_text("Short at first", shown.Shown_text(), third.text);
        shown.show_full = true;
        Check_text("All digits when asked", shown.Shown_text(), third.full_text);
        shown.full_text.clear();
        Check_text("Nothing more: the short text", shown.Shown_text(), third.text);
    }

    void Test_digit_groups_in_the_console() {
        lang::Console console;
        dSettings::Calculation_settings defaults;
        defaults.output.group_digits = true;
        const dConsole::Line big = Last_line(console, "123456 * 10", defaults);
        Check_text("Grouped", big.text, "= 1" + THIN + "234" + THIN + "560");
        Check_text("Copy without groups", big.copy_text, "1234560");
        const std::vector<dConsole::Line>& lines = console.Get_lines();
        Check_text("Copying a line takes the groups out", lang::Lines_to_text(lines, lines.size() - 1, lines.size() - 1), "= 1234560");
        Check_text("Several lines too", lang::Lines_to_text(lines, lines.size() - 2, lines.size() - 1), "> 123456 * 10\n  = 1234560");

        // A setting of the tab, and in settings.json
        dSettings::Session_settings own;
        own.group_digits = false;
        Check("Own value wins", !lang::Get_effective_settings(defaults, own).output.group_digits);
        own.group_digits.reset();
        Check("Default", lang::Get_effective_settings(defaults, own).output.group_digits);
        dSettings::App_settings app;
        app.defaults.output.group_digits = true;
        std::vector<std::string> problems;
        Check("In settings.json", lang::App_settings_from_json(lang::App_settings_to_json(app), problems).defaults.output.group_digits);
        Check("No problems", problems.empty());
    }

    void Test_all_digits_in_files() {
        lang::Session_state state;
        dConsole::Line line{Line_kind::ROUNDED, "\xE2\x89\x88 1.414" + ELLIPSIS};
        line.full_text = "\xE2\x89\x88 1.41421356" + ELLIPSIS;
        line.copy_text = "1.41421356";
        line.show_full = true; // Only on the screen: not saved
        state.lines.push_back(line);
        state.lines.push_back(dConsole::Line{Line_kind::RESULT, "= 2"});
        state.settings.group_digits = true;
        std::vector<std::string> problems;
        const lang::Session_state loaded = lang::Session_from_json(lang::Session_to_json(state), problems);
        Check("No problems", problems.empty());
        Check_text("Full text kept", loaded.lines.at(0).full_text, line.full_text);
        Check_text("Copy text kept", loaded.lines.at(0).copy_text, "1.41421356");
        Check("Shown short again", !loaded.lines.at(0).show_full);
        Check("Nothing for a line without", loaded.lines.at(1).full_text.empty() && loaded.lines.at(1).copy_text.empty());
        Check("Own setting kept", loaded.settings.group_digits == std::optional<bool>(true));
    }

    void Test_insert_text() {
        Check_text("A whole number as it is", lang::Text_for_insert("42"), "42");
        Check_text("A decimal as it is", lang::Text_for_insert("1.4142"), "1.4142");
        Check_text("Scientific as it is", lang::Text_for_insert("1.5e+30"), "1.5e+30");
        Check_text("A fraction in brackets", lang::Text_for_insert("1/3"), "(1/3)");
        Check_text("A negative number in brackets", lang::Text_for_insert("-2"), "(-2)");
        Check_text("A list as it is", lang::Text_for_insert("[1/3, -2]"), "[1/3, -2]");
        Check_text("Nothing", lang::Text_for_insert(""), "");
    }

    void Test_ans_for_an_operator() {
        Check("* at the start", lang::Should_insert_ans("", '*', true));
        Check("All of them", lang::Should_insert_ans("", '^', true) && lang::Should_insert_ans("", '+', true)
                             && lang::Should_insert_ans("", '%', true));
        Check("Not /: that is a command", !lang::Should_insert_ans("", '/', true));
        Check("Not -: that is a negative number", !lang::Should_insert_ans("", '-', true));
        Check("Not without ans", !lang::Should_insert_ans("", '*', false));
        Check("Not in the middle", !lang::Should_insert_ans("2", '*', true));
        Check("Only spaces count as empty", lang::Should_insert_ans("  ", '*', true));
        Check("Not for other letters", !lang::Should_insert_ans("", 'a', true) && !lang::Should_insert_ans("", '(', true));
    }
}

namespace {
    // The candidates as "Sqrt( Sum( ..." and the part they replace as [start, end)
    std::string Candidates(std::string_view input, std::size_t cursor, const lang::Variables& variables) {
        const std::optional<lang::Completion_result> result = lang::Get_completions(input, cursor, variables);
        if (!result) {
            return "none";
        }
        std::string text = "[" + std::to_string(result->start) + "," + std::to_string(result->end) + ")";
        for (const lang::Completion& item : result->items) {
            text += " " + item.text;
        }
        return text;
    }

    void Test_completion() {
        lang::Session session(1);
        session.Calculate("sum_of_all = 5", dNumber::Precision{});
        session.Calculate("square(t) := t^2", dNumber::Precision{});
        session.Calculate("7", dNumber::Precision{});
        const lang::Variables& variables = session.Get_variables();
        const lang::Variables none;

        Check_text("Built-ins in any case", Candidates("sq", 2, none), "[0,2) Sqrt(");
        Check_text("Own names first, then built-ins", Candidates("1 + su", 6, variables), "[4,6) sum_of_all Sum(");
        Check_text("Own functions get a bracket", Candidates("squ", 3, variables), "[0,3) square(");
        Check_text("Constants without bracket", Candidates("P", 1, none), "[0,1) Perm( Phi( Prod( Pi");
        Check_text("E only as a capital", Candidates("e", 1, none), "[0,1) Exp(");
        Check_text("ans", Candidates("an", 2, variables), "[0,2) ans");
        Check_text("No ans without a result", Candidates("an", 2, none), "none");
        Check_text("The whole word at the cursor", Candidates("Sqr + 1", 2, none), "[0,3) Sqrt(");
        Check_text("Nothing after a digit", Candidates("2e", 2, none), "none");
        Check_text("Nothing without a word", Candidates("2 + ", 4, none), "none");
        Check_text("Nothing unknown", Candidates("xyz", 3, none), "none");
        Check_text("Commands", Candidates("/sa", 3, none), "[0,3) /save ");
        Check_text("All commands with /", Candidates("/", 1, none).substr(0, 18), "[0,1) /clear /dele");
        Check_text("Commands without arguments get no space", Candidates("/wh", 3, none), "[0,3) /why");
        Check_text("The functions of /graph", Candidates("/graph Si", 9, none), "[7,9) Sign( Sin( Sinh(");
        Check_text("Not in other commands", Candidates("/load Si", 8, none), "none");

        // Using one: the word is replaced, the cursor goes behind it
        const lang::Completion_result result = *lang::Get_completions("1 + sq(2", 6, none);
        const lang::Completed done = lang::Apply_completion("1 + sq(2", result, 0);
        Check_text("No second bracket", done.text, "1 + Sqrt(2");
        Check_equal("Cursor in the bracket", done.cursor, std::size_t{9});
        const lang::Completed plain = lang::Apply_completion("su", *lang::Get_completions("su", 2, variables), 1);
        Check_text("The second one", plain.text, "Sum(");
        Check_equal("Cursor at the end", plain.cursor, std::size_t{4});
        Check_text("Common start", lang::Common_start(*lang::Get_completions("R", 1, none)), "R");
        Check_text("Common start of Random", lang::Common_start(*lang::Get_completions("rand", 4, none)), "Random");
    }

    void Run(lang::Console& console, const std::string& input, const dSettings::Calculation_settings& defaults) {
        Check("Submit " + input, console.Submit(input, defaults));
        Check("Done in time: " + input, console.Wait(TIMEOUT));
    }

    void Test_unsaved_changes() {
        const Temporary_folder folder;
        const dSettings::Calculation_settings defaults;
        lang::Console console;
        console.Set_sessions_folder(folder.Get());
        Check("A new console has nothing to lose", !console.Has_unsaved_changes());
        Run(console, "/help", defaults);
        Run(console, "/settings", defaults);
        Check("Only help and other text: nothing to lose", !console.Has_unsaved_changes());
        Run(console, "x = 2", defaults);
        Check("A variable is work", console.Has_unsaved_changes());
        Run(console, "/save work", defaults);
        Check("Saved", !console.Has_unsaved_changes());
        Run(console, "/vars", defaults);
        Check("Looking is no change", !console.Has_unsaved_changes());
        Run(console, "y = 3", defaults);
        Check("Changed after saving", console.Has_unsaved_changes());
        Run(console, "/load work", defaults);
        Check("Just loaded", !console.Has_unsaved_changes());
        console.Get_settings().significant_digits = 50;
        Check("An own setting is work", console.Has_unsaved_changes());
        console.Get_settings().significant_digits.reset();
        Run(console, "/load work", defaults);
        Run(console, "y = 4", defaults);
        Run(console, "/save work2", defaults);
        Check("Saved under another name", !console.Has_unsaved_changes());

        lang::Console other;
        other.Set_sessions_folder(folder.Get());
        Run(other, "/load does_not_exist", defaults);
        Check("A failed load changes nothing", !other.Has_unsaved_changes());
        Run(other, "/graph x^2", defaults);
        Check("A graph is work", other.Has_unsaved_changes());
    }

    void Test_state_round_trip() {
        const dSettings::Calculation_settings defaults;
        lang::Console console;
        Run(console, "a = 1/3", defaults);
        Run(console, "f(x) := x^2", defaults);
        Run(console, "/graph f(x)", defaults);
        console.Set_name("Work");
        console.Get_settings().output_digits = 5;

        lang::Console copy;
        copy.Restore_state(console.Get_state(), "C:/somewhere/work.json", true);
        Check_text("Lines", lang::Lines_to_text(copy.Get_lines(), 0, copy.Get_lines().size() - 1),
                   lang::Lines_to_text(console.Get_lines(), 0, console.Get_lines().size() - 1));
        Check("Inputs", copy.Get_inputs() == console.Get_inputs());
        Check_text("Name", copy.Get_name(), "Work");
        Check("Settings", copy.Get_settings() == console.Get_settings());
        Check("Graphs", copy.Get_graphs().size() == 1 && copy.Get_graphs()[0].functions.size() == 1);
        Check("Variables", copy.Get_session().Get_variables().values.size() == 1
                           && copy.Get_session().Get_variables().functions.size() == 1);
        Check("File", copy.Get_file() == std::filesystem::path("C:/somewhere/work.json"));
        Check("Marked as unsaved", copy.Has_unsaved_changes());
        Check_text("It calculates on", Last_line(copy, "a * 3 + f(2)", defaults).text, "= 5");

        lang::Console saved;
        saved.Restore_state(console.Get_state(), "", false);
        Check("Marked as saved", !saved.Has_unsaved_changes());
        Run(saved, "b = 1", defaults);
        Check("Then changed", saved.Has_unsaved_changes());
    }

    void Test_open_tabs() {
        const Temporary_folder folder;
        const dSettings::Calculation_settings defaults;
        lang::Console first;
        Run(first, "x = 7", defaults);
        lang::Console empty;
        lang::Console third;
        third.Set_sessions_folder(folder.Get());
        Run(third, "y = 1", defaults);
        Run(third, "/save third", defaults);

        const std::vector<const lang::Console*> consoles{&first, &empty, &third};
        lang::Save_open_tabs(folder.Get() / "autosave", consoles, 2);
        std::vector<std::string> problems;
        std::size_t focused = 99;
        std::vector<lang::Restored_tab> restored = lang::Load_open_tabs(folder.Get() / "autosave", focused, problems);
        Check("No problems", problems.empty());
        Check("The empty tab is left out", restored.size() == 2);
        Check("The focused tab, counted without the empty one", focused == 1);
        Check("Unsaved", restored[0].unsaved && restored[0].file.empty());
        Check("Saved, with its file", !restored[1].unsaved && restored[1].file == folder.Get() / "third.json");
        lang::Console back;
        back.Restore_state(std::move(restored[0].state), restored[0].file, restored[0].unsaved);
        Check_text("The value is back", Last_line(back, "x", defaults).text, "= 7");

        // Saving again replaces the old files; nothing open gives nothing
        lang::Save_open_tabs(folder.Get() / "autosave", std::vector<const lang::Console*>{&empty}, 0);
        Check("Nothing to restore", lang::Load_open_tabs(folder.Get() / "autosave", focused, problems).empty() && focused == 0);
        Check("No old files left", std::distance(std::filesystem::directory_iterator(folder.Get() / "autosave"),
                                                 std::filesystem::directory_iterator()) == 1);
        Check("A missing folder: nothing", lang::Load_open_tabs(folder.Get() / "nothing", focused, problems).empty());
        Check("Still no problems", problems.empty());
    }

    void Test_recent_sessions() {
        std::vector<std::string> recent;
        lang::Add_recent(recent, "a.json");
        lang::Add_recent(recent, "b.json");
        Check("Newest first", recent == std::vector<std::string>{"b.json", "a.json"});
        lang::Add_recent(recent, "a.json");
        Check("Moved to the front, not twice", recent == std::vector<std::string>{"a.json", "b.json"});
        for (int i = 0; i < 20; i++) {
            lang::Add_recent(recent, std::to_string(i));
        }
        Check("At most MAX_RECENT_SESSIONS", recent.size() == lang::MAX_RECENT_SESSIONS && recent.front() == "19");
        lang::Add_recent(recent, "");
        Check("Nothing for an empty path", recent.front() == "19");

        dSettings::App_settings settings;
        settings.recent_sessions = {"C:/x/a.json", "b.json"};
        settings.restore_tabs = false;
        settings.light_theme = true;
        settings.textbook_math = false;
        std::vector<std::string> problems;
        const dSettings::App_settings back = lang::App_settings_from_json(lang::App_settings_to_json(settings), problems);
        Check("Saved in settings.json", back == settings && problems.empty());
        lang::App_settings_from_json(R"({"recent_sessions": [1, "a"], "restore_tabs": 3})", problems);
        Check("Broken values are problems", problems.size() == 2);
    }

    std::string All_text(const lang::Console& console) {
        return console.Get_lines().empty() ? "" : lang::Lines_to_text(console.Get_lines(), 0, console.Get_lines().size() - 1);
    }

    void Test_undo() {
        const dSettings::Calculation_settings defaults;
        lang::Console console;
        Check_text("Nothing to undo yet", Last_line(console, "/undo", defaults).text,
                   "Nothing to undo. /undo brings back what the last /clear, /reset or /delete took away.");
        Run(console, "x = 2", defaults);
        Run(console, "f(t) := t + 1", defaults);

        Run(console, "/reset", defaults);
        Check("Reset", console.Get_session().Get_variables().values.empty());
        Check_text("Undo of /reset", Last_line(console, "/undo", defaults).text, "Brought back what /reset took away");
        Check_text("x is back", Last_line(console, "f(x)", defaults).text, "= 3");
        Check_text("Only one step", Last_line(console, "/undo", defaults).text,
                   "Nothing to undo. /undo brings back what the last /clear, /reset or /delete took away.");

        Run(console, "/del x", defaults);
        Run(console, "/undo", defaults);
        Check_text("Undo of /del", Last_line(console, "x", defaults).text, "= 2");

        Run(console, "/delete f", defaults);
        Run(console, "y = 1", defaults);
        Check_text("Not after a new change", Last_line(console, "/undo", defaults).text,
                   "Something changed after /delete, so /undo would lose it. Nothing was changed.");
        Check("f stays deleted", console.Get_session().Get_variables().functions.empty());

        const std::string before_clear = All_text(console);
        Run(console, "/clear", defaults);
        Check("Cleared", console.Get_lines().empty());
        Run(console, "1 + 1", defaults);
        Run(console, "/undo", defaults);
        const std::string after = All_text(console);
        Check("The old lines come back first", after.starts_with(before_clear + "\n> 1 + 1\n"));
        Check("Then a note", after.ends_with("> /undo\n  Brought back the lines /clear took away"));
    }

    void Test_variable_rows() {
        const dSettings::Calculation_settings defaults;
        lang::Console console;
        Check("Nothing at the start", lang::Get_variable_rows(console.Get_session().Get_variables(), defaults.output).empty());
        Run(console, "b = 1/3", defaults);
        Run(console, "a = [1, 2, 3, 4, 5, 6, 7]", defaults);
        Run(console, "sq(x) := x^2", defaults);
        Run(console, "E", defaults);
        const std::vector<lang::Variable_row> rows = lang::Get_variable_rows(console.Get_session().Get_variables(), defaults.output);
        Check("Four rows", rows.size() == 4);
        Check_text("ans first", rows[0].name, "ans");
        Check_text("ans value", rows[0].value, "\xE2\x89\x88 2.718281828" + ELLIPSIS);
        Check_text("Then the variables by name", rows[1].name + " " + rows[2].name, "a b");
        Check_text("A long list", rows[1].value, "a list of 7 items");
        Check_text("A fraction", rows[2].value, "= 0.3333333333" + ELLIPSIS + " (1/3)");
        Check_text("Then the functions", rows[3].name, "sq(x)");
        Check_text("With their text", rows[3].value, "sq(x) := x^2");
        Check_text("A click puts in the name", rows[2].insert, "b");
        Check_text("A function with its bracket", rows[3].insert, "sq(");
        Check("Kinds", rows[0].kind == lang::Completion_kind::VARIABLE && rows[3].kind == lang::Completion_kind::USER_FUNCTION);

        dNumber::Output_settings output = defaults.output;
        output.output_digits = 3;
        Check_text("The settings of the tab", lang::Get_variable_rows(console.Get_session().Get_variables(), output)[2].value,
                   "= 0.333" + ELLIPSIS + " (1/3)");
    }
}

std::vector<Test> Get_ux_tests() {
    return {
        Make_test("Results: all digits and the value to copy", Test_all_digits),
        Make_test("Results: digit groups", Test_digit_groups_in_the_console),
        Make_test("Results: all digits in session files", Test_all_digits_in_files),
        Make_test("Input: inserting a result", Test_insert_text),
        Make_test("Input: an operator at the start uses ans", Test_ans_for_an_operator),
        Make_test("Input: completion with Tab", Test_completion),
        Make_test("Tabs: unsaved changes", Test_unsaved_changes),
        Make_test("Tabs: state round trip", Test_state_round_trip),
        Make_test("Tabs: restore the open tabs", Test_open_tabs),
        Make_test("Tabs: recent sessions", Test_recent_sessions),
        Make_test("Commands: /undo", Test_undo),
        Make_test("Variables panel: rows", Test_variable_rows),
    };
}
