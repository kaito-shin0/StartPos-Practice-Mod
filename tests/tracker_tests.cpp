// v1.13: every Run is one from-0% session inside this level.
// Run R ends at StartPos #R; the last Run ends at 100%.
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
    // SP1 = 10%, SP2 = 50%, SP3 = 90%.
    StartPosObject objects[3];
    std::vector<sp::StartPosInfo> poses;
    for (int i = 0; i < 3; ++i) poses.push_back({i, 100.f + i * 400, 0.f, 10.f + i * 40, &objects[i]});
    const bool reload = argc == 3;

    // Legacy save blocks must exist before the store is first read. On a reload
    // run the file holds what the first pass saved, so leave it alone.
    if (!reload) {
        std::ofstream(savePath)
            << "LEVEL legacy\nCUR_RUN 4\nRUN_BLOCK 2\nSESS 1 0 50 12 3 50 0\nEND_RUN\n"
            << "RUN_BLOCK 4\nSESS 3 90 100 42 9 100 1\nEND_RUN\nEND_LEVEL\n";
    }

    auto& tracker = sp::Tracker::get();

    if (reload) {
        tracker.load("persist", "Persisted level", 1);
        tracker.setStartPoses({poses[0]});
        CHECK(tracker.sessions()[0].attempts == 2);
        CHECK(tracker.sessions()[0].deaths == 1);
        CHECK(tracker.sessions()[0].seconds == 30.0);
        CHECK(tracker.sessions()[0].checked);
        CHECK(tracker.sessions()[0].best == 45.f);
        std::cout << "PASS reload persistence (" << checks << " checks)\n";
        return 0;
    }

    /* ---- Runs and their targets ---- */
    tracker.load("test-level", "Three starts", 123);
    tracker.setStartPoses(poses);
    CHECK(tracker.runNumber() == 1);
    CHECK(tracker.maxRun() == 4);          // 3 StartPos + the 0% -> 100% Run
    CHECK(tracker.sessions().size() == 1); // one session per Run

    auto const& first = tracker.sessions()[0];
    CHECK(first.startPosIndex == -1);      // always starts at 0%
    CHECK(first.from == 0.f);
    CHECK(first.endStartPos == 0);
    CHECK(first.to == 10.f);               // SP1
    CHECK(!tracker.hasVisitActivity());

    CHECK(sp::zero::label(1, 3) == "Run 1 - 0% -> SP1");
    CHECK(sp::zero::label(3, 3) == "Run 3 - 0% -> SP3");
    CHECK(sp::zero::label(4, 3) == "Run 4 - 0% -> 100%");
    CHECK(sp::sessionLinkLabel(first) == "0%->SP1");

    /* ---- attempt lifecycle ---- */
    auto epoch = tracker.epoch();
    sp::AttemptState attempt;
    CHECK(attempt.begin(epoch, 1, 0, 20));
    CHECK(!attempt.begin(epoch, 1, 0, 25));
    CHECK(attempt.run == 1 && attempt.previousBest == 20);
    CHECK(attempt.finish());
    CHECK(!attempt.finish());
    CHECK(!attempt.begin(epoch, 2, 0, 0));
    CHECK(attempt.begin(epoch + 1, 2, 0, 0));

    /* ---- recording + completing a target ---- */
    tracker.addAttempt(0, 1);
    tracker.addAttempt(0, 1);
    tracker.addTime(0, 30, 1);
    tracker.addDeath(0, 1);
    tracker.reportProgress(0, 5, 1);
    CHECK(tracker.hasVisitActivity());
    CHECK(tracker.sessions()[0].best == 5.f);
    CHECK(tracker.completeTarget(true) == sp::AdvanceResult::AdvancedToNextRun);
    CHECK(tracker.runNumber() == 2);
    CHECK(tracker.sessions()[0].attempts == 0);

    /* ---- the next Run starts at 0% and targets SP2 ---- */
    CHECK(tracker.sessions()[0].startPosIndex == -1);
    CHECK(tracker.sessions()[0].from == 0.f);
    CHECK(tracker.sessions()[0].endStartPos == 1);
    CHECK(tracker.sessions()[0].to == 50.f);

    tracker.addAttempt(0, 2);
    tracker.addTime(0, 11, 2);
    tracker.addDeath(0, 2);
    tracker.reportProgress(0, 9, 2);

    /* ---- all Runs stay visible, stats are not shared ---- */
    CHECK(tracker.allRunsSeconds() == 41);
    CHECK(tracker.allRunsDeaths() == 2);
    CHECK(tracker.totalSeconds() == 11);   // active Run only

    /* ---- progress before the target is not a fluke ---- */
    CHECK(tracker.sessions()[0].best == 9.f);
    CHECK(!tracker.bestFluke().has_value());

    /* ---- going past the target is a fluke, measured from 0% ---- */
    tracker.reportProgress(0, 62.f, 2, true);
    CHECK(tracker.sessions()[0].bestFluke == 62.f);
    CHECK(tracker.sessions()[0].flukeGoal == 50.f);
    CHECK(tracker.bestFluke().has_value());
    CHECK(tracker.bestFluke()->run == 2);
    CHECK(tracker.bestFluke()->from == 0.f);
    CHECK(tracker.bestFluke()->reached == 62.f);

    /* ---- final Run: 0% -> 100% ---- */
    CHECK(tracker.selectRun(4));
    CHECK(tracker.sessions()[0].endStartPos == -1);
    CHECK(tracker.sessions()[0].to == 100.f);
    CHECK(tracker.completeTarget(false) == sp::AdvanceResult::AllRunsCompleted);

    /* ---- manual run navigation is not completion ---- */
    CHECK(tracker.selectRun(1));
    CHECK(tracker.nextRun() && tracker.runNumber() == 2);
    CHECK(tracker.prevRun() && tracker.runNumber() == 1);

    /* ---- ticking a Run away from the active one does not move the Run ---- */
    tracker.selectRun(1);
    tracker.toggleChecked(3, false);   // Run 3 was never visited
    CHECK(tracker.runNumber() == 1);
    CHECK(!tracker.runs().contains(3) || tracker.runs().at(3)[0].checked == false);

    /* ---- old save files stay readable and keep matching stats ---- */
    {
        // v1.12 stored a SP->SP chain; the loaded record lives in memory.
        tracker.load("legacy");
        tracker.setStartPoses(poses);
        CHECK(tracker.runNumber() == 4);
        CHECK(tracker.sessions()[0].endStartPos == -1);
        CHECK(tracker.sessions()[0].deaths == 9);
        CHECK(tracker.sessions()[0].seconds == 42);
        CHECK(tracker.sessions()[0].attempts == 0);
        CHECK(tracker.sessions()[0].legacyAttempts);
        CHECK(tracker.sessions()[0].checked);

        // Run 2 saved a SP2 -> SP3 row; the new Run 2 targets SP2 (50%). The
        // entry point becomes 0%, and stats only carry over on a target match.
        CHECK(tracker.selectRun(2));
        CHECK(tracker.sessions()[0].startPosIndex == -1);
        CHECK(tracker.sessions()[0].from == 0.f);
        CHECK(tracker.sessions()[0].endStartPos == 1);
        CHECK(tracker.sessions()[0].deaths == 0); // row ended at SP3 (90%), not SP2
    }

    /* ---- reset clears every Run but keeps the StartPos ---- */
    tracker.load("test-level", "Three starts", 123);
    tracker.setStartPoses(poses);
    tracker.addAttempt(0, 1);
    tracker.addDeath(0, 1);
    tracker.resetStats();
    CHECK(tracker.runNumber() == 1);
    CHECK(tracker.sessions().size() == 1);
    CHECK(tracker.sessions()[0].deaths == 0);
    CHECK(tracker.sessions()[0].attempts == 0);
    CHECK(tracker.hasStartPos());

    /* ---- an attempt cannot be reused across Runs or resets ---- */
    {
        auto e = tracker.epoch();
        sp::AttemptState a;
        CHECK(a.begin(e, 1, 0, 0.f));
        CHECK(!a.begin(e, 2, 0, 0.f));        // already counted
        tracker.resetStats();
        CHECK(tracker.epoch() != e);
        CHECK(a.begin(tracker.epoch(), 1, 0, 0.f)); // new epoch -> fresh attempt
    }

    /* ---- a level with no StartPos has no Runs to show ---- */
    tracker.load("empty", "Empty", 9);
    tracker.setStartPoses({});
    CHECK(tracker.maxRun() == 1);
    CHECK(!tracker.hasStartPos());

    /* ---- saving and reloading keeps everything above ---- */
    tracker.load("persist", "Persisted level", 1);
    tracker.setStartPoses({poses[0]});
    tracker.addAttempt(0, 1);
    tracker.addAttempt(0, 1);
    tracker.addTime(0, 30, 1);
    tracker.addDeath(0, 1);
    tracker.reportProgress(0, 45, 1);
    tracker.completeTarget(false);
    tracker.save();

    std::cout << "PASS tracker, Runs, targets, legacy migration (" << checks << " checks)\n";
    return 0;
}
