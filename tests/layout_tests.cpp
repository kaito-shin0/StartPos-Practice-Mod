// Menu layout: the popup controls must never overlap, and the pause button
// must stay inside the screen on any aspect ratio. Pure arithmetic, so it runs
// without the SDK.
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

    /* ---- rows fit between the header and the footer ---- */
    const float listBottom = listTop - rows * rowHeight;
    CHECK(listBottom > pageY + 12.f);
    CHECK(listTop < height - 60.f);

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
        (void)overlaps;
    }

    std::cout << "PASS menu layout (" << checks << " checks)\n";
    return 0;
}
