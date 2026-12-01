#pragma once

#include "VisualPolicy.hpp"

class PlayLayer;
class GameObject;

namespace sp::visual {
    /// Why this exists
    /// ---------------
    /// Entering the original from the StartPos copy builds the new scene while
    /// the old one is still fading out. Objects and the player that receive
    /// their layout in that window inherit the transition's half transform, so
    /// orbs render at ~0.5x, never start their pulse (their base scale is wrong
    /// when the pulse is armed) and the wave trail is built at the same wrong
    /// size. Nothing in GD re-applies those values later, so the level stays
    /// broken until it is re-entered.
    ///
    /// This class only *restores* the values GD itself would have set. It never
    /// changes positions, physics, hitboxes, object data or level progress.
    class VisualRepair {
    public:
        /// Call once on the first update of a PlayLayer that was entered by a
        /// level switch (not on normal menu entries). Runs a bounded number of
        /// frames so orbs spawned in batches are all covered.
        void arm();

        /// True while the pass still has frames left to run.
        bool active() const { return m_frames > 0; }

        /// One repair frame. `settled` is false during the level fade in.
        /// Returns true when this frame changed something worth logging.
        bool tick(PlayLayer* layer);

        /// Frames already run (for the log / toast).
        int frames() const { return m_ran; }

    private:
        void sample(PlayLayer* layer, Sample& out);
        bool repair(PlayLayer* layer, Sample const& s, bool& changed);

        int  m_frames = 0;   ///< frames left to run
        int  m_ran    = 0;   ///< frames already run
        bool m_repairedContainer = false;
    };

    /// Restarts the pulse of orbs whose base scale was wrong at creation time.
    /// GD's own orb animation is driven by the object's base scale, so an orb
    /// created with a bad base never pulses again, no matter what its current
    /// scale is. Returns how many orbs were rewound.
    int rewindOrbAnimations(PlayLayer* layer, int maxObjects);

    /// Number of orbs in the layer (capped scan, main thread only).
    int countOrbs(PlayLayer* layer, int maxObjects, float* firstScale, float* firstBase);
}
