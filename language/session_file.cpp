#include "session_file.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "json.hpp"

#include "../number/number_text.hpp"
#include "../utilities/file_handler.hpp"
#include "commands.hpp"
#include "language_error.hpp"
#include "parser.hpp"
#include "settings.hpp"
#include "tokenizer.hpp"

// "Library-private" functions
namespace {
    using nlohmann::json;
    using nlohmann::ordered_json; // Keeps the order of the keys, so the file is easy to read
    using lang::Value;

    // Marks a JSON file as a session file, so loading settings.json by mistake gives a clear error
    const std::string PROGRAM = "ExactCalculator";
    const std::string KIND = "session";

    // ---- Values: every digit and the exact flag ----
    //   {"fraction": "1/3", "exact": true}
    //   {"decimal": "14142135623730950488e-19", "exact": false}
    //   {"decimal": "...", "exact": false, "form": [<terms>]}: an exact form (Sqrt(2), Pi/4), its digits rounded.
    //       A term is {"coefficient": "1/2", "pi": 1, "roots": [[2, 1, 2]]}: 1/2 * Pi^1 * 2^(1/2).
    //   {"complex": [<real part>, <imaginary part>]}, the parts like numbers
    //   {"list": [<values>]}

    ordered_json Number_to_json(const num::Number& number) {
        ordered_json object;
        if (number.Is_fraction()) {
            object["fraction"] = num::To_text(number.Get_fraction());
        } else {
            const num::Decimal& decimal = number.Get_decimal();
            object["decimal"] = decimal.mantissa.To_text() + "e" + std::to_string(decimal.exponent);
        }
        object["exact"] = number.Is_exact();
        if (number.Has_exact_form()) {
            ordered_json terms = ordered_json::array();
            for (const num::Exact_term& term : number.Get_exact_form().Get_terms()) {
                ordered_json roots = ordered_json::array();
                for (const num::Prime_power& power : term.radical) {
                    roots.push_back(ordered_json::array({power.prime, power.numerator, power.denominator}));
                }
                ordered_json item;
                item["coefficient"] = num::To_text(term.coefficient);
                item["pi"] = term.pi_power;
                item["roots"] = std::move(roots);
                terms.push_back(std::move(item));
            }
            object["form"] = std::move(terms);
        }
        return object;
    }

    ordered_json Value_to_json(const Value& value) {
        if (value.Is_list()) {
            ordered_json items = ordered_json::array();
            for (const Value& item : value.Get_items()) {
                items.push_back(Value_to_json(item));
            }
            ordered_json object;
            object["list"] = std::move(items);
            return object;
        }
        if (value.Is_complex()) {
            ordered_json object;
            object["complex"] = ordered_json::array({Number_to_json(value.Get_complex().Get_real()),
                                                     Number_to_json(value.Get_complex().Get_imaginary())});
            return object;
        }
        return Number_to_json(value.Get_number());
    }

    std::int64_t To_int64(std::string_view text) {
        std::int64_t value = 0;
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
        if (result.ec != std::errc() || result.ptr != text.data() + text.size()) {
            throw std::runtime_error("the exponent \"" + std::string(text) + "\" is not a whole number");
        }
        return value;
    }

    num::Number Number_from_json(const json& object);

    num::Fraction Fraction_from_text(const std::string& text) {
        const std::size_t slash = text.find('/');
        const num::BigInt numerator = num::BigInt::From_text(text.substr(0, slash));
        const num::BigInt denominator = slash == std::string::npos ? num::BigInt(1) : num::BigInt::From_text(text.substr(slash + 1));
        if (denominator.Is_zero()) {
            throw std::runtime_error("the denominator is 0");
        }
        return num::Make_fraction(numerator, denominator);
    }

