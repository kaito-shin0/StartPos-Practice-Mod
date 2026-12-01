#pragma once

#include <Geode/Geode.hpp>

#include <string>

namespace sp {
    /// The goal marker: a line across GD's progress bar at the end of the
    /// current session (e.g. 20% for Session 1 "10% - 20%"), a small pointer,
    /// and a label ("Goal!" by default) next to it.
    ///
    /// It is added as a sibling of the progress bar, one z-order above it, so
    /// it is always drawn on top of the bar and hides together with it.
    class GoalIndicator : public cocos2d::CCNode {
    public:
        static GoalIndicator* create();

        /// Applies the text / color settings. Cheap when nothing changed.
        /// defaultColor == true draws the label with the same untinted gold
        /// font as the info overlay; custom colors use a white font tinted
        /// with `color` so the chosen color shows exactly.
        void configure(std::string const& text, cocos2d::ccColor3B color, bool defaultColor);

        /// Places the marker at `percent` on the layer's progress bar.
        /// Returns false (and hides itself) when the bar is missing or hidden.
        bool sync(PlayLayer* layer, float percent);

        /// Short bounce when the player reaches the goal.
        void celebrate();

        /// World-space box of the label and pointer, or an empty rect.
        cocos2d::CCRect worldBounds();

    protected:
        bool init() override;
        void rebuildLabel();
        void redrawMarker(float barHalfHeight, bool labelBelow);

        cocos2d::CCDrawNode*    m_marker = nullptr;
        cocos2d::CCLabelBMFont* m_label  = nullptr;

        std::string        m_text;
        cocos2d::ccColor3B m_color        = cocos2d::ccc3(255, 200, 40);
        bool               m_defaultColor = true;
        bool               m_configured   = false;
        bool               m_dirtyMarker  = true;
        float              m_baseScale    = 0.42f;
        float              m_lastHalfH    = -1.f;
        bool               m_lastBelow    = true;
    };
}
