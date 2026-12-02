#pragma once

namespace sp::layout {
    inline constexpr float width = 440.f;
    inline constexpr float height = 308.f;
    inline constexpr int rows = 3;
    inline constexpr float rowHeight = 40.f;
    inline constexpr float listTop = 232.f;
    inline constexpr float pageY = 96.f;
    inline constexpr float totalsY = 75.f;
    inline constexpr float bottomY = 19.f;

    /// Pause menu: one "Practice+" button, right-aligned with a margin.
    inline constexpr float pauseButtonScale = 0.7f;
    inline constexpr float pauseButtonHeight = 34.f;
    inline constexpr float pauseMargin = 10.f;

    struct Rect { float x, y, w, h; };
    constexpr bool overlaps(Rect a, Rect b) {
        return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
    }
    // Separate, testable hit areas for the page switcher and the Run controls.
    inline constexpr Rect controls[] = {
        {146, 85, 30, 22}, {196, 85, 48, 22}, {264, 85, 30, 22},
        {10, 6, 62, 26}, {100, 6, 80, 26}, {206, 6, 94, 26}, {336, 6, 76, 26},
    };
}
