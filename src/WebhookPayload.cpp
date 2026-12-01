#include "WebhookPayload.hpp"

#include <iomanip>
#include <sstream>

namespace sp::discord {
namespace {
    std::string clipped(std::string text, std::size_t bytes) {
        if (text.size() <= bytes) return text;
        auto end = bytes - 3;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) --end;
        return text.substr(0, end) + "...";
    }

    std::string percent(float n) { return pctText(n); }

    std::string duration(double seconds) {
        if (!std::isfinite(seconds)) return "0s";
        const auto s = static_cast<std::uint64_t>(std::max(0.0, seconds));
        if (s < 60) return std::to_string(s) + "s";
        if (s < 3600) return std::to_string(s / 60) + "m " + std::to_string(s % 60) + "s";
        return std::to_string(s / 3600) + "h " + std::to_string((s / 60) % 60) + "m";
    }

    void field(matjson::Value& fields, std::string name, std::string value, bool inLine = false) {
        auto item = matjson::makeObject({
            {"name", clipped(std::move(name), 128)},
            {"value", clipped(value.empty() ? "None recorded" : std::move(value), 1000)},
            {"inline", inLine}
        });
        fields.push(std::move(item));
    }

    /// "StartPos" or "from 0%": which end of the run the attempt started at.
    std::string originLabel(bool fromZero) { return fromZero ? "from 0%" : "StartPos"; }

    std::string placeLine(std::string const& name, int id) {
        return clipped(name, 180) + "\n" + (id > 0 ? "ID " + std::to_string(id) : std::string("Local level"));
    }
}

