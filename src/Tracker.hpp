#pragma once

#include "StartPos.hpp"
#include "RunReports.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sp {
    /// Result of recording the end of a session or Run.
    enum class AdvanceResult {
        None,
        SessionCompleted,     ///< Session done; the next session of this Run is active
        AdvancedToNextRun,    ///< Last session of the Run done; the next Run is active
        AllRunsCompleted,     ///< The final 100% Run is complete
    };

    /// "0% -> SP3", "SP3 -> SP5" or "SP5 -> 100%"
    std::string sessionLinkLabel(Session const& s);

    /// Tracks the from-0% practice Runs of one level. Persisted in the mod save
    /// folder.
    ///
    /// A level with N StartPos has N+1 Runs. Run R walks the level in steps of R
    /// StartPos; the first session of every Run starts at 0% of this level:
    ///
    ///   Run 1: 0% -> SP1, SP1 -> SP2, SP2 -> SP3, ... , SPn -> 100%
    ///   Run 2: 0% -> SP2, SP2 -> SP4, ... , SPn -> 100%
    ///   Run 3: 0% -> SP3, SP3 -> SP6, ...
    ///   Run N+1: 0% -> 100%
    class Tracker {
    public:
        static Tracker& get();

        /// Loads this level's record (defaults to Run 1 if new).
        void load(std::string const& levelKey, std::string const& name = "", int levelID = 0);
        /// Writes all level records back to disk.
        void save();

        /// Sets the detected StartPos objects and rebuilds the Runs, preserving
        /// any stats already recorded for the same segments.
        void setStartPoses(std::vector<StartPosInfo> const& poses);
        bool selectRun(int run);
        /// Selects a session (1-based) of the active Run.
        bool selectSession(int session);

        bool                            hasStartPos() const;
        std::vector<Session> const&     sessions() const;
        std::vector<StartPosInfo> const& startPoses() const;

        /// 1-based session of the active Run that the player is working on.
        int activeSession() const;
        /// The active session, or nullptr when nothing is tracked.
        Session const* activeSessionPtr() const;

        /// 1-based StartPos # of any StartPosObject in the level, or 0 if null.
        int startPosNumber(StartPosObject const* pos) const;
        /// 0-based index of a StartPosObject, or -1.
        int startPosIndexOf(StartPosObject const* pos) const;

        void addAttempt(int session, int run);
        void addTime(int session, double dt, int run = 0);
        void addDeath(int session, int run = 0);
        void reportProgress(int session, float percent, int run = 0, bool goalReached = false, bool finishedLevel = false);
        void trackAttempt(AttemptState& attempt, float percent, double dt = 0.0);
        void finishAttempt(AttemptState& attempt, float percent, bool died);

        /// Marks the active session reached. The physical attempt continues, so a
        /// fluke can still be counted. Advances to the next session or Run.
        AdvanceResult completeSession(bool autoAdvance);
        /// Flips a session checkbox in the UI (1-based session of `run`).
        AdvanceResult toggleChecked(int run, int session, bool autoAdvance);

        /// Current Run and session numbers (both 1-based).
        int  runNumber() const;
        int  sessionNumber() const;
        /// Sessions in the active Run, and Runs for this level.
        int  sessionCount() const;
        int  maxRun() const;
        bool canNextRun() const;
        bool canPrevRun() const;
        bool canNextSession() const;
        bool canPrevSession() const;

        bool nextRun();
        bool prevRun();
        bool nextSession();
        bool prevSession();

        /// Every Run recorded for this level (active Run included).
        std::map<int, std::vector<Session>> const& runs() const { return m_runs; }
        /// Sessions of an arbitrary Run, or nullptr when it was never recorded.
        std::vector<Session> const* runSessions(int run) const;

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
        std::string const& levelName() const { return m_levelName; }
        std::string const& levelKey() const { return m_levelKey; }
        int levelID() const { return m_levelID; }

    private:
        Tracker() = default;

        void rebuildSessionsForRun(int run);
        void storeActive();

        std::string                          m_levelKey;
        std::string                          m_levelName;
        int                                  m_levelID = 0;
        int                                  m_runNumber = 1;
        int                                  m_sessionNumber = 1;
        std::vector<StartPosInfo>            m_poses;
        std::vector<Session>                 m_sessions;
        std::map<int, std::vector<Session>>  m_runs;
        std::vector<std::pair<float, float>> m_calibration;
        std::uint64_t                        m_epoch = 0;
        bool                                 m_visitActivity = false;
    };
}
