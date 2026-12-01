#include "Tracker.hpp"
#include "TrackerStorage.hpp"
#include "WebhookPolicy.hpp"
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
    // 8 StartPos: SP1=10%, SP2=20%, ..., SP7=70%, SP8=80%.
    StartPosObject objects[8];
    std::vector<sp::StartPosInfo> poses;
    for (int i = 0; i < 8; ++i) poses.push_back({i, 100.f + 100.f * i, 0.f, 10.f + 10.f * i, &objects[i]});
    auto& t = sp::Tracker::get();
    std::vector<sp::ProgressReport> events;
    t.setCompletionObserver([&](sp::ProgressReport r) { events.push_back(std::move(r)); });

    if (argc == 3) {
        t.load("local-Fluke_Span_Test", "Fluke Span Test", 0);
        t.setStartPoses(poses);
        auto recap = t.snapshot(sp::ReportEvent::ManualRecap);
        CHECK(recap.levelID == 0);
        CHECK(recap.runs.size() == 2);
        auto best = t.bestFluke();
        CHECK(best.has_value());
        // SP1 (10% -> 70%, 60% span) beats SP7 (70% -> 100%, 30%) and SP8 (80% -> 100%, 20%).
        CHECK(best->startPosIndex == 0 && best->from == 10 && best->reached == 70);
        CHECK(sp::flukeSpan(best->from, best->reached) == 60);
        CHECK(sp::flukeText(best->from, best->reached) == "from 10% to 70%");
        std::cout << "PASS saved span-ranked flukes (" << checks << " checks)\n";
        return 0;
    }

    // Direct ranking check: 70% -> 100% (30%) beats 80% -> 100% (20%),
    // and 10% -> 70% (60%) beats 70% -> 100% (30%).
    sp::FlukeRecord sp8{1, 7, -1, 80.f, 100.f, 100.f}; // 20% span
    sp::FlukeRecord sp7{1, 6,  7, 70.f,  80.f, 100.f}; // 30% span
    sp::FlukeRecord sp1{1, 0,  1, 10.f,  20.f,  70.f}; // 60% span
    CHECK(sp::validFluke(sp8) && sp::validFluke(sp7) && sp::validFluke(sp1));
    CHECK(sp::flukeSpan(80.f, 100.f) == 20.f);
    CHECK(sp::flukeSpan(70.f, 100.f) == 30.f);
    CHECK(sp::flukeSpan(10.f,  70.f) == 60.f);
    CHECK(sp::betterFluke(sp7, sp8));
    CHECK(!sp::betterFluke(sp8, sp7));
    CHECK(sp::betterFluke(sp1, sp7));
    CHECK(!sp::betterFluke(sp7, sp1));

    // Start level: Run 1 with 8 StartPos.
    t.load("local-Fluke_Span_Test", "Fluke Span Test", 0);
    t.setStartPoses(poses);
    CHECK(t.runNumber() == 1 && t.sessionCount() == 8);
    CHECK(!t.bestFluke().has_value());

    // 1) SP8 (80% -> 100%, final session): dying at 95% is NOT a fluke.
    sp::AttemptState a8fail;
    CHECK(a8fail.begin(t.epoch(), 1, 7, 0));
    t.addAttempt(7, 1);
    t.trackAttempt(a8fail, 95.f, 3.0);
    t.trackAttempt(a8fail, 100.f, 0.5); // Bar rounding without levelComplete -> capped at 99.9%.
    t.finishAttempt(a8fail, 99.9f, true);
    CHECK(!t.bestFluke().has_value());

    // 2) SP8 (80% -> 100%): real level completion -> 20% span fluke!
    sp::AttemptState a8win;
    CHECK(a8win.begin(t.epoch(), 1, 7, 99.9f));
    t.addAttempt(7, 1);
    a8win.goalReached = true;
    a8win.finishedLevel = true;
    t.trackAttempt(a8win, 100.f, 4.0);
    t.completeSession(7, true, 99.9f);
    t.finishAttempt(a8win, 100.f, false);
    auto best = t.bestFluke();
    CHECK(best.has_value());
    CHECK(best->startPosIndex == 7 && best->from == 80.f && best->reached == 100.f);
    CHECK(sp::flukeSpan(best->from, best->reached) == 20.f);

    // 3) SP7 (70% -> goal SP8 80%): fluked all the way to 100% -> 30% span!
    // Must beat SP8's 20% span and become the new best fluke!
    sp::AttemptState a7win;
    CHECK(a7win.begin(t.epoch(), 1, 6, 0));
    t.addAttempt(6, 1);
    a7win.goalReached = true;
    a7win.finishedLevel = true;
    t.trackAttempt(a7win, 100.f, 6.0);
    t.completeSession(6, true, 0);
    t.finishAttempt(a7win, 100.f, false);
    best = t.bestFluke();
    CHECK(best.has_value());
    CHECK(best->startPosIndex == 6 && best->from == 70.f && best->reached == 100.f);
    CHECK(sp::flukeSpan(best->from, best->reached) == 30.f);

    // 4) Switch to Run 2 and fluke SP1 (10%, goal SP3 30%) to 70% alive -> 60% span!
    // Even though 70% < 100%, 60% in between beats 30% in between!
    CHECK(t.nextRun());
    CHECK(t.runNumber() == 2);
    sp::AttemptState a1fluke;
    CHECK(a1fluke.begin(t.epoch(), 2, 0, 0));
    t.addAttempt(0, 2);
    a1fluke.goalReached = true;
    t.trackAttempt(a1fluke, 70.f, 12.0);
    t.completeSession(0, true, 0);
    t.finishAttempt(a1fluke, 70.f, true);
    best = t.bestFluke();
    CHECK(best.has_value());
    CHECK(best->run == 2 && best->startPosIndex == 0 && best->from == 10.f && best->reached == 70.f);
    CHECK(sp::flukeSpan(best->from, best->reached) == 60.f);

    // Manual recap snapshot includes BOTH Run 1 and Run 2, with flukes sorted by span.
    auto recap = t.snapshot(sp::ReportEvent::ManualRecap);
    CHECK(recap.runs.size() == 2);
    CHECK(recap.runs[0].number == 1 && recap.runs[1].number == 2);
    CHECK(recap.runs[0].flukes.size() == 2);
    CHECK(recap.runs[0].flukes[0].from == 70.f && recap.runs[0].flukes[0].reached == 100.f);
    CHECK(recap.runs[0].flukes[1].from == 80.f && recap.runs[0].flukes[1].reached == 100.f);
    CHECK(recap.runs[1].flukes.size() == 1);
    CHECK(recap.runs[1].flukes[0].from == 10.f && recap.runs[1].flukes[0].reached == 70.f);
    CHECK(sp::sumReport(recap).bestFluke == 60.f);

    // Manual checkbox never fabricates a fluke on a ->100% session.
    t.toggleChecked(6, false); // SP7 -> 100% in Run 2
    CHECK(t.sessions()[6].bestFluke == 0.f);

    // 5) Test Auto-Jump Session logic:
    //    - Backward (default): Session 10 -> 9 -> 8 (0-based: 9 -> 8 -> 7)
    //    - Forward:            Session 5  -> 6 -> 7 (0-based: 4 -> 5 -> 6)
    std::vector<sp::Session> ten(10);
    for (int i = 0; i < 10; ++i) { ten[i].startPosIndex = i; ten[i].checked = false; }
    // Complete Session 10 (index 9) -> backward jumps to Session 9 (index 8)
    ten[9].checked = true;
    CHECK(sp::nextAutoJumpSession(ten, 9, false, false) == 8);
    // Complete Session 9 (index 8) -> backward jumps to Session 8 (index 7)
    ten[8].checked = true;
    CHECK(sp::nextAutoJumpSession(ten, 8, false, false) == 7);
    // Complete Session 8 (index 7) -> backward jumps to Session 7 (index 6)
    ten[7].checked = true;
    CHECK(sp::nextAutoJumpSession(ten, 7, false, false) == 6);

    // Forward mode: Session 5 (index 4) -> Session 6 (index 5) -> Session 7 (index 6)
    for (auto& s : ten) s.checked = false;
    ten[4].checked = true;
    CHECK(sp::nextAutoJumpSession(ten, 4, true, false) == 5);
    ten[5].checked = true;
    CHECK(sp::nextAutoJumpSession(ten, 5, true, false) == 6);
    ten[6].checked = true;
    CHECK(sp::nextAutoJumpSession(ten, 6, true, false) == 7);

    // When a Run just advanced to Run + 1:
    // - backward starts at the last session (count - 1)
    // - forward starts at the first session (0)
    for (auto& s : ten) s.checked = false;
    CHECK(sp::nextAutoJumpSession(ten, 0, false, true) == 9);
    CHECK(sp::nextAutoJumpSession(ten, 9, true,  true) == 0);

    t.save();
    std::cout << "PASS span-ranked best flukes & auto-jump (10->9->8 & 5->6->7) (" << checks << " checks)\n";
}
