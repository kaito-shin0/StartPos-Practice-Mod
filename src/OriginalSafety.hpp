#pragma once

#include <cmath>

namespace sp {
    struct OriginalSignals {
        bool startPos = false;
        bool practice = false;
        bool testMode = false;
        bool ignoreDamage = false;
        bool replay = false;
        bool platformer = false;
    };

    inline bool assisted(OriginalSignals const& s) {
        return s.startPos || s.practice || s.testMode || s.ignoreDamage || s.replay;
    }

    // Read-only qualification, never an anti-cheat bypass. Once invalidated,
    // an attempt cannot become valid again merely by turning another mod off.
    struct OriginalSafety {
        bool observed = false;
        bool fromZero = false;
        bool tainted = false;

        bool observe(float percent, OriginalSignals const& signals) {
            if (!observed) {
                observed = true;
                fromZero = std::isfinite(percent) && percent >= 0.f && percent <= 0.5f;
            }
            tainted = tainted || assisted(signals);
            return fromZero && !tainted && !signals.platformer;
        }
    };
}