    // The terms of an exact form. Checks what the math needs: roots between 0 and 1, primes in increasing order.
    num::Exact_form Exact_form_from_json(const json& terms) {
        if (!terms.is_array()) {
            throw std::runtime_error("\"form\" must be a list of terms");
        }
        std::vector<num::Exact_term> parts;
        for (const json& item : terms) {
            const auto coefficient = item.find("coefficient");
            const auto pi = item.find("pi");
            const auto roots = item.find("roots");
            if (!item.is_object() || coefficient == item.end() || !coefficient->is_string() || pi == item.end()
                || !pi->is_number_integer() || roots == item.end() || !roots->is_array()) {
                throw std::runtime_error("a term of \"form\" needs \"coefficient\", \"pi\" and \"roots\"");
            }
            num::Exact_term term{Fraction_from_text(coefficient->get<std::string>()), pi->get<std::int32_t>(), {}};
            if (term.coefficient.numerator.Is_zero() || std::abs(term.pi_power) > num::MAX_PI_POWER) {
                throw std::runtime_error("a term of \"form\" has a coefficient of 0 or a power of Pi that is too big");
            }
            for (const json& root : *roots) {
                if (!root.is_array() || root.size() != 3 || !root[0].is_number_unsigned() || !root[1].is_number_unsigned()
                    || !root[2].is_number_unsigned()) {
                    throw std::runtime_error("a root of \"form\" is written like [2, 1, 2]");
                }
                const num::Prime_power power{root[0].get<std::uint64_t>(), root[1].get<std::uint32_t>(), root[2].get<std::uint32_t>()};
                const bool increasing = term.radical.empty() || term.radical.back().prime < power.prime;
                if (power.prime < 2 || power.numerator == 0 || power.numerator >= power.denominator
                    || power.denominator > num::MAX_ROOT_INDEX || !increasing) {
                    throw std::runtime_error("a root of \"form\" is not valid");
                }
                term.radical.push_back(power);
            }
            parts.push_back(std::move(term));
        }
        const std::optional<num::Exact_form> form = num::Exact_form::From_terms(std::move(parts));
        if (!form || form->To_fraction()) {
            throw std::runtime_error("\"form\" has too many terms or is only a fraction");
        }
        return *form;
    }

    // Throws std::runtime_error with a short reason. "depth": how deep in lists this value is.
    Value Value_from_json(const json& object, std::size_t depth = 0) {
        if (!object.is_object()) {
            throw std::runtime_error("it is not a value");
        }
        if (const auto list = object.find("list"); list != object.end()) {
            if (!list->is_array()) {
                throw std::runtime_error("\"list\" must be a list of values");
            }
            if (depth >= lang::MAX_LIST_DEPTH) {
                throw std::runtime_error("the lists are inside each other too deep");
            }
            std::vector<Value> items;
            items.reserve(list->size());
            for (const json& item : *list) {
                items.push_back(Value_from_json(item, depth + 1));
            }
            return Value::Make_list(std::move(items));
        }
        if (const auto complex = object.find("complex"); complex != object.end()) {
            if (!complex->is_array() || complex->size() != 2) {
                throw std::runtime_error("\"complex\" must be a list of two numbers");
            }
            return Value(num::Complex(Number_from_json((*complex)[0]), Number_from_json((*complex)[1])));
        }
        return Number_from_json(object);
    }

    num::Number Number_from_json(const json& object) {
        if (!object.is_object()) {
            throw std::runtime_error("it is not a number");
        }
        const auto exact = object.find("exact");
        if (exact == object.end() || !exact->is_boolean()) {
            throw std::runtime_error("\"exact\" must be true or false");
        }
        if (const auto fraction = object.find("fraction"); fraction != object.end() && fraction->is_string()) {
            const num::Fraction value = Fraction_from_text(fraction->get<std::string>());
            // With a precision that keeps every digit: the value must not be rounded on loading
            const std::size_t digits = std::max(value.numerator.Digit_count(), value.denominator.Digit_count());
            const auto keep_all = static_cast<std::int32_t>(std::min<std::size_t>(digits, std::numeric_limits<std::int32_t>::max()));
            return num::Number::From_fraction(value, dNumber::Precision{keep_all, 0}, exact->get<bool>());
        }
        if (const auto decimal = object.find("decimal"); decimal != object.end() && decimal->is_string()) {
            const std::string text = decimal->get<std::string>();
            const std::size_t e = text.find('e');
            if (e == std::string::npos) {
                throw std::runtime_error("a decimal is written like 123e-2");
            }
            const num::Decimal value{num::BigInt::From_text(text.substr(0, e)), To_int64(std::string_view(text).substr(e + 1))};
            if (const auto form = object.find("form"); form != object.end()) {
                return num::Number::From_exact_form(Exact_form_from_json(*form), value);
            }
            return num::Number::From_decimal(value, exact->get<bool>());
        }
        throw std::runtime_error("it has no \"fraction\" or \"decimal\"");
    }

