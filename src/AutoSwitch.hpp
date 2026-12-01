#pragma once
#include "AutoSwitchProfiles.hpp"
class GJGameLevel;
class PlayLayer;
class PlayerObject;
class StartPosObject;

namespace sp::autoswitch {
    void onLevelEnter(GJGameLevel* level);
    bool isOriginalLevel(GJGameLevel* level);
    bool inOriginal();
    void captureClone(std::vector<StartPosInfo> const& poses);
    bool saveOriginalID(int levelID);
    void saveOriginalRun(int run);
    std::string currentTrackingKey();
    bool tryAutoSwitch(PlayLayer*, StartPosObject*, PlayerObject*, float spawnX, bool& triggered);
    void requestSwitchToOriginal(int levelID, bool manual = false);
    /// True when the Back button has somewhere to go (linked original only).
    bool canReturnToClone();
    /// Reopens the StartPos copy this original was linked from. Safe to call
    /// from the pause menu: it never submits a score and never edits the level.
    void requestReturnToClone();
    bool transitionBusy();
    /// True once, on the first PlayLayer created by a level switch (either
    /// direction). Used to run the one-shot visual repair pass.
    bool consumeSwitchedEntry();
    Profile* activeProfile();
    std::string const& activeProfileKey();
}
