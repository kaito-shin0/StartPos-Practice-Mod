#pragma once

#include "StartPos.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace sp::autoswitch {
    /// One per source (clone) level. "Run N (from 0%) -> StartPos #N".
    struct Profile {
        std::string key;              // sp::levelKey() of the clone level
        std::string name;             // clone level name, for display
        int         originalLevelID = 0;  // rated Demon / original level to open
        int         nextRun         = 1;  // current run target (1-based)
        bool        enabled         = true;
        int         switches        = 0;  // completed auto-switches (informational)
        // Key this clone's practice stats are saved under (sp::levelKey of the
        // clone). Used to combine its runs into the original's all-runs recap.
        std::string statsKey;
        // Value-only checkpoints copied from the clone. No live GameObject pointers.
        std::vector<StartPosInfo> checkpoints;
        // StartPos copy this profile was linked from, used by the Back button.
        // backLevelID > 0 means an uploaded level; 0 means a local/editor copy
        // that is found by backName. Values only, never live object pointers.
        int         backLevelID = 0;
        std::string backName;
    };

    /// Accepts only a plain decimal level ID between 1 and 2,000,000,000.
    std::optional<long long> parseLevelID(std::string const& text);
    /// Empty string when the ID is usable, otherwise why it is not.
    std::string levelIDError(std::string const& text);

    struct Target {
        bool ok            = false;
        int  run           = 1;
        int  startPosIndex = -1;
        int  startPosNumber = 0;
        float percent      = 0.f;
        std::string reason;
    };

    /// Run 1 -> StartPos #1, Run N -> StartPos #N. Missing StartPos is a reason, never a crash.
    Target resolveTarget(Profile const& profile, std::vector<StartPosInfo> const& poses);

    struct Decision {
        bool   trigger        = false;
        int    originalLevelID = 0;
        Target target;
        std::string reason;   // why it did/did not trigger
    };

    /// All guards in one pure function so they can be tested without Geometry Dash.
    /// fromZero == the player is playing from 0% (no active StartPosObject).
    Decision evaluate(Profile const& profile,
                      std::vector<StartPosInfo> const& poses,
                      bool globallyEnabled,
                      bool fromZero,
                      bool alreadyTriggered,
                      bool transitionBusy,
                      bool alive,
                      bool paused,
                      float playerX,
                      float spawnX);

    /// Remember which practice save key this clone uses, so a recap opened
    /// later on the original can find the clone's runs.
    std::string cloneStatsKey(Profile const& profile);

    /// Increments the run target after opening the original level.
    void advanceAfterSwitch(Profile& profile);

    std::string encodeName(std::string const& name);
    std::string decodeName(std::string const& encoded);

    /// Separate, independent store: never touches the existing practice-runs save.
    class ProfileStore {
    public:
        static ProfileStore& get();
        Profile& forLevel(std::string const& key, std::string const& name);
        Profile* find(std::string const& key);
        Profile* forOriginal(int originalID);
        bool hasOriginal(int originalID);
        bool link(std::string const& cloneKey, int originalID);
        bool capture(std::string const& cloneKey, std::vector<StartPosInfo> const& poses);
        /// Remembers which StartPos copy this profile came from (Back button).
        bool rememberOrigin(std::string const& cloneKey, int levelID, std::string const& name);
        std::string originalStatsKey(Profile const& profile) const;
        void save();
        std::size_t size() const;
        void resetForTests();
    private:
        void loadIfNeeded();
        std::map<std::string, Profile> m_profiles;
        std::map<int, std::string> m_originalProfiles;
        bool m_loaded = false;
    };

    /// Implemented in AutoSwitchStorage.cpp (Geode) or stubbed by tests.
    std::string profileSavePath();
}
