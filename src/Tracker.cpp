#include "Tracker.hpp"
#include "TrackerStorage.hpp"
#include "ZeroMode.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace sp {

std::string sessionLinkLabel(Session const& s) {
    const std::string from = s.startPosIndex < 0
        ? std::string("0%")
        : "SP" + std::to_string(s.startPosIndex + 1);
    if (s.endStartPos >= 0) return from + "->SP" + std::to_string(s.endStartPos + 1);
    return from + "->100%";
}

Tracker& Tracker::get() {
    static Tracker instance;
    return instance;
}

/* ------------------------------------------------------------------ */
/*  persistence                                                        */
/*                                                                      */
/*  Saved per level in practice-runs-v2.txt:                            */
/*      LEVEL level-1234                                                */
/*      CUR_RUN 1                                                       */
/*      CAL <x> <bar%>                                                  */
/*      RUN_BLOCK 1                                                     */
/*      SESS <startIdx> <from> <to> <seconds> <deaths> <best> <checked> */
/*           <attempts> <legacy> <manual> <firstClear> <preClearBest>   */
/*           <firstClearAttempt> <bestFluke> <flukeGoal> <endStartPos>  */
/*      END_RUN                                                         */
/*      END_LEVEL                                                       */
/* ------------------------------------------------------------------ */

namespace {
    struct LevelRecord {
        int                                  currentRun = 1;
        std::map<int, std::vector<Session>>  runs;
        std::vector<std::pair<float, float>> calibration;   // CAL <x> <bar%>
    };

    std::map<std::string, LevelRecord>& allRecords() {
        static std::map<std::string, LevelRecord> store;
        static bool loadedFromDisk = false;

        if (!loadedFromDisk) {
            loadedFromDisk = true;
            const auto path = practiceSavePath();
            std::ifstream file(path);
            if (file) {
                std::string line;
                std::string curLevel;
                LevelRecord curRec;
                int         curBlockRun = 0;

                while (std::getline(file, line)) {
                    std::istringstream ss(line);
                    std::string tag;
                    ss >> tag;

                    if (tag == "LEVEL") {
                        if (!curLevel.empty()) store[curLevel] = curRec;
                        curRec = LevelRecord{};
                        curBlockRun = 0;
                        ss >> curLevel;
                    } else if (curLevel.empty()) {
                        continue;
                    } else if (tag == "CUR_RUN") {
                        int r = 1;
                        if (ss >> r) curRec.currentRun = std::max(1, r);
                    } else if (tag == "CAL") {
                        float x = 0.f;
                        float pct = 0.f;
                        if (ss >> x >> pct) curRec.calibration.emplace_back(x, pct);
                    } else if (tag == "RUN_BLOCK") {
                        ss >> curBlockRun;
                    } else if (tag == "SESS" && curBlockRun >= 1) {
                        Session s;
                        int checked = 0;
                        if (ss >> s.startPosIndex >> s.from >> s.to
                               >> s.seconds >> s.deaths >> s.best >> checked) {
                            s.checked = (checked != 0);
                            // Older rows have no attempt/first-clear columns. Keep their
                            // stats, but never invent an attempt count or a fluke.
                            int legacy = 1, manual = 0, clear = 0;
                            if (ss >> s.attempts >> legacy >> manual >> clear
                                   >> s.preClearBest >> s.firstClearAttempt) {
                                s.legacyAttempts = legacy != 0;
                                s.manualCheck = manual != 0;
                                s.firstClearRecorded = clear != 0;
                                // Trailing columns, in the order save() writes them:
                                // <bestFluke> <flukeGoal> <endStartPos>. Older rows
                                // have fewer, so each is read only if present.
                                float fluke = 0.f, goal = 0.f;
                                if (ss >> fluke >> goal) {
                                    s.bestFluke = fluke;
                                    s.flukeGoal = goal;
                                }
                                int endStartPos = -1;
                                if (ss >> endStartPos) s.endStartPos = endStartPos;
                                if (!hasFluke(s)) { s.bestFluke = 0.f; s.flukeGoal = 0.f; }
                            } else {
                                s.attempts = 0;
                                s.legacyAttempts = true;
                                s.firstClearRecorded = false;
                            }
                            curRec.runs[curBlockRun].push_back(s);
                        }
                    } else if (tag == "END_RUN") {
                        curBlockRun = 0;
                    } else if (tag == "END_LEVEL") {
                        store[curLevel] = curRec;
                        curLevel.clear();
                        curRec = LevelRecord{};
                        curBlockRun = 0;
                    }
                }
                if (!curLevel.empty()) store[curLevel] = curRec;
            }
        }
        return store;
    }
}

