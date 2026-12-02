#pragma once

#include "StartPos.hpp"
#include "RunReports.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sp {
    /// Result of recording the end of a Run.
    enum class AdvanceResult {
        None,
        SessionCompleted,     ///< Run target reached; still the same Run
        AdvancedToNextRun,    ///< Run complete and the next Run is now active
        AllRunsCompleted,     ///< The final (100%) Run is complete
    };

    /// "0% -> SP3" or "0% -> 100%"
    std::string sessionLinkLabel(Session const& s);

    /// Tracks the from-0% Runs of one level. Persisted in the mod save folder.
    ///
    /// Every Run is a single session that starts at 0% inside this level:
    /// Run R ends at StartPos #R, and the last Run ends at 100%.
    class Tracker {
    public:
        static Tracker& get();

        /// Loads this level's record (defaults to Run 1 if new).
        void load(std::string const& levelKey, std::string const& name = "", int levelID = 0);
        /// Writes all level records back to disk.
        void save();

        /// Sets the detected StartPos objects and rebuilds the Runs, preserving
        /// any stats already recorded for the same target.
        void setStartPoses(std::vector<StartPosInfo> const& poses);
        bool selectRun(int run);

        bool                            hasStartPos() const;
        std::vector<Session> const&     sessions() const;
        std::vector<StartPosInfo> const& startPoses() const;

        /// Index into startPoses() of the StartPos the active Run ends at,
        /// or -1 for the final 0% -> 100% Run, or -2 when there is nothing tracked.
        int activeTargetIndex() const;
        /// 1-based StartPos # of any StartPosObject in the level, or 0 if null.
        int startPosNumber(StartPosObject const* pos) const;

        void addAttempt(int session, int run);
        void addTime(int session, double dt, int run = 0);
        void addDeath(int session, int run = 0);
        void reportProgress(int session, float percent, int run = 0, bool goalReached = false, bool finishedLevel = false);
        void trackAttempt(AttemptState& attempt, float percent, double dt = 0.0);
        void finishAttempt(AttemptState& attempt, float percent, bool died);

        /// Records the Run's target as reached; this is what completes a Run.
        /// (The physical attempt continues, so a fluke can still be counted.)
        AdvanceResult completeTarget(bool autoAdvance);
        /// Flips a Run's checkbox in the UI; auto-advances if that completes it.
        AdvanceResult toggleChecked(int run, bool autoAdvance);

        /// Current Run number (1-based: starts at 1, up to maxRun()).
        int  runNumber() const;
        /// Total Runs for this level (StartPos count + the final 100% Run).
        int  maxRun() const;
        bool canNextRun() const;
        bool canPrevRun() const;

        /// Manually advances to Run + 1 (or steps back to Run - 1).
        bool nextRun();
        bool prevRun();

        /// All Runs recorded for this level, active Run first, then earlier ones.
        std::map<int, std::vector<Session>> const& runs() const { return m_runs; }

        /// Totals for the currently active Run.
        int    totalDeaths() const;
        double totalSeconds() const;

        /// Totals aggregated across ALL Runs on this level.
        int    allRunsDeaths() const;
        double allRunsSeconds() const;

        /// Remembers the exact progress-bar percent GD showed when the player
        /// passed level x. Ignored if it is implausibly far from `estimate`.
        void  calibrate(float x, float barPercent, float estimate);
        /// The recorded bar percent at x, or `estimate` if none is recorded.
        float exactPercentAt(float x, float estimate) const;
        /// Session range as it appears on the progress bar.
        float displayFrom(Session const& s) const;
        float displayTo(Session const& s) const;

        /// The best fluke across every tracked Run of this level (furthest alive
        /// beyond a goal), or nothing yet. `from` is where the attempt started.
        std::optional<FlukeRecord> bestFluke() const;

        /// Resets this level back to Run 1 and clears all Run stats.
        void resetStats();

        bool belongsTo(std::string const& key) const { return key == m_levelKey; }
        std::uint64_t epoch() const { return m_epoch; }
        bool hasVisitActivity() const { return m_visitActivity; }

    private:
        Tracker() = default;

        void rebuildSessionsForRun(int run);

        std::string                          m_levelKey;
        std::string                          m_levelName;
        int                                  m_levelID = 0;
        int                                  m_runNumber = 1;
        std::vector<StartPosInfo>            m_poses;
        std::vector<Session>                 m_sessions;
        std::map<int, std::vector<Session>>  m_runs;
        std::vector<std::pair<float, float>> m_calibration;
        std::uint64_t                        m_epoch = 0;
        bool                                 m_visitActivity = false;
    };
}
