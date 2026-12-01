#pragma once

// Pure visual-repair policy. No Geode / cocos2d headers, so every rule below
// can be unit tested on the host without Geometry Dash (see tests/visual_tests.cpp).

#include <algorithm>
#include <cmath>
#include <string>

namespace sp::visual {
    /// Everything the repair pass measures on a freshly entered PlayLayer.
    /// Values are the *current* transforms, not what we want them to be.
    struct Sample {
        float container = 1.f;  ///< PlayLayer::m_objectLayer scale
        float scene     = 1.f;  ///< running CCScene scale
        float player    = 1.f;  ///< PlayerObject scale (1 normal, <1 mini)
        float trail     = 1.f;  ///< PlayerObject::m_waveTrail scale
        float orb       = 1.f;  ///< scale of a sampled orb (last one seen)
        float orbBase   = 1.f;  ///< GameObject::m_baseScale of that same orb
        int   orbs      = 0;    ///< how many orbs were sampled
        bool  paused    = false;///< layer or its scheduler arrived paused
    };

    inline bool usable(float v) { return std::isfinite(v) && v > 0.f; }

    inline bool near(float a, float b, float tolerance) {
        if (!std::isfinite(a) || !std::isfinite(b)) return false;
        const float reference = std::max(1.f, std::fabs(b));
        return std::fabs(a - b) <= tolerance * reference;
    }

    /// A container (object layer / scene) must be exactly 1.0. Anything else
    /// multiplies every child, which is what makes orbs and trails look small.
    inline bool containerBroken(float v) {
        return !usable(v) || !near(v, 1.f, 0.01f);
    }

    /// The bug signature: a value sitting at half of its authored reference
    /// while not being at the reference itself. Deliberately narrow so levels
    /// that scale objects on purpose (0.8, 1.4, ...) are never touched.
    inline bool halved(float v, float reference) {
        if (!usable(v) || !usable(reference)) return false;
        return near(v, reference * 0.5f, 0.08f) && !near(v, reference, 0.02f);
    }

    inline float containerFix(float v) {
        return containerBroken(v) ? 1.f : v;
    }

    /// Wave trail thickness always follows the player. If the trail disagrees
    /// with the player, the trail is the thing that is wrong (mini players keep
    /// a matching, smaller trail).
    inline bool trailBroken(float trail, float player) {
        return usable(trail) && usable(player) && !near(trail, player, 0.05f);
    }

    inline float trailFix(float trail, float player) {
        if (!usable(trail)) return usable(player) ? player : 1.f;
        return trailBroken(trail, player) ? player : trail;
    }

    /// Only repaired when *both* the container is healthy (otherwise the
    /// container pass already explains the shrink) and the orb itself is halved.
    inline bool orbBroken(Sample const& s, float orbScale, float orbBase) {
        if (!usable(orbScale) || !usable(orbBase)) return false;
        if (containerBroken(s.container)) return false;
        return halved(orbScale, orbBase);
    }

    inline std::string summary(Sample const& s, bool changed) {
        std::string out = changed ? "Visuals restored" : "Visuals OK";
        out += " (layer " + std::to_string(s.container) +
               ", scene " + std::to_string(s.scene) +
               ", player " + std::to_string(s.player) +
               ", trail " + std::to_string(s.trail);
        if (s.orbs > 0) out += ", orbs " + std::to_string(s.orbs);
        out += ")";
        return out;
    }
}