void Tracker::save() {
    if (m_levelKey.empty() || m_levelKey == "none") return;

    this->storeActive();

    auto& store = allRecords();
    auto& rec   = store[m_levelKey];
    rec.currentRun  = std::max(1, m_runNumber);
    rec.runs        = m_runs;
    rec.calibration = m_calibration;

    std::ofstream file(practiceSavePath(), std::ios::trunc);
    if (!file) {
        reportSaveFailure();
        return;
    }

    for (auto const& [key, levelRec] : store) {
        file << "LEVEL " << key << "\n";
        file << "CUR_RUN " << std::max(1, levelRec.currentRun) << "\n";
        for (auto const& [x, pct] : levelRec.calibration) {
            file << "CAL " << x << ' ' << pct << "\n";
        }
        for (auto const& [r, sessList] : levelRec.runs) {
            if (r < 1 || sessList.empty()) continue;
            file << "RUN_BLOCK " << r << "\n";
            for (auto const& s : sessList) {
                file << "SESS " << s.startPosIndex << ' ' << s.from << ' ' << s.to << ' '
                     << s.seconds << ' ' << s.deaths << ' ' << s.best << ' '
                     << (s.checked ? 1 : 0) << ' ' << s.attempts << ' '
                     << s.legacyAttempts << ' ' << s.manualCheck << ' '
                     << s.firstClearRecorded << ' ' << s.preClearBest << ' '
                     << s.firstClearAttempt << ' ' << s.bestFluke << ' ' << s.flukeGoal
                     << ' ' << s.endStartPos << "\n";
            }
            file << "END_RUN\n";
        }
        file << "END_LEVEL\n";
    }
}

void Tracker::load(std::string const& levelKey, std::string const& name, int levelID) {
    m_levelKey = levelKey;
    m_levelName = name.empty() ? levelKey : name;
    m_levelID = levelID;
    ++m_epoch;
    m_visitActivity = false;
    m_poses.clear();
    m_sessions.clear();
    m_runs.clear();
    m_calibration.clear();
    m_runNumber = 1; // Default MUST always start at Run 1!
    m_sessionNumber = 1;

    auto& store = allRecords();
    auto it = store.find(m_levelKey);
    if (it != store.end()) {
        m_runNumber   = std::max(1, it->second.currentRun);
        m_runs        = it->second.runs;
        m_calibration = it->second.calibration;
    }
}

/* ------------------------------------------------------------------ */
/*  exact progress-bar percentages                                     */
/* ------------------------------------------------------------------ */

void Tracker::calibrate(float x, float barPercent, float estimate) {
    if (!(barPercent > 0.05f && barPercent < 100.f)) return;
    if (std::abs(barPercent - estimate) > 25.f) return;   // implausible: keep the estimate

    for (auto& [cx, cp] : m_calibration) {
        if (std::abs(cx - x) < 2.f) {
            cp = barPercent;
            return;
        }
    }
    m_calibration.emplace_back(x, barPercent);
}

float Tracker::exactPercentAt(float x, float estimate) const {
    for (auto const& [cx, cp] : m_calibration) {
        if (std::abs(cx - x) < 2.f) return cp;
    }
    return estimate;
}

float Tracker::displayFrom(Session const& s) const {
    if (s.startPosIndex < 0) return 0.f;
    return this->exactPercentAt(s.fromX, s.from);
}

float Tracker::displayTo(Session const& s) const {
    if (s.endStartPos < 0) return s.startPosIndex < 0 ? s.to : 100.f;
    return this->exactPercentAt(s.toX, s.to);
}

std::optional<FlukeRecord> Tracker::bestFluke() const {
    std::optional<FlukeRecord> best;
    auto consider = [&](int number, std::vector<Session> const& sessions) {
        for (auto const& fluke : topFlukes(number, sessions)) {
            if (!best || betterFluke(fluke, *best)) best = fluke;
        }
    };
    // The active Run lives in m_sessions; m_runs may hold an older copy of it.
    for (auto const& [number, sessions] : m_runs) {
        if (number != m_runNumber && number >= 1) consider(number, sessions);
    }
    consider(m_runNumber, m_sessions);
    return best;
}

