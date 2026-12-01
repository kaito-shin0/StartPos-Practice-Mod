#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>
#include "DiscordWebhook.hpp"
#include "Mod.hpp"
#include "Tracker.hpp"
#include "AutoSwitchProfiles.hpp"

using namespace geode::prelude;

// Hook code stays in Hooks.cpp; the overlay and goal indicator are unchanged.
// Gameplay completions are emitted when the original attempt ends, so a fluke
// beyond its goal is included even if auto-next already selected another Run.
$on_mod(Loaded) {
    sp::reloadSettings();
    sp::Tracker::get().setCompletionObserver([](sp::ProgressReport report) {
        sp::discord::notify(sp::discord::enqueue(std::move(report)));
    });
    listenForAllSettingChanges([](std::string_view, std::shared_ptr<SettingV3>) {
        sp::reloadSettings();
    });

    // Clone -> original level auto-switch: per-level profiles live in their
    // own save file (auto-switch-profiles.txt), separate from practice runs.
    sp::autoswitch::ProfileStore::get();
    log::info("Run auto-switch profiles ready");
}