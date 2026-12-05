#include "hma_watch.h"

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <dirent.h>
#include <map>
#include <memory>
#include <poll.h>
#include <string_view>
#include <sys/inotify.h>
#include <thread>
#include <unistd.h>

namespace uid_filter::hma {
namespace {
enum class Directory { Misc, System, Hma, Users, User, Adb, Modules, Standalone, ThisModule };

constexpr uint32_t watched = IN_CLOSE_WRITE | IN_ATTRIB | IN_CREATE | IN_DELETE | IN_MOVED_FROM |
    IN_MOVED_TO | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR | IN_DONT_FOLLOW;
constexpr uint32_t gone = IN_DELETE_SELF | IN_MOVE_SELF | IN_IGNORED;

bool digits(std::string_view name) {
    return !name.empty() && name.find_first_not_of("0123456789") == name.npos;
}

bool hma_directory(std::string_view name) {
    return name.compare(0, 15, "hide_my_applist") == 0;
}

bool relevant(Directory directory, std::string_view name, uint32_t mask) {
    switch (directory) {
    case Directory::Misc: return hma_directory(name);
    case Directory::System:
        return hma_directory(name) || name == "packages.xml" || name == "packages.list" || name == "users";
    case Directory::Hma: return name == "config.json" || name == "preset_cache_v2.json";
    case Directory::Users:
        return name == "userlist.xml" || digits(name) ||
            (name.size() > 4 && name.substr(name.size() - 4) == ".xml" && digits(name.substr(0, name.size() - 4)));
    case Directory::User: return name == "package-restrictions.xml";
    case Directory::Adb: return name == "modules" || name == "modules_update";
    case Directory::Modules: return name == "fgetpriority";
    case Directory::Standalone: return name == "module.prop";
    case Directory::ThisModule:
        return name == "disable" || name == "remove" || (name == "module.prop" && (mask & (IN_DELETE | IN_MOVED_FROM)));
    }
    return false;
}

class Watcher {
    int fd_;
    const std::string& data_root_;
    const std::string& module_dir_;
    std::map<int, Directory> directories_;

public:
    enum class Change { None, Relevant, Stop, Error };

    Watcher(int fd, const std::string& data_root, const std::string& module_dir)
        : fd_(fd), data_root_(data_root), module_dir_(module_dir) {}

    bool refresh() {
        std::map<int, Directory> next;
        const auto add = [&](const std::string& path, Directory type) {
            const int id = inotify_add_watch(fd_, path.c_str(), watched);
            if (id < 0) return false;
            next.emplace(id, type);
            return true;
        };
        const auto children = [&](const std::string& path, Directory type, bool (*matches)(std::string_view)) {
            const auto close_dir = [](DIR* dir) { if (dir) closedir(dir); };
            const std::unique_ptr<DIR, decltype(close_dir)> dir(opendir(path.c_str()), close_dir);
            if (!dir) return;
            while (const auto* entry = readdir(dir.get())) {
                if (matches(entry->d_name)) add(path + "/" + entry->d_name, type);
            }
        };
        if (!add(module_dir_, Directory::ThisModule)) return false;
        const auto misc = data_root_ + "/misc";
        const auto system = data_root_ + "/system";
        const auto users = system + "/users";
        add(misc, Directory::Misc);
        add(system, Directory::System);
        children(misc, Directory::Hma, hma_directory);
        children(system, Directory::Hma, hma_directory);
        add(users, Directory::Users);
        children(users, Directory::User, digits);

        const auto adb = data_root_ + "/adb";
        add(adb, Directory::Adb);
        for (const auto* suffix : {"/modules", "/modules_update"}) {
            const auto modules = adb + suffix;
            add(modules, Directory::Modules);
            add(modules + "/fgetpriority", Directory::Standalone);
        }
        for (const auto& entry : directories_) {
            if (!next.count(entry.first)) inotify_rm_watch(fd_, entry.first);
        }
        directories_.swap(next);
        return true;
    }

    Change read_changes() const {
        alignas(inotify_event) char buffer[8192];
        ssize_t length;
        do { length = read(fd_, buffer, sizeof(buffer)); } while (length < 0 && errno == EINTR);
        if (length < 0 && errno == EAGAIN) return Change::None;
        if (length <= 0) return Change::Error;
        bool refresh_needed = false;
        for (ssize_t offset = 0; offset < length;) {
            const auto& event = *reinterpret_cast<const inotify_event*>(buffer + offset);
            offset += sizeof(event) + event.len;
            if (event.mask & IN_Q_OVERFLOW) {
                refresh_needed = true;
                continue;
            }
            const auto dir = directories_.find(event.wd);
            if (dir == directories_.end()) continue;
            if ((event.mask & gone) && dir->second == Directory::ThisModule) return Change::Stop;
            const std::string_view name = event.len ? event.name : "";
            if ((event.mask & gone) || relevant(dir->second, name, event.mask)) refresh_needed = true;
        }
        return refresh_needed ? Change::Relevant : Change::None;
    }
};

bool active(const std::string& path) {
    return access((path + "/module.prop").c_str(), F_OK) == 0 &&
        access((path + "/disable").c_str(), F_OK) != 0 && access((path + "/remove").c_str(), F_OK) != 0;
}

int run_watcher(int fd, const std::string& data_root, const std::string& module_dir, bool (*update)()) {
    Watcher watcher(fd, data_root, module_dir);
    while (active(module_dir)) {
        if (!watcher.refresh() || !update()) return 1;
        for (;;) {
            pollfd descriptor{fd, POLLIN, 0};
            int ready;
            do { ready = poll(&descriptor, 1, -1); } while (ready < 0 && errno == EINTR);
            if (ready <= 0 || !(descriptor.revents & POLLIN)) return 1;
            const auto change = watcher.read_changes();
            if (change == Watcher::Change::None) continue;
            if (change == Watcher::Change::Stop) return 0;
            if (change == Watcher::Change::Error) return 1;
            break;
        }

        // Coalesce atomic renames and the writes that immediately follow them.
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        for (;;) {
            const auto pending = watcher.read_changes();
            if (pending == Watcher::Change::None) break;
            if (pending == Watcher::Change::Stop) return 0;
            if (pending == Watcher::Change::Error) return 1;
        }
    }
    return 0;
}
}  // namespace

int watch_changes(const std::string& data_root, const std::string& module_dir, bool (*update)()) {
    const int fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    if (fd < 0) {
        if (active(module_dir)) update();
        return 1;
    }
    const int result = run_watcher(fd, data_root, module_dir, update);
    close(fd);
    return result;
}
}