    // A name the user could have typed: letters, digits and _, not starting with a digit, not ans, not i
    bool Is_valid_name(std::string_view name) {
        try {
            const std::vector<dLanguage::Token> tokens = lang::Tokenize(name);
            return tokens.size() == 2 && tokens[0].kind == dLanguage::Token_kind::NAME && tokens[0].text == name
                && !lang::Is_ans(name) && !lang::Is_reserved_name(name);
        } catch (const lang::Language_error&) {
            return false;
        }
    }

    // ---- Settings: only the ones the tab set itself ----

    ordered_json Settings_to_json(const dSettings::Session_settings& settings) {
        ordered_json object = ordered_json::object();
        const auto put = [&](const char* key, const auto& value) {
            if (value) {
                object[key] = *value;
            }
        };
        put("significant_digits", settings.significant_digits);
        put("guard_percent", settings.guard_percent);
        put("output_digits", settings.output_digits);
        if (settings.notation) {
            object["notation"] = lang::Notation_to_text(*settings.notation);
        }
        put("scientific_from", settings.scientific_from);
        put("scientific_below", settings.scientific_below);
        put("show_fraction", settings.show_fraction);
        put("group_digits", settings.group_digits);
        put("show_time", settings.show_time);
        put("complex_results", settings.complex_results);
        return object;
    }

