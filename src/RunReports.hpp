#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace sp {
    struct Session {
        int startPosIndex = 0;
        int endStartPos = -1;
        float from = 0.f;
        float to = 100.f;
        float fromX = 0.f;
        float toX = 0.f;
        double seconds = 0.0;
        int deaths = 0;
        float best = 0.f;
        bool checked = false;
        std::uint64_t attempts = 0;
        bool legacyAttempts = false;
        bool manualCheck = false;
        bool firstClearRecorded = false;
        float preClearBest = 0.f;
        std::uint64_t firstClearAttempt = 0;
        float bestFluke = 0.f;      // furthest endpoint in a qualifying fluke attempt
        float flukeGoal = 0.f;      // progress-bar target when that fluke was recorded
    };

    struct FlukeRecord {
        int run = 1;
        int startPosIndex = 0;
        int endStartPos = -1;
        float from = 0.f;
        float goal = 0.f;
        float reached = 0.f;
    };

    /// How many percentage points lie between the StartPos and where the attempt got.
    /// Example: from 70% to 100% = 30%, which beats from 80% to 100% (20%).
    inline float flukeSpan(float from, float reached) {
        if (!std::isfinite(from) || !std::isfinite(reached)) return 0.f;
        return std::max(0.f, std::clamp(reached, 0.f, 100.f) - std::clamp(from, 0.f, 100.f));
    }

    inline bool validFluke(FlukeRecord const& f) {
        if (!std::isfinite(f.from) || !std::isfinite(f.goal) || !std::isfinite(f.reached)) return false;
        if (f.reached <= f.from + 0.05f || f.reached > 100.f) return false;
        // Intermediate goal: must have gone strictly past the goal.
        if (f.goal < 99.95f) return f.goal >= 0.f && f.reached > f.goal + 0.05f;
        // Final-to-100% session (e.g. SP8 80% -> 100%): requires a real 100% completion.
        return f.reached >= 99.95f;
    }

    inline bool hasFluke(Session const& s) {
        return validFluke({1, s.startPosIndex, s.endStartPos, s.from, s.flukeGoal, s.bestFluke});
    }

    /// "70%" or "91.5%". Whole numbers stay whole, and 99.95+ never rounds up
    /// to a false 100%: only a real level completion may show 100%.
    inline std::string pctText(float n) {
        n = std::isfinite(n) ? std::clamp(n, 0.f, 100.f) : 0.f;
        if (n > 99.9f && n < 100.f) n = 99.9f;
        char buffer[24];
        if (std::fabs(n - std::round(n)) < 0.05f) std::snprintf(buffer, sizeof buffer, "%.0f%%", static_cast<double>(n));
        else std::snprintf(buffer, sizeof buffer, "%.1f%%", static_cast<double>(n));
        return buffer;
    }

    /// "from 70% to 100%": the StartPos the attempt began at, and the furthest
    /// point it reached while still alive.
    inline std::string flukeText(float from, float reached) {
        return "from " + pctText(from) + " to " + pctText(reached);
    }

    /// Ranks flukes by distance covered (reached - from) first:
    /// 70% -> 100% (30%) beats 80% -> 100% (20%), and 10% -> 70% (60%) beats both.
    inline bool betterFluke(FlukeRecord const& a, FlukeRecord const& b) {
        const float spanA = flukeSpan(a.from, a.reached);
        const float spanB = flukeSpan(b.from, b.reached);
        // Use a strict ordering: tolerance-based comparisons can form cycles
        // and violate std::sort's comparator contract.
        if (spanA != spanB) return spanA > spanB;
        if (a.reached != b.reached) return a.reached > b.reached;
        if (a.from != b.from) return a.from < b.from;
        if (a.run != b.run) return a.run < b.run;
        return a.startPosIndex < b.startPosIndex;
    }

    inline std::vector<FlukeRecord> topFlukes(int run, std::vector<Session> const& sessions) {
        std::vector<FlukeRecord> out;
        for (auto const& s : sessions) {
            FlukeRecord rec{run, s.startPosIndex, s.endStartPos, s.from, s.flukeGoal, s.bestFluke};
            if (!validFluke(rec)) continue;
            out.push_back(rec);
            std::sort(out.begin(), out.end(), betterFluke);
            if (out.size() > 3) out.resize(3);
        }
        return out;
    }

    struct RunTotals {
        std::uint64_t attempts = 0;
        std::uint64_t deaths = 0;
        double seconds = 0.0;
        float best = 0.f;
        int completed = 0;
        int sessions = 0;
        int manualChecks = 0;
        bool partialAttempts = false;
        float bestFluke = 0.f;       // largest span (reached - from) in this run
    };

    inline RunTotals sumSessions(std::vector<Session> const& sessions) {
        RunTotals out;
        for (auto const& s : sessions) {
            out.attempts += s.attempts;
            out.deaths += static_cast<std::uint64_t>(std::max(0, s.deaths));
            if (std::isfinite(s.seconds)) out.seconds += std::max(0.0, s.seconds);
            if (std::isfinite(s.best)) out.best = std::max(out.best, std::clamp(s.best, 0.f, 100.f));
            out.completed += s.checked;
            out.manualChecks += s.checked && s.manualCheck;
            out.partialAttempts = out.partialAttempts || s.legacyAttempts;
            if (hasFluke(s)) out.bestFluke = std::max(out.bestFluke, flukeSpan(s.from, s.bestFluke));
        }
        out.sessions = static_cast<int>(sessions.size());
        return out;
    }

    enum class ReportEvent { ManualRecap, RunCompleted };

    struct RunReport {
        int number = 1;
        RunTotals totals;
        std::vector<FlukeRecord> flukes;
        bool fromZero = false;   ///< played from 0% up to a StartPos (original level)
    };

    // A value snapshot: no Cocos nodes, game pointers, URL, or live Tracker references.
    struct ProgressReport {
        ReportEvent event = ReportEvent::ManualRecap;
        std::string levelKey;
        std::string levelName;
        int levelID = 0;
        int runNumber = 1;
        bool completedViaChecklist = false;
        bool fromZero = false;   ///< this level's runs start at 0% (original mode)
        std::vector<RunReport> runs;

        // Optional second source: the level linked by the saved original ID
        // (clone -> original, or original -> clone). Only the manual recap uses it.
        std::string linkedName;
        int linkedID = 0;
        bool linkedFromZero = false;
        std::vector<RunReport> linkedRuns;
    };

    inline RunTotals sumRuns(std::vector<RunReport> const& runs) {
        RunTotals out;
        for (auto const& run : runs) {
            auto const& t = run.totals;
            out.attempts += t.attempts;
            out.deaths += t.deaths;
            out.seconds += t.seconds;
            out.best = std::max(out.best, t.best);
            out.completed += t.completed;
            out.sessions += t.sessions;
            out.manualChecks += t.manualChecks;
            out.partialAttempts = out.partialAttempts || t.partialAttempts;
            out.bestFluke = std::max(out.bestFluke, t.bestFluke);
        }
        return out;
    }

    inline RunTotals addTotals(RunTotals out, RunTotals const& t) {
        out.attempts += t.attempts;
        out.deaths += t.deaths;
        out.seconds += t.seconds;
        out.best = std::max(out.best, t.best);
        out.completed += t.completed;
        out.sessions += t.sessions;
        out.manualChecks += t.manualChecks;
        out.partialAttempts = out.partialAttempts || t.partialAttempts;
        out.bestFluke = std::max(out.bestFluke, t.bestFluke);
        return out;
    }

    inline RunTotals sumReport(ProgressReport const& report) {
        return addTotals(sumRuns(report.runs), sumRuns(report.linkedRuns));
    }

    // Keeps one physical attempt attached to its original Run across auto-advance.
    struct AttemptState {
        std::uint64_t epoch = 0;
        int run = 0;
        int session = -1;
        float previousBest = 0.f;
        bool counted = false;
        bool ended = false;
        bool goalReached = false;
        bool finishedLevel = false;

        bool begin(std::uint64_t currentEpoch, int currentRun, int index, float best) {
            if (epoch != currentEpoch) { *this = {}; epoch = currentEpoch; }
            if (counted || ended || currentRun < 1 || index < 0) return false;
            run = currentRun;
            session = index;
            previousBest = best;
            counted = true;
            return true;
        }

        bool finish() {
            if (!counted || ended) return false;
            ended = true;
            return true;
        }
    };

    /// Picks the next session index (0 .. sessions.size()-1) to auto-jump to
    /// after `completedIndex` is completed.
    /// - If `runJustAdvanced` is true (`sessions` is already the new Run's list):
    ///   - backward (`forward == false`): starts at the last session (`count - 1`)
    ///   - forward  (`forward == true`):  starts at the first session (`0`)
    /// - If `runJustAdvanced` is false (still in the same Run):
    ///   - steps in direction `step = forward ? +1 : -1` from `completedIndex`
    ///     to find the next unchecked session (wrapping around if needed).
    ///   - if all sessions are checked (e.g. auto-next-run is off), steps to
    ///     `completedIndex + step` if in bounds, or returns -1.
    inline int nextAutoJumpSession(
        std::vector<Session> const& sessions,
        int completedIndex,
        bool forward,
        bool runJustAdvanced
    ) {
        const int count = static_cast<int>(sessions.size());
        if (count <= 0) return -1;

        if (runJustAdvanced) {
            return forward ? 0 : (count - 1);
        }

        const int step = forward ? 1 : -1;
        for (int k = 1; k < count; ++k) {
            const int candidate = ((completedIndex + k * step) % count + count) % count;
            if (!sessions[candidate].checked) {
                return candidate;
            }
        }

        const int adjacent = completedIndex + step;
        if (adjacent >= 0 && adjacent < count && adjacent != completedIndex) {
            return adjacent;
        }
        return -1;
    }
}
