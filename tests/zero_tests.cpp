// v1.13: from-0% practice inside the StartPos level.
// A level with N StartPos has N+1 Runs; Run R walks the level in steps of R
// StartPos, and the first session of every Run starts at 0%.
#include "ZeroMode.hpp"

#include <cstdlib>
#include <iostream>

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

int main() {
    using namespace sp::zero;

    /* ---- one Run per StartPos step, plus the full Run ---- */
    CHECK(runCount(5) == 6);
    CHECK(runCount(1) == 2);
    CHECK(runCount(0) == 0);
    CHECK(runCount(-1) == 0);

    /* ---- the step of a Run is its own number ---- */
    CHECK(runStep(1, 5) == 1);
    CHECK(runStep(2, 5) == 2);
    CHECK(runStep(5, 5) == 5);
    CHECK(runStep(6, 5) == 5);      // the full Run uses the whole level
    CHECK(runStep(0, 5) == 0);
    CHECK(runStep(9, 5) == 0);

    /* ---- Run 1: 0% -> SP1, SP1 -> SP2, ..., SPn -> 100% ---- */
    CHECK(sessionCount(1, 3) == 4);     // SP1, SP2, SP3, 100%
    CHECK(sessionStartIndex(1, 1, 3) == -1);   // starts at 0%
    CHECK(sessionEndIndex(1, 1, 3) == 0);      // ends at SP1
    CHECK(sessionEndIndex(1, 2, 3) == 1);      // SP2
    CHECK(sessionEndIndex(1, 3, 3) == 2);      // SP3
    CHECK(sessionEndIndex(1, 4, 3) == -1);     // 100%

    /* ---- Run 2: 0% -> SP2, SP2 -> SP4, ... (the user's example) ---- */
    CHECK(sessionCount(2, 4) == 3);     // SP2, SP4, 100%
    CHECK(sessionStartIndex(2, 1, 4) == -1);
    CHECK(sessionEndIndex(2, 1, 4) == 1);      // SP2
    CHECK(sessionStartIndex(2, 2, 4) == 1);    // starts at SP2
    CHECK(sessionEndIndex(2, 2, 4) == 3);      // SP4
    CHECK(sessionEndIndex(2, 3, 4) == -1);     // 100%

    /* ---- every Run's first session starts at 0% ---- */
    for (int n = 1; n <= 6; ++n) {
        for (int r = 1; r <= runCount(n); ++r) {
            CHECK(sessionStartIndex(r, 1, n) == -1);
            CHECK(sessionCount(r, n) >= 1);
        }
    }

    /* ---- the last Run is the whole level in one session ---- */
    CHECK(sessionCount(4, 3) == 1);
    CHECK(sessionStartIndex(4, 1, 3) == -1);
    CHECK(sessionEndIndex(4, 1, 3) == -1);
    CHECK(runFinishesLevel(4, 3));
    // Every Run is a full traversal, so Run 1 also ends at 100%.
    CHECK(runFinishesLevel(1, 3));
    CHECK(runFinishesLevel(2, 3));

    /* ---- 1 StartPos: Run 1 -> SP1 -> 100%, Run 2 -> 100% ---- */
    CHECK(sessionCount(1, 1) == 2);
    CHECK(sessionEndIndex(1, 1, 1) == 0);
    CHECK(sessionEndIndex(1, 2, 1) == -1);
    CHECK(sessionCount(2, 1) == 1);

    /* ---- a Run that lands exactly on the last StartPos still ends at 100% -- */
    // 4 StartPos, Run 2: SP2, SP4, then 100%.
    CHECK(sessionCount(2, 4) == 3);
    CHECK(sessionEndIndex(2, 2, 4) == 3);
    CHECK(sessionEndIndex(2, 3, 4) == -1);

    /* ---- invalid input never invents a session ---- */
    CHECK(sessionCount(0, 5) == 0);
    CHECK(sessionCount(7, 5) == 0);
    CHECK(sessionStartIndex(1, 0, 5) == -2);
    CHECK(sessionStartIndex(1, 99, 5) == -2);
    CHECK(sessionEndIndex(1, 0, 5) == -2);

    /* ---- menu labels ---- */
    CHECK(label(1, 3) == "Run 1 - step 1 (4 sessions)");
    CHECK(label(2, 3) == "Run 2 - step 2 (2 sessions)");
    CHECK(label(4, 3) == "Run 4 - 0% -> 100%");
    CHECK(label(1, 0) == "Run 1 - no StartPos");

    /* ---- eligibility: a 0% session needs a real 0% respawn ---- */
    AttemptSignals clean;
    clean.entryPercent = 0.f;
    CHECK(eligibleAttempt(clean, true));

    AttemptSignals tiny;
    tiny.entryPercent = 0.4f;
    CHECK(eligibleAttempt(tiny, true));

    AttemptSignals startPos;
    startPos.entryPercent = 0.f;
    startPos.spawnedAtStartPos = true;
    CHECK(!eligibleAttempt(startPos, true));   // practice respawn is not a 0% start

    AttemptSignals late;
    late.entryPercent = 12.f;
    CHECK(!eligibleAttempt(late, true));

    AttemptSignals nan;
    nan.entryPercent = std::nanf("");
    CHECK(!eligibleAttempt(nan, true));

    /* ---- a later session only needs ordinary gameplay ---- */
    AttemptSignals mid;
    mid.entryPercent = 40.f;
    mid.spawnedAtStartPos = true;
    CHECK(eligibleAttempt(mid, false));

    for (int flag = 0; flag < 3; ++flag) {
        AttemptSignals s;
        s.entryPercent = 0.f;
        if (flag == 0) s.testMode = true;
        if (flag == 1) s.ignoreDamage = true;
        if (flag == 2) s.replay = true;
        CHECK(!eligibleAttempt(s, true));
        CHECK(!eligibleAttempt(s, false));
    }

    AttemptSignals platformer;
    platformer.platformer = true;
    CHECK(!eligibleAttempt(platformer, false));

    /* ---- progress is clamped and never divides by zero ---- */
    CHECK(progressTo(0.f, 40.f) == 0.f);
    CHECK(progressTo(20.f, 40.f) == 50.f);
    CHECK(progressTo(80.f, 40.f) == 100.f);
    CHECK(progressTo(10.f, 0.f) == 0.f);
    CHECK(progressTo(std::nanf(""), 40.f) == 0.f);

    std::cout << "PASS from-0% session ladder (" << checks << " checks)\n";
    return 0;
}
