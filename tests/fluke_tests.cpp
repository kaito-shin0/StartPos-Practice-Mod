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
void sp::reportSaveFailure() { std::abort(); }
static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

int main(int argc, char** argv) {
    CHECK(argc >= 2);
    savePath = argv[1];
    // SP1 = 10%, SP2 = 20%, ..., SP8 = 80%.
    StartPosObject objects[8];
    std::vector<sp::StartPosInfo> poses;
    for (int i = 0; i < 8; ++i) poses.push_back({i, 100.f + 100.f * i, 0.f, 10.f + 10.f * i, &objects[i]});
    auto& tracker = sp::Tracker::get();

    if (argc == 3) {
        tracker.load("local-Fluke_Span_Test", "Fluke Span Test", 0);
        tracker.setStartPoses(poses);
        // Both saved flukes survive: the 70% one on Run 3 and the real 100%
        // completion on Run 9, which has the longer span and therefore wins.
        auto const best = tracker.bestFluke();
        CHECK(best.has_value());
        CHECK(best->run == 9);
        CHECK(best->from == 0.f && best->reached == 100.f);
        CHECK(sp::flukeSpan(best->from, best->reached) == 100.f);

        CHECK(tracker.selectRun(3));
        CHECK(tracker.sessions()[0].bestFluke == 70.f);
        CHECK(tracker.sessions()[0].flukeGoal == 30.f);
        std::cout << "PASS saved flukes keep their span (" << checks << " checks)\n";
        return 0;
    }

    /* ---- direct ranking: a longer span from 0% wins ---- */
    // Target 10%, reached 70% -> a 70 point span.
    sp::FlukeRecord zero70{1, 0, 0, 0.f, 10.f, 70.f};
    // Target 40%, reached 55% -> a 55 point span.
    sp::FlukeRecord zero55{5, 0, 4, 0.f, 40.f, 55.f};
    // Target 45%, reached 50% -> a 5 point span.
    sp::FlukeRecord zero5{2, 0, 1, 0.f, 45.f, 50.f};
    CHECK(sp::validFluke(zero70) && sp::validFluke(zero55) && sp::validFluke(zero5));
    CHECK(sp::flukeSpan(0.f, 70.f) == 70.f);
    CHECK(sp::betterFluke(zero70, zero55));
    CHECK(!sp::betterFluke(zero55, zero70));
    CHECK(sp::betterFluke(zero55, zero5));

    /* ---- a 100% goal needs a real completion, not a bar rounding ---- */
    sp::FlukeRecord final99{9, 0, -1, 0.f, 100.f, 99.9f};
    sp::FlukeRecord final100{9, 0, -1, 0.f, 100.f, 100.f};
    CHECK(!sp::validFluke(final99));
    CHECK(sp::validFluke(final100));

    /* ---- progress short of the target is not a fluke ---- */
    sp::FlukeRecord shortOfGoal{1, 0, 0, 0.f, 10.f, 9.f};
    CHECK(!sp::validFluke(shortOfGoal));
    sp::FlukeRecord pastGoal{1, 0, 0, 0.f, 10.f, 14.f};
    CHECK(sp::validFluke(pastGoal));

    /* ---- attempt tracking ---- */
    tracker.load("local-Fluke_Span_Test", "Fluke Span Test", 0);
    tracker.setStartPoses(poses);
    CHECK(tracker.runNumber() == 1);
    CHECK(tracker.maxRun() == 9);      // 8 StartPos + the 0% -> 100% Run
    CHECK(tracker.sessions().size() == 1);

    // Run 1 targets SP1 (10%): progress before the target is recorded as the
    // best percent but is not a fluke.
    sp::AttemptState a1;
    CHECK(a1.begin(tracker.epoch(), 1, 0, 0));
    tracker.addAttempt(0, 1);
    tracker.trackAttempt(a1, 5.f, 2.0);
    CHECK(tracker.sessions()[0].best == 5.f);
    CHECK(!tracker.bestFluke().has_value());
    tracker.finishAttempt(a1, 5.f, true);
    CHECK(tracker.sessions()[0].deaths == 1);
    CHECK(tracker.sessions()[0].endStartPos == 0);

    // Same Run, passing the target and continuing: that is a fluke.
    sp::AttemptState a1b;
    CHECK(a1b.begin(tracker.epoch(), 1, 0, 0));
    a1b.goalReached = true;
    tracker.trackAttempt(a1b, 14.f, 1.0);
    CHECK(tracker.sessions()[0].bestFluke == 14.f);
    CHECK(tracker.sessions()[0].flukeGoal == 10.f);
    CHECK(tracker.bestFluke()->reached == 14.f);

    // Run 3 targets SP3 (30%); a longer fluke from 0% wins.
    tracker.selectRun(3);
    sp::AttemptState a3;
    CHECK(a3.begin(tracker.epoch(), 3, 0, 0));
    tracker.addAttempt(0, 3);
    tracker.trackAttempt(a3, 70.f, 20.0);
    tracker.finishAttempt(a3, 70.f, true);
    CHECK(tracker.sessions()[0].best == 70.f);
    CHECK(tracker.sessions()[0].bestFluke == 70.f);
    CHECK(tracker.sessions()[0].flukeGoal == 30.f);   // the target it fluked past
    auto const best = tracker.bestFluke();
    CHECK(best.has_value());
    CHECK(best->run == 3 && best->from == 0.f && best->reached == 70.f);
    CHECK(sp::flukeSpan(best->from, best->reached) == 70.f);

    // Run 9 is the 0% -> 100% Run; dying at 95% must not fake a 100% completion.
    tracker.selectRun(9);
    sp::AttemptState a9;
    CHECK(a9.begin(tracker.epoch(), 9, 0, 0));
    tracker.addAttempt(0, 9);
    tracker.trackAttempt(a9, 95.f, 30.0);
    tracker.trackAttempt(a9, 100.f, 0.5);   // bar rounding, no levelComplete
    tracker.finishAttempt(a9, 99.9f, true);
    CHECK(tracker.sessions()[0].bestFluke == 0.f);   // no 100% recorded

    // The real completion does record it.
    sp::AttemptState a9b;
    CHECK(a9b.begin(tracker.epoch(), 9, 0, 0));
    a9b.finishedLevel = true;
    a9b.goalReached = true;
    tracker.trackAttempt(a9b, 100.f, 1.0);
    CHECK(tracker.sessions()[0].bestFluke == 100.f);

    // Manual check never fabricates a fluke.
    tracker.selectRun(2);
    tracker.toggleChecked(2, false);
    CHECK(tracker.sessions()[0].bestFluke == 0.f);

    /* ---- a level with no flukes reports none ---- */
    {
        auto fresh = sp::Tracker::get();
        fresh.load("clean", "Clean", 3);
        fresh.setStartPoses({poses[0]});
        CHECK(!fresh.bestFluke().has_value());
    }

    tracker.save();
    std::cout << "PASS from-0% flukes and 100% protection (" << checks << " checks)\n";
}
