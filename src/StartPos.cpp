#include "StartPos.hpp"
#include "RunReports.hpp"
#include <Geode/Geode.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace sp {

float estimatePercent(GJBaseGameLayer* layer, float x) {
    if (!layer) return 0.f;

    const float length = layer->m_levelLength;
    if (length <= 0.f) return 0.f;

    return std::clamp(x / length * 100.f, 0.f, 100.f);
}

std::vector<StartPosInfo> scanStartPoses(GJBaseGameLayer* layer) {
    std::vector<StartPosInfo> out;
    if (!layer || !layer->m_objects) return out;

    for (auto* obj : CCArrayExt<GameObject*>(layer->m_objects)) {
        auto* startPos = typeinfo_cast<StartPosObject*>(obj);
        if (!startPos) continue;

        StartPosInfo info;
        info.object  = startPos;
        info.x       = startPos->getPositionX();
        info.y       = startPos->getPositionY();
        info.percent = estimatePercent(layer, info.x);
        out.push_back(info);
    }

    // GD reads StartPos objects left to right, so keep ours in the same order.
    std::sort(out.begin(), out.end(), [](StartPosInfo const& a, StartPosInfo const& b) {
        return a.x < b.x;
    });

    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i].index = static_cast<int>(i);
    }
    return out;
}

std::string percentRange(float from, float to) {
    return pctText(from) + " - " + pctText(to);
}

std::string formatTime(double seconds) {
    if (seconds < 0.0) seconds = 0.0;
    const auto total = static_cast<long long>(seconds);
    const auto h = total / 3600;
    const auto m = (total / 60) % 60;
    const auto s = total % 60;

    if (h > 0) return fmt::format("{}h {:02}m", h, m);
    if (m > 0) return fmt::format("{}m {:02}s", m, s);
    return fmt::format("{}s", s);
}

std::string formatPercent(float percent) {
    return pctText(percent);
}
}
