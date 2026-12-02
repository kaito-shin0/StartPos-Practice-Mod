#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>
#include "Mod.hpp"

using namespace geode::prelude;

// Hook code lives in Hooks.cpp. Nothing here contacts the network or switches
// levels: the mod only tracks runs and draws its overlay.
$on_mod(Loaded) {
    sp::reloadSettings();
    listenForAllSettingChanges([](std::string_view, std::shared_ptr<SettingV3>) {
        sp::reloadSettings();
    });
}
