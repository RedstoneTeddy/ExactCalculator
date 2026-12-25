#include "test_tools.hpp"

#include <chrono>
#include <filesystem>
#include <functional>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include "../language/commands.hpp"
#include "../language/console.hpp"
#include "../language/session_file.hpp"
#include "../language/settings.hpp"
#include "json.hpp"
#include "../utilities/file_handler.hpp"
#include "calculation_tools.hpp"

// Tests for session files: language/session_file, /save and /load

using namespace calculation_tests;
using dConsole::Line_kind;
using lang::Session_state;

// "Library-private" functions
namespace {
    constexpr auto TIMEOUT = std::chrono::seconds(20); // Only reached when something is broken

    bool Same_value(const Number& a, const Number& b) {
        if (a.Is_exact() != b.Is_exact() || a.Is_fraction() != b.Is_fraction()) {
            return false;
        }
        return a.Is_fraction() ? a.Get_fraction() == b.Get_fraction() : a.Get_decimal() == b.Get_decimal();
    }

    // Through the file and back
    Session_state Round_trip(const Session_state& state, std::vector<std::string>& problems) {
        return lang::Session_from_json(lang::Session_to_json(state), problems);
    }

    // Runs one line in the console and waits; the lines after its input line, one per line
    std::string Run(lang::Console& console, const std::string& input) {
        Check("Submit " + input, console.Submit(input, {}));
        Check("Done in time: " + input, console.Wait(TIMEOUT));
        const auto& lines = console.Get_lines();
        std::size_t start = lines.size();
        while (start > 0 && lines[start - 1].kind != Line_kind::INPUT) {
            start--;
        }
        std::string text;
        for (std::size_t i = start; i < lines.size(); i++) {
            text += (text.empty() ? "" : "\n") + lines[i].text;
        }
        return text;
    }

    // Every digit, like Exact() of calculation_tools, but in this session
    std::string Exact_in(Session& session, std::string_view input) {
        const Number value = session.Calculate(input, DEFAULT).value.Get_number();
        const std::string start = value.Is_exact() ? "" : "~";
        const std::string form = value.Has_exact_form() ? " (" + num::To_input_text(value.Get_exact_form()) + ")" : "";
        return start + form + (value.Is_fraction() ? num::To_text(value.Get_fraction()) : value.Get_decimal().mantissa.To_text() + "e"
                                                                                + std::to_string(value.Get_decimal().exponent));
    }

    void Test_values() {
        Session session(SEED);
        const std::vector<std::string> inputs = {
            "0", "-7", "1/3", "-22/7", "2^400", "1/(3^200)", "Sqrt(2)", "-Pi * 10^500", "Exp(-2000)", "Cos(0 * E)",
            "(Sqrt(6) - Sqrt(2))/4", "Root(5, 3) * Pi^2", "1/(2*Pi)", "Sqrt(2) * 10^-300",
            "10^-300", "123456789/1000 * 10^-40", "G", "U * 1e30",
        };
        Session_state state;
        for (std::size_t i = 0; i < inputs.size(); i++) {
            state.variables.values.insert_or_assign("v" + std::to_string(i), session.Calculate(inputs[i], DEFAULT).value.Get_number());
        }
        // A fraction with more digits than N + G now: loading must not round it
        state.variables.values.insert_or_assign("long", Number::From_fraction(
            num::Make_fraction(num::BigInt::From_text(std::string(300, '7')), num::BigInt(3)), Precision{400, 0}));
        state.variables.ans = session.Calculate("Sqrt(3)", DEFAULT).value.Get_number();

        std::vector<std::string> problems;
        const Session_state loaded = Round_trip(state, problems);
        Check_equal("No problems", problems.size(), std::size_t{0});
        Check_equal("Count", loaded.variables.values.size(), state.variables.values.size());
        for (const auto& [name, value] : state.variables.values) {
            Check("Same " + name, loaded.variables.values.contains(name) && Same_value(loaded.variables.values.at(name).Get_number(), value.Get_number()));
        }
        Check("ans", loaded.variables.ans && Same_value(loaded.variables.ans->Get_number(), state.variables.ans->Get_number()));
        Check("Long stays a fraction", loaded.variables.values.at("long").Get_number().Is_fraction());
    }

