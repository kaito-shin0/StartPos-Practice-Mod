#include "Tracker.hpp"
#include "TrackerStorage.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

namespace sp {

std::string sessionLinkLabel(Session const& s) {
    if (s.startPosIndex < 0) return "0%->SP" + std::to_string(s.endStartPos + 1);
    if (s.endStartPos >= 0) {
        return "SP" + std::to_string(s.startPosIndex + 1) + "->SP" + std::to_string(s.endStartPos + 1);
    }
    return "SP" + std::to_string(s.startPosIndex + 1) + "->100%";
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
/*      RUN_BLOCK 1                                                     */
/*      SESS <spIdx> <from> <to> <seconds> <deaths> <best> <checked>    */
/*      END_RUN                                                         */
/*      END_LEVEL                                                       */
/* ------------------------------------------------------------------ */

namespace {
    struct LevelRecord {
        int                                  currentRun = 1;
        std::map<int, std::vector<Session>>  runs;
        std::vector<std::pair<float, float>> calibration;   // CAL <x> <bar%>
        std::set<int>                       completionEvents;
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
                    } else if (tag == "COMPLETED_ONCE") {
                        int r = 0;
                        if (ss >> r && r > 0) curRec.completionEvents.insert(r);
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
                            // v1.3 rows have no attempt/first-clear columns. Keep their
                            // stats, but never invent an attempt count or a fluke.
                            int legacy = 1, manual = 0, clear = 0;
                            if (ss >> s.attempts >> legacy >> manual >> clear
                                   >> s.preClearBest >> s.firstClearAttempt) {
                                s.legacyAttempts = legacy != 0;
                                s.manualCheck = manual != 0;
                                s.firstClearRecorded = clear != 0;
                                // v1.4 rows have no verified beyond-goal records.
                                // Keep the old best field, but do not relabel it a fluke.
                                float fluke = 0.f, goal = 0.f;
                                if (ss >> fluke >> goal) {
                                    s.bestFluke = fluke;
                                    s.flukeGoal = goal;
                                    if (!hasFluke(s)) { s.bestFluke = 0.f; s.flukeGoal = 0.f; }
                                } else if (s.firstClearRecorded && s.to < 100.f && s.best > s.to + 0.05f) {
                                    // v1.4 recorded gameplay clears already prove the target
                                    // was reached. Carry genuine beyond-target peaks forward.
                                    s.bestFluke = s.best;
                                    s.flukeGoal = s.to;
                                }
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

    if (!m_sessions.empty()) {
        m_runs[m_runNumber] = m_sessions;
    }

    auto& store = allRecords();
    auto& rec   = store[m_levelKey];
    rec.currentRun  = std::max(1, m_runNumber);
    rec.runs        = m_runs;
    rec.calibration = m_calibration;
    rec.completionEvents = m_completionEvents;

    std::ofstream file(practiceSavePath(), std::ios::trunc);
    if (!file) {
        reportSaveFailure();
        return;
    }

    for (auto const& [key, levelRec] : store) {
        file << "LEVEL " << key << "\n";
        file << "CUR_RUN " << std::max(1, levelRec.currentRun) << "\n";
        for (int run : levelRec.completionEvents) file << "COMPLETED_ONCE " << run << "\n";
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
                     << s.firstClearAttempt << ' ' << s.bestFluke << ' ' << s.flukeGoal << "\n";
            }
            file << "END_RUN\n";
        }
        file << "END_LEVEL\n";
    }
}

void Tracker::load(std::string const& levelKey, std::string const& name, int levelID) {
    // Finish any old-level completion notification before replacing its data.
    flushPendingCompletions();
    m_levelKey = levelKey;
    m_levelName = name.empty() ? levelKey : name;
    m_levelID = levelID;
    ++m_epoch;
    m_visitActivity = false;
    m_originalMode = false;
    m_poses.clear();
    m_sessions.clear();
    m_runs.clear();
    m_calibration.clear();
    m_completionEvents.clear();
    m_pendingCompletions.clear();
    m_runNumber = 1; // Default MUST always start at Run 1!

    auto& store = allRecords();
    auto it = store.find(m_levelKey);
    if (it != store.end()) {
        m_runNumber   = std::max(1, it->second.currentRun);
        m_runs        = it->second.runs;
        m_calibration = it->second.calibration;
        m_completionEvents = it->second.completionEvents;
        for (auto const& [run, sessions] : m_runs) {
            // Never post old completions retroactively after installing the update.
            if (!sessions.empty() && std::all_of(sessions.begin(), sessions.end(),
                [](auto const& s) { return s.checked; })) m_completionEvents.insert(run);
        }
    }
}

/* ------------------------------------------------------------------ */
/*  exact progress-bar percentages                                     */
/*                                                                      */
/*  StartPos percentages are estimated from x / level length. In GD     */
/*  2.2 the progress bar can be time based, so the real bar value can   */
/*  differ. Whenever the player passes a session's target StartPos we   */
/*  record what the bar actually showed there and prefer that value.    */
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
    if (s.startPosIndex < 0) return s.to;
    return s.endStartPos >= 0 ? this->exactPercentAt(s.toX, s.to) : 100.f;
}

std::vector<Session> Tracker::displaySessions(std::vector<Session> const& list) const {
    // Report percentages the way the progress bar shows them (calibrated).
    auto out = list;
    for (auto& s : out) {
        s.from = displayFrom(s);
        s.to   = displayTo(s);
    }
    return out;
}

std::optional<FlukeRecord> Tracker::bestFluke() const {
    std::optional<FlukeRecord> best;
    auto consider = [&](int number, std::vector<Session> const& sessions) {
        for (auto const& fluke : topFlukes(number, displaySessions(sessions))) {
            if (!best || betterFluke(fluke, *best)) best = fluke;
        }
    };
    // The active Run's sessions replace the cached copy in m_runs.
    for (auto const& [number, sessions] : m_runs) {
        if (number != m_runNumber && number >= 1) consider(number, sessions);
    }
    consider(m_runNumber, m_sessions);
    return best;
}

/* ------------------------------------------------------------------ */
/*  run & session building                                             */
/* ------------------------------------------------------------------ */

void Tracker::rebuildSessionsForRun(int run) {
    m_sessions.clear();
    if (m_poses.empty()) return;

    const int n = static_cast<int>(m_poses.size());
    const int clampedRun = std::clamp(run, 1, n);
    m_runNumber = clampedRun;

    // Look up any existing saved sessions for this Run so stats & checks persist.
    std::vector<Session> const* savedForRun = nullptr;
    if (auto it = m_runs.find(clampedRun); it != m_runs.end()) {
        savedForRun = &it->second;
    }

    // Run R spans R segments (skipping R - 1 intermediate StartPos objects):
    // Session i goes from StartPos[i] -> StartPos[i + R] (where StartPos[n] = 100%).
    // Valid starting indices: 0 <= i <= n - R (yielding n - R + 1 sessions).
    const int count = m_originalMode ? 1 : n - clampedRun + 1;
    m_sessions.reserve(count);

    for (int i = 0; i < count; ++i) {
        Session s;
        s.startPosIndex = m_originalMode ? -1 : i;
        s.from          = m_originalMode ? 0.f : m_poses[i].percent;
        s.fromX         = m_originalMode ? 0.f : m_poses[i].x;

        const int targetIdx = m_originalMode ? clampedRun - 1 : i + clampedRun;
        if (targetIdx < n) {
            s.endStartPos = targetIdx;
            s.to          = m_poses[targetIdx].percent;
            s.toX         = m_poses[targetIdx].x;
        } else {
            s.endStartPos = -1;
            s.to          = 100.f;
            s.toX         = 0.f;
        }

        // Restore stats if a matching session was already recorded in this Run.
        if (savedForRun) {
            for (auto const& old : *savedForRun) {
                if (old.startPosIndex == s.startPosIndex
                    && std::abs(old.from - s.from) < 1.0f
                    && std::abs(old.to - s.to) < 1.0f) {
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
        }

        m_sessions.push_back(s);
    }

    m_runs[m_runNumber] = m_sessions;
}

void Tracker::setStartPoses(std::vector<StartPosInfo> const& poses) {
    if (!m_sessions.empty()) {
        m_runs[m_runNumber] = m_sessions;
    }

    m_poses = poses;
    if (m_poses.empty()) {
        m_sessions.clear();
        m_runNumber = 1;
        return;
    }

    m_runNumber = std::clamp(m_runNumber, 1, static_cast<int>(m_poses.size()));
    this->rebuildSessionsForRun(m_runNumber);
}

void Tracker::setOriginalTargets(std::vector<StartPosInfo> const& points, int selectedRun) {
    m_originalMode = true;
    m_runNumber = std::max(1, selectedRun);
    auto values = points;
    for (auto& p : values) p.object = nullptr;
    setStartPoses(values);
}

bool Tracker::selectRun(int run) {
    if (run < 1 || run > maxRun() || m_poses.empty()) return false;
    m_runs[m_runNumber] = m_sessions;
    rebuildSessionsForRun(run);
    return true;
}

std::vector<Session> Tracker::originalOverview() const {
    std::vector<Session> rows;
    if (!m_originalMode) return rows;
    for (int run = 1; run <= static_cast<int>(m_poses.size()); ++run) {
        Session s;
        s.startPosIndex = -1;
        s.endStartPos = run - 1;
        s.to = m_poses[run - 1].percent;
        s.toX = m_poses[run - 1].x;
        if (auto existing = sessionAt(run, 0); existing && existing->startPosIndex == -1 &&
            std::abs(existing->to - s.to) < 1.f) s = *existing;
        s.endStartPos = run - 1;
        s.from = 0.f;
        s.fromX = 0.f;
        s.toX = m_poses[run - 1].x;
        rows.push_back(s);
    }
    return rows;
}

bool Tracker::hasStartPos() const {
    return !m_poses.empty();
}

std::size_t Tracker::sessionCount() const {
    return m_sessions.size();
}

std::vector<Session> const& Tracker::sessions() const {
    return m_sessions;
}

std::vector<StartPosInfo> const& Tracker::startPoses() const {
    return m_poses;
}

int Tracker::sessionForStartPos(StartPosObject const* pos) const {
    if (m_originalMode) return pos == nullptr && !m_sessions.empty() ? 0 : -1;
    if (!pos) return -1;
    for (std::size_t i = 0; i < m_sessions.size(); ++i) {
        const int spIdx = m_sessions[i].startPosIndex;
        if (spIdx >= 0 && spIdx < static_cast<int>(m_poses.size())
            && m_poses[spIdx].object == pos) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int Tracker::startPosNumber(StartPosObject const* pos) const {
    if (!pos) return 0;
    for (auto const& p : m_poses) {
        if (p.object == pos) return p.index + 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/*  recording & run progression                                        */
/* ------------------------------------------------------------------ */

Session* Tracker::mutableSession(int run, int index) {
    auto* list = &m_sessions;
    if (run > 0 && run != m_runNumber) {
        auto it = m_runs.find(run);
        if (it == m_runs.end()) return nullptr;
        list = &it->second;
    }
    return index >= 0 && index < static_cast<int>(list->size()) ? &(*list)[index] : nullptr;
}

Session const* Tracker::sessionAt(int run, int index) const {
    auto const* list = &m_sessions;
    if (run > 0 && run != m_runNumber) {
        auto it = m_runs.find(run);
        if (it == m_runs.end()) return nullptr;
        list = &it->second;
    }
    return index >= 0 && index < static_cast<int>(list->size()) ? &(*list)[index] : nullptr;
}

void Tracker::addAttempt(int session, int run) {
    if (auto* s = mutableSession(run, session)) {
        ++s->attempts;
        m_visitActivity = true;
    }
}

void Tracker::addTime(int session, double dt, int run) {
    if (!std::isfinite(dt) || dt <= 0.0) return;
    if (auto* s = mutableSession(run, session)) {
        s->seconds += dt;
        m_visitActivity = true;
    }
}

void Tracker::addDeath(int session, int run) {
    if (auto* s = mutableSession(run, session)) {
        ++s->deaths;
        m_visitActivity = true;
    }
}

void Tracker::reportProgress(int session, float percent, int run, bool goalReached, bool finishedLevel) {
    if (!std::isfinite(percent)) return;
    if (auto* s = mutableSession(run, session)) {
        percent = std::clamp(percent, 0.f, 100.f);
        s->best = std::max(s->best, percent);
        const float from = displayFrom(*s);
        const float goal = displayTo(*s);
        const bool beyondIntermediate =
            goalReached && s->endStartPos >= 0 && goal < 99.95f && percent > goal + 0.05f;
        const bool completedFinal =
            finishedLevel && (s->endStartPos < 0 || goal >= 99.95f) && percent >= 99.95f && from < 99.95f;
        if ((beyondIntermediate || completedFinal) && percent > s->bestFluke) {
            s->bestFluke = percent;
            s->flukeGoal = goal;
            m_visitActivity = true;
        }
    }
}

void Tracker::trackAttempt(AttemptState& attempt, float percent, double dt) {
    if (!attempt.counted || attempt.ended || attempt.epoch != m_epoch) return;
    // A progress bar can round to 100 before the finish callback. Reserve a
    // 100% fluke for a real level completion, not a death at the end portal.
    if (!attempt.finishedLevel && percent >= 100.f) percent = 99.9f;
    addTime(attempt.session, dt, attempt.run);
    reportProgress(attempt.session, percent, attempt.run, attempt.goalReached, attempt.finishedLevel);
}

void Tracker::finishAttempt(AttemptState& attempt, float percent, bool died) {
    if (attempt.epoch != m_epoch || !attempt.counted) return;
    trackAttempt(attempt, percent);
    if (attempt.finish() && died) addDeath(attempt.session, attempt.run);
    flushPendingCompletions(attempt.run);
}

AdvanceResult Tracker::completeSession(int session, bool autoAdvance, float previousBest) {
    if (session < 0 || session >= static_cast<int>(m_sessions.size())) {
        return AdvanceResult::None;
    }
    if (m_sessions[session].checked) {
        return AdvanceResult::None;
    }

    auto& completed = m_sessions[session];
    completed.checked = true;
    completed.manualCheck = previousBest < 0.f;
    if (!completed.manualCheck && completed.attempts > 0 && !completed.firstClearRecorded) {
        completed.firstClearRecorded = true;
        completed.preClearBest = std::clamp(previousBest, completed.from, 100.f);
        completed.firstClearAttempt = completed.attempts;
    }
    m_visitActivity = true;
    m_runs[m_runNumber] = m_sessions;

    if (this->allSessionsChecked()) {
        if (m_completionEvents.insert(m_runNumber).second) {
            if (completed.manualCheck) {
                if (m_completionObserver) m_completionObserver(snapshot(ReportEvent::RunCompleted, true));
            } else {
                // Do not end the attempt at its goal. The player may fluke to
                // 91% or 100%; publish its completion after the attempt ends.
                m_pendingCompletions.insert(m_runNumber);
            }
        }
        if (autoAdvance && this->canNextRun()) {
            this->nextRun();
            return AdvanceResult::AdvancedToNextRun;
        }
        if (!this->canNextRun()) {
            return AdvanceResult::AllRunsCompleted;
        }
    }
    return AdvanceResult::SessionCompleted;
}

AdvanceResult Tracker::toggleChecked(int session, bool autoAdvance) {
    if (m_originalMode) return AdvanceResult::None; // Original goals require actual clean gameplay.
    if (session < 0 || session >= static_cast<int>(m_sessions.size())) {
        return AdvanceResult::None;
    }
    if (m_sessions[session].checked) {
        m_sessions[session].checked = false;
        m_visitActivity = true;
        m_runs[m_runNumber] = m_sessions;
        return AdvanceResult::None;
    }
    return this->completeSession(session, autoAdvance);
}

bool Tracker::allSessionsChecked() const {
    if (m_sessions.empty()) return false;
    for (auto const& s : m_sessions) {
        if (!s.checked) return false;
    }
    return true;
}

int Tracker::checkedCount() const {
    int count = 0;
    for (auto const& s : m_sessions) {
        if (s.checked) count += 1;
    }
    return count;
}

int Tracker::runNumber() const {
    return std::max(1, m_runNumber);
}

int Tracker::maxRun() const {
    return std::max(1, static_cast<int>(m_poses.size()));
}

bool Tracker::canNextRun() const {
    return m_runNumber < this->maxRun();
}

bool Tracker::canPrevRun() const {
    return m_runNumber > 1;
}

bool Tracker::nextRun() {
    if (!this->canNextRun()) return false;
    m_runs[m_runNumber] = m_sessions;
    this->rebuildSessionsForRun(m_runNumber + 1);
    return true;
}

bool Tracker::prevRun() {
    if (!this->canPrevRun()) return false;
    m_runs[m_runNumber] = m_sessions;
    this->rebuildSessionsForRun(m_runNumber - 1);
    return true;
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
    int deaths = this->totalDeaths();
    for (auto const& [r, list] : m_runs) {
        if (r == m_runNumber) continue;
        for (auto const& s : list) deaths += s.deaths;
    }
    return deaths;
}

double Tracker::allRunsSeconds() const {
    double time = this->totalSeconds();
    for (auto const& [r, list] : m_runs) {
        if (r == m_runNumber) continue;
        for (auto const& s : list) time += s.seconds;
    }
    return time;
}

ProgressReport Tracker::snapshot(ReportEvent event, bool manual, int focusRun) const {
    ProgressReport out;
    out.event = event;
    out.levelKey = m_levelKey;
    out.levelName = m_levelName;
    out.levelID = m_levelID;
    out.runNumber = focusRun > 0 ? focusRun : m_runNumber;
    out.completedViaChecklist = manual;
    auto add = [&](int number, std::vector<Session> const& sessions) {
        RunReport report;
        report.number = number;
        report.fromZero = m_originalMode;
        auto shown = displaySessions(sessions);
        report.totals = sumSessions(shown);
        // A newly auto-selected but untouched Run is not yet tracked.
        auto const& t = report.totals;
        if (!t.attempts && !t.deaths && t.seconds == 0.0 && !t.completed && t.best == 0.f) return;
        report.flukes = topFlukes(number, shown);
        // Run N goes from SP i to SP i+N. Original (from 0%) sessions are
        // already resolved to 0% -> that StartPos.
        for (auto& fluke : report.flukes) {
            const int target = fluke.startPosIndex + number;
            fluke.endStartPos = target < static_cast<int>(m_poses.size()) ? target : -1;
        }
        out.runs.push_back(std::move(report));
    };

    // Both exit and completion report ALL tracked Runs in this level, online
    // or local. Replace the cached active copy instead of counting it twice.
    for (auto const& [number, sessions] : m_runs) {
        if (number != m_runNumber && number >= 1) add(number, sessions);
    }
    add(m_runNumber, m_sessions);
    std::sort(out.runs.begin(), out.runs.end(), [](auto const& a, auto const& b) {
        return a.number < b.number;
    });
    out.fromZero = m_originalMode;
    return out;
}

std::vector<RunReport> savedRunReports(std::string const& levelKey) {
    std::vector<RunReport> out;
    auto& store = allRecords();
    auto it = store.find(levelKey);
    if (it == store.end()) return out;

    auto const& rec = it->second;
    const bool fromZero = levelKey.starts_with("original-zero-");
    auto barPercent = [&](float x, float estimate) {
        for (auto const& [cx, cp] : rec.calibration) {
            if (std::abs(cx - x) < 2.f) return cp;
        }
        return estimate;
    };

    for (auto const& [number, stored] : rec.runs) {
        if (number < 1 || stored.empty()) continue;
        auto shown = stored;
        for (auto& s : shown) {
            if (s.startPosIndex < 0) continue;
            s.from = barPercent(s.fromX, s.from);
            s.to = s.endStartPos >= 0 ? barPercent(s.toX, s.to) : 100.f;
        }
        // Saved rows already know their goal StartPos; match each fluke back
        // to the session it came from so SP numbers stay correct.
        std::vector<std::pair<std::pair<float, float>, int>> links;
        for (auto const& s : shown) links.push_back({{s.from, s.to}, s.endStartPos});

        RunReport report;
        report.number = number;
        report.fromZero = fromZero;
        report.totals = sumSessions(shown);
        auto const& t = report.totals;
        if (!t.attempts && !t.deaths && t.seconds == 0.0 && !t.completed && t.best == 0.f) continue;
        report.flukes = topFlukes(number, shown);
        for (auto& fluke : report.flukes) {
            fluke.endStartPos = fromZero ? number - 1 : -1;
            for (auto const& [span, end] : links) {
                if (std::abs(span.first - fluke.from) < 0.2f && std::abs(span.second - fluke.goal) < 0.2f) {
                    fluke.endStartPos = end;
                    break;
                }
            }
        }
        out.push_back(std::move(report));
    }
    std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) {
        return a.number < b.number;
    });
    return out;
}


void Tracker::flushPendingCompletions(int run) {
    std::vector<int> ready;
    for (int pending : m_pendingCompletions) if (run == 0 || run == pending) ready.push_back(pending);
    for (int pending : ready) {
        m_pendingCompletions.erase(pending);
        if (m_completionObserver) m_completionObserver(snapshot(ReportEvent::RunCompleted, false, pending));
    }
}

void Tracker::setCompletionObserver(std::function<void(ProgressReport)> observer) {
    m_completionObserver = std::move(observer);
}

void Tracker::resetStats() {
    ++m_epoch;
    m_visitActivity = false;
    m_completionEvents.clear();
    m_pendingCompletions.clear();
    m_runs.clear();
    m_runNumber = 1;
    this->rebuildSessionsForRun(1);
    for (auto& s : m_sessions) {
        s.seconds = 0.0;
        s.deaths  = 0;
        s.best    = 0.f;
        s.checked = false;
    }
    m_runs[1] = m_sessions;
}
}
