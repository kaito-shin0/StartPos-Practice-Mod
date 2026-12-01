#pragma once

#include <string>
#include <vector>

class StartPosObject;
class GJBaseGameLayer;

namespace sp {
    /// One StartPosObject found in the level.
    struct StartPosInfo {
        int             index   = 0;
        float           x       = 0.f;
        float           y       = 0.f;
        float           percent = 0.f;  ///< estimated from x / level length
        StartPosObject* object  = nullptr;
    };

    /// Estimated completion percent for a level x coordinate, clamped to 0..100.
    float estimatePercent(GJBaseGameLayer* layer, float x);

    /// All StartPosObjects in the level, sorted left to right and indexed.
    std::vector<StartPosInfo> scanStartPoses(GJBaseGameLayer* layer);

    /// "10% - 50%"
    std::string percentRange(float from, float to);
    /// "45s", "1m 12s", "1h 02m"
    std::string formatTime(double seconds);
    /// "87%"
    std::string formatPercent(float percent);
}
