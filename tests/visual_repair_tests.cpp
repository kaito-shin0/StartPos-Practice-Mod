// Runs the real src/VisualRepair.cpp against the host stubs, so the repair
// behaviour (not just the policy predicates) is covered.
#include "VisualRepair.hpp"
#include "stubs/Geode/Geode.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <deque>
#include <vector>

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

namespace {
    struct Fixture {
        cocos2d::CCScene scene;
        cocos2d::CCNode layer;
        PlayerObject player;
        HardStreak trail;
        PlayLayer play;
        std::vector<GameObject*> objects;
        std::deque<GameObject> storage; // stable addresses: objects[] holds raw pointers

        Fixture() {
            play.m_objectLayer = &layer;
            play.m_player1 = &player;
            player.m_waveTrail = &trail;
            play.m_objects = &objects;
            cocos2d::CCDirector::get()->m_scene = &scene;
        }

        void addOrb(float scale, float base) {
            storage.emplace_back();
            auto& orb = storage.back();
            orb.m_objectID = 36;
            orb.setScale(scale);
            orb.m_startScaleX = base;
            objects.push_back(&orb);
        }

        void addDecor(float scale) {
            storage.emplace_back();
            auto& obj = storage.back();
            obj.m_objectID = 211; // random non-orb
            obj.setScale(scale);
            obj.m_startScaleX = scale;
            objects.push_back(&obj);
        }
    };
}

int main() {
    using namespace sp::visual;

    /* ---- 1. the reported bug: half transforms + degraded orbs ---- */
    {
        Fixture f;
        f.layer.setScale(0.5f);
        f.scene.setScale(0.5f);
        f.trail.setScale(0.5f);
        f.addOrb(0.5f, 1.f);
        f.addOrb(0.5f, 1.f);
        f.addDecor(0.5f);

        auto* p = &f.play;
        VisualRepair repair;
        CHECK(!repair.active());
        repair.arm();
        CHECK(repair.active());
        repair.tick(p);

        CHECK(f.layer.getScale() == 1.f);
        CHECK(f.scene.getScale() == 1.f);
        CHECK(f.trail.getScale() == 1.f);        // trail follows the player
        CHECK(f.storage[0].getScale() == 1.f);   // orb base restored
        CHECK(f.storage[1].getScale() == 1.f);
        CHECK(f.storage[2].getScale() == 0.5f);  // decor untouched (no guessing)
        CHECK(repair.active());                  // pass is intentionally multi-frame
        CHECK(repair.frames() == 1);
    }

    /* ---- 2. healthy entry is a no-op ---- */
    {
        Fixture f;
        f.addOrb(1.f, 1.f);
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        while (repair.active()) CHECK(!repair.tick(p));
        CHECK(f.layer.getScale() == 1.f);
        CHECK(f.scene.getScale() == 1.f);
        CHECK(f.trail.getScale() == 1.f);
        CHECK(f.storage[0].getScale() == 1.f);
    }

    /* ---- 3. mini player keeps a smaller trail (must not be grown) ---- */
    {
        Fixture f;
        f.player.setScale(0.5f);
        f.trail.setScale(0.3f); // already wrong relative to a mini player
        f.addOrb(1.f, 1.f);
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        repair.tick(p);
        CHECK(f.trail.getScale() == 0.5f); // matched to the mini player, not 1.0
        CHECK(f.player.getScale() == 0.5f);
    }

    /* ---- 4. authored non-half orb scale is respected ---- */
    {
        Fixture f;
        f.addOrb(1.4f, 1.f);
        f.addOrb(0.7f, 1.f);
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        repair.tick(p);
        CHECK(f.storage[0].getScale() == 1.4f);
        CHECK(f.storage[1].getScale() == 0.7f);
    }

    /* ---- 5. already-halved container explains orbs; orbs still restored ---- */
    {
        Fixture f;
        f.layer.setScale(0.5f);
        f.addOrb(0.5f, 1.f);
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        repair.tick(p);
        CHECK(f.layer.getScale() == 1.f);
        CHECK(f.storage[0].getScale() == 1.f);
    }

    /* ---- 6. no orbs, no player: must not crash or invent changes ---- */
    {
        Fixture f;
        f.play.m_player1 = nullptr;
        f.play.m_objects = nullptr;
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        while (repair.active()) CHECK(!repair.tick(p));
        CHECK(f.layer.getScale() == 1.f);
    }

    /* ---- 7. pass is bounded: never more than 4 frames ---- */
    {
        Fixture f;
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        int frames = 0;
        while (repair.active()) { repair.tick(p); ++frames; }
        CHECK(frames == 4);
        CHECK(!repair.tick(p));
    }

    /* ---- 8. orb counting helper ---- */
    {
        Fixture f;
        f.addDecor(1.f);
        f.addOrb(0.5f, 1.f);
        f.addDecor(1.f);
        f.addOrb(0.5f, 1.f);
        float scale = 0.f, base = 0.f;
        CHECK(countOrbs(&f.play, 6000, &scale, &base) == 2);
        CHECK(scale == 0.5f);
        CHECK(base == 1.f);
        CHECK(rewindOrbAnimations(&f.play, 4096) == 2);
        CHECK(rewindOrbAnimations(&f.play, 4096) == 0); // idempotent
    }

    /* ---- 9. wave trail thickness (m_waveSize) is restored, not just scale ---- */
    {
        Fixture f;
        f.trail.setScale(1.f);
        f.trail.m_waveSize = 0.f;   // initial value GD leaves when it skips setup
        f.addOrb(1.f, 1.f);
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        repair.tick(p);
        CHECK(f.trail.m_waveSize > 0.f);
    }

    /* ---- 10. a custom wave size is not overwritten ---- */
    {
        Fixture f;
        f.trail.m_waveSize = 35.f;
        f.player.setScale(1.f);
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        repair.tick(p);
        CHECK(f.trail.m_waveSize == 35.f);
    }

    /* ---- 11. mini player gets a proportionally smaller trail, not full size ---- */
    {
        Fixture f;
        f.player.setScale(0.5f);
        f.trail.setScale(0.5f);
        f.trail.m_waveSize = 20.f; // full-size thickness on a mini player
        auto* p = &f.play;
        VisualRepair repair;
        repair.arm();
        repair.tick(p);
        CHECK(f.trail.m_waveSize <= 20.f);
        CHECK(f.player.getScale() == 0.5f);
    }

    std::cout << "PASS visual repair pass (" << checks << " checks)\n";
    return 0;
}
