#include "hma_policy.h"
#include "hma_watch.h"
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace uid_filter::hma {
namespace {
constexpr size_t max_config = 1024 * 1024;

bool trusted(const struct stat& info) {
    return (info.st_uid == 0 || info.st_uid == 1000) && !(info.st_mode & 0022);
}

std::optional<std::string> read_data(int directory, const char* name) {
    const int fd = openat(directory, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) return {};
    struct stat info{};
    if (fstat(fd, &info) || !S_ISREG(info.st_mode) || !trusted(info) ||
        info.st_size <= 0 || size_t(info.st_size) > max_config) {
        close(fd);
        return {};
    }
    std::string output;
    char buffer[4096];
    ssize_t count;
    do {
        count = read(fd, buffer, sizeof(buffer));
        if (count > 0) output.append(buffer, size_t(count));
    } while ((count > 0 || (count < 0 && errno == EINTR)) && output.size() <= max_config);
    close(fd);
    if (count != 0 || output.size() != size_t(info.st_size)) return {};
    return output;
}

struct ConfigFiles {
    std::string config, presets;
};

std::optional<ConfigFiles> read_config() {
    const auto close_dir = [](DIR* dir) { if (dir) closedir(dir); };
    std::optional<ConfigFiles> files;
    for (const char* parent : {"/data/misc", "/data/system"}) {
        std::unique_ptr<DIR, decltype(close_dir)> dir(opendir(parent), close_dir);
        if (!dir) continue;
        while (const auto* entry = readdir(dir.get())) {
            if (std::string_view(entry->d_name).find("hide_my_applist") != 0) continue;
            const int child = openat(dirfd(dir.get()), entry->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (child < 0) continue;
            struct stat info{};
            if (fstat(child, &info) || !trusted(info)) {
                close(child);
                continue;
            }
            auto config = read_data(child, "config.json");
            auto presets = config ? read_data(child, "preset_cache_v2.json") : std::nullopt;
            close(child);
            if (!config) continue;
            if (files) return {};
            files = ConfigFiles{std::move(*config), presets.value_or("")};
        }
    }
    return files;
}

std::optional<std::string> read_command(const std::string& arguments) {
    const std::string command = "/system/bin/timeout -s KILL 5 /system/bin/cmd " + arguments;
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) return {};
    std::string output;
    char buffer[4096];
    while (const auto count = fread(buffer, 1, sizeof(buffer), pipe)) {
        output.append(buffer, count);
        if (output.size() > max_config) break;
    }
    const bool error = ferror(pipe);
    if (pclose(pipe) != 0 || error || output.size() > max_config || output.empty()) return {};
    return output;
}

std::optional<Inventory> package_inventory(uint32_t user, bool system) {
    const auto output = read_command("package list packages -U --user " +
        std::to_string(user) + (system ? " -s" : ""));
    return output ? parse_inventory(*output) : std::nullopt;
}

std::optional<uint32_t> current_user() {
    auto user = read_command("activity get-current-user");
    if (!user) return {};
    auto end = user->find_last_not_of("\r\n");
    if (end == user->npos) return {};
    user->resize(end + 1);
    if (user->size() > 5 || user->find_first_not_of("0123456789") != user->npos) return {};
    return uint32_t(std::stoul(*user));
}
}  // namespace

std::optional<size_t> current_hidden_count() {
    const auto config = read_config();
    if (!config) return {};
    const auto policies = parse_policies(config->config, config->presets);
    if (!policies) return {};
    if (policies->scope.empty()) return 0;

    const auto user = current_user();
    if (!user) return {};
    const auto installed = package_inventory(*user, false);
    if (!installed) return {};
    Inventory system;
    const bool needs_system = std::any_of(policies->scope.begin(), policies->scope.end(), [&](const auto& entry) {
        return installed->count(entry.first) && entry.second.whitelist && entry.second.exclude_system;
    });
    if (needs_system) {
        auto snapshot = package_inventory(*user, true);
        if (!snapshot) return {};
        for (const auto& [name, uid] : *snapshot) {
            const auto entry = installed->find(name);
            if (entry == installed->end() || entry->second != uid) return {};
        }
        system = std::move(*snapshot);
    }
    return count_hidden(*policies, *installed, system);
}
}  // namespace uid_filter::hma

namespace {
bool publish_count() {
    try {
        const auto count = uid_filter::hma::current_hidden_count();
        return (count ? std::printf("%zu\n", *count) : std::puts("-")) >= 0 && std::fflush(stdout) == 0;
    } catch (...) {
        return std::puts("-") >= 0 && std::fflush(stdout) == 0;
    }
}
}

int main(int argc, char* argv[]) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--watch" && argv[2][0] == '/')
            return uid_filter::hma::watch_changes("/data", argv[2], publish_count);
        if (argc != 1) return 2;
        const auto count = uid_filter::hma::current_hidden_count();
        if (!count) return 1;
        return std::printf("%zu\n", *count) < 0 ? 1 : 0;
    } catch (...) {
        return 1;
    }
}