/* ------------------------------------------------------------------ */
/*  Run building                                                       */
/* ------------------------------------------------------------------ */

void Tracker::storeActive() {
    if (!m_sessions.empty()) m_runs[m_runNumber] = m_sessions;
}

void Tracker::rebuildSessionsForRun(int run) {
    m_sessions.clear();
    if (m_poses.empty()) {
        m_runNumber = 1;
        m_sessionNumber = 1;
        return;
    }

    const int poses = static_cast<int>(m_poses.size());
    const int total = std::max(1, zero::runCount(poses));
    m_runNumber = std::clamp(run, 1, total);
    const int count = zero::sessionCount(m_runNumber, poses);

    // Saved rows for this Run, so stats survive a rebuild.
    auto saved = m_runs.find(m_runNumber);

    for (int session = 1; session <= count; ++session) {
        const int startIdx = zero::sessionStartIndex(m_runNumber, session, poses);
        const int endIdx   = zero::sessionEndIndex(m_runNumber, session, poses);

        Session s;
        s.startPosIndex = startIdx;
        s.endStartPos   = endIdx;
        if (startIdx < 0) {
            s.from  = 0.f;
            s.fromX = 0.f;
        } else if (startIdx < poses) {
            s.from  = m_poses[startIdx].percent;
            s.fromX = m_poses[startIdx].x;
        }
        if (endIdx < 0) {
            s.to  = 100.f;
            s.toX = 0.f;
        } else if (endIdx < poses) {
            s.to  = m_poses[endIdx].percent;
            s.toX = m_poses[endIdx].x;
        }

        // Restore stats from the same segment, matched on both endpoints: that
        // pair is unique within a Run and keeps v1.12 SP->SP rows working.
        if (saved != m_runs.end()) {
            for (auto const& old : saved->second) {
                if (old.startPosIndex != s.startPosIndex || old.endStartPos != s.endStartPos) continue;
                s.seconds = old.seconds;
                s.deaths  = old.deaths;
                s.best    = old.best;
                s.checked = old.checked;
                s.attempts = old.attempts;
                s.legacyAttempts = old.legacyAttempts;
                s.manualCheck = old.manualCheck;
                s.firstClearRecorded = old.firstClearRecorded;
                s.preClearBest = old.preClearBest;
                s.firstClearAttempt = old.firstClearAttempt;
                s.bestFluke = old.bestFluke;
                s.flukeGoal = old.flukeGoal;
                break;
            }
        }
        m_sessions.push_back(s);
    }

    // Keep the player on the session they were on when it still exists.
    m_sessionNumber = std::clamp(m_sessionNumber, 1, std::max(1, count));
    m_runs[m_runNumber] = m_sessions;
}

void Tracker::setStartPoses(std::vector<StartPosInfo> const& poses) {
    this->storeActive();

    m_poses = poses;
    if (m_poses.empty()) {
        m_sessions.clear();
        m_runNumber = 1;
        m_sessionNumber = 1;
        return;
    }

    const int total = std::max(1, zero::runCount(static_cast<int>(m_poses.size())));
    m_runNumber = std::clamp(m_runNumber, 1, total);
    this->rebuildSessionsForRun(m_runNumber);
}

bool Tracker::selectRun(int run) {
    if (m_poses.empty()) return false;
    const int total = zero::runCount(static_cast<int>(m_poses.size()));
    if (run < 1 || run > total) return false;
    this->storeActive();
    m_sessionNumber = 1;
    this->rebuildSessionsForRun(run);
    return true;
}

bool Tracker::selectSession(int session) {
    const int count = this->sessionCount();
    if (session < 1 || session > count) return false;
    m_sessionNumber = session;
    return true;
}

bool Tracker::hasStartPos() const {
    return !m_poses.empty();
}

std::vector<Session> const& Tracker::sessions() const {
    return m_sessions;
}

std::vector<StartPosInfo> const& Tracker::startPoses() const {
    return m_poses;
}

int Tracker::activeSession() const {
    return std::clamp(m_sessionNumber, 1, std::max(1, this->sessionCount()));
}

Session const* Tracker::activeSessionPtr() const {
    if (m_sessions.empty()) return nullptr;
    const int index = this->activeSession() - 1;
    if (index < 0 || index >= static_cast<int>(m_sessions.size())) return nullptr;
    return &m_sessions[index];
}

int Tracker::startPosIndexOf(StartPosObject const* pos) const {
    if (!pos) return -1;
    for (auto const& p : m_poses) {
        if (p.object == pos) return p.index;
    }
    return -1;
}

