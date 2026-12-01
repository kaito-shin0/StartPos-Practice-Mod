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
    bool transitionBusy();
    Profile* activeProfile();
    std::string const& activeProfileKey();
}
