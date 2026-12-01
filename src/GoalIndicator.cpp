#include "GoalIndicator.hpp"

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace sp {
namespace {
    constexpr int   BOUNCE_TAG      = 0x60A1;
    constexpr float MAX_LABEL_WIDTH = 110.f;   // label never gets wider than this
    constexpr float POINTER_GAP     = 9.5f;    // distance from the bar edge to the label

    bool visibleInWorld(CCNode* node) {
        for (auto* n = node; n; n = n->getParent()) {
            if (!n->isVisible()) return false;
        }
        return true;
    }

    /// Limits the label to 24 bytes without cutting a UTF-8 character in half.
    std::string clampText(std::string text) {
        constexpr std::size_t MAX_BYTES = 24;
        if (text.size() <= MAX_BYTES) return text;
        text.resize(MAX_BYTES);

        std::size_t lead = text.size();
        while (lead > 0 && (static_cast<unsigned char>(text[lead - 1]) & 0xC0) == 0x80) --lead;
        if (lead > 0) {
            const auto c          = static_cast<unsigned char>(text[lead - 1]);
            const std::size_t need = (c & 0x80) == 0 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
            const std::size_t have = text.size() - (lead - 1);
            if (have < need) text.resize(lead - 1);
        }
        return text;
    }
}

GoalIndicator* GoalIndicator::create() {
    auto ret = new GoalIndicator();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool GoalIndicator::init() {
    if (!CCNode::init()) return false;

    this->setID("goal-indicator"_spr);
    this->setVisible(false);

    m_marker = CCDrawNode::create();
    this->addChild(m_marker, 1);
    return true;
}

void GoalIndicator::configure(std::string const& text, ccColor3B color, bool defaultColor) {
    auto clamped = clampText(text);

    const bool colorChanged = color.r != m_color.r || color.g != m_color.g || color.b != m_color.b
                              || defaultColor != m_defaultColor;
    const bool textChanged  = clamped != m_text;
    if (m_configured && !colorChanged && !textChanged) return;

    m_text         = std::move(clamped);
    m_color        = color;
    m_defaultColor = defaultColor;
    m_configured   = true;
    m_dirtyMarker  = true;
    this->rebuildLabel();
}

void GoalIndicator::rebuildLabel() {
    if (m_label) {
        m_label->removeFromParent();
        m_label = nullptr;
    }
    if (m_text.empty()) return;  // empty text = marker only

    // Default: the untinted goldFont, exactly like the info overlay.
    // Custom color: the white bigFont, tinted, so the color is shown as picked.
    m_label = CCLabelBMFont::create(m_text.c_str(), m_defaultColor ? "goldFont.fnt" : "bigFont.fnt");
    if (!m_defaultColor) m_label->setColor(m_color);

    m_baseScale = m_defaultColor ? 0.42f : 0.36f;
    const float width = m_label->getContentSize().width;
    if (width > 0.f && width * m_baseScale > MAX_LABEL_WIDTH) {
        m_baseScale = MAX_LABEL_WIDTH / width;
    }
    m_label->setScale(m_baseScale);
    this->addChild(m_label, 2);
}

void GoalIndicator::redrawMarker(float h, bool below) {
    m_marker->clear();

    const ccColor4F fill = ccc4FFromccc3B(m_color);
    const ccColor4F dark = { 0.f, 0.f, 0.f, 0.85f };

    // Line across the bar (dark outline first, then the color).
    m_marker->drawSegment({ 0.f, -h - 2.f }, { 0.f, h + 1.5f }, 1.6f, dark);
    m_marker->drawSegment({ 0.f, -h - 2.f }, { 0.f, h + 1.5f }, 0.9f, fill);

    // Small pointer on the label's side, pointing at the bar.
    // Vertices are counter-clockwise in both cases.
    const float tip  = h + 2.5f;
    const float base = h + 8.5f;
    if (below) {
        CCPoint tri[3] = { { 0.f, -tip }, { -4.5f, -base }, { 4.5f, -base } };
        m_marker->drawPolygon(tri, 3, fill, 0.8f, dark);
    } else {
        CCPoint tri[3] = { { 0.f, tip }, { 4.5f, base }, { -4.5f, base } };
        m_marker->drawPolygon(tri, 3, fill, 0.8f, dark);
    }

    m_lastHalfH   = h;
    m_lastBelow   = below;
    m_dirtyMarker = false;
}

bool GoalIndicator::sync(PlayLayer* layer, float percent) {
    CCSprite* bar = layer ? layer->m_progressBar : nullptr;
    CCNode* parent = bar ? bar->getParent() : nullptr;
    if (!bar || !parent || !visibleInWorld(bar)) {
        this->setVisible(false);
        return false;
    }

    // Live next to the bar, one z-order above it, so we're drawn on top.
    const int z = bar->getZOrder() + 1;
    if (this->getParent() != parent) {
        this->removeFromParentAndCleanup(false);
        parent->addChild(this, z);
    } else if (this->getZOrder() != z) {
        parent->reorderChild(this, z);
    }

    // The bar's rectangle in world space.
    const CCSize size = bar->getContentSize();
    const CCPoint p0  = bar->convertToWorldSpace({ 0.f, 0.f });
    const CCPoint p1  = bar->convertToWorldSpace({ size.width, size.height });
    const float left   = std::min(p0.x, p1.x);
    const float right  = std::max(p0.x, p1.x);
    const float bottom = std::min(p0.y, p1.y);
    const float top    = std::max(p0.y, p1.y);
    if (right - left < 4.f) {
        this->setVisible(false);
        return false;
    }

    // Where the green fill starts and how wide it is at 100%. GD keeps the
    // full width in m_progressWidth; fall back to the bar if that looks off.
    float fillLeft  = left + (right - left) * 0.01f;
    float fillWidth = (right - left) * 0.98f;
    if (CCSprite* fill = layer->m_progressFill; fill && layer->m_progressWidth > 0.f) {
        const CCPoint f0 = fill->convertToWorldSpace({ 0.f, 0.f });
        const CCPoint f1 = fill->convertToWorldSpace({ layer->m_progressWidth, 0.f });
        const float w    = f1.x - f0.x;
        if (w > (right - left) * 0.5f && w <= (right - left) * 1.05f
            && f0.x >= left - 2.f && f0.x < right) {
            fillLeft  = f0.x;
            fillWidth = w;
        }
    }

    const float goalX = std::clamp(
        fillLeft + fillWidth * std::clamp(percent, 0.f, 100.f) / 100.f, left, right
    );
    const float midY  = (top + bottom) / 2.f;
    const float halfH = (top - bottom) / 2.f;

    // Cancel the parent's scale so our local units are world units.
    const CCPoint o = parent->convertToWorldSpace({ 0.f, 0.f });
    const CCPoint u = parent->convertToWorldSpace({ 1.f, 0.f });
    const float parentScale = std::max(0.01f, std::hypot(u.x - o.x, u.y - o.y));
    this->setScale(1.f / parentScale);
    this->setPosition(parent->convertToNodeSpace({ goalX, midY }));

    // Label below the bar unless there is room above it (GD's bar sits at
    // the very top of the screen, so normally it goes below).
    const CCSize win = CCDirector::get()->getWinSize();
    float labelW = 0.f;
    float labelH = 0.f;
    if (m_label) {
        labelW = m_label->getContentSize().width * m_baseScale;
        labelH = m_label->getContentSize().height * m_baseScale;
    }
    const bool below = (win.height - top) < labelH + POINTER_GAP + 4.f;

    if (m_dirtyMarker || std::abs(halfH - m_lastHalfH) > 0.25f || below != m_lastBelow) {
        this->redrawMarker(halfH, below);
    }

    if (m_label) {
        // Keep the label on screen near the ends of the bar (e.g. at 100%).
        float shift = 0.f;
        const float half = labelW / 2.f;
        if (goalX - half < 4.f) shift = 4.f - (goalX - half);
        else if (goalX + half > win.width - 4.f) shift = (win.width - 4.f) - (goalX + half);

        m_label->setAnchorPoint({ 0.5f, below ? 1.f : 0.f });
        m_label->setPosition({ shift, below ? -(halfH + POINTER_GAP) : (halfH + POINTER_GAP) });
    }

    this->setVisible(true);
    return true;
}

void GoalIndicator::celebrate() {
    if (!m_label) return;

    m_label->stopActionByTag(BOUNCE_TAG);
    m_label->setScale(m_baseScale);

    auto* bounce = CCSequence::create(
        CCEaseOut::create(CCScaleTo::create(0.09f, m_baseScale * 1.35f), 2.f),
        CCEaseIn::create(CCScaleTo::create(0.16f, m_baseScale), 2.f),
        nullptr
    );
    bounce->setTag(BOUNCE_TAG);
    m_label->runAction(bounce);
}

CCRect GoalIndicator::worldBounds() {
    if (!this->isVisible() || !this->getParent()) return CCRect(0.f, 0.f, 0.f, 0.f);

    // The label (at its resting scale) plus the pointer up to the bar.
    CCRect box;
    if (m_label) {
        const CCSize sz = m_label->getContentSize();
        const float w   = sz.width * m_baseScale;
        const float h   = sz.height * m_baseScale;
        const CCPoint p = m_label->getPosition();
        const float y0  = m_lastBelow ? p.y - h : p.y;
        box = CCRect(p.x - w / 2.f, y0, w, h);
    } else {
        box = CCRect(-5.f, m_lastBelow ? -(m_lastHalfH + POINTER_GAP) : m_lastHalfH, 10.f, POINTER_GAP);
    }

    const CCPoint a = this->convertToWorldSpace(box.origin);
    const CCPoint b = this->convertToWorldSpace({ box.getMaxX(), box.getMaxY() });
    return CCRect(std::min(a.x, b.x), std::min(a.y, b.y), std::abs(b.x - a.x), std::abs(b.y - a.y));
}
}
