#include "Mod.hpp"

#include "Discord.hpp"

#include <cctype>
#include <memory>
#include <string>
#include <string_view>

using namespace geode::prelude;

namespace sp {
namespace {
    Settings      g_settings;
    SessionChoice g_choice = SessionChoice::Unanswered;
}

Settings const& settings() {
    return g_settings;
}

ccColor3B goalDefaultColor() {
    return ccc3(255, 200, 40);
}

void reloadSettings() {
    auto* mod = Mod::get();
    g_settings.showGoal  = mod->getSettingValue<bool>("show-goal");
    g_settings.goalText  = mod->getSettingValue<std::string>("goal-text");
    g_settings.goalColor = mod->getSettingValue<ccColor3B>("goal-color");
    {
        const auto def = goalDefaultColor();
        const auto c   = g_settings.goalColor;
        g_settings.goalColorIsDefault = c.r == def.r && c.g == def.g && c.b == def.b;
    }
    g_settings.enabled          = mod->getSettingValue<bool>("enabled");
    g_settings.autoNextRun      = mod->getSettingValue<bool>("auto-next-run");
    g_settings.allowJump     = mod->getSettingValue<bool>("allow-jump");
    g_settings.showOverlay   = mod->getSettingValue<bool>("show-overlay");
    g_settings.overlayScale  = static_cast<float>(mod->getSettingValue<double>("overlay-scale"));
    g_settings.overlayCorner = mod->getSettingValue<std::string>("overlay-corner");

    // A changed or disabled webhook must never deliver a queued recap later.
    const bool        hadDiscord = g_settings.discordEnabled;
    const std::string oldUrl     = g_settings.discordUrl;

    g_settings.discordEnabled = mod->getSettingValue<bool>("discord-enabled");
    g_settings.discordUrl     = mod->getSettingValue<std::string>("discord-url");
    g_settings.discordToasts  = mod->getSettingValue<bool>("discord-toasts");

    if ((hadDiscord && !g_settings.discordEnabled) || oldUrl != g_settings.discordUrl) {
        discord::cancelPending();
    }
}

std::string levelKey(GJGameLevel* level) {
    if (!level) return "none";

    // Uploaded levels have a positive ID -> the cleanest key.
    const int id = static_cast<int>(level->m_levelID);
    if (id > 0) {
        return fmt::format("level-{}", id);
    }

    // Local / editor levels: fall back to a sanitized name.
    std::string name = level->m_levelName;
    if (name.empty()) return "untitled";
    for (auto& c : name) {
        if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
    }
    return fmt::format("local-{}", name);
}

void setSessionChoice(SessionChoice choice) {
    g_choice = choice;
}

SessionChoice sessionChoice() {
    return g_choice;
}

bool trackingActive() {
    if (!g_settings.enabled) return false;
    // Tracking is on by default; the menu's Track tick can pause it for a level.
    return g_choice != SessionChoice::Skipped;
}
}
