// The Discord recap and overlay wording. Pure string building, no SDK.
#include "UI/RecapText.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

static sp::Session makeSession(int endStartPos, float from, float to, int deaths, double seconds) {
    sp::Session s;
    s.startPosIndex = -1;          // v1.13: every session starts at 0% of the level
    s.endStartPos = endStartPos;
    s.from = from;
    s.to = to;
    s.deaths = deaths;
    s.seconds = seconds;
    s.attempts = 1;
    return s;
}

int main() {
    using namespace sp::recap;

    /* ---- durations ---- */
    CHECK(duration(0.0) == "0s");
    CHECK(duration(9.9) == "9s");
    CHECK(duration(45.0) == "45s");
    CHECK(duration(60.0) == "1m 0s");
    CHECK(duration(192.0) == "3m 12s");
    CHECK(duration(3600.0) == "1h 0m");
    CHECK(duration(-5.0) == "0s");
    CHECK(duration(1.0 / 0.0) == "0s");          // infinity never prints as "inf"

    /* ---- a single Run line ---- */
    RunLine line;
    line.run = 1;
    line.step = 1;
    line.sessions = 4;
    line.done = 2;
    line.deaths = 14;
    line.seconds = 192.0;
    CHECK(runLineText(line) == "Run 1 - 2/4 sessions, 14 deaths, 3m 12s");

    // Run 1 has step 1, which is left out; later Runs show their step.
    line.run = 2;
    line.step = 2;
    CHECK(runLineText(line) == "Run 2 (step 2) - 2/4 sessions, 14 deaths, 3m 12s");

    // A fluke is shown with both endpoints and the span it covered.
    line.hasFluke = true;
    line.flukeFrom = 0.f;
    line.flukeReached = 68.f;
    CHECK(runLineText(line) == "Run 2 (step 2) - 2/4 sessions, 14 deaths, 3m 12s, fluke 0% -> 68% (68%)");

    /* ---- makeRunLine rebuilds a line from saved sessions ---- */
    {
        std::vector<sp::Session> sessions = {
            makeSession(0, 0.f, 10.f, 3, 30.0),
            makeSession(1, 10.f, 50.f, 7, 90.0),
            makeSession(-1, 50.f, 100.f, 4, 72.0),
        };
        sessions[0].checked = true;
        sessions[1].checked = true;

        auto const built = makeRunLine(1, 4, sessions);
        CHECK(built.run == 1);
        CHECK(built.step == 1);
        CHECK(built.sessions == 3);
        CHECK(built.done == 2);
        CHECK(built.deaths == 14);
        CHECK(built.seconds == 192.0);
        CHECK(!built.hasFluke);                 // nothing went past its target yet
        CHECK(runLineText(built) == "Run 1 - 2/3 sessions, 14 deaths, 3m 12s");
    }

    /* ---- the fluke kept is the one that covered the most ground ---- */
    {
        std::vector<sp::Session> sessions = {
            makeSession(0, 0.f, 10.f, 0, 5.0),
            makeSession(1, 10.f, 50.f, 0, 5.0),
        };
        sessions[0].bestFluke = 20.f;           // fluked 0% -> 20%, 20 points
        sessions[0].flukeGoal = 10.f;
        sessions[1].bestFluke = 85.f;           // fluked 10% -> 85%, 75 points
        sessions[1].flukeGoal = 50.f;
        auto const built = makeRunLine(3, 4, sessions);
        CHECK(built.step == 3);
        CHECK(built.hasFluke);
        CHECK(built.flukeFrom == 10.f);
        CHECK(built.flukeReached == 85.f);
    }

    /* ---- a Run with no sessions is not described as played ---- */
    {
        auto const empty = makeRunLine(2, 4, {});
        CHECK(empty.sessions == 0);
        CHECK(!empty.hasFluke);
        CHECK(runLineText(empty) == "Run 2 (step 2) - 0/0 sessions, 0 deaths, 0s");
    }

    /* ---- the full level recap ---- */
    {
        std::vector<sp::Session> run1 = {
            makeSession(0, 0.f, 10.f, 2, 20.0),
            makeSession(1, 10.f, 50.f, 5, 60.0),
        };
        run1[0].checked = true;
        run1[1].checked = true;
        run1[1].bestFluke = 90.f;
        run1[1].flukeGoal = 50.f;

        std::vector<sp::Session> run2 = {
            makeSession(1, 0.f, 50.f, 3, 45.0),
            makeSession(-1, 50.f, 100.f, 1, 30.0),
        };
        run2[0].checked = true;

        std::vector<std::pair<int, std::vector<sp::Session>>> runs = { {1, run1}, {2, run2} };
        auto const text = levelRecap("Dash", 4, runs);

        // Header names the level and the mod.
        CHECK(text.rfind("**Dash** - StartPos Practice+", 0) == 0);
        // One line per played Run, in order.
        const auto run1At = text.find("Run 1 - 2/2 sessions");
        const auto run2At = text.find("Run 2 (step 2) - 1/2 sessions");
        CHECK(run1At != std::string::npos);
        CHECK(run2At != std::string::npos);
        CHECK(run1At < run2At);
        // The fluke made it into Run 1's line.
        CHECK(text.find("fluke 10% -> 90% (80%)") != std::string::npos);
        // The footer totals every session of every Run.
        CHECK(text.find("3/4 sessions done, 11 deaths, 2m 35s") != std::string::npos);
    }

    /* ---- Runs that were never played are skipped ---- */
    {
        std::vector<sp::Session> played = { makeSession(2, 0.f, 30.f, 1, 12.0) };
        played[0].checked = true;
        // Never entered: no attempts, no deaths, no time, not ticked.
        std::vector<sp::Session> untouched(2);

        std::vector<std::pair<int, std::vector<sp::Session>>> runs = {
            {1, untouched}, {2, played}, {3, untouched},
        };
        auto const text = levelRecap("Stereo Madness", 2, runs);
        CHECK(text.find("Run 1") == std::string::npos);
        CHECK(text.find("Run 2 (step 2)") != std::string::npos);
        CHECK(text.find("Run 3") == std::string::npos);
        CHECK(text.find("1/1 sessions done, 1 deaths, 12s") != std::string::npos);
    }

    /* ---- nothing tracked at all produces no message ---- */
    {
        CHECK(levelRecap("Empty", 3, {}).empty());
        std::vector<sp::Session> neverEntered(1);
        std::vector<std::pair<int, std::vector<sp::Session>>> blank = { {1, neverEntered} };
        CHECK(levelRecap("Empty", 3, blank).empty());
    }

    /* ---- a manually ticked session still counts as played ---- */
    {
        std::vector<sp::Session> manual = { makeSession(2, 0.f, 30.f, 0, 0.0) };
        manual[0].checked = true;
        manual[0].manualCheck = true;
        std::vector<std::pair<int, std::vector<sp::Session>>> runs = { {2, manual} };
        CHECK(!levelRecap("Flagged", 2, runs).empty());
    }

    /* ---- a level with a single StartPos still recaps both Runs ---- */
    {
        std::vector<sp::Session> run1 = { makeSession(0, 0.f, 40.f, 2, 20.0), makeSession(-1, 40.f, 100.f, 1, 40.0) };
        std::vector<sp::Session> run2 = { makeSession(-1, 0.f, 100.f, 0, 55.0) };
        run2[0].checked = true;
        std::vector<std::pair<int, std::vector<sp::Session>>> runs = { {1, run1}, {2, run2} };
        auto const text = levelRecap("Practice", 1, runs);
        // Step 1 is implicit and never printed, so Run 2 reads as plain "Run 2".
        CHECK(text.find("Run 2 (step") == std::string::npos);
        CHECK(text.find("Run 2 - 1/1 sessions") != std::string::npos);
        CHECK(text.find("1/2 sessions") == std::string::npos);   // Run 1 had none done
        // Totals cover both played Runs: one of three sessions, all their time.
        CHECK(text.find("1/3 sessions done, 3 deaths, 1m 55s") != std::string::npos);
    }

    /* ---- the recap ends with a totals line, never a trailing newline ---- */
    {
        std::vector<sp::Session> s = { makeSession(0, 0.f, 10.f, 0, 5.0) };
        s[0].checked = true;
        std::vector<std::pair<int, std::vector<sp::Session>>> runs = { {1, s} };
        auto const text = levelRecap("Level", 1, runs);
        CHECK(!text.empty());
        CHECK(text.back() != '\n');
        CHECK(text.find("1/1 sessions done") != std::string::npos);
    }

    std::cout << "PASS recap wording (" << checks << " checks)\n";
    return 0;
}
