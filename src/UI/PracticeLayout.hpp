#pragma once

namespace sp::layout {
    inline constexpr float width = 440.f;
    inline constexpr float height = 308.f;
    inline constexpr int rows = 3;
    inline constexpr float rowHeight = 37.f;
    inline constexpr float listTop = 224.f;
    inline constexpr float pageY = 98.f;
    inline constexpr float totalsY = 78.f;
    inline constexpr float bottomY = 20.f;

    /// Pause menu: one "Practice+" button, right-aligned with a margin.
    inline constexpr float pauseButtonScale = 0.7f;
    inline constexpr float pauseButtonHeight = 34.f;
    inline constexpr float pauseMargin = 10.f;

    struct Rect { float x, y, w, h; };
    constexpr bool overlaps(Rect a, Rect b) {
        return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
    }

    /// A control described by its centre and size, which is how buttons and
    /// sprites are actually placed.
    struct Box { float cx, cy, w, h; };
    constexpr Rect rect(Box b) { return { b.cx - b.w / 2.f, b.cy - b.h / 2.f, b.w, b.h }; }

    /* ---------------------------------------------------------------- */
    /*  Session list                                                     */
    /* ---------------------------------------------------------------- */
    inline constexpr float rowLeft       = 14.f;    // background left edge
    inline constexpr float rowBackground = 412.f;   // background width
    inline constexpr float tickCx        = 31.f;
    inline constexpr float textLeft      = 49.f;
    inline constexpr float jumpCx        = 393.f;
    inline constexpr float jumpW         = 66.f;
    inline constexpr float jumpMaxH      = 24.f;

    constexpr float rowTop(int index) { return listTop - (index + 1) * rowHeight; }
    constexpr float rowMid(int index) { return rowTop(index) + rowHeight / 2.f; }

    /// Vertical band each list row occupies, used by the layout test.
    constexpr Rect rowBand(int index) {
        return { rowLeft, rowTop(index) + 1.5f, rowBackground, rowHeight - 3.f };
    }

    /// Leftmost edge of the Jump button, so text can be checked against it.
    constexpr float leftOfJump() { return jumpCx - jumpW / 2.f; }

    /// Space a row's text may use before it would touch the Jump button.
    constexpr float rowTextWidth = (jumpCx - jumpW / 2.f - 8.f) - textLeft;

    /* ---------------------------------------------------------------- */
    /*  Page switcher                                                    */
    /* ---------------------------------------------------------------- */
    inline constexpr Box pagePrev   = { 158.f, pageY, 26.f, 22.f };
    inline constexpr Box pageNext   = { 282.f, pageY, 26.f, 22.f };
    inline constexpr Box pageLabel  = { 220.f, pageY, 64.f, 22.f };

    /* ---------------------------------------------------------------- */
    /*  Footer controls                                                  */
    /*                                                                   */
    /*   [x] Track  [Prev Run] [Next Run] [Recap] [Reset]                */
    /* ---------------------------------------------------------------- */
    inline constexpr Box trackTick  = { 30.f, bottomY, 22.f, 22.f };
    /// Drawn with a left anchor, so its box starts at the label's left edge.
    inline constexpr Box trackLabel = { 65.f, bottomY, 44.f, 16.f };
    inline constexpr Box prevRun    = { 132.f, bottomY, 80.f, 24.f };
    inline constexpr Box nextRun    = { 223.f, bottomY, 88.f, 24.f };
    inline constexpr Box recap      = { 300.f, bottomY, 62.f, 24.f };
    inline constexpr Box reset      = { 372.f, bottomY, 68.f, 24.f };

    // Separate, testable hit areas: page controls on the first row, footer on
    // the second, so nothing can ever sit on top of anything else.
    inline constexpr Rect controls[] = {
        rect(pagePrev), rect(pageNext), rect(pageLabel),
        rect(trackTick), rect(trackLabel),
        rect(prevRun), rect(nextRun), rect(recap), rect(reset),
    };
}
