// Host tests for the two pure policies added in v1.12.0.
// No Geode / Geometry Dash needed: run via tests/run-tests.sh.
#include "NavPolicy.hpp"
#include "VisualPolicy.hpp"

#include <cstdlib>
#include <iostream>

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

int main() {
    using namespace sp::visual;
    using sp::nav::BackTarget;

    /* ---- visual: the reported bug signature ---- */
    Sample broken;
    broken.container = 0.5f;
    broken.scene     = 0.5f;
    broken.player    = 1.f;
    broken.trail     = 0.5f;
    broken.orb       = 0.5f;
    broken.orbBase   = 1.f;
    broken.orbs      = 12;
    CHECK(containerBroken(broken.container));
    CHECK(containerBroken(broken.scene));
    CHECK(containerFix(broken.container) == 1.f);
    CHECK(containerFix(broken.scene) == 1.f);
    CHECK(trailBroken(broken.trail, broken.player));
    CHECK(trailFix(broken.trail, broken.player) == 1.f);
    // While the container is broken, per-orb scale is not touched separately:
    // fixing the container already explains and repairs the shrink.
    CHECK(!orbBroken(broken, broken.orb, broken.orbBase));

    /* ---- visual: healthy entry must be a no-op ---- */
    Sample clean;
    clean.orbs = 12;
    CHECK(!containerBroken(clean.container));
    CHECK(!containerBroken(clean.scene));
    CHECK(!trailBroken(clean.trail, clean.player));
    CHECK(!orbBroken(clean, 1.f, 1.f));
    CHECK(containerFix(1.f) == 1.f);

    /* ---- visual: container fixed, one orb still stuck at half ---- */
    Sample layered = clean;
    CHECK(orbBroken(layered, 0.5f, 1.f));
    CHECK(!orbBroken(layered, 1.f, 1.f));

    /* ---- visual: authored (non-half) scales are left alone ---- */
    CHECK(!halved(0.8f, 1.f));
    CHECK(!halved(1.4f, 1.f));
    CHECK(!halved(1.f, 1.f));
    // Authored half-size objects are indistinguishable from the bug at the
    // object level, which is exactly why only halved *orbs* are touched and
    // only after the container was already healthy.
    CHECK(halved(0.5f, 1.f));
    // Authored 2.0x objects: 2.0 itself is healthy, 1.0 is genuinely half and
    // is repairable. Normal-sized objects are never reported as halved.
    CHECK(!halved(2.f, 2.f));
    CHECK(halved(1.f, 2.f));
    CHECK(!halved(1.f, 1.f));

    /* ---- visual: mini player keeps a matching smaller trail ---- */
    CHECK(!trailBroken(0.5f, 0.5f));
    CHECK(trailFix(0.5f, 0.5f) == 0.5f);
    // ...but a normal player with a shrunken trail is repaired.
    CHECK(trailBroken(0.62f, 1.f));

    /* ---- visual: junk values never crash or propagate ---- */
    CHECK(containerFix(0.f) == 1.f);
    CHECK(containerFix(-3.f) == 1.f);
    CHECK(!usable(std::nanf("")));
    CHECK(containerFix(std::nanf("")) == 1.f);
    CHECK(!trailBroken(std::nanf(""), 1.f));
    CHECK(trailFix(std::nanf(""), 1.f) == 1.f);
    CHECK(!orbBroken(clean, 0.f, 1.f));
    CHECK(!orbBroken(clean, 1.f, 0.f));

    /* ---- nav: key parsing ---- */
    using sp::nav::idFromKey;
    CHECK(idFromKey("level-123456") == 123456);
    CHECK(idFromKey("level-1") == 1);
    CHECK(idFromKey("level-2000000000") == 2000000000); // upper bound allowed
    CHECK(idFromKey("level-2000000001") == 0);          // out of range, refused
    CHECK(idFromKey("level-9999999999") == 0);          // too many digits
    CHECK(idFromKey("level-0") == 0);
    CHECK(idFromKey("level-") == 0);
    CHECK(idFromKey("level--5") == 0);
    CHECK(idFromKey("level-12a") == 0);
    CHECK(idFromKey("local-My_Level") == 0);
    CHECK(idFromKey("") == 0);
    CHECK(idFromKey("original-zero-9-clone") == 0);

    /* ---- nav: target resolution ---- */
    auto byId = sp::nav::resolve("level-777", "My Clone", false);
    CHECK(byId.kind == BackTarget::Kind::LevelID);
    CHECK(byId.levelID == 777);
    CHECK(byId.name == "My Clone");
    CHECK(!sp::nav::selfTarget(byId, 999, false));

    auto localLive = sp::nav::resolve("local-My_Level", "My Level", true);
    CHECK(localLive.kind == BackTarget::Kind::LocalCopy);

    // The Back button resolves a named local copy as live only when it will
    // actually look it up; with no key and no name there is nothing to open.
    auto namedLive = sp::nav::resolve("", "My Level", true);
    CHECK(namedLive.kind == BackTarget::Kind::LocalCopy);
    auto namedGone = sp::nav::resolve("", "My Level", false);
    CHECK(namedGone.kind == BackTarget::Kind::None);

    auto localGone = sp::nav::resolve("local-My_Level", "My Level", false);
    CHECK(localGone.kind == BackTarget::Kind::None);
    CHECK(!localGone.reason.empty());

    auto missing = sp::nav::resolve("", "", false);
    CHECK(missing.kind == BackTarget::Kind::None);
    CHECK(!missing.reason.empty());
    CHECK(sp::nav::selfTarget(missing, 5, false));

    /* ---- nav: never re-open the level we are already in ---- */
    CHECK(sp::nav::selfTarget(byId, 777, false));
    CHECK(!sp::nav::selfTarget(byId, 777, true)); // editor copy with same id is fine
    auto gaming = sp::nav::resolve("level-101", "Original", false);
    CHECK(sp::nav::selfTarget(gaming, 101, false));

    std::cout << "PASS visual + navigation policy (" << checks << " checks)\n";
    return 0;
}
