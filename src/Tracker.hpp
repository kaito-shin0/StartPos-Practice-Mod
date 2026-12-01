#pragma once

#include "StartPos.hpp"
#include "RunReports.hpp"

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sp {
    /// Result of completing or checking off a session.
    enum class AdvanceResult {
        None,
        SessionCompleted,
        AdvancedToNextRun,
        AllRunsCompleted,
    };

    /// "SP3->SP5" or "SP4->100%"
    std::string sessionLinkLabel(Session const& s);

    /// Runs saved for `levelKey` from an earlier visit (same process or disk).
    /// Used to combine a StartPos copy with the level linked by its original ID.
    std::vector<RunReport> savedRunReports(std::string const& levelKey);

    /// Tracks StartPos runs & sessions for one level. Persisted in the mod save folder.
    class Tracker {
    public:
        static Tracker& get();

        /// Loads this level's record (defaults to Run 1 if new).
        void load(std::string const& levelKey, std::string const& name = "", int levelID = 0);
        /// Writes all level records back to disk.
        void save();

        /// Sets the detected StartPos objects and builds sessions for the active Run,
        /// preserving any stats recorded for matching StartPos/ranges.
        void setStartPoses(std::vector<StartPosInfo> const& poses);
        void setOriginalTargets(std::vector<StartPosInfo> const& points, int selectedRun = 1);
        bool originalMode() const { return m_originalMode; }
        bool selectRun(int run);
        std::vector<Session> originalOverview() const;

        bool                            hasStartPos() const;
        std::size_t                     sessionCount() const;
        std::vector<Session> const&     sessions() const;
        std::vector<StartPosInfo> const& startPoses() const;

        /// Session index (0..sessionCount-1) in the active Run for a StartPosObject,
        /// or -1 if null or skipped in this Run.
        int sessionForStartPos(StartPosObject const* pos) const;
        /// 1-based StartPos # (1..N) of any StartPosObject in the level, or 0 if null.
        int startPosNumber(StartPosObject const* pos) const;

        void addAttempt(int session, int run);
        void addTime(int session, double dt, int run = 0);
        void addDeath(int session, int run = 0);
        void reportProgress(int session, float percent, int run = 0, bool goalReached = false, bool finishedLevel = false);
        Session const* sessionAt(int run, int index) const;
        void trackAttempt(AttemptState& attempt, float percent, double dt = 0.0);
        void finishAttempt(AttemptState& attempt, float percent, bool died);

        /// Marks a session completed in gameplay; auto-advances to Next Run if all done.
        AdvanceResult completeSession(int session, bool autoAdvance, float previousBest = -1.f);
        /// Flips a session's checkbox in the UI; auto-advances if the last one was checked.
        AdvanceResult toggleChecked(int session, bool autoAdvance);

        bool allSessionsChecked() const;
        int  checkedCount() const;

        /// Current Run number (1-based: starts at 1, up to maxRun()).
        int  runNumber() const;
        /// Maximum Run number (= number of StartPos objects, at least 1).
        int  maxRun() const;
        bool canNextRun() const;
        bool canPrevRun() const;

        /// Manually advances to Run + 1 (or steps back to Run - 1).
        bool nextRun();
        bool prevRun();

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
        /// beyond a goal), or nothing yet. `from` is the StartPos's bar percent.
        std::optional<FlukeRecord> bestFluke() const;

        /// Resets this level back to Run 1 and clears all session stats.
        void resetStats();

        ProgressReport snapshot(ReportEvent event, bool manual = false, int focusRun = 0) const;
        void flushPendingCompletions(int run = 0);
        bool belongsTo(std::string const& key) const { return key == m_levelKey; }
        void setCompletionObserver(std::function<void(ProgressReport)> observer);
        std::uint64_t epoch() const { return m_epoch; }
        bool hasVisitActivity() const { return m_visitActivity; }

    private:
        Tracker() = default;

        void rebuildSessionsForRun(int run);
        Session* mutableSession(int run, int index);
        std::vector<Session> displaySessions(std::vector<Session> const& list) const;

        std::string                          m_levelKey;
        std::string                          m_levelName;
        int                                  m_levelID = 0;
        std::vector<StartPosInfo>            m_poses;
        std::vector<Session>                 m_sessions;
        std::map<int, std::vector<Session>>  m_runs;
        int                                  m_runNumber = 1;
        std::vector<std::pair<float, float>> m_calibration;   ///< (level x, bar %)
        std::set<int>                       m_completionEvents;
        std::set<int>                       m_pendingCompletions;
        std::function<void(ProgressReport)> m_completionObserver;
        std::uint64_t                        m_epoch = 0;
        bool                                 m_visitActivity = false;
        bool                                 m_originalMode = false;
    };
}
