#pragma once

#include <Geode/Geode.hpp>

#include <string>

namespace sp {
    /// Cached copy of the mod.json settings (kept in sync with the settings popup).
    struct Settings {
        bool        enabled          = true;   // master switch
        bool        autoNextRun      = true;   // advance to the next session/Run automatically
        bool        allowJump        = true;   // "Jump" buttons in the menu
        bool        showOverlay      = true;   // live overlay during practice
        float       overlayScale  = 1.f;
        std::string overlayCorner = "top-right";

        bool               showGoal           = true;     // goal marker on the progress bar
        std::string        goalText           = "Goal!";
        cocos2d::ccColor3B goalColor          = cocos2d::ccc3(255, 200, 40);
        bool               goalColorIsDefault = true;     // still the overlay gold?

        // Discord progress recaps (opt-in).
        bool        discordEnabled = false;
        std::string discordUrl;
        bool        discordToasts  = true;
    };

    /// Default goal color: the gold of the info overlay text.
    /// Must match the "goal-color" default in mod.json (#FFC828).
    cocos2d::ccColor3B goalDefaultColor();

    Settings const& settings();

    /// Re-reads every setting. Called on load and whenever a setting changes.
    void reloadSettings();

    /// Stable, whitespace-free key used to persist practice data per level.
    std::string levelKey(GJGameLevel* level);

    /// Per-level switch inside the Practice+ menu ("Track" tick).
    enum class SessionChoice { Unanswered, Enabled, Skipped };

    void          setSessionChoice(SessionChoice choice);
    SessionChoice sessionChoice();
    /// True only when the mod is enabled AND tracking is active for this level.
    bool trackingActive();

    // ---- implemented in Hooks.cpp (they need the PlayLayer hook) ----

    /// Restarts the level from the given StartPos using GD's own switcher.
    bool jumpToStartPos(int startPosIndex);
    /// 1-based session of the active Run that the player is working on.
    int activeSessionNumber();
    /// 1-based StartPos # of m_startPosObject, or 0.
    int rawStartPosNumber();
}
