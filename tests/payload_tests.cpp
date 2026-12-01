#include "WebhookPayload.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace sp;
using namespace sp::discord;
static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) throw std::runtime_error(#x); } while (false)

static std::string field(matjson::Value const& payload, std::string const& name) {
    auto fields = payload["embeds"][0]["fields"].asArray().unwrap();
    for (auto const& f : fields) if (f["name"].asString().unwrap() == name) return f["value"].asString().unwrap();
    return "";
}

static std::vector<std::string> fieldValues(matjson::Value const& payload, std::string const& name) {
    std::vector<std::string> out;
    for (auto const& f : payload["embeds"][0]["fields"].asArray().unwrap())
        if (f["name"].asString().unwrap() == name) out.push_back(f["value"].asString().unwrap());
    return out;
}

static void validate(matjson::Value const& payload) {
    CHECK(payload["embeds"].asArray().unwrap().size() == 1);
    CHECK(payload["allowed_mentions"]["parse"].asArray().unwrap().empty());
    auto const& embed = payload["embeds"][0];
    CHECK(embed["title"].asString().unwrap().size() <= 256);
    CHECK(embed["description"].asString().unwrap().size() <= 4096);
    auto fields = embed["fields"].asArray().unwrap();
    CHECK(fields.size() <= 25);
    auto size = embed["title"].asString().unwrap().size() + embed["description"].asString().unwrap().size();
    for (auto const& f : fields) {
        const auto n = f["name"].asString().unwrap();
        const auto v = f["value"].asString().unwrap();
        CHECK(!n.empty() && n.size() <= 256);
        CHECK(!v.empty() && v.size() <= 1024);
        CHECK(!f["inline"].asBool().unwrap()); // Full-width on Discord mobile.
        size += n.size() + v.size();
    }
    size += embed["footer"]["text"].asString().unwrap().size();
    CHECK(size <= 6000);
    CHECK(matjson::parse(payload.dump()).isOk());
}

int main(int argc, char** argv) {
    // 8-StartPos local level: SP1=10% .. SP7=70%, SP8=80%.
    // Demonstrates span ranking:
    //   1) SP1 (10% -> 70%) = 60% in between (1st)
    //   2) SP7 (70% -> 100%) = 30% in between (2nd)
    //   3) SP8 (80% -> 100%) = 20% in between (3rd)
    ProgressReport manual;
    manual.event = ReportEvent::ManualRecap;
    manual.levelKey = "local-System_Split_SP";
    manual.levelName = "System Split SP";
    manual.levelID = 0;
    manual.runNumber = 2;

    Session sp8;
    sp8.startPosIndex = 7; sp8.endStartPos = -1; sp8.from = 80; sp8.to = 100;
    sp8.attempts = 6; sp8.deaths = 5; sp8.seconds = 28;
    sp8.best = 100; sp8.bestFluke = 100; sp8.flukeGoal = 100; sp8.checked = true;

    Session sp7;
    sp7.startPosIndex = 6; sp7.endStartPos = 7; sp7.from = 70; sp7.to = 80;
    sp7.attempts = 9; sp7.deaths = 8; sp7.seconds = 44;
    sp7.best = 100; sp7.bestFluke = 100; sp7.flukeGoal = 80; sp7.checked = true;

    Session sp1;
    sp1.startPosIndex = 0; sp1.endStartPos = 2; sp1.from = 10; sp1.to = 30;
    sp1.attempts = 11; sp1.deaths = 10; sp1.seconds = 78;
    sp1.best = 70; sp1.bestFluke = 70; sp1.flukeGoal = 30; sp1.checked = true;

    RunReport run1;
    run1.number = 1;
    run1.totals = sumSessions({sp7, sp8});
    run1.totals.sessions = 8;
    run1.totals.completed = 8;
    run1.totals.attempts = 38;
    run1.totals.deaths = 31;
    run1.totals.seconds = 185;
    run1.flukes = topFlukes(1, {sp7, sp8});

    RunReport run2;
    run2.number = 2;
    run2.totals = sumSessions({sp1});
    run2.totals.sessions = 7;
    run2.totals.completed = 7;
    run2.totals.attempts = 46;
    run2.totals.deaths = 42;
    run2.totals.seconds = 249;
    run2.flukes = topFlukes(2, {sp1});

    manual.runs = {run1, run2};

    const auto manualPayload = buildPayload(manual);
    validate(manualPayload);
    CHECK(manualPayload["embeds"][0]["title"].asString().unwrap() == "All-runs recap - StartPos");
    CHECK(field(manualPayload, "All-run totals").find("84 attempts") != std::string::npos);
    CHECK(field(manualPayload, "All-run totals").find("73 deaths") != std::string::npos);
    CHECK(field(manualPayload, "All-run totals").find("7m 14s") != std::string::npos);
    CHECK(field(manualPayload, "Runs").find("Run 1") != std::string::npos);
    CHECK(field(manualPayload, "Runs").find("Run 2") != std::string::npos);

    // Flukes MUST be ranked by % in between: 60% > 30% > 20%.
    const auto flukes = field(manualPayload, "Best flukes");
    CHECK(flukes.find("**Fluke from 10% to 70%** (60%)") != std::string::npos);
    CHECK(flukes.find("**Fluke from 70% to 100%** (30%)") != std::string::npos);
    CHECK(flukes.find("**Fluke from 80% to 100%** (20%)") != std::string::npos);
    CHECK(flukes.find("from 10% to 70%") < flukes.find("from 70% to 100%"));
    CHECK(flukes.find("from 70% to 100%") < flukes.find("from 80% to 100%"));
    CHECK(flukes.find("SP8 | Run 1 | goal 100%") != std::string::npos);
    CHECK(flukes.find("SP7 | Run 1 | goal SP8 (80%)") != std::string::npos);
    CHECK(manualPayload.dump().find("KaitoShin0") != std::string::npos);

    ProgressReport complete = manual;
    complete.event = ReportEvent::RunCompleted;
    complete.runNumber = 2;
    const auto completePayload = buildPayload(complete);
    validate(completePayload);
    CHECK(completePayload["embeds"][0]["title"].asString().unwrap() == "Run 2 complete - StartPos");
    CHECK(field(completePayload, "Best flukes") == flukes);

    // From 0% completion gets its own title, so StartPos and original runs differ.
    ProgressReport zeroComplete = complete;
    zeroComplete.fromZero = true;
    for (auto& run : zeroComplete.runs) run.fromZero = true;
    const auto zeroPayload = buildPayload(zeroComplete);
    validate(zeroPayload);
    CHECK(zeroPayload["embeds"][0]["title"].asString().unwrap() == "Run 2 complete - from 0% to StartPos");
    CHECK(zeroPayload["embeds"][0]["description"].asString().unwrap().find("From 0%") != std::string::npos);

    // Combined recap: StartPos copy + linked original ID runs in one message.
    ProgressReport combined = manual;
    combined.fromZero = false;
    combined.runs[0].fromZero = false;
    combined.runs[1].fromZero = false;
    combined.linkedName = "Original Demon";
    combined.linkedID = 12345;
    combined.linkedFromZero = true;
    combined.linkedRuns = {run1};
    combined.linkedRuns[0].number = 1;
    combined.linkedRuns[0].fromZero = true;
    combined.linkedRuns[0].flukes = {{1, -1, 0, 0.f, 10.f, 70.f}};
    const auto combinedPayload = buildPayload(combined);
    validate(combinedPayload);
    const auto title = combinedPayload["embeds"][0]["title"].asString().unwrap();
    CHECK(title == "All-runs recap - StartPos + from 0%");
    const auto description = combinedPayload["embeds"][0]["description"].asString().unwrap();
    CHECK(description.find("Original Demon") != std::string::npos);
    CHECK(description.find("ID 12345") != std::string::npos);
    CHECK(description.find("All 3 tracked runs combined") != std::string::npos);
    CHECK(field(combinedPayload, "All-run totals (both levels)").find("122 attempts") != std::string::npos);
    // Both sources kept apart: StartPos runs and from-0% runs, no mixing of "Run 1".
    const auto sections = fieldValues(combinedPayload, "Runs");
    CHECK(sections.size() == 1);
    CHECK(sections[0].find("StartPos runs") != std::string::npos);
    CHECK(sections[0].find("from 0% runs") != std::string::npos);
    CHECK(sections[0].find("Original Demon") != std::string::npos);
    CHECK(sections[0].find("**Run 1** | 8/8 done (StartPos)") != std::string::npos);
    CHECK(sections[0].find("**Run 1** | 8/8 done (from 0%)") != std::string::npos);
    // Flukes from both sides are ranked together and labelled.
    const auto combinedFlukes = field(combinedPayload, "Best flukes");
    CHECK(combinedFlukes.find("Fluke from 10% to 70%") != std::string::npos);
    CHECK(combinedFlukes.find("| from 0%") != std::string::npos);
    CHECK(combinedFlukes.find("| StartPos") != std::string::npos);

    // A from-0% all-runs recap (sent on the original) gets its own title too.
    ProgressReport zeroRecap = combined;
    zeroRecap.levelName = "Original Demon";
    zeroRecap.fromZero = true;
    for (auto& run : zeroRecap.runs) run.fromZero = true;
    zeroRecap.linkedName = "System Split SP";
    zeroRecap.linkedRuns[0].fromZero = false;
    const auto zeroRecapPayload = buildPayload(zeroRecap);
    validate(zeroRecapPayload);
    CHECK(zeroRecapPayload["embeds"][0]["title"].asString().unwrap() == "All-runs recap - StartPos + from 0%");

    auto original = manual;
    original.levelID = 12345;
    original.levelName = "Original Demon";
    original.runs[0].flukes = {{1, -1, 0, 0.f, 10.f, 70.f}};
    original.runs[1].flukes.clear();
    auto originalPayload = buildPayload(original);
    validate(originalPayload);
    CHECK(field(originalPayload, "Best flukes").find("from 0% to 70%") != std::string::npos);
    CHECK(field(originalPayload, "Best flukes").find("From 0% | Run 1 | goal SP1") != std::string::npos);
    CHECK(originalPayload.dump().find("SP0") == std::string::npos);

    auto none = manual;
    for (auto& r : none.runs) r.flukes.clear();
    CHECK(field(buildPayload(none), "Best flukes").find("No flukes yet") != std::string::npos);
    validate(buildPayload(none));

    if (argc > 1) {
        std::filesystem::create_directories(argv[1]);
        std::ofstream(std::filesystem::path(argv[1]) / "level-exit.json") << manualPayload.dump(2) << '\n';
        std::ofstream(std::filesystem::path(argv[1]) / "run-completed.json") << completePayload.dump(2) << '\n';
    }
    std::cout << "PASS manual recap, span-ranked flukes (60% > 30% > 20%), clear titles and embed limits (" << checks << " checks)\n";
}
