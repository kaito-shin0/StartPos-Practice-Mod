#include "AutoSwitchStorage.hpp"
#include <Geode/Geode.hpp>

std::string sp::autoswitch::autoSwitchSavePath() {
    return (geode::Mod::get()->getSaveDir() / "auto-switch-profiles.txt").string();
}

void sp::autoswitch::reportAutoSwitchSaveFailure() {
    geode::log::warn("[StartPos Practice+] Could not write auto-switch profiles");
}
