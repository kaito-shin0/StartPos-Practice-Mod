#pragma once

// Pure text building for the Discord recap and the in-game overlay. No Geode
// headers, so the wording is unit tested (tests/recap_tests.cpp).

#include "../RunReports.hpp"
#include "../ZeroMode.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace sp::recap {
    /// One Run's summary line.
    struct RunLine {
        int    run = 1;
        int    step = 1;
        int    sessions = 0;
        int    done = 0;
        int    deaths = 0;
        double seconds = 0.0;
        bool   hasFluke = false;
        float  flukeFrom = 0.f;
        float  flukeReached = 0.f;
    };

    /// Recomputes a RunLine from the saved sessions of one Run.
    inline RunLine makeRunLine(int run, int startPosCount, std::vector<Session> const& sessions) {
        RunLine line;
        line.run = run;
        line.step = zero::runStep(run, startPosCount);
        line.sessions = static_cast<int>(sessions.size());
        float bestSpan = 0.f;
        for (auto const& s : sessions) {
            line.done += s.checked ? 1 : 0;
            line.deaths += s.deaths;
            if (std::isfinite(s.seconds)) line.seconds += std::max(0.0, s.seconds);
            if (hasFluke(s)) {
                const float span = flukeSpan(s.from, s.bestFluke);
                if (span > bestSpan) {
                    bestSpan = span;
                    line.flukeFrom = s.from;
                    line.flukeReached = s.bestFluke;
                }
            }
        }
        line.hasFluke = bestSpan > 0.f;
        return line;
    }

    /// "3m 12s" style duration, matching the in-game overlay.
    inline std::string duration(double seconds) {
        if (!std::isfinite(seconds) || seconds < 0.0) seconds = 0.0;
        const auto total = static_cast<long long>(seconds);
        const auto h = total / 3600;
        const auto m = (total / 60) % 60;
        const auto s = total % 60;
        if (h > 0) return std::to_string(h) + "h " + std::to_string(m) + "m";
        if (m > 0) return std::to_string(m) + "m " + std::to_string(s) + "s";
        return std::to_string(s) + "s";
    }

    /// "Run 2 (step 2) - 2/3 sessions, 14 deaths, 3m 12s, fluke 0% -> 68% (68%)"
    inline std::string runLineText(RunLine const& l) {
        std::string text = "Run " + std::to_string(l.run);
        if (l.step > 1) text += " (step " + std::to_string(l.step) + ")";
        text += " - " + std::to_string(l.done) + "/" + std::to_string(l.sessions) + " sessions, "
              + std::to_string(l.deaths) + " deaths, " + duration(l.seconds);
        if (l.hasFluke) {
            text += ", fluke " + pctText(l.flukeFrom) + " -> " + pctText(l.flukeReached)
                  + " (" + pctText(flukeSpan(l.flukeFrom, l.flukeReached)) + ")";
        }
        return text;
    }

    /// The full recap message for one level: a header, one line per Run with any
    /// recorded activity, and a totals footer. Empty when nothing is tracked.
    inline std::string levelRecap(
        std::string const& levelName,
        int startPosCount,
        std::vector<std::pair<int, std::vector<Session>>> const& runs
    ) {
        int totalRuns = 0, doneSessions = 0, sessions = 0, deaths = 0;
        double seconds = 0.0;
        std::string lines;

        for (auto const& [run, list] : runs) {
            if (run < 1 || list.empty()) continue;
            // Skip Runs that were never played, so the recap stays short.
            bool played = false;
            for (auto const& s : list) {
                if (s.attempts > 0 || s.deaths > 0 || s.seconds > 0.0 || s.checked) { played = true; break; }
            }
            if (!played) continue;

            const auto line = makeRunLine(run, startPosCount, list);
            lines += runLineText(line) + "\n";
            ++totalRuns;
            doneSessions += line.done;
            sessions += line.sessions;
            deaths += line.deaths;
            seconds += line.seconds;
        }

        if (totalRuns == 0) return {};

        std::string text = "**" + levelName + "** - StartPos Practice+\n";
        text += lines;
        text += "\n" + std::to_string(doneSessions) + "/" + std::to_string(sessions)
              + " sessions done, " + std::to_string(deaths) + " deaths, " + duration(seconds);
        return text;
    }
}
