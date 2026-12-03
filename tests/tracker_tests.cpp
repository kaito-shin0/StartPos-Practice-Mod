// v1.13: a level with N StartPos has N+1 Runs; Run R walks the level in steps
// of R StartPos and its first session starts at 0%.
#include "Tracker.hpp"
#include "TrackerStorage.hpp"
#include "ZeroMode.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>

class StartPosObject {};
static std::string savePath;
std::string sp::practiceSavePath() { return savePath; }
void sp::reportSaveFailure() { throw std::runtime_error("test save failed"); }

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

int main(int argc, char** argv) {
    CHECK(argc >= 2);
    savePath = argv[1];
    // SP1 = 10%, SP2 = 50%, SP3 = 90%, SP4 = 95%.
    StartPosObject objects[4];
    std::vector<sp::StartPosInfo> poses;
    const float pcts[4] = { 10.f, 50.f, 90.f, 95.f };
    for (int i = 0; i < 4; ++i)
        poses.push_back({i, 100.f + i * 400, 0.f, pcts[i], &objects[i]});

    const bool reload = argc == 3;

    if (!reload) {
        // A v1.12 save: Run blocks full of SP->SP sessions.
        std::ofstream(savePath)
            << "LEVEL legacy\nCUR_RUN 2\nRUN_BLOCK 1\n"
            << "SESS -1 0 10 5 1 9 1 3 0 0 0 0 0 0 0 0\n"
            << "SESS 0 10 50 12 2 40 0 2 0 0 0 0 0 0 0 1\n"
            << "END_RUN\nEND_LEVEL\n";
    }

    auto& tracker = sp::Tracker::get();

    if (reload) {
        tracker.load("persist", "Persisted level", 1);
        tracker.setStartPoses(poses);
        CHECK(tracker.sessions().size() == 5);      // Run 1 has 5 sessions
        CHECK(tracker.sessions()[0].attempts == 2);
        CHECK(tracker.sessions()[0].deaths == 1);
        CHECK(tracker.sessions()[0].seconds == 30.0);
        CHECK(tracker.sessions()[0].checked);
        CHECK(tracker.sessions()[0].best == 45.f);
        CHECK(tracker.sessions()[1].attempts == 1);  // second session survives too
        std::cout << "PASS reload persistence (" << checks << " checks)\n";
        return 0;
    }

    /* ---- Run 1 is the step-1 ladder ---- */
    tracker.load("test-level", "Four starts", 123);
    tracker.setStartPoses(poses);
    CHECK(tracker.runNumber() == 1);
    CHECK(tracker.sessionNumber() == 1);
    CHECK(tracker.maxRun() == 5);                 // 4 StartPos + the full Run
    CHECK(tracker.sessions().size() == 5);        // SP1, SP2, SP3, SP4, 100%
    CHECK(tracker.sessionCount() == 5);

    auto const& first = tracker.sessions()[0];
    CHECK(first.startPosIndex == -1);             // starts at 0%
    CHECK(first.from == 0.f);
    CHECK(first.endStartPos == 0);
    CHECK(first.to == 10.f);                      // SP1
    CHECK(sp::sessionLinkLabel(first) == "0%->SP1");
    CHECK(sp::sessionLinkLabel(tracker.sessions()[1]) == "SP1->SP2");
    CHECK(sp::sessionLinkLabel(tracker.sessions()[4]) == "SP4->100%");
    CHECK(!tracker.hasVisitActivity());

    /* ---- Run 2 is the step-2 ladder, still starting at 0% ---- */
    CHECK(tracker.selectRun(2));
    CHECK(tracker.sessions().size() == 3);        // SP2, SP4, 100%
    CHECK(tracker.sessions()[0].startPosIndex == -1);
    CHECK(tracker.sessions()[0].endStartPos == 1);
    CHECK(tracker.sessions()[0].to == 50.f);      // SP2
    CHECK(tracker.sessions()[1].startPosIndex == 1);
    CHECK(tracker.sessions()[1].endStartPos == 3);
    CHECK(tracker.sessions()[2].endStartPos == -1);
    CHECK(tracker.sessionCount() == 3);

    /* ---- Run 3 is step 3, Run 5 is the whole level ---- */
    CHECK(tracker.selectRun(3));
    CHECK(tracker.sessions().size() == 2);        // SP3, 100%
    CHECK(tracker.selectRun(5));
    CHECK(tracker.sessions().size() == 1);
    CHECK(tracker.sessions()[0].startPosIndex == -1);
    CHECK(tracker.sessions()[0].endStartPos == -1);

    /* ---- attempt lifecycle ---- */
    CHECK(tracker.selectRun(1));
    auto epoch = tracker.epoch();
    sp::AttemptState attempt;
    CHECK(attempt.begin(epoch, 1, 0, 20));
    CHECK(!attempt.begin(epoch, 1, 0, 25));
    CHECK(attempt.run == 1 && attempt.previousBest == 20);
    CHECK(attempt.finish());
    CHECK(!attempt.finish());
    CHECK(!attempt.begin(epoch, 2, 0, 0));
    CHECK(attempt.begin(epoch + 1, 2, 0, 0));

    /* ---- recording + completing a session ---- */
    tracker.addAttempt(0, 1);
    tracker.addAttempt(0, 1);
    tracker.addTime(0, 30, 1);
    tracker.addDeath(0, 1);
    tracker.reportProgress(0, 5, 1);
    CHECK(tracker.hasVisitActivity());
    CHECK(tracker.sessions()[0].best == 5.f);

    // Completing session 1 of Run 1 moves to session 2, not to the next Run.
    CHECK(tracker.completeSession(true) == sp::AdvanceResult::SessionCompleted);
    CHECK(tracker.runNumber() == 1);
    CHECK(tracker.sessionNumber() == 2);
    CHECK(tracker.sessions()[0].checked);
    CHECK(tracker.sessions()[1].attempts == 0);

    // Finish sessions 2, 3 and 4 of Run 1.
    CHECK(tracker.completeSession(true) == sp::AdvanceResult::SessionCompleted);
    CHECK(tracker.sessionNumber() == 3);
    CHECK(tracker.completeSession(true) == sp::AdvanceResult::SessionCompleted);
    CHECK(tracker.sessionNumber() == 4);
    CHECK(tracker.completeSession(true) == sp::AdvanceResult::SessionCompleted);
    CHECK(tracker.sessionNumber() == 5);

    /* ---- the last session of a Run advances to the next Run ---- */
    CHECK(tracker.completeSession(true) == sp::AdvanceResult::AdvancedToNextRun);
    CHECK(tracker.runNumber() == 2);
    CHECK(tracker.sessionNumber() == 1);

    /* ---- totals span every session of every Run ---- */
    CHECK(tracker.allRunsDeaths() == 1);
    CHECK(tracker.allRunsSeconds() == 30);

    /* ---- a fluke is measured from the session's own start ---- */
    tracker.selectRun(1);
    CHECK(tracker.selectSession(1));
    // Session 1 of Run 1 is 0% -> SP1 (10%). Reaching 40% is a fluke of 40%.
    tracker.reportProgress(0, 40.f, 1, true);
    CHECK(tracker.sessions()[0].bestFluke == 40.f);
    CHECK(tracker.sessions()[0].flukeGoal == 10.f);
    auto best = tracker.bestFluke();
    CHECK(best.has_value());
    CHECK(best->from == 0.f && best->reached == 40.f);

    // Session 2 is SP1 -> SP2 (10% -> 50%). Passing 50% is a fluke from 10%.
    CHECK(tracker.selectSession(2));
    tracker.reportProgress(1, 70.f, 1, true);
    CHECK(tracker.sessions()[1].bestFluke == 70.f);
    best = tracker.bestFluke();
    CHECK(best.has_value());
    CHECK(best->from == 10.f && best->reached == 70.f);   // span 60 beats span 40
    CHECK(sp::flukeSpan(best->from, best->reached) == 60.f);

    /* ---- a session ending at 100% needs a real completion ---- */
    CHECK(tracker.selectRun(5));            // 0% -> 100%
    sp::AttemptState finalAttempt;
    CHECK(finalAttempt.begin(tracker.epoch(), 5, 0, 0.f));
    tracker.addAttempt(0, 5);
    tracker.trackAttempt(finalAttempt, 95.f, 10.0);
    tracker.trackAttempt(finalAttempt, 100.f, 0.5);    // bar rounding, not a finish
    tracker.finishAttempt(finalAttempt, 99.9f, true);
    CHECK(tracker.sessions()[0].bestFluke == 0.f);

    /* ---- time stops once the session target is passed ---- */
    {
        tracker.selectRun(1);
        CHECK(tracker.selectSession(1));
        const double before = tracker.sessions()[0].seconds;
        sp::AttemptState clocked;
        CHECK(clocked.begin(tracker.epoch(), 1, 0, 0.f));
        for (int i = 0; i < 10; ++i) tracker.trackAttempt(clocked, 2.f, 1.0);
        CHECK(tracker.sessions()[0].seconds == before + 10.0);
        clocked.crossedTarget = true;
        for (int i = 0; i < 10; ++i) tracker.trackAttempt(clocked, 80.f, 1.0);
        CHECK(tracker.sessions()[0].seconds == before + 10.0);   // clock frozen
        CHECK(tracker.sessions()[0].bestFluke == 80.f);          // fluke still kept
    }

    /* ---- a session ending at 100% still needs a real completion ---- */
    tracker.selectRun(5);
    sp::AttemptState realFinish;
    CHECK(realFinish.begin(tracker.epoch(), 5, 0, 0.f));
    realFinish.finishedLevel = true;
    realFinish.goalReached = true;
    tracker.trackAttempt(realFinish, 100.f, 1.0);
    CHECK(tracker.sessions()[0].bestFluke == 100.f);

    /* ---- manual navigation never completes anything ---- */
    CHECK(tracker.selectRun(1));
    CHECK(tracker.nextRun() && tracker.runNumber() == 2);
    CHECK(tracker.prevRun() && tracker.runNumber() == 1);
    CHECK(tracker.nextSession() && tracker.sessionNumber() == 2);
    CHECK(tracker.prevSession() && tracker.sessionNumber() == 1);
    // Sessions 1-5 of Run 1 were completed above; navigating must not add more,
    // and Run 2 must still be untouched by simply visiting it.
    for (int i = 0; i < 5; ++i) CHECK(tracker.sessions()[i].checked);
    auto const* run2 = tracker.runSessions(2);
    CHECK(run2 != nullptr);
    for (auto const& s : *run2) CHECK(!s.checked);

    /* ---- ticking another Run's session does not move the active Run ---- */
    tracker.selectRun(1);
    tracker.toggleChecked(2, 1, false);          // Run 2 was visited earlier
    CHECK(tracker.runNumber() == 1);             // still on Run 1
    auto const* toggled = tracker.runSessions(2);
    CHECK(toggled && (*toggled)[0].checked);
    tracker.toggleChecked(2, 1, false);          // and it can be unticked
    toggled = tracker.runSessions(2);
    CHECK(toggled && !(*toggled)[0].checked);

    /* ---- v1.12 saves keep their stats, matched on both endpoints ---- */
    {
        tracker.load("legacy");
        tracker.setStartPoses(poses);
        CHECK(tracker.runNumber() == 2);
        CHECK(tracker.selectRun(1));
        // The saved "0% -> SP1" row matches session 1 exactly.
        CHECK(tracker.sessions()[0].startPosIndex == -1);
        CHECK(tracker.sessions()[0].endStartPos == 0);
        CHECK(tracker.sessions()[0].deaths == 1);
        CHECK(tracker.sessions()[0].seconds == 5);
        CHECK(tracker.sessions()[0].attempts == 3);
        CHECK(tracker.sessions()[0].checked);
        // The saved "SP1 -> SP2" row matches session 2.
        CHECK(tracker.sessions()[1].startPosIndex == 0);
        CHECK(tracker.sessions()[1].endStartPos == 1);
        CHECK(tracker.sessions()[1].deaths == 2);
        CHECK(tracker.sessions()[1].seconds == 12);
        CHECK(!tracker.sessions()[1].checked);
    }

    /* ---- reset clears every Run but keeps the StartPos ---- */
    tracker.load("test-level", "Four starts", 123);
    tracker.setStartPoses(poses);
    tracker.addAttempt(0, 1);
    tracker.addDeath(0, 1);
    tracker.resetStats();
    CHECK(tracker.runNumber() == 1);
    CHECK(tracker.sessionNumber() == 1);
    CHECK(tracker.sessions().size() == 5);
    CHECK(tracker.sessions()[0].deaths == 0);
    CHECK(tracker.sessions()[0].attempts == 0);
    CHECK(tracker.hasStartPos());

    /* ---- an attempt cannot be reused across Runs or resets ---- */
    {
        auto e = tracker.epoch();
        sp::AttemptState a;
        CHECK(a.begin(e, 1, 0, 0.f));
        CHECK(!a.begin(e, 2, 0, 0.f));
        tracker.resetStats();
        CHECK(tracker.epoch() != e);
        CHECK(a.begin(tracker.epoch(), 1, 0, 0.f));
    }

    /* ---- a level with no StartPos has nothing to show ---- */
    tracker.load("empty", "Empty", 9);
    tracker.setStartPoses({});
    CHECK(!tracker.hasStartPos());
    CHECK(tracker.maxRun() == 1);

    /* ---- saving and reloading keeps every session ---- */
    tracker.load("persist", "Persisted level", 1);
    tracker.setStartPoses(poses);
    tracker.addAttempt(0, 1);
    tracker.addAttempt(0, 1);
    tracker.addTime(0, 30, 1);
    tracker.addDeath(0, 1);
    tracker.reportProgress(0, 45, 1);
    tracker.completeSession(false);
    tracker.addAttempt(1, 1);
    tracker.save();

    std::cout << "PASS tracker, Runs, sessions (" << checks << " checks)\n";
    return 0;
}
