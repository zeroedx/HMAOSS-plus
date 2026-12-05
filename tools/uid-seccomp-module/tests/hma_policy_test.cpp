#include "hma_policy.h"
#include <cassert>

using namespace uid_filter::hma;

int main() {
    const std::string config = R"({
        "configVersion": 90,
        "templates": {
            "Hidden": {"isWhitelist": false, "appList": ["com.demo.hidden", "com.demo.shared_hidden"]},
            "Visible": {"isWhitelist": true, "appList": ["com.demo.visible", "com.demo.shared_visible",
                "com.demo.shared_hidden", "com.demo.blacklist", "com.demo.whitelist"]}
        },
        "scope": {
            "com.demo.blacklist": {"extraAppList": ["com.demo.extra", "com.demo.uninstalled"], "applyTemplates": ["Hidden"]},
            "com.demo.whitelist": {"useWhitelist": true, "applyTemplates": ["Visible"]},
            "com.demo.inactive": {"useWhitelist": true}
        }
    })";
    const auto installed = parse_inventory(
        "package:com.demo.blacklist uid:10100\n"
        "package:com.demo.whitelist uid:10101\n"
        "package:com.demo.hidden uid:10102\n"
        "package:com.demo.visible uid:10103\n"
        "package:com.demo.shared_hidden uid:10104\n"
        "package:com.demo.shared_visible uid:10104\n"
        "package:com.android.permissioncontroller uid:10105\n"
        "package:com.demo.system uid:10106\n"
        "package:com.demo.extra uid:10107\n");
    assert(installed);
    const Inventory system{{"com.demo.system", 10106}};
    const auto policies = parse_policies(config);
    assert(policies && count_hidden(*policies, *installed, system) == 3);
    assert(count_hidden({}, *installed, system) == 0);

    auto include_system = *policies;
    include_system.scope.at("com.demo.whitelist").exclude_system = false;
    assert(count_hidden(include_system, *installed, system) == 4);
    assert(!parse_policies(config + " true"));
    assert(!parse_policies(R"({"configVersion":91,"scope":{}})"));
    assert(!parse_policies(R"({"configVersion":90,"scope":{"com.demo.app":{"applyTemplates":["Missing"]}}})"));
    const std::string oss_config = R"({
        "configVersion":95, "ignoredPackagesForPresets":["com.demo.extra"],
        "scope":{"com.demo.blacklist":{
            "applyPresets":["Test"], "extraOppositeAppList":["com.demo.visible"],
            "extraAppList":["com.demo.shared_visible"]}}})";
    const std::string presets = R"({"cache":{"Test":["com.demo.hidden","com.demo.visible","com.demo.extra"]}})";
    assert(!parse_policies(oss_config));
    const auto oss = parse_policies(oss_config, presets);
    assert(oss && count_hidden(*oss, *installed, system) == 2);

    assert(!parse_inventory("package:com.demo.invalid uid:4294967296\n"));
    assert(!parse_inventory("Error: user unavailable\n"));
}