    void Test_whole_state() {
        Session session(SEED);
        session.Calculate("x = 1/3", DEFAULT);
        session.Calculate("f(t, u) := t^2 + x*u", DEFAULT);
        session.Calculate("sq(n) := If(n < 1, 0, sq(n - 1) + 2*n - 1)", DEFAULT);
        session.Calculate("r(a) := Ln(a) + 1", DEFAULT);
        session.Calculate("3 * r(2) + Pi", DEFAULT);

        Session_state state{session.Get_variables(), session.Get_last_input(), session.Get_last_losses(), {}, {}, {}, {}};
        state.settings.significant_digits = 30;
        state.settings.notation = dNumber::Notation::SCIENTIFIC;
        state.settings.show_time = true;
        state.lines = {{Line_kind::INPUT, "x = 1/3"}, {Line_kind::RESULT, "= 0.3333333333\xE2\x80\xA6 (1/3)", "(0.012 ms)"},
                       {Line_kind::ROUNDED, "\xE2\x89\x88 1"}, {Line_kind::ERROR, "^ oops"}, {Line_kind::INFO, "Defined f(t, u)"}};
        state.inputs = {"x = 1/3", "f(t, u) := t^2 + x*u", "/save test"};
        state.name = "Physik \xC3\xBC" "bung";

        std::vector<std::string> problems;
        const Session_state loaded = Round_trip(state, problems);
        Check_equal("No problems", problems.size(), std::size_t{0});
        Check_text("Same file again", lang::Session_to_json(loaded), lang::Session_to_json(state));
        Check("Settings", loaded.settings == state.settings);
        Check_text("Name", loaded.name, state.name);
        state.name.clear();
        Check("No name, no entry", !lang::Session_to_json(state).contains("\"name\""));
        Check("Unset settings stay unset", !loaded.settings.guard_percent && !loaded.settings.show_fraction);
        Check_equal("Lines", loaded.lines.size(), state.lines.size());
        Check_text("Note", loaded.lines[1].note, "(0.012 ms)");
        Check("Kinds", loaded.lines[2].kind == Line_kind::ROUNDED && loaded.lines[3].kind == Line_kind::ERROR);
        Check("Inputs", loaded.inputs == state.inputs);

        // The loaded session calculates like the old one
        Session restored(SEED);
        restored.Restore(loaded.variables, loaded.last_input, loaded.last_losses);
        Check_text("ans", lang::Result_to_text(*restored.Get_variables().ans, {}, DEFAULT),
                   lang::Result_to_text(*session.Get_variables().ans, {}, DEFAULT));
        Check_text("/why", restored.Explain_last_result(), session.Explain_last_result());
        Check("/why inside the function", restored.Explain_last_result().contains("Rounded inside r:"));
        Check_text("Function", Exact_in(restored, "f(3, 6)"), "11");
        Check_text("Recursive function", Exact_in(restored, "sq(12)"), "144");
    }