    void Read_integer(const json& object, const char* key, lang::Setting_range range, std::optional<std::int32_t>& value,
                      std::vector<std::string>& problems) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        if (!found->is_number_integer() || *found < range.minimum || *found > range.maximum) {
            problems.push_back(std::string("The setting ") + key + " must be a whole number from " + std::to_string(range.minimum)
                               + " to " + std::to_string(range.maximum) + ", the default is used");
            return;
        }
        value = found->get<std::int32_t>();
    }

    void Read_bool(const json& object, const char* key, std::optional<bool>& value, std::vector<std::string>& problems) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        if (!found->is_boolean()) {
            problems.push_back(std::string("The setting ") + key + " must be true or false, the default is used");
            return;
        }
        value = found->get<bool>();
    }

    dSettings::Session_settings Settings_from_json(const json& object, std::vector<std::string>& problems) {
        dSettings::Session_settings settings;
        Read_integer(object, "significant_digits", lang::SIGNIFICANT_DIGITS_RANGE, settings.significant_digits, problems);
        Read_integer(object, "guard_percent", lang::GUARD_PERCENT_RANGE, settings.guard_percent, problems);
        Read_integer(object, "output_digits", lang::OUTPUT_DIGITS_RANGE, settings.output_digits, problems);
        if (const auto found = object.find("notation"); found != object.end()) {
            settings.notation = found->is_string() ? lang::Notation_from_text(found->get<std::string>()) : std::nullopt;
            if (!settings.notation) {
                problems.emplace_back("The setting notation must be \"Auto\", \"Plain\" or \"Scientific\", the default is used");
            }
        }
        Read_integer(object, "scientific_from", lang::SCIENTIFIC_LIMIT_RANGE, settings.scientific_from, problems);
        Read_integer(object, "scientific_below", lang::SCIENTIFIC_LIMIT_RANGE, settings.scientific_below, problems);
        Read_bool(object, "show_fraction", settings.show_fraction, problems);
        Read_bool(object, "group_digits", settings.group_digits, problems);
        Read_bool(object, "show_time", settings.show_time, problems);
        Read_bool(object, "complex_results", settings.complex_results, problems);
        return settings;
    }

    // ---- /why: the input and the places ----

    ordered_json Loss_to_json(const dLanguage::Loss& loss) {
        ordered_json object;
        object["position"] = loss.span.position;
        object["length"] = loss.span.length;
        object["reason"] = loss.reason;
        if (!loss.function_name.empty()) {
            object["function_name"] = loss.function_name;
            object["function_text"] = loss.function_text;
            object["function_position"] = loss.function_span.position;
            object["function_length"] = loss.function_span.length;
        }
        return object;
    }

    std::size_t Read_size(const json& object, const char* key) {
        const auto found = object.find(key);
        if (found == object.end() || !found->is_number_unsigned()) {
            throw std::runtime_error(std::string("\"") + key + "\" must be a whole number >= 0");
        }
        return found->get<std::size_t>();
    }

    std::string Read_text(const json& object, const char* key) {
        const auto found = object.find(key);
        if (found == object.end() || !found->is_string()) {
            throw std::runtime_error(std::string("\"") + key + "\" must be a text");
        }
        return found->get<std::string>();
    }

    dLanguage::Loss Loss_from_json(const json& object) {
        if (!object.is_object()) {
            throw std::runtime_error("it is not an object");
        }
        dLanguage::Loss loss{{Read_size(object, "position"), Read_size(object, "length")}, Read_text(object, "reason")};
        if (object.contains("function_name")) {
            loss.function_name = Read_text(object, "function_name");
            loss.function_text = Read_text(object, "function_text");
            loss.function_span = dLanguage::Span{Read_size(object, "function_position"), Read_size(object, "function_length")};
        }
        return loss;
    }

    // ---- The parts of the file ----

    void Read_variables(const json& file, lang::Session_state& state, std::vector<std::string>& problems) {
        const auto variables = file.find("variables");
        if (variables == file.end()) {
            return;
        }
        if (!variables->is_object()) {
            problems.emplace_back("\"variables\" is not an object, no variables were loaded");
            return;
        }
        for (const auto& [name, value] : variables->items()) {
            if (!Is_valid_name(name)) {
                problems.push_back("\"" + name + "\" is not a valid variable name, it was left out");
                continue;
            }
            try {
                state.variables.values.insert_or_assign(name, Value_from_json(value));
            } catch (const std::exception& e) {
                problems.push_back("The variable " + name + " was left out: " + e.what());
            }
        }
    }

    void Read_functions(const json& file, lang::Session_state& state, std::vector<std::string>& problems) {
        const auto functions = file.find("functions");
        if (functions == file.end()) {
            return;
        }
        if (!functions->is_array()) {
            problems.emplace_back("\"functions\" is not a list, no functions were loaded");
            return;
        }
        for (const json& entry : *functions) {
            if (!entry.is_string()) {
                problems.emplace_back("A function is not a text, it was left out");
                continue;
            }
            const std::string text = entry.get<std::string>();
            try {
                std::shared_ptr<const dLanguage::Node> tree = lang::Parse(text);
                if (tree->kind != dLanguage::Node_kind::DEFINE) {
                    throw std::runtime_error("it is not a definition like f(x) := x^2");
                }
                lang::User_function function = lang::Make_user_function(text, std::move(tree));
                const std::string name = function.Get_name();
                if (state.variables.values.erase(name) > 0) {
                    problems.push_back(name + " is a variable and a function in the file, the function was kept");
                }
                state.variables.functions.insert_or_assign(name, std::move(function));
            } catch (const std::exception& e) {
                problems.push_back("The function \"" + text + "\" was left out: " + e.what());
            }
        }
    }

    // ---- Graphs ----
    //   {"functions": [{"text": "x^2", "color": 0, "visible": true},
    //                  {"text": "(Cos(t), Sin(t))", "color": 1, "visible": true, "t_from": "0", "t_to": "2*Pi"}],
    //    "view": {"center_x": 0, "center_y": 0, "scale_x": 0.025, "scale_y": 0.025}, "legend": true}
    // A curve has "t_from" and "t_to", a parametric surface of 3D "u_from", "u_to", "v_from" and "v_to" (instead of
    // t). Other functions have them only when they were changed (a text with an error keeps them). A function of x of 2D with its area shown has "area": true, "area_from" and "area_to" (section 8.4).
    // A 3D graph (docs/PLAN.md, section 8.1) starts with "kind": "3d" and has
    //    "view": {"center_x": 0, "center_y": 0, "range_x": 5, "range_y": 5, "yaw": -0.6, "pitch": 0.5, "zoom": 1},
    //    "z_from": "", "z_to": "", "height_colors": false, "contours": false
    // A graph without "kind" is a 2D graph (older files too). Sliders (section 8.3), only when there are any:
    //    "sliders": [{"name": "a", "from": -10, "to": 10}]

    ordered_json Graph_to_json(const dGraph::Graph& graph) {
        ordered_json functions = ordered_json::array();
        for (const dGraph::Function& function : graph.functions) {
            ordered_json object = {{"text", function.text}, {"color", function.color}, {"visible", function.visible}};
            // The ranges of its kind, and ranges that were changed (kept while the text has an error)
            const dGraph::Function usual;
            const bool parametric = graph.three_d && lang::Is_parametric_surface_text(function.text);
            const bool point = lang::Split_point(function.text).has_value();
            if ((point && !parametric) || function.t_from != usual.t_from || function.t_to != usual.t_to) {
                object["t_from"] = function.t_from;
                object["t_to"] = function.t_to;
            }
            if (parametric || function.u_from != usual.u_from || function.u_to != usual.u_to || function.v_from != usual.v_from
                || function.v_to != usual.v_to) {
                object["u_from"] = function.u_from;
                object["u_to"] = function.u_to;
                object["v_from"] = function.v_from;
                object["v_to"] = function.v_to;
            }
            if (!graph.three_d && function.area) {
                object["area"] = true;
                object["area_from"] = function.area_from;
                object["area_to"] = function.area_to;
            }
            functions.push_back(std::move(object));
        }
        ordered_json object;
        if (graph.three_d) {
            object["kind"] = "3d";
        }
        object["functions"] = std::move(functions);
        if (graph.three_d) {
            const dGraph::View_3d& view = graph.view_3d;
            object["view"] = {{"center_x", view.center_x}, {"center_y", view.center_y}, {"range_x", view.range_x},
                              {"range_y", view.range_y},
                              {"yaw", view.yaw}, {"pitch", view.pitch}, {"zoom", view.zoom}};
            object["z_from"] = graph.z_from;
            object["z_to"] = graph.z_to;
            object["height_colors"] = graph.height_colors;
            object["contours"] = graph.contours;
        } else {
            object["view"] = {{"center_x", graph.view.center_x}, {"center_y", graph.view.center_y},
                              {"scale_x", graph.view.scale_x}, {"scale_y", graph.view.scale_y}};
        }
        object["legend"] = graph.legend;
        if (!graph.sliders.empty()) {
            ordered_json sliders = ordered_json::array();
            for (const dGraph::Slider& slider : graph.sliders) {
                sliders.push_back({{"name", slider.name}, {"from", slider.from}, {"to", slider.to}});
            }
            object["sliders"] = std::move(sliders);
        }
        return object;
    }

    double Read_view_value(const json& view, const char* key, double minimum, double maximum, double fallback, bool& broken) {
        const auto found = view.find(key);
        if (found == view.end() || !found->is_number() || !(found->get<double>() >= minimum && found->get<double>() <= maximum)) {
            broken = true;
            return fallback;
        }
        return found->get<double>();
    }

    // The view and z range of a 3D graph. A broken view gives the usual view, a broken z range "auto".
    void Read_view_3d(const json& object, dGraph::Graph& graph, std::vector<std::string>& problems) {
        const dGraph::View_3d usual;
        bool broken = false;
        if (const auto view = object.find("view"); view != object.end() && view->is_object()) {
            constexpr double FAR = 1e300;
            constexpr double TURNS = 1e6; // Any angle works, but a huge one is a broken file
            dGraph::View_3d& read = graph.view_3d;
            read.center_x = Read_view_value(*view, "center_x", -FAR, FAR, usual.center_x, broken);
            read.center_y = Read_view_value(*view, "center_y", -FAR, FAR, usual.center_y, broken);
            if (view->contains("range")) { // Older files: one range for x and y
                read.range_x = Read_view_value(*view, "range", dGraph::MIN_RANGE_3D, dGraph::MAX_RANGE_3D, usual.range_x, broken);
                read.range_y = read.range_x;
            } else {
                read.range_x = Read_view_value(*view, "range_x", dGraph::MIN_RANGE_3D, dGraph::MAX_RANGE_3D, usual.range_x, broken);
                read.range_y = Read_view_value(*view, "range_y", dGraph::MIN_RANGE_3D, dGraph::MAX_RANGE_3D, usual.range_y, broken);
            }
            read.yaw = Read_view_value(*view, "yaw", -TURNS, TURNS, usual.yaw, broken);
            read.pitch = Read_view_value(*view, "pitch", -dGraph::MAX_PITCH_3D, dGraph::MAX_PITCH_3D, usual.pitch, broken);
            read.zoom = Read_view_value(*view, "zoom", dGraph::MIN_ZOOM_3D, dGraph::MAX_ZOOM_3D, usual.zoom, broken);
        } else {
            broken = true;
        }
        if (broken) {
            graph.view_3d = usual;
            problems.emplace_back("The view of a 3D graph could not be read, it shows the usual view");
        }
        for (const auto& [key, target] : {std::pair("z_from", &graph.z_from), std::pair("z_to", &graph.z_to)}) {
            if (const auto end = object.find(key); end != object.end() && end->is_string()) {
                *target = end->get<std::string>();
            }
        }
        for (const auto& [key, target] : {std::pair("height_colors", &graph.height_colors), std::pair("contours", &graph.contours)}) {
            if (const auto found = object.find(key); found != object.end() && found->is_boolean()) {
                *target = found->get<bool>();
            }
        }
    }

    // Throws std::runtime_error when nothing of the graph can be used. A broken view gives the usual view.
    dGraph::Graph Graph_from_json(const json& object, std::vector<std::string>& problems) {
        if (!object.is_object()) {
            throw std::runtime_error("it is not an object");
        }
        const auto functions = object.find("functions");
        if (functions == object.end() || !functions->is_array()) {
            throw std::runtime_error("\"functions\" must be a list");
        }
        dGraph::Graph graph;
        if (const auto kind = object.find("kind"); kind != object.end()) {
            if (!kind->is_string() || (kind->get<std::string>() != "3d" && kind->get<std::string>() != "2d")) {
                throw std::runtime_error("its \"kind\" is not \"2d\" or \"3d\"");
            }
            graph.three_d = kind->get<std::string>() == "3d";
        }
        for (const json& function : *functions) {
            if (!function.is_object() || !function.contains("text") || !function["text"].is_string()) {
                throw std::runtime_error("a function has no text");
            }
            dGraph::Function loaded{function["text"].get<std::string>()};
            const auto color = function.find("color");
            loaded.color = color != function.end() && color->is_number_integer()
                         ? static_cast<int>(std::clamp<std::int64_t>(color->get<std::int64_t>(), 0, dGraph::COLOR_COUNT - 1))
                         : static_cast<int>(graph.functions.size() % dGraph::COLOR_COUNT);
            const auto visible = function.find("visible");
            loaded.visible = visible == function.end() || !visible->is_boolean() || visible->get<bool>();
            // A missing or broken end of t, u or v keeps the usual one
            for (const auto& [key, target] : {std::pair("t_from", &loaded.t_from), std::pair("t_to", &loaded.t_to),
                                              std::pair("u_from", &loaded.u_from), std::pair("u_to", &loaded.u_to),
                                              std::pair("v_from", &loaded.v_from), std::pair("v_to", &loaded.v_to),
                                              std::pair("area_from", &loaded.area_from), std::pair("area_to", &loaded.area_to)}) {
                const auto end = function.find(key);
                if (end != function.end() && end->is_string()) {
                    *target = end->get<std::string>();
                }
            }
            const auto area = function.find("area");
            loaded.area = area != function.end() && area->is_boolean() && area->get<bool>();
            graph.functions.push_back(std::move(loaded));
        }
        const auto legend = object.find("legend");
        graph.legend = legend == object.end() || !legend->is_boolean() || legend->get<bool>();
        // A broken slider is left out: the slider gets its usual range again
        if (const auto sliders = object.find("sliders"); sliders != object.end() && sliders->is_array()) {
            for (const json& slider : *sliders) {
                const auto number = [&](const char* key) {
                    const auto found = slider.is_object() ? slider.find(key) : slider.end();
                    return found != slider.end() && found->is_number() && std::isfinite(found->get<double>())
                             ? std::optional<double>(found->get<double>())
                             : std::nullopt;
                };
                const std::optional<double> from = number("from");
                const std::optional<double> to = number("to");
                if (slider.is_object() && slider.contains("name") && slider["name"].is_string() && from && to && *from < *to) {
                    graph.sliders.push_back(dGraph::Slider{slider["name"].get<std::string>(), *from, *to});
                }
            }
        }
        if (graph.three_d) {
            Read_view_3d(object, graph, problems);
            return graph;
        }
        const dGraph::View usual;
        bool broken = false;
        if (const auto view = object.find("view"); view != object.end() && view->is_object()) {
            constexpr double FAR = 1e300;
            graph.view.center_x = Read_view_value(*view, "center_x", -FAR, FAR, usual.center_x, broken);
            graph.view.center_y = Read_view_value(*view, "center_y", -FAR, FAR, usual.center_y, broken);
            graph.view.scale_x = Read_view_value(*view, "scale_x", 1e-12, 1e12, usual.scale_x, broken);
            graph.view.scale_y = Read_view_value(*view, "scale_y", 1e-12, 1e12, usual.scale_y, broken);
        } else {
            broken = true;
        }
        if (broken) {
            graph.view = usual;
            problems.emplace_back("The visible area of a graph could not be read, it shows the usual area");
        }
        return graph;
    }

    void Read_graphs(const json& file, lang::Session_state& state, std::vector<std::string>& problems) {
        const auto graphs = file.find("graphs");
        if (graphs == file.end()) {
            return;
        }
        if (!graphs->is_array()) {
            problems.emplace_back("\"graphs\" is not a list, no graphs were loaded");
            return;
        }
        for (const json& graph : *graphs) {
            try {
                state.graphs.push_back(Graph_from_json(graph, problems));
            } catch (const std::exception& e) {
                problems.push_back(std::string("A graph was left out: ") + e.what());
            }
        }
    }

    void Read_why(const json& file, lang::Session_state& state, std::vector<std::string>& problems) {
        const auto why = file.find("why");
        if (why == file.end()) {
            return;
        }
        try {
            if (!why->is_object()) {
                throw std::runtime_error("it is not an object");
            }
            std::vector<dLanguage::Loss> losses;
            if (const auto list = why->find("losses"); list != why->end()) {
                if (!list->is_array()) {
                    throw std::runtime_error("\"losses\" is not a list");
                }
                for (const json& loss : *list) {
                    losses.push_back(Loss_from_json(loss));
                }
            }
            state.last_input = Read_text(*why, "input");
            state.last_losses = std::move(losses);
        } catch (const std::exception& e) {
            problems.push_back(std::string("/why for the last result was left out: ") + e.what());
        }
    }

    void Read_inputs_and_lines(const json& file, lang::Session_state& state, std::vector<std::string>& problems) {
        if (const auto inputs = file.find("inputs"); inputs != file.end()) {
            if (inputs->is_array()) {
                for (const json& input : *inputs) {
                    if (input.is_string()) {
                        state.inputs.push_back(input.get<std::string>());
                    }
                }
            } else {
                problems.emplace_back("\"inputs\" is not a list, the older inputs were left out");
            }
        }
        const auto lines = file.find("lines");
        if (lines == file.end()) {
            return;
        }
        if (!lines->is_array()) {
            problems.emplace_back("\"lines\" is not a list, the console lines were left out");
            return;
        }
        std::size_t broken = 0;
        for (const json& line : *lines) {
            try {
                const std::string kind = Read_text(line, "kind");
                const auto found = std::ranges::find(dConsole::LINE_KIND_NAMES, kind);
                if (found == dConsole::LINE_KIND_NAMES.end()) {
                    throw std::runtime_error("unknown kind");
                }
                dConsole::Line read{static_cast<dConsole::Line_kind>(found - dConsole::LINE_KIND_NAMES.begin()), Read_text(line, "text")};
                if (line.contains("note")) {
                    read.note = Read_text(line, "note");
                }
                if (line.contains("full")) {
                    read.full_text = Read_text(line, "full");
                }
                if (line.contains("copy")) {
                    read.copy_text = Read_text(line, "copy");
                }
                state.lines.push_back(std::move(read));
            } catch (const std::exception&) {
                broken++;
            }
        }
        if (broken > 0) {
            problems.push_back(std::to_string(broken) + " console lines could not be read and were left out");
        }
    }
}

