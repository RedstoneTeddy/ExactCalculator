#include "open_tabs.hpp"

#include <system_error>

#include "json.hpp"

#include "../utilities/file_handler.hpp"

// "Library-private" functions
namespace {
    using nlohmann::json;

    constexpr const char* INDEX_FILE = "tabs.json";
    constexpr int OPEN_TABS_VERSION = 1;

    std::string Tab_file_name(std::size_t index) {
        return "tab_" + std::to_string(index + 1) + ".json";
    }

    // The tab files of an earlier start, so a closed tab does not come back
    void Remove_old_files(const std::filesystem::path& folder) {
        std::error_code error;
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, error)) {
            const std::string name = util::Path_to_text(entry.path().filename());
            if (name.starts_with("tab_") && name.ends_with(".json")) {
                std::error_code ignored;
                std::filesystem::remove(entry.path(), ignored);
            }
        }
    }
}

namespace lang {

    std::filesystem::path Get_default_open_tabs_folder() {
        return util::Get_program_folder() / "autosave";
    }

    void Save_open_tabs(const std::filesystem::path& folder, std::span<const Console* const> consoles, std::size_t focused) {
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        if (error) {
            throw std::runtime_error("Could not create " + util::Path_to_text(folder) + ": " + error.message());
        }
        Remove_old_files(folder);
        json tabs = json::array();
        std::size_t focused_index = 0;
        for (std::size_t i = 0; i < consoles.size(); i++) {
            const Console& console = *consoles[i];
            if (console.Is_empty() && console.Get_name().empty()) {
                continue;
            }
            if (i == focused) {
                focused_index = tabs.size();
            }
            const std::string name = Tab_file_name(tabs.size());
            util::Write_file(folder / name, Session_to_json(console.Get_state()));
            tabs.push_back({{"autosave", name}, {"file", util::Path_to_text(console.Get_file())},
                            {"unsaved", console.Has_unsaved_changes()}});
        }
        const json index = {{"version", OPEN_TABS_VERSION}, {"tabs", std::move(tabs)}, {"focused", focused_index}};
        util::Write_file(folder / INDEX_FILE, index.dump(4) + "\n");
    }

    std::vector<Restored_tab> Load_open_tabs(const std::filesystem::path& folder, std::size_t& focused,
                                             std::vector<std::string>& problems) {
        focused = 0;
        std::vector<Restored_tab> restored;
        const std::optional<std::string> text = util::Try_read_file(folder / INDEX_FILE);
        if (!text) {
            return restored;
        }
        const json index = json::parse(*text, nullptr, false);
        if (!index.is_object() || !index.contains("tabs") || !index["tabs"].is_array()) {
            problems.emplace_back("The list of the last tabs (" + util::Path_to_text(folder / INDEX_FILE) + ") is broken");
            return restored;
        }
        const json& tabs = index["tabs"];
        std::size_t wanted_focus = 0;
        if (const auto found = index.find("focused"); found != index.end() && found->is_number_unsigned()) {
            wanted_focus = found->get<std::size_t>();
        }
        for (std::size_t i = 0; i < tabs.size(); i++) {
            const json& tab = tabs[i];
            if (!tab.is_object() || !tab.contains("autosave") || !tab["autosave"].is_string()) {
                problems.push_back("Tab " + std::to_string(i + 1) + " of the last start is broken");
                continue;
            }
            const std::filesystem::path path = folder / util::Text_to_path(tab["autosave"].get<std::string>());
            const std::optional<std::string> session = util::Try_read_file(path);
            if (!session) {
                problems.push_back("The file " + util::Path_to_text(path) + " is missing");
                continue;
            }
            Restored_tab restored_tab;
            try {
                std::vector<std::string> session_problems;
                restored_tab.state = Session_from_json(*session, session_problems);
                problems.insert(problems.end(), session_problems.begin(), session_problems.end());
            } catch (const std::exception& e) {
                problems.push_back("Could not read " + util::Path_to_text(path) + ": " + e.what());
                continue;
            }
            if (const auto file = tab.find("file"); file != tab.end() && file->is_string()) {
                restored_tab.file = util::Text_to_path(file->get<std::string>());
            }
            if (const auto unsaved = tab.find("unsaved"); unsaved != tab.end() && unsaved->is_boolean()) {
                restored_tab.unsaved = unsaved->get<bool>();
            }
            if (i == wanted_focus) {
                focused = restored.size();
            }
            restored.push_back(std::move(restored_tab));
        }
        return restored;
    }
}
