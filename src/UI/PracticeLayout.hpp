#pragma once

namespace sp::layout {
    inline constexpr float width = 440.f;
    inline constexpr float height = 308.f;
    inline constexpr int rows = 3;
    inline constexpr float rowHeight = 40.f;
    inline constexpr float listTop = 232.f;
    inline constexpr float pageY = 96.f;
    inline constexpr float totalsY = 75.f;
    inline constexpr float actionsY = 49.f;
    inline constexpr float bottomY = 19.f;

    struct Rect { float x, y, w, h; };
    constexpr bool overlaps(Rect a, Rect b) {
        return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
    }
    // Separate, testable hit areas for navigation, actions, and run controls.
    inline constexpr Rect controls[] = {
        {145, 85, 28, 22}, {184, 85, 72, 22}, {267, 85, 28, 22},
        {27, 36, 106, 26}, {167, 36, 106, 26}, {307, 36, 106, 26},
        {16, 6, 70, 26}, {96, 6, 88, 26}, {202, 6, 102, 26}, {330, 6, 88, 26},
    };
}