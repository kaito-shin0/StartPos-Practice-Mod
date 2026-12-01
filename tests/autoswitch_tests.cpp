#include "AutoSwitchProfiles.hpp"
#include "AutoSwitchStorage.hpp"
#include <stdexcept>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

class StartPosObject {};
static std::string savePath;
std::string sp::autoswitch::autoSwitchSavePath() { return savePath; }
void sp::autoswitch::reportAutoSwitchSaveFailure() { throw std::runtime_error("auto-switch save failed"); }

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

using namespace sp;
using namespace sp::autoswitch;

int main(int argc, char** argv) {
    CHECK(argc >= 2);
    savePath = argv[1];

    // -------- level ID validation --------
    CHECK(parseLevelID("12345678").value() == 12345678);
    CHECK(parseLevelID("  42  ").value() == 42);
    CHECK(parseLevelID("1").value() == 1);
    CHECK(parseLevelID("2000000000").value() == 2000000000LL);
    for (auto bad : {"", "  ", "0", "-1", "+1", "12a", "1.5", "2000000001", "99999999999", " 12 34"})
        CHECK(!parseLevelID(bad));
    CHECK(levelIDError("").find("Enter") != std::string::npos);
    CHECK(levelIDError("abc").find("whole number") != std::string::npos);
    CHECK(levelIDError("123").empty());

    // -------- Run N -> StartPos #N mapping --------
    StartPosObject objects[4];
    std::vector<StartPosInfo> poses;
    poses.push_back({0, 100.f, 0.f, 5.f, &objects[0]});
    poses.push_back({1, 500.f, 0.f, 25.f, &objects[1]});
    poses.push_back({2, 1000.f, 0.f, 50.f, &objects[2]});
    poses.push_back({3, 1500.f, 0.f, 75.f, &objects[3]});

    Profile profile;
    profile.key = "level-1234";
    profile.name = "Modified Blitzkrieg Clone";
    profile.originalLevelID = 987654;
    profile.nextRun = 1;

    auto target = resolveTarget(profile, poses);
    CHECK(target.ok && target.run == 1 && target.startPosNumber == 1 && target.startPosIndex == 0);
    profile.nextRun = 2;
    target = resolveTarget(profile, poses);
    CHECK(target.ok && target.startPosNumber == 2 && target.percent == 25.f);
    profile.nextRun = 4;
    CHECK(resolveTarget(profile, poses).startPosNumber == 4);
    profile.nextRun = 5;
    target = resolveTarget(profile, poses);
    CHECK(!target.ok && target.reason.find("StartPos #5") != std::string::npos);
    profile.nextRun = 1;
    CHECK(!resolveTarget(profile, {}).ok);

    // -------- guards --------
    auto d = evaluate(profile, poses, true, true, false, false, true, false, 0.f, 0.f);
    CHECK(!d.trigger); // not reached yet
    d = evaluate(profile, poses, true, true, false, false, true, false, 510.f, 0.f);
    CHECK(d.trigger && d.originalLevelID == 987654);
    CHECK(!evaluate(profile, poses, false, true, false, false, true, false, 510.f, 0.f).trigger); // globally off
    Profile off = profile; off.enabled = false;
    CHECK(!evaluate(off, poses, true, true, false, false, true, false, 510.f, 0.f).trigger);
    CHECK(!evaluate(profile, poses, true, false, false, false, true, false, 510.f, 0.f).trigger); // StartPos active
    CHECK(!evaluate(profile, poses, true, true, true, false, true, false, 510.f, 0.f).trigger);  // already
    CHECK(!evaluate(profile, poses, true, true, false, true, true, false, 510.f, 0.f).trigger);  // busy
    CHECK(!evaluate(profile, poses, true, true, false, false, false, false, 510.f, 0.f).trigger); // dead
    CHECK(!evaluate(profile, poses, true, true, false, false, true, true, 510.f, 0.f).trigger);   // paused
    CHECK(!evaluate(profile, poses, true, true, false, false, true, false, 510.f, 600.f).trigger); // spawned after
    Profile noId = profile; noId.originalLevelID = 0;
    CHECK(!evaluate(noId, poses, true, true, false, false, true, false, 510.f, 0.f).trigger);
    Profile run5 = profile; run5.nextRun = 5;
    CHECK(!evaluate(run5, poses, true, true, false, false, true, false, 5000.f, 0.f).trigger);
    std::vector<StartPosInfo> atSpawn;
    atSpawn.push_back({0, 0.f, 0.f, 0.f, &objects[0]});
    CHECK(!evaluate(profile, atSpawn, true, true, false, false, true, false, 50.f, 0.f).trigger);

    // -------- advance after switch --------
    profile.nextRun = 2;
    advanceAfterSwitch(profile);
    CHECK(profile.nextRun == 3 && profile.switches == 1);

    // -------- per-level profiles are isolated --------
    auto& store = ProfileStore::get();
    store.resetForTests();
    auto& a = store.forLevel("level-111", "Clone A");
    a.originalLevelID = 111222; a.nextRun = 2; a.enabled = true;
    auto& b = store.forLevel("local-Clone_B", "Clone / B % test");
    b.originalLevelID = 333444; b.nextRun = 1; b.enabled = false;
    CHECK(store.size() == 2);
    CHECK(store.forLevel("level-111", "Clone A").originalLevelID == 111222);
    CHECK(store.forLevel("local-Clone_B", "").name == "Clone / B % test");
    store.save();

    // Reload from disk: IDs, run targets, toggles and names must survive.
    store.resetForTests();
    auto& a2 = store.forLevel("level-111", "Clone A");
    auto& b2 = store.forLevel("local-Clone_B", "Clone / B % test");
    CHECK(a2.originalLevelID == 111222 && a2.nextRun == 2 && a2.enabled);
    CHECK(b2.originalLevelID == 333444 && b2.nextRun == 1 && !b2.enabled);
    CHECK(b2.name == "Clone / B % test");

    // Invalid IDs never load as a usable profile.
    {
        std::ofstream extra(savePath, std::ios::app);
        extra << "PROFILE level-bad Bad%20Clone 0 1 1 0\n";
    }
    store.resetForTests();
    auto* bad = store.find("level-bad");
    CHECK(bad && bad->originalLevelID == 0);

    std::cout << "PASS auto-switch profiles, Run N -> StartPos #N, guards and persistence (" << checks << " checks)\n";
}