namespace lang {

    std::string Session_to_json(const Session_state& state) {
        ordered_json file;
        file["program"] = PROGRAM;
        file["kind"] = KIND;
        file["version"] = SESSION_FILE_VERSION;
        if (!state.name.empty()) {
            file["name"] = state.name;
        }
        file["settings"] = Settings_to_json(state.settings);

        ordered_json variables = ordered_json::object();
        for (const auto& [name, value] : state.variables.values) {
            variables[name] = Value_to_json(value);
        }
        file["variables"] = std::move(variables);
        ordered_json functions = ordered_json::array();
        for (const auto& [name, function] : state.variables.functions) {
            functions.push_back(function.text);
        }
        file["functions"] = std::move(functions);
        if (state.variables.ans) {
            file["ans"] = Value_to_json(*state.variables.ans);
        }

        ordered_json losses = ordered_json::array();
        for (const dLanguage::Loss& loss : state.last_losses) {
            losses.push_back(Loss_to_json(loss));
        }
        file["why"] = {{"input", state.last_input}, {"losses", std::move(losses)}};
        file["inputs"] = state.inputs;
        ordered_json lines = ordered_json::array();
        for (const dConsole::Line& line : state.lines) {
            ordered_json object;
            object["kind"] = dConsole::LINE_KIND_NAMES.at(static_cast<std::size_t>(line.kind));
            object["text"] = line.text;
            if (!line.note.empty()) {
                object["note"] = line.note;
            }
            if (!line.full_text.empty()) {
                object["full"] = line.full_text;
            }
            if (!line.copy_text.empty()) {
                object["copy"] = line.copy_text;
            }
            lines.push_back(std::move(object));
        }
        file["lines"] = std::move(lines);
        if (!state.graphs.empty()) {
            ordered_json graphs = ordered_json::array();
            for (const dGraph::Graph& graph : state.graphs) {
                graphs.push_back(Graph_to_json(graph));
            }
            file["graphs"] = std::move(graphs);
        }
        // Invalid UTF-8 (it can only come from pasted text) is replaced instead of throwing
        return file.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
    }

