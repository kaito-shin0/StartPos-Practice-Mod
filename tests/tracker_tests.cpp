#include "Tracker.hpp"
#include "TrackerStorage.hpp"
#include "WebhookPolicy.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>

class StartPosObject {};
static std::string savePath;
std::string sp::practiceSavePath() { return savePath; }
void sp::reportSaveFailure() { throw std::runtime_error("test save failed"); }

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

int main(int argc, char** argv) {
    CHECK(argc >= 2);
    savePath = argv[1];
    StartPosObject objects[3];
    std::vector<sp::StartPosInfo> poses;
    for (int i = 0; i < 3; ++i) poses.push_back({i, 100.f + i * 400, 0.f, 10.f + i * 40, &objects[i]});
    auto& tracker = sp::Tracker::get();
    std::vector<sp::ProgressReport> events;
    tracker.setCompletionObserver([&](sp::ProgressReport report) { events.push_back(std::move(report)); });

    if (argc == 3) {
        tracker.load("persist", "Persisted level", 1);
        tracker.setStartPoses({poses[0]});
        CHECK(tracker.sessions()[0].attempts == 1);
        CHECK(tracker.sessions()[0].firstClearRecorded);
        CHECK(tracker.sessions()[0].preClearBest == 25.f);
        tracker.toggleChecked(0, false);
        tracker.toggleChecked(0, false);
        CHECK(events.empty());
        std::cout << "PASS reload persistence and completion dedup (" << checks << " checks)\n";
        return 0;
    }

    // Old files remain readable without inventing historical attempt counts.
    std::ofstream(savePath) << "LEVEL legacy\nCUR_RUN 1\nRUN_BLOCK 1\nSESS 0 10 100 42 9 100 1\nEND_RUN\nEND_LEVEL\n";
    tracker.load("legacy");
    tracker.setStartPoses({poses[0]});
    CHECK(tracker.sessions()[0].deaths == 9);
    CHECK(tracker.sessions()[0].seconds == 42);
    CHECK(tracker.sessions()[0].attempts == 0);
    CHECK(tracker.sessions()[0].legacyAttempts);
    CHECK(sp::sumReport(tracker.snapshot(sp::ReportEvent::ManualRecap)).partialAttempts);
    tracker.toggleChecked(0, false);
    tracker.toggleChecked(0, false);
    CHECK(events.empty());

    tracker.load("test-level", "Three starts", 123);
    tracker.setStartPoses(poses);
    CHECK(tracker.runNumber() == 1);
    CHECK(tracker.sessionCount() == 3);
    CHECK(!tracker.hasVisitActivity());
    auto epoch = tracker.epoch();
    sp::AttemptState attempt;
    CHECK(attempt.begin(epoch, 1, 0, 20));
    CHECK(!attempt.begin(epoch, 1, 0, 25));
    CHECK(attempt.run == 1 && attempt.previousBest == 20);
    CHECK(attempt.finish());
    CHECK(!attempt.finish());
    CHECK(!attempt.begin(epoch, 2, 0, 0));
    CHECK(attempt.begin(epoch + 1, 2, 0, 0));

    tracker.addAttempt(0, 1);
    tracker.addAttempt(0, 1);
    tracker.addTime(0, 30, 1);
    tracker.addDeath(0, 1);
    tracker.reportProgress(0, 45, 1);
    CHECK(tracker.hasVisitActivity());
    CHECK(tracker.completeSession(0, true, 25) == sp::AdvanceResult::SessionCompleted);
    CHECK(events.empty());
    tracker.addAttempt(1, 1);
    tracker.reportProgress(1, 90, 1);
    tracker.completeSession(1, true, 70);
    tracker.addAttempt(2, 1);
    tracker.reportProgress(2, 100, 1);
    CHECK(tracker.completeSession(2, true, 95) == sp::AdvanceResult::AdvancedToNextRun);
    CHECK(events.empty()); // The physical attempt may continue beyond its goal.
    tracker.flushPendingCompletions(1);
    CHECK(events.size() == 1);
    CHECK(events[0].runNumber == 1); // Snapshot must be captured before auto-next!
    CHECK(events[0].runs.size() == 1);
    CHECK(sp::sumReport(events[0]).attempts == 4);
    CHECK(sp::sumReport(events[0]).best == 100);
    CHECK(tracker.runNumber() == 2);
    CHECK(tracker.sessions()[0].attempts == 0);
    auto exit = tracker.snapshot(sp::ReportEvent::ManualRecap);
    CHECK(exit.runs.size() == 1 && exit.runs[0].number == 1);
    CHECK(sp::sumReport(exit).attempts == 4); // All tracked runs; untouched Run 2 omitted.

    // Captured attempts cannot be silently reassigned by Next Run.
    tracker.addTime(0, 7, 1);
    CHECK(tracker.totalSeconds() == 0);
    CHECK(tracker.allRunsSeconds() == 37);
    CHECK(events[0].runs[0].totals.seconds == 30); // Immutable snapshot.
    tracker.addAttempt(0, 2);
    tracker.addTime(0, 11, 2);
    tracker.addDeath(0, 2);
    tracker.reportProgress(0, 83, 2);
    exit = tracker.snapshot(sp::ReportEvent::ManualRecap);
    CHECK(exit.runs.size() == 2);
    CHECK(sp::sumReport(exit).attempts == 5);
    CHECK(sp::sumReport(exit).deaths == 2 && sp::sumReport(exit).seconds == 48);
    CHECK(sp::sumReport(exit).best == 100);

    CHECK(tracker.nextRun());
    CHECK(events.size() == 1); // Manual skipping is NOT completion.
    CHECK(tracker.prevRun());
    tracker.toggleChecked(0, false);
    tracker.toggleChecked(1, false);
    CHECK(events.size() == 2 && events[1].runNumber == 2);
    CHECK(events[1].completedViaChecklist);
    CHECK(sp::sumReport(events[1]).attempts == 5); // Active run counted exactly once.
    CHECK(sp::sumReport(events[1]).seconds == 48);
    CHECK(sp::sumReport(events[1]).best == 100);
    CHECK(!tracker.sessions()[1].firstClearRecorded); // No fabricated manual fluke.
    tracker.toggleChecked(1, false);
    tracker.toggleChecked(1, false);
    CHECK(events.size() == 2); // Uncheck/recheck cannot spam completions.

    tracker.nextRun();
    tracker.addAttempt(0, 3);
    tracker.reportProgress(0, 100, 3);
    CHECK(tracker.completeSession(0, true, 80) == sp::AdvanceResult::AllRunsCompleted);
    tracker.flushPendingCompletions(3);
    CHECK(events.size() == 3 && events.back().runNumber == 3);
    CHECK(sp::sumReport(events.back()).attempts == 6);
    CHECK(tracker.completeSession(0, true, 80) == sp::AdvanceResult::None);
    CHECK(events.size() == 3);
    tracker.addTime(0, std::numeric_limits<double>::infinity());
    tracker.reportProgress(0, std::numeric_limits<float>::quiet_NaN());
    CHECK(std::isfinite(tracker.totalSeconds()));
    CHECK(tracker.sessions()[0].best == 100);

    tracker.resetStats();
    CHECK(tracker.runNumber() == 1 && tracker.allRunsDeaths() == 0);
    CHECK(tracker.epoch() != epoch && !tracker.hasVisitActivity());
    CHECK(!tracker.sessions()[0].firstClearRecorded);

    tracker.load("persist", "Persisted level", 1);
    tracker.setStartPoses({poses[0]});
    tracker.addAttempt(0, 1);
    tracker.completeSession(0, true, 25);
    tracker.flushPendingCompletions();
    tracker.save();

    using namespace sp::discord;
    CHECK(sameHeader("x-ratelimit-remaining", "X-RateLimit-Remaining"));
    CHECK(sameHeader("retry-after", "Retry-After"));
    CHECK(!sameHeader("X-RateLimit-Reset", "X-RateLimit-Reset-After"));
    const auto valid = "https://discord.com/api/webhooks/123456789012345678/TEST_TOKEN_DO_NOT_SEND";
    CHECK(normalizeWebhook(valid).has_value());
    CHECK(normalizeWebhook(std::string(valid) + "?thread_id=123&wait=false")->ends_with("?wait=true&thread_id=123"));
    for (auto bad : {"", "  ", "http://discord.com/api/webhooks/1/TOKEN", "https://discord.com.evil.test/api/webhooks/1/TOKEN",
         "https://discord.com@127.0.0.1/api/webhooks/1/TOKEN", "https://127.0.0.1/api/webhooks/1/TOKEN",
         "https://discord.com/api/webhooks/1/TOKEN/slack", "https://discord.com/api/webhooks/1/TOKEN?redirect=evil",
         "https://discord.com/api/webhooks/1/TOKEN\r\nX: bad"}) CHECK(!normalizeWebhook(bad));
    CHECK(!planResponse(200, 0, 0, 0, false).retry);
    CHECK(planResponse(200, 0, 0, 9.5, true).delaySeconds >= 9.5);
    CHECK(planResponse(429, 0, 12.5, 0, false).retry);
    CHECK(planResponse(429, 0, 12.5, 0, false).delaySeconds > 12.5);
    CHECK(!planResponse(429, 2, 1, 0, false).retry);
    CHECK(planResponse(404, 0, 0, 0, false).suspend);
    CHECK(planResponse(403, 0, 0, 0, false).suspend);
    CHECK(!planResponse(500, 0, 0, 0, false).retry);
    CHECK(!planResponse(-1, 0, 0, 0, false).retry);

    // One bad payload (HTTP 400) must not silence every later recap.
    CHECK(!planResponse(400, 0, 0, 0, false).suspend);
    CHECK(planResponse(400, 0, 0, 0, false).forget);
    CHECK(planResponse(302, 0, 0, 0, false).suspend);
    CHECK(planResponse(500, 0, 0, 0, false).forget);
    CHECK(planResponse(-1, 0, 0, 0, false).forget);
    CHECK(!planResponse(200, 0, 0, 0, false).forget);   // delivered: remember it
    CHECK(!planResponse(429, 0, 1, 0, false).forget);   // will be retried
    CHECK(planResponse(429, 2, 1, 0, false).forget);    // gave up

    RecentReports recent;
    const auto key = reportFingerprint(events[0]);
    CHECK(recent.accept(key, 100) == Seen::New);
    CHECK(recent.accept(key, 105) == Seen::RecentDuplicate);   // same exit seen by several hooks
    CHECK(recent.accept(key, 500) == Seen::OldDuplicate);      // nothing new since the last recap
    CHECK(recent.accept(reportFingerprint(events[1]), 501) == Seen::New);
    recent.forget(key);                                         // a failed delivery may be sent again
    CHECK(recent.accept(key, 502) == Seen::New);

    // What the player is told, and when to stay quiet.
    CHECK(describe(EnqueueResult::DuplicateRecent, false).empty());
    CHECK(describe(EnqueueResult::Queued, false).empty());
    CHECK(describe(EnqueueResult::Disabled, false).empty());
    CHECK(!describe(EnqueueResult::Queued, true).empty());
    CHECK(!describe(EnqueueResult::Disabled, true).empty());
    CHECK(describe(EnqueueResult::DuplicateOld, false).find("nothing new") != std::string::npos);
    CHECK(describe(EnqueueResult::BadUrl, false).find("invalid") != std::string::npos);
    CHECK(describe(EnqueueResult::Empty, false).find("no tracked runs") != std::string::npos);
    CHECK(failureText(404).find("404") != std::string::npos);
    CHECK(failureText(400).find("rejected the recap") != std::string::npos);
    CHECK(failureText(0).find("Could not reach") != std::string::npos);
    CHECK(failureText(404).find("http") == std::string::npos);   // never echoes a URL
    std::cout << "PASS tracker, scopes, attempts, migration, dedup, URLs and retry policy (" << checks << " checks)\n";
}