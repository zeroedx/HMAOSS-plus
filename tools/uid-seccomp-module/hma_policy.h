#pragma once

#include "../../third_party/picojson/picojson.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>

namespace uid_filter::hma {

inline bool valid_package(std::string_view package) {
    return !package.empty() && package.size() <= 255 &&
        package.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.") == package.npos;
}

struct Policy {
    bool whitelist = false;
    bool exclude_system = true;
    std::set<std::string> extra, opposite, packages, presets;
    bool oss = false;
};

inline bool read_names(const picojson::value& object, const char* key, std::set<std::string>& names) {
    if (!object.contains(key)) return true;
    const auto& value = object.get(key);
    if (!value.is<picojson::array>()) return false;
    for (const auto& item : value.get<picojson::array>()) {
        if (!item.is<std::string>()) return false;
        names.insert(item.get<std::string>());
    }
    return true;
}

inline std::optional<Policy> scope_policy(const picojson::value& entry, const picojson::value& templates, bool oss) {
    if (!entry.is<picojson::object>()) return {};
    Policy policy;
    policy.oss = oss;
    for (const auto& item : {std::pair{"useWhitelist", &policy.whitelist},
                             std::pair{"excludeSystemApps", &policy.exclude_system}}) {
        if (!entry.contains(item.first)) continue;
        const auto& value = entry.get(item.first);
        if (!value.is<bool>()) return {};
        *item.second = value.get<bool>();
    }
    std::set<std::string> template_names;
    if (!read_names(entry, "applyTemplates", template_names) || !read_names(entry, "extraAppList", policy.extra)) return {};
    if (oss && (!read_names(entry, "extraOppositeAppList", policy.opposite) ||
                !read_names(entry, "applyPresets", policy.presets))) return {};
    for (const auto& name : template_names) {
        if (!templates.is<picojson::object>()) return {};
        const auto& tpl = templates.get(name);
        if (!tpl.is<picojson::object>() || !tpl.contains("appList") || !read_names(tpl, "appList", policy.packages)) return {};
    }
    return policy;
}

using Policies = std::map<std::string, Policy>;

inline std::optional<picojson::value> parse_object(const std::string& json) {
    picojson::value root;
    auto end = json.begin();
    if (!picojson::parse(root, end, json.end()).empty() || !root.is<picojson::object>()) return {};
    if (std::any_of(end, json.end(), [](char c) { return c != ' ' && c != '\n' && c != '\r' && c != '\t'; })) return {};
    return root;
}

struct Rules {
    Policies scope;
    std::set<std::string> gms_connected, ignored;
};

inline bool gms(std::string_view caller) {
    return caller == "com.google.android.gms" || caller == "com.google.android.gsf";
}

inline std::optional<Rules> parse_policies(const std::string& config, const std::string& cached_presets = {}) {
    const auto root = parse_object(config);
    if (!root || !root->get("configVersion").is<double>()) return {};
    const double version = root->get("configVersion").get<double>();
    if (version != 90 && version != 95) return {};
    const bool oss = version == 95;
    const auto& scope = root->get("scope");
    if (!scope.is<picojson::object>()) return {};
    const auto& templates = root->get("templates");
    Rules rules;
    bool requires_cache = false;
    for (const auto& [caller, entry] : scope.get<picojson::object>()) {
        auto policy = scope_policy(entry, templates, oss);
        if (!valid_package(caller) || !policy) return {};
        requires_cache |= oss && (!policy->presets.empty() || (gms(caller) && !policy->packages.empty()));
        rules.scope.emplace(caller, std::move(*policy));
    }
    if (!requires_cache) return rules;

    const auto cache = parse_object(cached_presets);
    if (!cache || !cache->get("cache").is<picojson::object>() ||
        !read_names(*cache, "riskyPackageCache", rules.gms_connected) ||
        !read_names(*root, "ignoredPackagesForPresets", rules.ignored)) return {};
    rules.gms_connected.insert("com.anydesk.anydeskandroid");
    const auto& entries = cache->get("cache");
    for (auto& [caller, policy] : rules.scope) {
        std::set<std::string> packages;
        for (const auto& preset : policy.presets) {
            if (!entries.contains(preset) || !read_names(entries, preset.c_str(), packages)) return {};
        }
        policy.presets = std::move(packages);
    }
    return rules;
}

inline bool hidden(const Rules& rules, const Policy& policy, std::string_view caller, const std::string& target, bool system) {
    // HMA exposes these framework packages even when a whitelist is active.
    static constexpr std::array<std::string_view, 12> always_visible{
        "android", "android.media", "android.uid.system", "android.uid.shell", "android.uid.systemui",
        "com.android.permissioncontroller", "com.android.providers.downloads", "com.android.providers.downloads.ui",
        "com.android.providers.media", "com.android.providers.media.module", "com.android.providers.settings",
        "com.google.android.providers.media.module"
    };
    const auto excluded = [&](std::string_view package) {
        if (policy.oss && (package == "com.miui.securitycenter" || package == "com.google.android.permissioncontroller"))
            return true;
        if (!policy.oss && package == "com.google.android.webview") return true;
        return std::find(always_visible.begin(), always_visible.end(), package) != always_visible.end();
    };
    if (caller == target || excluded(caller) || excluded(target)) return false;
    if (policy.oss) {
        if (caller == "org.frknkrc44.hma_oss") return false;
        if (policy.extra.count(target)) return !policy.whitelist;
        if (policy.opposite.count(target)) return policy.whitelist;
        const bool have_gms = rules.gms_connected.count(target) != 0;
        if (policy.packages.count(target)) return !policy.whitelist && !(gms(caller) && have_gms);
        if (policy.presets.count(target) && !rules.ignored.count(target))
            return !((gms(caller) || caller == "com.android.vending") && have_gms);
    } else {
        if (gms(caller) && target == "com.tsng.hidemyapplist") return false;
        if (policy.whitelist && policy.exclude_system && system) return false;
        if (policy.extra.count(target) || policy.packages.count(target)) return !policy.whitelist;
    }
    return policy.whitelist && !(policy.exclude_system && system);
}

using Inventory = std::map<std::string, uint32_t>;

inline std::optional<Inventory> parse_inventory(const std::string& output) {
    std::istringstream stream(output);
    Inventory inventory;
    std::string line;
    while (std::getline(stream, line)) {
        const auto sep = line.find(" uid:");
        if (line.compare(0, 8, "package:") != 0 || sep == line.npos) return {};
        auto name = line.substr(8, sep - 8);
        auto id = line.substr(sep + 5);
        if (!valid_package(name) || id.empty() || id.size() > 10 || id.find_first_not_of("0123456789") != id.npos) return {};
        const auto uid = std::stoull(id);
        if (uid > UINT32_MAX || !inventory.emplace(std::move(name), uint32_t(uid)).second) return {};
    }
    return inventory;
}

inline size_t count_hidden(const Rules& rules, const Inventory& installed, const Inventory& system) {
    std::set<std::string> result;
    for (const auto& [caller, policy] : rules.scope) {
        if (!installed.count(caller)) continue;
        for (const auto& [target, uid] : installed) {
            if (hidden(rules, policy, caller, target, system.count(target) != 0)) result.insert(target);
        }
    }
    return result.size();
}

}  // namespace uid_filter::hma
