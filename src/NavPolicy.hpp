#pragma once

// Pure clone/original navigation policy. No Geode headers: this decides which
// level the Back button opens and refuses unsafe targets. Unit tested in
// tests/visual_tests.cpp.

#include <string>

namespace sp::nav {
    /// Practice save keys look like "level-<id>" for uploaded levels and
    /// "local-<sanitized name>" for copies that only exist on the device.
    inline int idFromKey(std::string const& key) {
        const std::string prefix = "level-";
        if (key.rfind(prefix, 0) != 0) return 0;
        const std::string digits = key.substr(prefix.size());
        if (digits.empty() || digits.size() > 10) return 0;
        for (char c : digits) {
            if (c < '0' || c > '9') return 0;
        }
        long long id = 0;
        for (char c : digits) id = id * 10 + (c - '0');
        if (id < 1 || id > 2000000000LL) return 0;
        return static_cast<int>(id);
    }

    struct BackTarget {
        enum class Kind { None, LevelID, LocalCopy };
        Kind        kind    = Kind::None;
        int         levelID = 0;
        std::string name;
        std::string reason;
    };

    /// `originKey` is the practice key captured when the clone was linked.
    /// `hasLiveLevel` means this session still holds the actual GJGameLevel, so
    /// even a local copy can be reopened without touching the filesystem.
    inline BackTarget resolve(std::string const& originKey, std::string const& displayName,
                              bool hasLiveLevel) {
        BackTarget out;
        out.name = displayName;
        if (originKey.empty() && !hasLiveLevel) {
            out.reason = "No StartPos copy saved for this original yet.";
            return out;
        }
        if (const int id = idFromKey(originKey); id > 0) {
            out.kind    = BackTarget::Kind::LevelID;
            out.levelID = id;
            return out;
        }
        if (hasLiveLevel) {
            out.kind = BackTarget::Kind::LocalCopy;
            return out;
        }
        out.reason = "The StartPos copy is local to this device. Open it once to re-link it.";
        return out;
    }

    /// Never open the level we are already inside.
    inline bool selfTarget(BackTarget const& target, int currentLevelID, bool currentEditable) {
        if (target.kind == BackTarget::Kind::None) return true;
        if (target.kind == BackTarget::Kind::LevelID && !currentEditable &&
            target.levelID == currentLevelID) {
            return true;
        }
        return false;
    }
}
