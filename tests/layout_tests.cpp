// Menu layout: the popup controls must never overlap each other or the session
// rows, and the pause button must stay inside the screen on any aspect ratio.
// Pure arithmetic, so it runs without the SDK.
#include "UI/PracticeLayout.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

int main() {
    using namespace sp::layout;

    /* ---- every declared hit area is separate from the others ---- */
    constexpr int n = sizeof(controls) / sizeof(controls[0]);
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            if (overlaps(controls[i], controls[j])) {
                std::cerr << "FAIL controls " << i << " and " << j << " overlap\n";
                std::exit(1);
            }
            ++checks;
        }
    }

    /* ---- all controls stay inside the popup ---- */
    for (int i = 0; i < n; ++i) {
        CHECK(controls[i].x >= 0.f);
        CHECK(controls[i].y >= 0.f);
        CHECK(controls[i].x + controls[i].w <= width);
        CHECK(controls[i].y + controls[i].h <= height);
        CHECK(controls[i].w > 0.f && controls[i].h > 0.f);
    }

    /* ---- the page switcher sits on its own row, between the totals and the
            first session row ---- */
    {
        const Rect prev = rect(pagePrev), next = rect(pageNext), label = rect(pageLabel);
        CHECK(prev.x + prev.w <= label.x);
        CHECK(label.x + label.w <= next.x);
        CHECK(prev.y == next.y && prev.y == label.y);
        // Nothing from the footer may reach up into this row.
        for (int i = 3; i < n; ++i) CHECK(controls[i].y + controls[i].h < prev.y);
    }

    /* ---- the footer controls sit on one baseline, in reading order ---- */
    {
        const Box footer[] = { trackTick, trackLabel, prevRun, nextRun, recap, reset };
        for (int i = 0; i < 6; ++i) CHECK(footer[i].cy == bottomY);
        CHECK(rect(trackTick).x + rect(trackTick).w <= rect(trackLabel).x);
        CHECK(rect(trackLabel).x + rect(trackLabel).w <= rect(prevRun).x);
        CHECK(rect(prevRun).x + rect(prevRun).w <= rect(nextRun).x);
        CHECK(rect(nextRun).x + rect(nextRun).w <= rect(recap).x);
        CHECK(rect(recap).x + rect(recap).w <= rect(reset).x);
        // ...and the last one still keeps a margin from the frame.
        CHECK(rect(reset).x + rect(reset).w <= width - 8.f);
        CHECK(rect(trackTick).x >= 8.f);
    }

    /* ---- session rows stack downward without gaps or overlaps ---- */
    {
        for (int row = 0; row < rows; ++row) {
            const Rect band = rowBand(row);
            CHECK(band.h > 28.f);                       // still tall enough to read
            CHECK(band.x >= 4.f);
            CHECK(band.x + band.w <= width - 4.f);
            // The tick, the text and the Jump button all live inside the band.
            CHECK(tickCx - 11.f >= band.x);
            CHECK(textLeft >= band.x);
            CHECK(leftOfJump() <= band.x + band.w);
            CHECK(rowTextWidth > 200.f);
            if (row + 1 < rows) {
                const Rect below = rowBand(row + 1);
                CHECK(!overlaps(band, below));
                CHECK(band.y >= below.y + below.h);      // strictly above
            }
        }
    }

    /* ---- rows never touch the page row below them nor the header above ---- */
    {
        const float pageTop = rect(pageLabel).y + rect(pageLabel).h;
        const Rect last = rowBand(rows - 1);
        CHECK(last.y >= pageTop + 4.f);                 // clear of the page arrows
        CHECK(rowBand(0).y + rowBand(0).h <= height - 60.f);   // below the header
    }

    /* ---- the header text has room under the title ---- */
    CHECK(listTop < height - 60.f);
    CHECK(listTop > height - 110.f);
    CHECK(totalsY + 6.f < rect(pageLabel).y);

    /* ---- the pause button stays on screen at both edges ---- */
    // Mirrors Hooks.cpp: position = win.width - margin - width/2.
    struct Case { const char* name; float screen; float spriteWidth; };
    const std::vector<Case> screens = {
        {"16:9 phone 2400x1080", 2400.f, 210.f},
        {"4:3 tablet 2048x1536", 2048.f, 210.f},
        {"3:2 phone 1334x750",    1334.f, 210.f},
        {"narrow 1000x560",       1000.f, 210.f},
        {"tiny 800x480",           800.f, 210.f},
    };
    for (auto const& c : screens) {
        const float w = c.spriteWidth * pauseButtonScale;
        const float centre = c.screen - pauseMargin - w / 2.f;
        const float left = centre - w / 2.f;
        const float right = centre + w / 2.f;
        if (!(left >= 0.f && right <= c.screen)) {
            std::cerr << "FAIL pause button off screen: " << c.name << '\n';
            std::exit(1);
        }
        ++checks;
        // It must also clear the screen edge by the intended margin.
        if (!(right <= c.screen - pauseMargin + 0.01f)) {
            std::cerr << "FAIL pause button margin: " << c.name << '\n';
            std::exit(1);
        }
        ++checks;
    }

    std::cout << "PASS menu layout (" << checks << " checks)\n";
    return 0;
}
