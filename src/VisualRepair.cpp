#include "VisualRepair.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerObject.hpp>
#if __has_include(<Geode/binding/HardStreak.hpp>)
#include <Geode/binding/HardStreak.hpp>
#endif

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace sp::visual {
namespace {
    // Orbs whose pulse is driven by their authored base scale. Only these are
    // ever touched per object; everything else is repaired through the shared
    // container transform, so authored scaling is left alone.
    constexpr int kOrbIDs[] = {
        36,   // yellow
        84,   // blue
        141,  // pink
        133,  // red
        1751, // black
        1022, // green
    };

    // Binding names differ between SDK revisions, and a missing member must never
    // break the whole build. These helpers are templates so `if constexpr` really
    // discards the branch: in a non-template function the compiler still checks
    // every branch, which is exactly what failed to build v1.12.0/v1.12.1.

    /// Authored (un-animated) scale of an object. GD stores this as
    /// m_startScaleX/Y (there is no m_baseScale field, which is why v1.12.x
    /// silently repaired nothing). Returns 0 when the SDK exposes no such field,
    /// which callers read as "cannot judge, leave it alone".
    template <class T>
    float baseScaleOf(T* object) {
        if constexpr (requires { object->m_startScaleX; }) {
            const float value = object->m_startScaleX;
            return std::isfinite(value) && value > 0.f ? value : 0.f;
        } else {
            (void)object;
            return 0.f;
        }
    }

    /// Wave trail thickness. HardStreak draws with m_waveSize, which GD keeps in
    /// sync with the player's scale; when it is left small the trail renders
    /// thin no matter what the node's own scale is.
    template <class T>
    float* waveSizeOf(T* trail) {
        if constexpr (requires { trail->m_waveSize; }) return &trail->m_waveSize;
        else { (void)trail; return nullptr; }
    }

    /// GD's base wave trail thickness for a normal-size player.
    constexpr float kDefaultWaveSize = 20.f;

    /// The trail must keep its concrete type so its own fields stay reachable:
    /// erasing it to CCNode* here made every m_waveSize check fail silently.
    /// Returns nullptr when this SDK build has no m_waveTrail member.
    template <class T>
    auto* waveTrailOf(T* player) {
        if constexpr (requires { player->m_waveTrail; }) {
            return player->m_waveTrail;
        } else {
            (void)player;
            return static_cast<cocos2d::CCNode*>(nullptr);
        }
    }

    /// True when this SDK build can compare an orb's scale with its authored one.
    /// A variable template so the `requires` is evaluated lazily: a plain
    /// constexpr bool is still type-checked eagerly and breaks the build.
    template <class T = GameObject>
    constexpr bool canJudgeOrbScale() {
        return requires(T* object) { object->m_startScaleX; };
    }

    bool isOrb(GameObject* object) {
        if (!object) return false;
        const int id = static_cast<int>(object->m_objectID);
        return std::find(std::begin(kOrbIDs), std::end(kOrbIDs), id) != std::end(kOrbIDs);
    }

    bool dispatchHealth(CCNode* node) {
        return node && node->getScale() > 0.f && std::isfinite(node->getScale());
    }
}

void VisualRepair::arm() {
    m_frames = 4;      // covers the fade in plus the first object batches
    m_ran    = 0;
    m_repairedContainer = false;
}

void VisualRepair::sample(PlayLayer* layer, Sample& out) {
    out = {};
    if (!layer) return;

    if (auto* objects = layer->m_objectLayer) out.container = objects->getScale();
    if (auto* scene = CCDirector::get()->getRunningScene()) out.scene = scene->getScale();
    if (auto* player = layer->m_player1) {
        out.player = player->getScale();
        if (auto* trail = waveTrailOf(player)) out.trail = trail->getScale();
    }
    out.paused = layer->m_isPaused;

    out.orbs = countOrbs(layer, 6000, &out.orb, &out.orbBase);
}

int countOrbs(PlayLayer* layer, int maxObjects, float* firstScale, float* firstBase) {
    if (firstScale) *firstScale = 1.f;
    if (firstBase)  *firstBase  = 1.f;
    if (!layer || !layer->m_objects) return 0;

    int found = 0;
    float scale = 1.f;
    float base  = 1.f;
    for (auto* object : CCArrayExt<GameObject*>(layer->m_objects)) {
        if (!isOrb(object)) continue;
        if (found == 0) {
            scale = object->getScale();
            base  = baseScaleOf(object); // 0 when the field is unavailable
        }
        if (++found >= maxObjects) break;
    }
    if (firstScale) *firstScale = scale;
    if (firstBase)  *firstBase  = base;
    return found;
}

int rewindOrbAnimations(PlayLayer* layer, int maxObjects) {
    if (!layer || !layer->m_objects) return 0;

    int rewound = 0;
    for (auto* object : CCArrayExt<GameObject*>(layer->m_objects)) {
        if (!isOrb(object)) continue;
        const float base = baseScaleOf(object);
        if (base <= 0.f) continue; // no authored scale in this SDK: never guess
        const float current = object->getScale();
        if (!halved(current, base)) continue;

        // Restore the authored scale. GD re-arms the orb's pulse from this
        // value on the next frame, so the orb animates again.
        object->setScale(base);
        if (++rewound >= maxObjects) break;
    }
    return rewound;
}

bool VisualRepair::repair(PlayLayer* layer, Sample const& s, bool& changed) {
    changed = false;
    if (!layer) return false;

    // 1. Shared containers. A non-1.0 object layer or scene scales every child,
    //    which is what makes orbs and the wave trail look small.
    if (auto* objects = layer->m_objectLayer) {
        const float fixed = containerFix(s.container);
        if (fixed != s.container) {
            objects->setScale(fixed);
            changed = true;
        }
    }
    if (auto* scene = CCDirector::get()->getRunningScene()) {
        const float fixed = containerFix(s.scene);
        if (fixed != s.scene) {
            scene->setScale(fixed);
            changed = true;
        }
    }

    // 2. Player + wave trail. The trail always matches the player (mini players
    //    keep a smaller trail), so only a disagreement is repaired.
    // The player's own scale is never forced: 0.5 is a legitimate mini state.
    // Only the trail is re-matched, because the trail must follow the player.
    auto fixPlayer = [&](PlayerObject* player) {
        if (!player) return;
        auto* trail = waveTrailOf(player);
        if (!trail) return;

        const float playerScale = player->getScale();
        const float want = trailFix(trail->getScale(), playerScale);
        if (want != trail->getScale()) {
            trail->setScale(want);
            changed = true;
        }

        // Thickness: GD's default is a multiple of the player scale. Only
        // restored when it is clearly the halved/init value (0 or <= half of
        // what a 1.0 player would use), so custom wave sizes are left alone.
        if (float* size = waveSizeOf(trail)) {
            if (!std::isfinite(*size) || *size <= 0.f) {
                *size = kDefaultWaveSize * (playerScale > 0.f ? playerScale : 1.f);
                changed = true;
            } else if (halved(*size, kDefaultWaveSize * (playerScale > 0.f ? playerScale : 1.f))) {
                *size = kDefaultWaveSize * (playerScale > 0.f ? playerScale : 1.f);
                changed = true;
            }
        }
    };
    fixPlayer(layer->m_player1);
    fixPlayer(layer->m_player2);

    // 3. Frozen animations: a layer that arrived paused never ticks its
    //    scheduler, so orb pulses stand still. Only touched when the player is
    //    actually playing (the pause menu is never overridden).
    if (!s.paused && !layer->m_isPaused) {
        if (dispatchHealth(layer) && !layer->isRunning()) {
            layer->resumeSchedulerAndActions();
            changed = true;
        }
        if (auto* player = layer->m_player1; player && !player->isRunning()) {
            player->resumeSchedulerAndActions();
            changed = true;
        }
    }

    // 4. Orbs that were created with a halved scale: restart their pulse.
    //    Gated on the *repaired* containers: if the shared transform was the
    //    only problem, the orbs are already correct and must not be touched.
    const bool containersHealthy =
        !containerBroken(layer->m_objectLayer ? layer->m_objectLayer->getScale() : 1.f) &&
        !containerBroken(CCDirector::get()->getRunningScene() ? CCDirector::get()->getRunningScene()->getScale() : 1.f);
    if (s.orbs > 0 && containersHealthy && canJudgeOrbScale()) {
        if (rewindOrbAnimations(layer, 4096) > 0) changed = true;
    }
    return changed;
}

bool VisualRepair::tick(PlayLayer* layer) {
    if (m_frames <= 0 || !layer) return false;
    --m_frames;
    ++m_ran;

    Sample before;
    this->sample(layer, before);

    bool changed = false;
    this->repair(layer, before, changed);

    if (changed && !m_repairedContainer) {
        m_repairedContainer = true;
        log::info("[StartPos Practice+] {}", summary(before, true));
    }
    return changed;
}
}
