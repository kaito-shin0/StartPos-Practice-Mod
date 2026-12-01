#pragma once

#include <Geode/Geode.hpp>

#include <string>

namespace sp {
    /// Cached copy of the mod.json settings (kept in sync with the settings popup).
    struct Settings {
        bool        enabled          = true;   // master switch
        bool        autoNextRun      = true;   // auto-advance when all sessions done
        bool        autoJumpSession  = true;   // auto-jump to next session on death/respawn after completing one
        bool        autoJumpForward  = false;  // false = backward (10->9->8), true = forward (5->6->7)
        bool        askOnPause       = true;   // one-time prompt when pausing
        bool        allowJump        = true;   // "Jump" buttons in the menu
        bool        keepStartPos     = true;   // respawn at the chosen StartPos
        bool        showOverlay      = true;   // live overlay during practice
        float       overlayScale  = 1.f;
        std::string overlayCorner = "top-right";

        bool               showGoal           = true;     // goal marker on the progress bar
        std::string        goalText           = "Goal!";
        cocos2d::ccColor3B goalColor          = cocos2d::ccc3(255, 200, 40);
        bool               goalColorIsDefault = true;     // still the overlay gold?

        bool               discordToasts      = true;     // short status messages for Discord recaps

        bool               autoSwitchEnabled  = true;     // clone -> original level auto-switch
    };

    /// Default goal color: the gold of the info overlay text.
    /// Must match the "goal-color" default in mod.json (#FFC828).
    cocos2d::ccColor3B goalDefaultColor();

    Settings const& settings();

    /// Re-reads every setting. Called on load and whenever a setting changes.
    void reloadSettings();

    /// Stable, whitespace-free key used to persist practice data per level.
    std::string levelKey(GJGameLevel* level);

    /// What the player answered when the pause menu prompt showed up.
    enum class SessionChoice { Unanswered, Enabled, Skipped };

    void          setSessionChoice(SessionChoice choice);
    SessionChoice sessionChoice();
    /// True only when the mod is enabled AND tracking is active for this level.
    bool trackingActive();

    // ---- implemented in Hooks.cpp (they need the PlayLayer hook) ----

    /// Restarts the level from the session's StartPos and keeps respawning there.
    bool jumpToStartPos(int sessionIndex);
    /// Session index (0..sessionCount-1) in the current Run matching m_startPosObject, or -1.
    int activeStartPosIndex();
    /// 1-based StartPos # (1..N) of m_startPosObject even if skipped in this Run, or 0.
    int rawStartPosNumber();
    /// If the current target StartPos is skipped in the newly active Run, moves
    /// target to the last valid StartPos of the new Run for the next respawn.
    void syncTargetForCurrentRun();

    /// Sends the all-runs recap to Discord right now (the "Send recap" button).
    void sendRecapNow();

    /// Cycles Auto-Jump mode in the Practice+ menu: Backward (10->9) -> Forward (5->6) -> Off -> Backward.
    void cycleAutoJumpMode();
}
