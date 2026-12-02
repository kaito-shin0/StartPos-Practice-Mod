#pragma once

// Pure rule for the from-0% practice mode (v1.13).
//
// There is no separate "original" level any more. Every Run is played from 0%
// inside this StartPos level:
//
//   Run 1    0% -> StartPos #1
//   Run 2    0% -> StartPos #2
//   ...
//   Run N    0% -> StartPos #N
//   Run N+1  0% -> 100%          (the full level, as the last step)
//
// Each Run has exactly one session, and that session always starts at 0%.
//
// No Geode headers: unit tested in tests/zero_tests.cpp.

#include <algorithm>
#include <cmath>
#include <string>

namespace sp::zero {
    /// Number of tracked Runs for a level with `startPosCount` StartPos objects:
    /// one per StartPos, plus the final full run. 0 when there is no StartPos.
    inline int runCount(int startPosCount) {
        return startPosCount > 0 ? startPosCount + 1 : 0;
    }

    /// 0-based index of the StartPos a Run ends at, or -1 for the final
    /// 0% -> 100% Run. Returns -2 when `run` is not valid for this level.
    inline int targetStartPosIndex(int run, int startPosCount) {
        const int total = runCount(startPosCount);
        if (run < 1 || run > total) return -2;
        if (run == total) return -1;
        return run - 1;
    }

    /// True when this Run ends at the end of the level instead of a StartPos.
    inline bool isFinalRun(int run, int startPosCount) {
        return targetStartPosIndex(run, startPosCount) == -1;
    }

    /// Menu text, e.g. "Run 3 - 0% -> SP3" or "Run 5 - 0% -> 100%".
    inline std::string label(int run, int startPosCount) {
        const int index = targetStartPosIndex(run, startPosCount);
        const std::string head = "Run " + std::to_string(run) + " - ";
        if (index == -2) return head + "no StartPos";
        if (index == -1) return head + "0% -> 100%";
        return head + "0% -> SP" + std::to_string(index + 1);
    }

    /// A tracked Run must really begin at 0% of the level, with no assist.
    /// `spawnedAtStartPos` is false only for a run that starts at the level
    /// start; anything else (practice StartPos, test mode, replay) is untracked.
    struct AttemptSignals {
        bool  spawnedAtStartPos = false;
        bool  testMode          = false;
        bool  ignoreDamage      = false;
        bool  replay            = false;
        bool  platformer        = false;
        float entryPercent      = 0.f;
    };

    inline bool eligibleFromZero(AttemptSignals const& s) {
        if (s.spawnedAtStartPos || s.testMode || s.ignoreDamage || s.replay) return false;
        if (s.platformer) return false;
        if (!std::isfinite(s.entryPercent)) return false;
        return s.entryPercent >= 0.f && s.entryPercent <= 0.5f;
    }

    /// Progress toward the target, 0..100. Only used for the menu/overlay.
    inline float progressTo(float percent, float targetPercent) {
        if (!std::isfinite(percent) || !std::isfinite(targetPercent) || targetPercent <= 0.f) return 0.f;
        return std::clamp(percent / targetPercent * 100.f, 0.f, 100.f);
    }
}