int Tracker::startPosNumber(StartPosObject const* pos) const {
    const int index = this->startPosIndexOf(pos);
    return index < 0 ? 0 : index + 1;
}

/* ------------------------------------------------------------------ */
/*  recording & session progression                                    */
/* ------------------------------------------------------------------ */

namespace {
    std::vector<Session>* mutableSessions(
        std::vector<Session>* active, int activeRun,
        std::map<int, std::vector<Session>>& runs, int run
    ) {
        if (run <= 0 || run == activeRun) return active;
        auto it = runs.find(run);
        return it == runs.end() ? nullptr : &it->second;
    }
}

void Tracker::addAttempt(int session, int run) {
    auto* list = mutableSessions(&m_sessions, m_runNumber, m_runs, run);
    if (list && session >= 0 && session < static_cast<int>(list->size())) {
        ++(*list)[session].attempts;
        m_visitActivity = true;
    }
}

void Tracker::addTime(int session, double dt, int run) {
    if (!std::isfinite(dt) || dt <= 0.0) return;
    auto* list = mutableSessions(&m_sessions, m_runNumber, m_runs, run);
    if (list && session >= 0 && session < static_cast<int>(list->size())) {
        (*list)[session].seconds += dt;
        m_visitActivity = true;
    }
}

void Tracker::addDeath(int session, int run) {
    auto* list = mutableSessions(&m_sessions, m_runNumber, m_runs, run);
    if (list && session >= 0 && session < static_cast<int>(list->size())) {
        ++(*list)[session].deaths;
        m_visitActivity = true;
    }
}

void Tracker::reportProgress(int session, float percent, int run, bool goalReached, bool finishedLevel) {
    if (!std::isfinite(percent)) return;
    (void)goalReached;
    auto* list = mutableSessions(&m_sessions, m_runNumber, m_runs, run);
    if (!list || session < 0 || session >= static_cast<int>(list->size())) return;

    auto& s = (*list)[session];
    percent = std::clamp(percent, 0.f, 100.f);
    s.best = std::max(s.best, percent);
    const float from = this->displayFrom(s);
    const float goal = this->displayTo(s);
    const float span = flukeSpan(from, goal);

    // Being past the segment's end is itself proof the target was passed, so a
    // fluke does not depend on a separate flag being set in time.
    const bool beyondTarget = span >= 0.05f && percent > goal + 0.05f;
    // A segment ending at 100% still requires a real level completion: the bar
    // can round to 100 a moment before the finish callback.
    const bool completedFinal =
        finishedLevel && goal >= 99.95f && percent >= 99.95f && from < 99.95f;
    if ((beyondTarget || completedFinal) && percent > s.bestFluke) {
        s.bestFluke = percent;
        s.flukeGoal = goal;
        m_visitActivity = true;
    }
}

void Tracker::trackAttempt(AttemptState& attempt, float percent, double dt) {
    if (!attempt.counted || attempt.ended || attempt.epoch != m_epoch) return;
    // A progress bar can round to 100 before the finish callback. Reserve a
    // 100% fluke for a real level completion, not a death at the end portal.
    if (!attempt.finishedLevel && percent >= 100.f) percent = 99.9f;
    // Time stops when the session's target is passed: the rest of the attempt
    // is practice for the next session and must not pad this one's clock.
    if (!attempt.crossedTarget) addTime(attempt.session, dt, attempt.run);
    reportProgress(attempt.session, percent, attempt.run, attempt.goalReached, attempt.finishedLevel);
}

void Tracker::finishAttempt(AttemptState& attempt, float percent, bool died) {
    if (attempt.epoch != m_epoch || !attempt.counted) return;
    trackAttempt(attempt, percent);
    if (attempt.finish() && died) addDeath(attempt.session, attempt.run);
}

AdvanceResult Tracker::completeSession(bool autoAdvance) {
    if (m_sessions.empty()) return AdvanceResult::None;
    const int index = this->activeSession() - 1;
    if (index < 0 || index >= static_cast<int>(m_sessions.size())) return AdvanceResult::None;

    m_sessions[index].checked = true;
    m_visitActivity = true;
    m_runs[m_runNumber] = m_sessions;

    if (autoAdvance) {
        if (m_sessionNumber < this->sessionCount()) {
            ++m_sessionNumber;
            return AdvanceResult::SessionCompleted;
        }
        if (this->canNextRun()) {
            this->nextRun();
            return AdvanceResult::AdvancedToNextRun;
        }
    }
    if (m_sessionNumber < this->sessionCount()) return AdvanceResult::SessionCompleted;
    if (!this->canNextRun()) return AdvanceResult::AllRunsCompleted;
    return AdvanceResult::SessionCompleted;
}

