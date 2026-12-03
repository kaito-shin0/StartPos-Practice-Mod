#pragma once

// Pure rule for the from-0% practice mode (v1.13).
//
// Everything is played inside this StartPos level; no other level is involved.
// A level with N StartPos objects has N+1 Runs. Run R walks the level in steps
// of R StartPos, and each Run is split into sessions:
//
//   Run 1 (step 1): 0% -> SP1, SP1 -> SP2, SP2 -> SP3, ... , SPn -> 100%
//   Run 2 (step 2): 0% -> SP2, SP2 -> SP4, SP4 -> SP6, ... , SPn -> 100%
//   Run 3 (step 3): 0% -> SP3, SP3 -> SP6, ...
//   ...
//   Run N (step N): 0% -> SPn, SPn -> 100%
//   Run N+1        : 0% -> 100%          (the whole level in one session)
//
// So the first session of every Run starts at 0%, and each Run adds one more
// StartPos to the step of the Run before it.
//
// No Geode headers: unit tested in tests/zero_tests.cpp.

#include <algorithm>
#include <cmath>
#include <string>

namespace sp::zero {
    /// Runs for a level with `startPosCount` StartPos objects: one per start
    /// step, plus the full 0% -> 100% Run. 0 when there is no StartPos.
    inline int runCount(int startPosCount) {
        return startPosCount > 0 ? startPosCount + 1 : 0;
    }

    /// How many StartPos a session of `run` covers: the Run's step.
    inline int runStep(int run, int startPosCount) {
        const int total = runCount(startPosCount);
        if (run < 1 || run > total) return 0;
        return std::min(run, startPosCount);
    }

    /// Sessions in `run`. Run R ends its sessions at SP_R, SP_2R, SP_3R, ... and
    /// then one final session to 100% when the next multiple passes SP_N.
    inline int sessionCount(int run, int startPosCount) {
        const int total = runCount(startPosCount);
        if (run < 1 || run > total) return 0;
        if (run == total) return 1;                 // 0% -> 100%
        const int step = runStep(run, startPosCount);
        if (step <= 0) return 1;
        return startPosCount / step + 1;
    }

    /// 0-based StartPos index a session starts at, or -1 when it starts at 0%.
    /// `session` is 1-based.
    inline int sessionStartIndex(int run, int session, int startPosCount) {
        if (session < 1 || session > sessionCount(run, startPosCount)) return -2;
        if (session == 1) return -1;                // every Run starts at 0%
        return session * runStep(run, startPosCount) - runStep(run, startPosCount) - 1;
    }

    /// 0-based StartPos index a session ends at, or -1 for the end of the level.
    inline int sessionEndIndex(int run, int session, int startPosCount) {
        if (session < 1 || session > sessionCount(run, startPosCount)) return -2;
        if (run == runCount(startPosCount)) return -1;   // the whole level
        const int step = runStep(run, startPosCount);
        const int end = session * step - 1;             // SP_(session*step), 0-based
        return end < startPosCount ? end : -1;
    }

    /// True when this Run's last session ends at the end of the level.
    inline bool runFinishesLevel(int run, int startPosCount) {
        const int count = sessionCount(run, startPosCount);
        return count > 0 && sessionEndIndex(run, count, startPosCount) == -1;
    }

    /// Menu text for a Run, e.g. "Run 3 - step 3 (2 sessions)".
    inline std::string label(int run, int startPosCount) {
        const std::string head = "Run " + std::to_string(run) + " - ";
        if (run < 1 || run > runCount(startPosCount)) return head + "no StartPos";
        if (run == runCount(startPosCount)) return head + "0% -> 100%";
        return head + "step " + std::to_string(runStep(run, startPosCount))
               + " (" + std::to_string(sessionCount(run, startPosCount)) + " sessions)";
    }

    /// A tracked attempt must really begin where its session begins.
    /// `spawnedAtStartPos` is the index of the StartPos the respawn used, or
    /// nullptr/absent when it began at the level start.
    struct AttemptSignals {
        bool  spawnedAtStartPos = false;   // respawn used a StartPos object
        bool  testMode          = false;
        bool  ignoreDamage      = false;
        bool  replay            = false;
        bool  platformer        = false;
        float entryPercent      = 0.f;     // bar percent right after the respawn
    };

    /// True when the attempt is ordinary gameplay that the mod may record.
    /// A session that starts at 0% additionally needs the respawn to be at 0%.
    inline bool eligibleAttempt(AttemptSignals const& s, bool sessionStartsAtZero) {
        if (s.testMode || s.ignoreDamage || s.replay) return false;
        if (s.platformer) return false;
        if (!std::isfinite(s.entryPercent)) return false;
        if (!sessionStartsAtZero) return true;
        // The 0% session is only recorded when the level really started at 0%.
        if (s.spawnedAtStartPos) return false;
        return s.entryPercent >= 0.f && s.entryPercent <= 0.5f;
    }

    /// Progress toward the target, 0..100. Only used for the menu/overlay.
    inline float progressTo(float percent, float targetPercent) {
        if (!std::isfinite(percent) || !std::isfinite(targetPercent) || targetPercent <= 0.f) return 0.f;
        return std::clamp(percent / targetPercent * 100.f, 0.f, 100.f);
    }
}