    Session_state Session_from_json(std::string_view text, std::vector<std::string>& problems) {
        const json file = json::parse(text, nullptr, false); // No exception: a broken file gives "discarded"
        if (file.is_discarded()) {
            throw std::runtime_error("The file is not valid JSON");
        }
        // A text at "key", else "" (also when it is something else: value() would throw)
        const auto text_at = [&](const char* key) {
            const auto found = file.find(key);
            return found != file.end() && found->is_string() ? found->get<std::string>() : std::string();
        };
        if (!file.is_object() || text_at("program") != PROGRAM || text_at("kind") != KIND) {
            throw std::runtime_error("This is not a session file of ExactCalculator");
        }
        const auto version = file.find("version");
        if (version == file.end() || !version->is_number_integer() || *version < 1) {
            throw std::runtime_error("The session file has no valid version");
        }
        if (*version > SESSION_FILE_VERSION) {
            problems.push_back("The file is from a newer version of ExactCalculator, some parts may be missing");
        }

        Session_state state;
        if (const auto name = file.find("name"); name != file.end()) {
            if (name->is_string()) {
                state.name = name->get<std::string>();
            } else {
                problems.emplace_back("\"name\" is not a text, the tab keeps no name");
            }
        }
        if (const auto settings = file.find("settings"); settings != file.end()) {
            if (settings->is_object()) {
                state.settings = Settings_from_json(*settings, problems);
            } else {
                problems.emplace_back("\"settings\" is not an object, the defaults are used");
            }
        }
        Read_variables(file, state, problems);
        Read_functions(file, state, problems);
        if (const auto ans = file.find("ans"); ans != file.end()) {
            try {
                state.variables.ans = Value_from_json(*ans);
            } catch (const std::exception& e) {
                problems.push_back(std::string("ans was left out: ") + e.what());
            }
        }
        Read_why(file, state, problems);
        Read_inputs_and_lines(file, state, problems);
        Read_graphs(file, state, problems);
        return state;
    }

    std::filesystem::path Get_session_path(const std::filesystem::path& folder, std::string_view name) {
        std::filesystem::path path = util::Text_to_path(std::string(name));
        if (!path.has_root_path()) {
            path = folder / path;
        }
        if (!path.has_extension()) {
            path += ".json";
        }
        return path;
    }

    std::vector<std::string> List_session_files(const std::filesystem::path& folder) {
        std::vector<std::string> names;
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
            if (entry.is_regular_file(error) && entry.path().extension() == ".json") {
                names.push_back(util::Path_to_text(entry.path().stem()));
            }
        }
        std::ranges::sort(names);
        return names;
    }
}