AdvanceResult Tracker::toggleChecked(int run, int session, bool autoAdvance) {
    if (m_poses.empty()) return AdvanceResult::None;
    const int total = zero::runCount(static_cast<int>(m_poses.size()));
    if (run < 1 || run > total) return AdvanceResult::None;
    if (session < 1 || session > zero::sessionCount(run, static_cast<int>(m_poses.size())))
        return AdvanceResult::None;

    if (run == m_runNumber) {
        // Ticking the session being played is the same as finishing it.
        if (session == this->activeSession() && !m_sessions[session - 1].checked)
            return this->completeSession(autoAdvance);
        auto& s = m_sessions[session - 1];
        s.checked = !s.checked;
        s.manualCheck = s.checked;
        m_visitActivity = true;
        m_runs[m_runNumber] = m_sessions;
        return AdvanceResult::None;
    }

    // Ticking another Run's row: record it there without moving the active Run.
    auto it = m_runs.find(run);
    if (it == m_runs.end() || session > static_cast<int>(it->second.size()))
        return AdvanceResult::None;
    auto& s = it->second[session - 1];
    s.checked = !s.checked;
    s.manualCheck = s.checked;
    if (s.checked) m_visitActivity = true;
    return AdvanceResult::None;
}

int Tracker::runNumber() const {
    return std::max(1, m_runNumber);
}

int Tracker::sessionNumber() const {
    return std::max(1, m_sessionNumber);
}

int Tracker::sessionCount() const {
    if (m_poses.empty()) return 1;
    return std::max(1, zero::sessionCount(m_runNumber, static_cast<int>(m_poses.size())));
}

int Tracker::maxRun() const {
    return std::max(1, zero::runCount(static_cast<int>(m_poses.size())));
}

bool Tracker::canNextRun() const {
    return m_runNumber < this->maxRun();
}

bool Tracker::canPrevRun() const {
    return m_runNumber > 1;
}

bool Tracker::canNextSession() const {
    return m_sessionNumber < this->sessionCount();
}

bool Tracker::canPrevSession() const {
    return m_sessionNumber > 1;
}

bool Tracker::nextRun() {
    if (!this->canNextRun()) return false;
    this->storeActive();
    m_sessionNumber = 1;
    this->rebuildSessionsForRun(m_runNumber + 1);
    return true;
}

bool Tracker::prevRun() {
    if (!this->canPrevRun()) return false;
    this->storeActive();
    m_sessionNumber = 1;
    this->rebuildSessionsForRun(m_runNumber - 1);
    return true;
}

bool Tracker::nextSession() {
    if (!this->canNextSession()) return false;
    ++m_sessionNumber;
    return true;
}

bool Tracker::prevSession() {
    if (!this->canPrevSession()) return false;
    --m_sessionNumber;
    return true;
}

std::vector<Session> const* Tracker::runSessions(int run) const {
    auto it = m_runs.find(run);
    if (it == m_runs.end() || it->second.empty()) return nullptr;
    return &it->second;
}

int Tracker::totalDeaths() const {
    int deaths = 0;
    for (auto const& s : m_sessions) deaths += s.deaths;
    return deaths;
}

double Tracker::totalSeconds() const {
    double time = 0.0;
    for (auto const& s : m_sessions) time += s.seconds;
    return time;
}

int Tracker::allRunsDeaths() const {
    int deaths = 0;
    for (auto const& [r, list] : m_runs) {
        (void)r;
        for (auto const& s : list) deaths += s.deaths;
    }
    return deaths;
}

double Tracker::allRunsSeconds() const {
    double time = 0.0;
    for (auto const& [r, list] : m_runs) {
        (void)r;
        for (auto const& s : list) time += s.seconds;
    }
    return time;
}

void Tracker::resetStats() {
    m_runs.clear();
    m_sessions.clear();
    m_calibration.clear();
    m_runNumber = 1;
    m_sessionNumber = 1;
    ++m_epoch;
    m_visitActivity = false;
    if (!m_poses.empty()) this->rebuildSessionsForRun(1);
}

} // namespace sp