matjson::Value buildPayload(ProgressReport const& report) {
    const bool manual = report.event == ReportEvent::ManualRecap;
    // A manual recap may combine this level with the level linked by its
    // original ID (StartPos copy + original played from 0%).
    const bool combined = manual && !report.linkedRuns.empty();
    auto totals = sumReport(report);
    auto fields = matjson::Value::array();

    // Full-width fields and short lines stay readable on narrow phone screens.
    field(fields, combined ? "All-run totals (both levels)" : "All-run totals",
        "**" + std::to_string(totals.attempts) + " attempts** | **" + std::to_string(totals.deaths) + " deaths**\n" +
        "**" + duration(totals.seconds) + "** played | " + std::to_string(totals.completed) + "/" +
        std::to_string(totals.sessions) + " sessions done");

    // Ranked by percentage span in between (reached - from):
    // e.g. from 70% to 100% (30%) beats from 80% to 100% (20%).
    struct Entry { FlukeRecord fluke; bool fromZero; };
    std::vector<Entry> flukes;
    auto collect = [&](std::vector<RunReport> const& runs) {
        for (auto const& run : runs) {
            const bool fromZero = run.fromZero;
            for (auto const& fluke : run.flukes) {
                if (!validFluke(fluke)) continue;
                flukes.push_back({fluke, fromZero});
                std::sort(flukes.begin(), flukes.end(),
                    [](Entry const& a, Entry const& b) { return betterFluke(a.fluke, b.fluke); });
                if (flukes.size() > 3) flukes.resize(3);
            }
        }
    };
    collect(report.runs);
    collect(report.linkedRuns);

    std::string highlights;
    for (auto const& entry : flukes) {
        auto const& f = entry.fluke;
        if (!highlights.empty()) highlights += "\n\n";
        highlights += "**Fluke " + flukeText(f.from, f.reached) + "** (" + percent(flukeSpan(f.from, f.reached)) + ")\n";
        highlights += (f.startPosIndex < 0 ? std::string("From 0%") : "SP" + std::to_string(f.startPosIndex + 1)) +
            " | Run " + std::to_string(f.run) + " | goal " +
            (f.endStartPos >= 0 ? "SP" + std::to_string(f.endStartPos + 1) + " (" + percent(f.goal) + ")" : percent(f.goal));
        if (combined) highlights += " | " + originLabel(entry.fromZero);
    }
    field(fields, "Best flukes", highlights.empty() ? "No flukes yet. Beat a goal or finish from a StartPos to record one." : highlights);

    // Compact per-run breakdown (totals stay complete even on huge profiles).
    // Sections keep StartPos runs and from-0% runs apart, so two "Run 1"s
    // are never mistaken for each other.
    const std::size_t maxRunsPerField = combined ? 780u : 850u;
    std::string runs;
    int pages = 0, shown = 0;
    const int totalRuns = static_cast<int>(report.runs.size() + report.linkedRuns.size());

    auto flush = [&] {
        if (runs.empty()) return true;
        field(fields, pages == 0 ? "Runs" : "Runs (continued)", runs);
        runs.clear();
        return ++pages < 2;
    };

    auto addSource = [&](std::vector<RunReport> const& list, bool fromZero, std::string const& name) {
        if (list.empty() || pages >= 2) return;
        std::string header;
        if (combined) {
            header = "**" + originLabel(fromZero) + " runs**";
            if (!name.empty()) header += " - " + clipped(name, 60);
            header += "\n";
        }
        bool first = true;
        for (auto const& run : list) {
            std::string block = first ? header : "";
            first = false;
            block += "**Run " + std::to_string(run.number) + "** | " +
                std::to_string(run.totals.completed) + "/" + std::to_string(run.totals.sessions) + " done" +
                (combined ? " (" + originLabel(fromZero) + ")" : "") + "\n" +
                std::to_string(run.totals.attempts) + " attempts | " + std::to_string(run.totals.deaths) + " deaths | " +
                duration(run.totals.seconds) + "\n\n";
            if (runs.size() + block.size() > maxRunsPerField) {
                if (!flush()) return;
            }
            runs += block;
            ++shown;
        }
    };

    addSource(report.runs, report.fromZero, report.levelName);
    addSource(report.linkedRuns, report.linkedFromZero, report.linkedName);

    if (shown < totalRuns) {
        runs += std::to_string(totalRuns - shown) + " more runs included in the totals.";
    }
    if (!runs.empty()) field(fields, pages == 0 ? "Runs" : "Runs (continued)", runs);

    std::string notes;
    if (report.completedViaChecklist) notes = "Run completed with a manual check.\n";
    else if (totals.manualChecks) notes = std::to_string(totals.manualChecks) +
        (totals.manualChecks == 1 ? " manual check included.\n" : " manual checks included.\n");
    if (totals.partialAttempts) notes += "Older saves: historical attempt counts are unknown.";
    if (combined) {
        if (!notes.empty() && !notes.ends_with('\n')) notes += "\n";
        notes += "Combined recap: StartPos copy and the level linked by your original ID.";
    }
    if (!notes.empty()) field(fields, "Note", notes);

    std::string title;
    if (manual) {
        title = combined ? "All-runs recap - StartPos + from 0%"
                         : report.fromZero ? "All-runs recap - from 0% to StartPos"
                                           : "All-runs recap - StartPos";
    } else {
        title = "Run " + std::to_string(report.runNumber) + " complete - " +
            (report.fromZero ? "from 0% to StartPos" : "StartPos");
    }

    std::string description;
    if (combined) {
        description = placeLine(report.levelName, report.levelID) + " (" + originLabel(report.fromZero) + ")\n" +
            placeLine(report.linkedName.empty() ? "Linked level" : report.linkedName, report.linkedID) +
            " (" + originLabel(report.linkedFromZero) + ")\n" +
            "All " + std::to_string(totalRuns) + " tracked runs combined";
    } else {
        description = clipped(report.levelName, 220) + "\n" +
            (report.levelID > 0 ? "ID " + std::to_string(report.levelID) : "Local level") +
            " | " + (report.fromZero ? "From 0% to StartPos" : "StartPos sessions") +
            " | All " + std::to_string(report.runs.size()) + " tracked runs";
    }

    auto embed = matjson::makeObject({
        {"title", clipped(std::move(title), 240)},
        {"description", clipped(std::move(description), 3800)},
        {"color", manual ? 16762920 : 5436040},
        {"fields", std::move(fields)},
        {"footer", matjson::makeObject({{"text", "StartPos Practice+ by KaitoShin0 | Android64"}})}
    });
    auto embeds = matjson::Value::array();
    embeds.push(std::move(embed));
    return matjson::makeObject({
        {"embeds", std::move(embeds)},
        {"allowed_mentions", matjson::makeObject({{"parse", matjson::Value::array()}})}
    });
}
}
