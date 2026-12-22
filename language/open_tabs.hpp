#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "console.hpp"
#include "session_file.hpp"

// The console tabs at the end of the program, so the next start opens them again (the setting "restore_tabs").
// The folder holds "tabs.json" (the order, the file of each tab, the focused tab) and one session file per tab.

namespace lang {

    // "autosave" next to the program
    std::filesystem::path Get_default_open_tabs_folder();

    // Writes every console that is not empty and replaces what the folder held before. "focused": the index of the
    // focused console in "consoles". Throws std::runtime_error when a file can not be written.
    void Save_open_tabs(const std::filesystem::path& folder, std::span<const Console* const> consoles, std::size_t focused);

    struct Restored_tab {
        Session_state state;
        std::filesystem::path file; // Its session file (after /save or /load), or empty
        bool unsaved = false;       // It had changes that were not saved
    };
    // The tabs in their order. "focused" is set to the index of the focused one (0 when there are none). A missing
    // folder gives nothing; a broken tab is left out, and "problems" says why.
    std::vector<Restored_tab> Load_open_tabs(const std::filesystem::path& folder, std::size_t& focused,
                                             std::vector<std::string>& problems);
}
