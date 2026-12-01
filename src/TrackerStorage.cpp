#include "TrackerStorage.hpp"
#include <Geode/Geode.hpp>

std::string sp::practiceSavePath() {
    return (geode::Mod::get()->getSaveDir() / "practice-runs-v2.txt").string();
}

void sp::reportSaveFailure() {
    geode::log::warn("[StartPos Practice+] Could not write run data");
}