    void Test_broken_files() {
        std::vector<std::string> problems;
        Check_error("Not JSON", "The file is not valid JSON", [&] { lang::Session_from_json("{ broken", problems); });
        Check_error("settings.json", "This is not a session file", [&] {
            lang::Session_from_json(R"({"version": 1, "defaults": {}})", problems);
        });
        Check_error("No version", "no valid version", [&] {
            lang::Session_from_json(R"({"program": "ExactCalculator", "kind": "session"})", problems);
        });

        // Broken parts are left out, the rest is loaded
        const std::string text = R"({
            "program": "ExactCalculator", "kind": "session", "version": 99, "name": 7,
            "settings": {"significant_digits": 0, "output_digits": 15, "notation": "Fancy", "show_time": "yes"},
            "variables": {
                "good": {"fraction": "-6/4", "exact": true},
                "rounded": {"decimal": "15e-1", "exact": false},
                "1x": {"fraction": "1", "exact": true},
                "ans": {"fraction": "1", "exact": true},
                "no_exact": {"fraction": "1"},
                "zero": {"fraction": "1/0", "exact": true},
                "text": {"fraction": "abc", "exact": true},
                "exponent": {"decimal": "15ex", "exact": false},
                "both": {"fraction": "2", "exact": true},
                "i": {"fraction": "1", "exact": true}
            },
            "functions": ["f(x) := x + good", "g(x) := y = x", "1 + 2", "both(t) := t", 5, "i(x) := x"],
            "ans": {"nothing": 1},
            "why": {"losses": []},
            "inputs": ["a", 3, "b"],
            "lines": [{"kind": "Result", "text": "= 1"}, {"kind": "Strange", "text": "?"}, {"text": "no kind"}]
        })";
        problems.clear();
        const Session_state state = lang::Session_from_json(text, problems);
        const std::vector<std::string> expected_problems = {
            "The file is from a newer version of ExactCalculator, some parts may be missing",
            "\"name\" is not a text, the tab keeps no name",
            "The setting significant_digits must be a whole number from 1 to 1000000, the default is used",
            "The setting notation must be \"Auto\", \"Plain\" or \"Scientific\", the default is used",
            "The setting show_time must be true or false, the default is used",
            "\"1x\" is not a valid variable name, it was left out",
            "\"ans\" is not a valid variable name, it was left out",
            "The variable exponent was left out: the exponent \"x\" is not a whole number",
            "\"i\" is not a valid variable name, it was left out",
            "The variable no_exact was left out: \"exact\" must be true or false",
            "The variable text was left out: ",
            "The variable zero was left out: the denominator is 0",
            "The function \"g(x) := y = x\" was left out: A function can not change variables, it only calculates a value",
            "The function \"1 + 2\" was left out: it is not a definition like f(x) := x^2",
            "both is a variable and a function in the file, the function was kept",
            "A function is not a text, it was left out",
            "The function \"i(x) := x\" was left out: i is the imaginary unit (i^2 = -1), use another name",
            "ans was left out: \"exact\" must be true or false",
            "/why for the last result was left out: \"input\" must be a text",
            "2 console lines could not be read and were left out",
        };
        Check_equal("Problem count", problems.size(), expected_problems.size());
        for (std::size_t i = 0; i < problems.size(); i++) {
            // The reason of a bad number comes from BigInt, so only its start is checked
            Check_text("Problem " + std::to_string(i), problems[i].substr(0, std::min(problems[i].size(), expected_problems[i].size())),
                       expected_problems[i]);
        }
        Check_equal("Variables kept", state.variables.values.size(), std::size_t{2});
        Check("good", state.variables.values.at("good").Get_number().Get_fraction() == num::Make_fraction(num::BigInt(-3), num::BigInt(2)));
        Check("rounded", !state.variables.values.at("rounded").Is_exact());
        Check("Functions kept", state.variables.functions.size() == 2 && state.variables.functions.contains("both"));
        Check("Setting kept", state.settings.output_digits == 15 && !state.settings.significant_digits);
        Check("Inputs", state.inputs == std::vector<std::string>{"a", "b"});
        Check_equal("Lines kept", state.lines.size(), std::size_t{1});
    }

    // Complex numbers keep both parts, also in lists, and the setting "Complex results" is kept
    void Test_complex() {
        Session session(SEED);
        Session_state state;
        state.variables.values.insert_or_assign("z", session.Calculate("1/3 - 4i", DEFAULT).value);
        state.variables.values.insert_or_assign("w", session.Calculate("Sqrt(2) * i", DEFAULT).value);
        state.variables.values.insert_or_assign("list", session.Calculate("[i, 2, [3 + i]]", DEFAULT).value);
        state.settings.complex_results = true;
        std::vector<std::string> problems;
        const Session_state loaded = Round_trip(state, problems);
        Check_equal("No problems", problems.size(), std::size_t{0});
        Check_text("Same file again", lang::Session_to_json(loaded), lang::Session_to_json(state));
        Check("Setting", loaded.settings.complex_results == std::optional<bool>(true));
        const num::Complex z = loaded.variables.values.at("z").Get_complex();
        Check("z", Same_value(z.Get_real(), state.variables.values.at("z").Get_complex().Get_real())
                       && Same_value(z.Get_imaginary(), Number::From_int(-4)));
        const lang::Value& w = loaded.variables.values.at("w");
        Check("w keeps its exact form", w.Is_complex() && w.Is_exact() && w.Get_complex().Get_imaginary().Has_exact_form());
        Check("w", Same_value(w.Get_complex().Get_imaginary(), state.variables.values.at("w").Get_complex().Get_imaginary()));
        // Unset stays unset
        state.settings.complex_results.reset();
        Check("Unset", !Round_trip(state, problems).settings.complex_results);
    }

    void Test_tab_name() {
        lang::Console console;
        Check_text("No name at first", console.Get_name(), "");
        console.Set_name("  Physics \t");
        Check_text("Trimmed", console.Get_name(), "Physics");
        console.Set_name(std::string(100, 'a'));
        Check_equal("Cut", console.Get_name().size(), lang::MAX_TAB_NAME_LENGTH);
        // "ü" has two bytes: cut before it, not inside it
        console.Set_name(std::string(lang::MAX_TAB_NAME_LENGTH - 1, 'a') + "\xC3\xBC");
        Check_equal("Not inside a character", console.Get_name().size(), lang::MAX_TAB_NAME_LENGTH - 1);
        console.Set_name("   ");
        Check_text("Only spaces take it away", console.Get_name(), "");
        Check("Still empty", console.Is_empty());
    }

    void Test_paths() {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "sessions";
        Check("Name", lang::Get_session_path(folder, "test") == folder / "test.json");
        Check("Spaces", lang::Get_session_path(folder, "my test") == folder / "my test.json");
        Check("Extension kept", lang::Get_session_path(folder, "test.session") == folder / "test.session");
        Check("Sub folder", lang::Get_session_path(folder, "old/test") == folder / "old" / "test.json");
        const std::filesystem::path full = folder.parent_path() / "elsewhere" / "x";
        Check("Full path", lang::Get_session_path(folder, util::Path_to_text(full)) == full.string() + ".json");
        Check("Umlaut", lang::Get_session_path(folder, "R\xC3\xA4tsel") == folder / util::Text_to_path("R\xC3\xA4tsel.json"));

        Temporary_folder temporary;
        Check("Missing folder", lang::List_session_files(temporary.Get() / "missing").empty());
        util::Write_file(temporary.Get() / "b.json", "{}");
        util::Write_file(temporary.Get() / "a.json", "{}");
        util::Write_file(temporary.Get() / "notes.txt", "");
        std::filesystem::create_directories(temporary.Get() / "folder.json");
        Check("List", lang::List_session_files(temporary.Get()) == std::vector<std::string>{"a", "b"});
    }

    void Test_commands() {
        Temporary_folder temporary;
        const std::filesystem::path file = temporary.Get() / "my test.json";

        lang::Console first;
        first.Set_sessions_folder(temporary.Get());
        Check_text("Nothing saved", Run(first, "/load"),
                   "There are no saved sessions in " + util::Path_to_text(temporary.Get()) + " yet. Save one with /save name.");
        Check_text("No name", Run(first, "/save"), "Write a name, like /save my_session");
        Run(first, "x = 1/3");
        Run(first, "f(t) := t^2 + x");
        first.Get_settings().significant_digits = 30;
        Run(first, "y = Sqrt(2)");
        Check_text("Save", Run(first, "/save my test"), "Saved to " + util::Path_to_text(file));
        Check("File", std::filesystem::exists(file) && first.Get_file() == file);
        Check_text("Save again", Run(first, "/save"), "Saved to " + util::Path_to_text(file));

        lang::Console second;
        second.Set_sessions_folder(temporary.Get());
        Run(second, "z = 5");
        Check_text("List", Run(second, "/load"),
                   "Saved sessions in " + util::Path_to_text(temporary.Get()) + ":\n  my test\nLoad one with /load name");
        Check_text("Load", Run(second, "/load my test"), "Loaded " + util::Path_to_text(file) + ": 2 variables, 1 function");
        Check("Old variable gone", !second.Get_session().Get_variables().values.contains("z"));
        Check_text("Function", Run(second, "f(3) == 28/3"), "= 1");
        Check("Exact form kept", Run(second, "y").starts_with("= 1.414213562"));
        Check_text("Still exact", Run(second, "y^2"), "= 2");
        Check("Setting", second.Get_settings().significant_digits == 30);
        Check("File of the tab", second.Get_file() == file);
        // The lines of the first console, then the /load line; without the /save lines
        const auto& lines = second.Get_lines();
        Check_text("First line", lines.at(0).text, "/load");
        Check("Lines of the first console", std::ranges::any_of(lines, [](const dConsole::Line& line) { return line.text == "y = Sqrt(2)"; }));
        Check("No old line", std::ranges::none_of(lines, [](const dConsole::Line& line) { return line.text == "z = 5"; }));
        Check("Inputs", second.Get_inputs().at(second.Get_inputs().size() - 4) == "/load my test"
                        && second.Get_inputs().front() == "/load");

        // The name of the tab is saved and loaded; a file without a name takes the old name away
        first.Set_name("  Homework  ");
        Run(first, "/save named");
        Check_text("Name loaded", (Run(second, "/load named"), second.Get_name()), "Homework");
        Run(second, "/load my test");
        Check_text("No name in the file", second.Get_name(), "");

        // Another tab replaces the file: it says so
        lang::Console third;
        third.Set_sessions_folder(temporary.Get());
        Check_text("Replace", Run(third, "/save my test"), "Saved to " + util::Path_to_text(file) + " (the old file was replaced)");

        // Errors change nothing
        Check_text("Missing", Run(second, "/load nothing"),
                   "There is no file " + util::Path_to_text(temporary.Get() / "nothing.json") + " (see /load for the saved sessions)");
        util::Write_file(temporary.Get() / "broken.json", "not json");
        Check_text("Broken", Run(second, "/load broken"), "Could not load " + util::Path_to_text(temporary.Get() / "broken.json")
                                                         + ": The file is not valid JSON");
        Check("Still loaded", second.Get_session().Get_variables().values.contains("y") && second.Get_file() == file);
        Check("Help", lang::Get_help_text().contains("/save [name]") && lang::Get_help_text().contains("/load [name]"));
    }

    // Calls "load" with every damaged form of "whole": each value (at every depth) replaced by values of the wrong
    // kind, and each key of an object left out. Returns how many there were.
    std::size_t For_each_damage(const nlohmann::json& whole, const std::function<void(const nlohmann::json&, const std::string&)>& load) {
        const std::vector<nlohmann::json> wrong = {nullptr, 7, -1, 1e308, -1e308, 0.5, "", "x +", true, nlohmann::json::array(),
                                                   nlohmann::json::object(), nlohmann::json::array({1, "a", nullptr})};
        std::vector<nlohmann::json::json_pointer> places;
        const std::function<void(const nlohmann::json&, const nlohmann::json::json_pointer&)> walk =
            [&](const nlohmann::json& node, const nlohmann::json::json_pointer& at) {
                if (!at.empty()) {
                    places.push_back(at);
                }
                if (node.is_object()) {
                    for (const auto& [key, child] : node.items()) {
                        walk(child, at / key);
                    }
                } else if (node.is_array()) {
                    for (std::size_t k = 0; k < node.size(); k++) {
                        walk(node[k], at / k);
                    }
                }
            };
        walk(whole, nlohmann::json::json_pointer());
        std::size_t count = 0;
        for (const auto& place : places) {
            for (const nlohmann::json& value : wrong) {
                nlohmann::json damaged = whole;
                damaged[place] = value;
                load(damaged, place.to_string() + " = " + value.dump());
                count++;
            }
            nlohmann::json without = whole;
            const nlohmann::json::json_pointer parent = place.parent_pointer();
            if (without[parent].is_object()) {
                without[parent].erase(place.back());
                load(without, place.to_string() + " left out");
                count++;
            }
        }
        return count;
    }

    // A damaged session file: loading never crashes and never throws anything but the std::runtime_error of a file
    // that is no session at all
    void Test_damaged_files() {
        lang::Console console;
        Run(console, "a = 2");
        Run(console, "z = [1, 2/3, 3 + 4i]");
        Run(console, "f(x) := a*x^2");
        Run(console, "/name Damaged");
        Run(console, "/graph f(x); (Cos(t), Sin(t)); x^2 + y^2 = 4");
        Run(console, "/graph3d x*y; (u, v, u*v); (t, t, t)");
        dGraph::Graph& flat = *console.Find_graph(console.Get_graphs()[0].id);
        flat.functions[0].area = true;
        flat.sliders = {dGraph::Slider{"a", -5.0, 5.0}};
        console.Find_graph(console.Get_graphs()[1].id)->height_colors = true;
        const nlohmann::json whole = nlohmann::json::parse(lang::Session_to_json(console.Get_state()));

        std::size_t loaded = 0;
        std::string failure;
        const std::size_t tried = For_each_damage(whole, [&](const nlohmann::json& damaged, const std::string& where) {
            std::vector<std::string> problems;
            try {
                // What was loaded can be saved and loaded again, without problems
                const lang::Session_state state = lang::Session_from_json(damaged.dump(), problems);
                std::vector<std::string> again;
                lang::Session_from_json(lang::Session_to_json(state), again);
                if (!again.empty() && failure.empty()) {
                    failure = where + ": saved again with problems: " + again[0];
                }
                loaded++;
            } catch (const std::runtime_error&) {
                // No session at all: fine
            } catch (const std::exception& e) {
                if (failure.empty()) {
                    failure = where + ": " + e.what();
                }
            }
        });
        Check_text("Nothing but runtime errors", failure, "");
        Check("Many tried", tried > 1000);
        Check("Most still load", loaded * 2 > tried);
    }

    // The settings of the program: a damaged settings.json gives the defaults where it is broken, and never throws
    void Test_damaged_settings() {
        dSettings::App_settings settings;
        settings.font_size = 20;
        settings.light_theme = true;
        settings.recent_sessions = {"a.json", "b/c.json"};
        settings.defaults.output.notation = dNumber::Notation::SCIENTIFIC;
        const nlohmann::json whole = nlohmann::json::parse(lang::App_settings_to_json(settings));
        std::string failure;
        const std::size_t tried = For_each_damage(whole, [&](const nlohmann::json& damaged, const std::string& where) {
            std::vector<std::string> problems;
            try {
                const dSettings::App_settings loaded = lang::App_settings_from_json(damaged.dump(), problems);
                std::vector<std::string> again;
                lang::App_settings_from_json(lang::App_settings_to_json(loaded), again);
                if (!again.empty() && failure.empty()) {
                    failure = where + ": saved again with problems: " + again[0];
                }
            } catch (const std::exception& e) {
                if (failure.empty()) {
                    failure = where + ": " + e.what();
                }
            }
        });
        Check_text("Never throws", failure, "");
        Check("Many tried", tried > 100);
    }
}

std::vector<Test> Get_session_file_tests() {
    return {
        Make_test("Session files: values keep every digit", Test_values),
        Make_test("Session files: variables, functions, settings and lines", Test_whole_state),
        Make_test("Session files: broken files", Test_broken_files),
        Make_test("Session files: damaged files", Test_damaged_files),
        Make_test("Session files: damaged settings", Test_damaged_settings),
        Make_test("Session files: paths and the list", Test_paths),
        Make_test("Session files: /save and /load", Test_commands),
        Make_test("Session files: the name of a tab", Test_tab_name),
        Make_test("Session files: complex numbers", Test_complex),
    };
}
