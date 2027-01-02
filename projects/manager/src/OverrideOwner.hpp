#pragma once

#include <nxui/core/ReadFile.hpp>

#include <string>

namespace switchu::manager {

// Whether an exefs.nsp is ours: its NPDM, which is not compressed, has the name of
// projects/daemon/daemon.json.
inline bool isSwitchUOverride(const char* path) {
    std::string nsp;
    return nxui::readFile(path, nsp, 32 * 1024 * 1024) && nsp.find("SwitchU-Daemon") != std::string::npos;
}

} // namespace switchu::manager
