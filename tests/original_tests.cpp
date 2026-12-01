#include "AutoSwitchProfiles.hpp"
#include "AutoSwitchStorage.hpp"
#include "OriginalSafety.hpp"
#include "Tracker.hpp"
#include "TrackerStorage.hpp"
#include "UI/PracticeLayout.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>

class StartPosObject {};
static std::string base;
std::string sp::practiceSavePath() { return base + ".runs"; }
void sp::reportSaveFailure() { std::abort(); }
std::string sp::autoswitch::autoSwitchSavePath() { return base + ".profiles"; }
void sp::autoswitch::reportAutoSwitchSaveFailure() { std::abort(); }
static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while(false)

int main(int argc, char** argv) {
    CHECK(argc >= 2);
    base = argv[1];
    using namespace sp;
    using namespace sp::autoswitch;
    if (argc == 3) {
        auto& store = ProfileStore::get();
        auto* p = store.forOriginal(123456);
        CHECK(p && p->key == "clone-A" && p->checkpoints.size() == 3);
        // v1.12.0 Back-button target survives a restart.
        CHECK(p->backLevelID == 424242 && p->backName == "My clone");
        for (auto const& point : p->checkpoints) CHECK(point.object == nullptr);
        auto& tracker = Tracker::get();
        tracker.load(store.originalStatsKey(*p), "Original Demon", 123456);
        tracker.setOriginalTargets(p->checkpoints, 2);
        CHECK(tracker.originalMode() && tracker.runNumber() == 2);
        const auto rows = tracker.originalOverview();
        CHECK(rows.size() == 3 && rows[0].from == 0 && rows[1].from == 0);
        CHECK(rows[0].checked && rows[0].bestFluke == 70);
        CHECK(rows[0].endStartPos == 0 && rows[1].endStartPos == 1);
        CHECK(tracker.snapshot(ReportEvent::ManualRecap).levelID == 123456);
        std::cout << "PASS fresh-process original checkpoint/profile/stat reload (" << checks << " checks)\n";
        return 0;
    }
    StartPosObject objects[3];
    std::vector<StartPosInfo> clone = {{0,420,30,4.2f,&objects[0]}, {1,1030,30,10.3f,&objects[1]}, {2,1580,30,15.8f,&objects[2]}};
    auto& store = ProfileStore::get();
    auto& a = store.forLevel("clone-A", "My clone");
    CHECK(store.capture(a.key, clone));
    CHECK(store.link(a.key, 123456));
    CHECK(store.rememberOrigin(a.key, 424242, "My clone"));
    CHECK(a.originalLevelID == 123456 && a.nextRun == 1);
    CHECK(store.forOriginal(123456)->key == "clone-A");
    CHECK(store.forOriginal(123456)->checkpoints[0].object == nullptr);
    store.save();
    store.resetForTests();
    auto* profile = store.forOriginal(123456);
    CHECK(profile && profile->checkpoints.size() == 3);
    CHECK(profile->checkpoints[0].x == 420 && profile->checkpoints[0].percent == 4.2f);
    for (auto const& p : profile->checkpoints) CHECK(p.object == nullptr);
    CHECK(!store.capture(profile->key, {}));
    CHECK(profile->checkpoints.size() == 3); // Original with no objects cannot erase the map.

    auto& tracker = Tracker::get();
    std::vector<ProgressReport> events;
    tracker.setCompletionObserver([&](auto r) { events.push_back(std::move(r)); });
    const std::string key = store.originalStatsKey(*profile);
    tracker.load(key, "Original Demon", 123456);
    tracker.setOriginalTargets(profile->checkpoints, 1);
    CHECK(tracker.originalMode() && tracker.runNumber() == 1);
    CHECK(tracker.sessions().size() == 1);
    CHECK(tracker.sessions()[0].from == 0 && tracker.sessions()[0].to == 4.2f);
    CHECK(tracker.sessions()[0].startPosIndex == -1 && tracker.sessions()[0].endStartPos == 0);
    CHECK(sessionLinkLabel(tracker.sessions()[0]) == "0%->SP1");
    CHECK(tracker.sessionForStartPos(nullptr) == 0);
    CHECK(tracker.sessionForStartPos(&objects[0]) == -1);
    const auto overview = tracker.originalOverview();
    CHECK(overview.size() == 3);
    for (int i = 0; i < 3; ++i) {
        CHECK(overview[i].from == 0 && overview[i].to == clone[i].percent);
        CHECK(overview[i].endStartPos == i);
        CHECK(overview[i].startPosIndex == -1);
    }
    CHECK(tracker.toggleChecked(0, true) == AdvanceResult::None); // no manual original clears
    CHECK(!tracker.sessions()[0].checked);

    AttemptState attempt;
    CHECK(attempt.begin(tracker.epoch(), 1, 0, 0));
    tracker.addAttempt(0,1);
    tracker.trackAttempt(attempt, 4.2f, 2);
    attempt.goalReached = true;
    CHECK(tracker.completeSession(0, true, 0) == AdvanceResult::AdvancedToNextRun);
    CHECK(tracker.runNumber() == 2);
    CHECK(tracker.sessions()[0].from == 0 && tracker.sessions()[0].to == 10.3f);
    CHECK(attempt.run == 1 && !attempt.ended); // uninterrupted original attempt never teleported
    tracker.trackAttempt(attempt, 70, 7);
    tracker.finishAttempt(attempt, 70, true);
    CHECK(tracker.sessionAt(1,0)->bestFluke == 70);
    CHECK(tracker.sessionAt(2,0)->attempts == 0);
    CHECK(events.size() == 1 && events[0].runNumber == 1);
    CHECK(events[0].runs[0].flukes[0].from == 0);
    CHECK(events[0].runs[0].flukes[0].endStartPos == 0);
    CHECK(events[0].levelID == 123456);
    tracker.save();
    tracker.load(key, "Original Demon",123456);
    tracker.setOriginalTargets(profile->checkpoints,2);
    CHECK(tracker.originalOverview()[0].checked);
    CHECK(tracker.originalOverview()[0].endStartPos == 0);
    CHECK(tracker.originalOverview()[0].from == 0);
    CHECK(tracker.originalOverview()[0].bestFluke == 70);
    CHECK(tracker.selectRun(3));
    CHECK(sessionLinkLabel(tracker.sessions()[0]) == "0%->SP3");
    CHECK(!tracker.selectRun(0) && !tracker.selectRun(4));

    auto& local = store.forLevel("clone-local-3-My_Level", "My Level");
    CHECK(store.rememberOrigin(local.key, 0, "My Level"));
    CHECK(local.backLevelID == 0 && local.backName == "My Level");
    CHECK(!store.rememberOrigin("nope", 5, "x"));   // unknown key is refused
    CHECK(!store.rememberOrigin(local.key, 0, "")); // nothing to remember
    CHECK(local.backName == "My Level");            // rejected call did not clear it

    auto& second = store.forLevel("clone-B", "Other clone");
    auto points = clone; points[0].percent = 8.5f;
    CHECK(store.capture(second.key,points));
    CHECK(store.link(second.key, 123456));
    CHECK(store.forOriginal(123456)->key == "clone-B"); // explicit saved binding, no merging
    CHECK(store.find("clone-A")->checkpoints[0].percent == 4.2f);
    CHECK(store.originalStatsKey(second) != key);
    CHECK(store.link(second.key, 987654));
    CHECK(store.forOriginal(987654)->key == "clone-B");
    CHECK(store.forOriginal(123456)->key == "clone-A");

    tracker.load("clone-A", "My clone", 0);
    tracker.setStartPoses(clone);
    CHECK(!tracker.originalMode());
    CHECK(tracker.sessions()[0].from == 4.2f && tracker.sessions()[0].to == 10.3f);
    CHECK(tracker.sessions()[0].bestFluke == 0); // clone and original histories stay separate

    OriginalSignals clean;
    OriginalSafety safety;
    CHECK(safety.observe(0, clean));
    CHECK(safety.observe(90, clean));
    auto noclip = clean; noclip.ignoreDamage = true;
    CHECK(!safety.observe(91, noclip) && safety.tainted);
    CHECK(!safety.observe(92, clean)); // switching a cheat off cannot clean the attempt
    for (int k = 0; k < 5; ++k) {
        OriginalSignals bad;
        if (k == 0) bad.startPos = true;
        if (k == 1) bad.practice = true;
        if (k == 2) bad.testMode = true;
        if (k == 3) bad.ignoreDamage = true;
        if (k == 4) bad.replay = true;
        OriginalSafety guard;
        CHECK(!guard.observe(0, bad));
        CHECK(guard.tainted);
    }
    OriginalSafety late;
    CHECK(!late.observe(30,clean) && !late.tainted); // clean gameplay may continue, but no from-0 claim
    OriginalSignals platformer; platformer.platformer = true;
    OriginalSafety platformerGuard;
    CHECK(!platformerGuard.observe(0, platformer));

    // Exact menu hit areas: navigation is NOT in the Profile/Auto/Recap row.
    for (std::size_t i = 0; i < std::size(layout::controls); ++i) {
        auto r = layout::controls[i];
        CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= layout::width && r.y + r.h <= layout::height);
        for (std::size_t j = i + 1; j < std::size(layout::controls); ++j) CHECK(!layout::overlaps(r,layout::controls[j]));
    }
    CHECK(layout::listTop - layout::rows * layout::rowHeight > layout::pageY + 11);
    std::cout << "PASS linked profiles, original 0%-targets, safety latch, persistence, mobile hit areas (" << checks << " checks)\n";
}