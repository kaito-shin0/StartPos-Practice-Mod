// v1.13: from-0% practice inside the StartPos level.
// Run R runs from 0% to StartPos #R; the last Run runs from 0% to 100%.
#include "ZeroMode.hpp"

#include <cstdlib>
#include <iostream>

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

int main() {
    using namespace sp::zero;

    /* ---- Run R -> StartPos #R, always from 0% ---- */
    CHECK(runCount(5) == 6);              // 5 targets + the full run
    CHECK(runCount(0) == 0);
    CHECK(targetStartPosIndex(1, 5) == 0);
    CHECK(targetStartPosIndex(2, 5) == 1);
    CHECK(targetStartPosIndex(5, 5) == 4);

    /* ---- the last Run goes to the end of the level ---- */
    CHECK(targetStartPosIndex(6, 5) == -1);
    CHECK(isFinalRun(6, 5));
    CHECK(!isFinalRun(5, 5));

    /* ---- invalid Runs never invent a target ---- */
    CHECK(targetStartPosIndex(0, 5) == -2);
    CHECK(targetStartPosIndex(7, 5) == -2);
    CHECK(targetStartPosIndex(-3, 5) == -2);
    CHECK(targetStartPosIndex(1, 0) == -2);
    CHECK(runCount(-1) == 0);

    /* ---- menu labels ---- */
    CHECK(label(1, 5) == "Run 1 - 0% -> SP1");
    CHECK(label(3, 5) == "Run 3 - 0% -> SP3");
    CHECK(label(6, 5) == "Run 6 - 0% -> 100%");
    CHECK(label(1, 0) == "Run 1 - no StartPos");

    /* ---- 1 StartPos: Run 1 -> SP1, Run 2 -> 100% ---- */
    CHECK(runCount(1) == 2);
    CHECK(targetStartPosIndex(1, 1) == 0);
    CHECK(isFinalRun(2, 1));

    /* ---- eligibility: must really start at 0% with no assist ---- */
    AttemptSignals clean;
    clean.entryPercent = 0.f;
    CHECK(eligibleFromZero(clean));

    AttemptSignals tiny;
    tiny.entryPercent = 0.4f;   // initialisation tolerance
    CHECK(eligibleFromZero(tiny));

    AttemptSignals startPos;
    startPos.entryPercent = 40.f;
    startPos.spawnedAtStartPos = true;
    CHECK(!eligibleFromZero(startPos));  // a StartPos respawn is not from 0%

    for (int flag = 0; flag < 3; ++flag) {
        AttemptSignals s;
        if (flag == 0) s.testMode = true;
        if (flag == 1) s.ignoreDamage = true;
        if (flag == 2) s.replay = true;
        CHECK(!eligibleFromZero(s));
    }

    AttemptSignals platformer;
    platformer.platformer = true;
    CHECK(!eligibleFromZero(platformer));

    AttemptSignals late;
    late.entryPercent = 12.f;
    CHECK(!eligibleFromZero(late));

    AttemptSignals nan;
    nan.entryPercent = std::nanf("");
    CHECK(!eligibleFromZero(nan));

    /* ---- progress is clamped and never divides by zero ---- */
    CHECK(progressTo(0.f, 40.f) == 0.f);
    CHECK(progressTo(20.f, 40.f) == 50.f);
    CHECK(progressTo(80.f, 40.f) == 100.f);
    CHECK(progressTo(10.f, 0.f) == 0.f);
    CHECK(progressTo(std::nanf(""), 40.f) == 0.f);

    std::cout << "PASS from-0% Run rule (" << checks << " checks)\n";
    return 0;
}
