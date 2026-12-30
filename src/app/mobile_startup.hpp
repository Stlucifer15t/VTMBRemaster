#pragma once

#include "openbl/vfs/mod_list.hpp"
#include <optional>
#include <string>
#include <vector>

namespace openbl::app {

// args.txt supplies optional launch settings, not a second folder picker.
// Only the Android cold-start file goes through this: desktop CLI arguments
// and in-app Mods -> Play/Browse keep their existing explicit-path semantics.
inline std::vector<std::string> mobile_startup_arguments(const std::vector<std::string>& file_args,
                                                        const std::optional<std::filesystem::path>& selected) {
    if (!selected) return file_args;
    const auto root = vfs::install_root(*selected);
    if (!root) return file_args;
    std::vector<std::string> result;
    for (std::size_t i = 0; i < file_args.size(); ++i) {
        if (file_args[i] == "--game") {
            if (i + 1 < file_args.size() && !file_args[i + 1].starts_with("--")) ++i;
        } else {
            result.push_back(file_args[i]);
        }
    }
    result.insert(result.end(), {"--game", root->string()});
    return result;
}

} // namespace openbl::app
