#pragma once

#include <string>

namespace uid_filter::hma {
int watch_changes(const std::string& data_root, const std::string& module_dir, bool (*update)());
}
