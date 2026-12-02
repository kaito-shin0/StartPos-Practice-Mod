#include "PracticePopup.hpp"

#include "../Mod.hpp"
#include "../Tracker.hpp"
#include "../ZeroMode.hpp"
#include "PracticeLayout.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace sp {
namespace {
    constexpr float W = layout::width;
    constexpr float H = layout::height;
    constexpr int ROWS = layout::rows;
    constexpr float ROW_H = layout::rowHeight;
    constexpr float LIST_TOP = layout::listTop;

    /// Creates a label and shrinks it if it would exceed maxWidth.
    CCLabelBMFont* makeLabel(
        CCNode* parent, std::string const& text, const char* font, float scale,
        CCPoint const& position, float maxWidth, CCPoint const& anchor = { 0.5f, 0.5f }
    ) {
        auto* label = CCLabelBMFont::create(text.c_str(), font);
        const float width = label->getContentSize().width;
        if (width > 0.f && width * scale > maxWidth) {
            scale = maxWidth / width;
        }
        label->setScale(scale);
        label->setAnchorPoint(anchor);
        label->setPosition(position);
        parent->addChild(label);
        return label;
    }

    /// Creates a button whose sprite is guaranteed to fit inside maxWidth x maxHeight.
    CCMenuItemSpriteExtra* makeButton(
        const char* caption, const char* texture, float textScale,
        float maxWidth, float maxHeight,
        CCObject* target, SEL_MenuHandler callback
    ) {
        auto* spr = ButtonSprite::create(caption, "goldFont.fnt", texture, textScale);
        float scale = 1.f;
        const auto sz = spr->getContentSize();
        if (sz.width > 0.f && sz.width * scale > maxWidth) {
            scale = maxWidth / sz.width;
        }
        if (sz.height > 0.f && sz.height * scale > maxHeight) {
            scale = maxHeight / sz.height;
        }
        spr->setScale(scale);
        return CCMenuItemSpriteExtra::create(spr, target, callback);
    }
}

PracticePopup* PracticePopup::create() {
    auto ret = new PracticePopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

void PracticePopup::open() {
    if (auto* popup = PracticePopup::create()) {
        popup->show();
    }
}

bool PracticePopup::init() {
    if (!Popup::init(W, H, "GJ_square05.png")) {
        return false;
    }
    this->setTitle("StartPos Practice");
    const auto win = CCDirector::get()->getWinSize();
    m_mainLayer->setScale(std::min({1.f, (win.width - 24.f) / W, (win.height - 12.f) / H}));

    // Plain container at the popup's bottom-left corner (0..W x 0..H).
    m_content = CCNode::create();
    m_content->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(m_content, 5);

    // Open on the page containing the active Run.
    m_page = (Tracker::get().runNumber() - 1) / ROWS;

    this->rebuild();
    return true;
}

void PracticePopup::addItem(CCNode* item, CCPoint const& position) {
    item->setPosition(position);
    m_buttonMenu->addChild(item);
    m_items.push_back(item);
}

void PracticePopup::queueRebuild() {
    Loader::get()->queueInMainThread([self = Ref<PracticePopup>(this)] {
        if (self->getParent()) self->rebuild();
    });
}

void PracticePopup::rebuild() {
    m_content->removeAllChildren();
    for (auto* item : m_items) item->removeFromParent();
    m_items.clear();

    auto& tracker = Tracker::get();
    const int startPosCount = static_cast<int>(tracker.startPoses().size());
    const int total     = tracker.maxRun();
    const int count     = startPosCount > 0 ? total : 0;
    const int pages     = std::max(1, (count + ROWS - 1) / ROWS);
    m_page              = std::clamp(m_page, 0, pages - 1);
    const int run       = tracker.runNumber();
    const bool tracking = trackingActive();

    /* ---------------- header ---------------- */
    makeLabel(
        m_content,
        fmt::format("Run {}/{}  |  {} StartPos  |  from 0%", run, total, startPosCount),
        "bigFont.fnt", 0.42f, { W / 2.f, H - 41.f }, W - 56.f
    )->setColor({ 150, 255, 160 });

    makeLabel(
        m_content,
        !settings().enabled ? "Tracking is disabled in mod settings"
            : tracking ? "Start every Run from 0% - the target is marked on the bar"
                       : "Tracking OFF - tick Track below to record stats",
        "goldFont.fnt", 0.38f, { W / 2.f, H - 56.f }, W - 56.f
    );

    /* ---------------- Run rows ---------------- */
    for (int row = 0; row < ROWS; ++row) {
        const int index = m_page * ROWS + row;   // 0-based Run index
        if (index >= count) break;

        const int thisRun = index + 1;
        const int target  = zero::targetStartPosIndex(thisRun, startPosCount);
        const bool active = thisRun == run;

        const float y    = LIST_TOP - (row + 1) * ROW_H;
        const float midY = y + ROW_H / 2.f;

        auto* bg = CCLayerColor::create(
            active ? ccc4(40, 110, 160, 115) : ccc4(0, 0, 0, row % 2 ? 50 : 85),
            W - 28.f, ROW_H - 3.f
        );
        bg->setPosition({ 14.f, y + 1.5f });
        m_content->addChild(bg);

        // Per-Run stats: every Run has exactly one session.
        auto const& list = tracker.runs();
        bool checked = false;
        int deaths = 0;
        double seconds = 0.0;
        std::string flukeLine = "no fluke yet";
        if (thisRun == run && !tracker.sessions().empty()) {
            auto const& s = tracker.sessions()[0];
            checked = s.checked;
            deaths = s.deaths;
            seconds = s.seconds;
            if (hasFluke(s)) flukeLine = "fluke " + flukeText(0.f, s.bestFluke)
                                       + " (" + pctText(flukeSpan(0.f, s.bestFluke)) + ")";
        } else if (auto it = list.find(thisRun); it != list.end() && !it->second.empty()) {
            auto const& s = it->second[0];
            checked = s.checked;
            deaths = s.deaths;
            seconds = s.seconds;
            if (hasFluke(s)) flukeLine = "fluke " + flukeText(0.f, s.bestFluke)
                                       + " (" + pctText(flukeSpan(0.f, s.bestFluke)) + ")";
        }

        auto* check = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(PracticePopup::onToggle), 0.56f);
        check->setTag(thisRun);
        check->toggle(checked);
        this->addItem(check, {31.f, midY});

        makeLabel(
            m_content,
            zero::label(thisRun, startPosCount) + (active ? "   [current]" : ""),
            "bigFont.fnt", 0.37f, { 49.f, midY + 6.5f }, W - 49.f - 88.f, { 0.f, 0.5f }
        )->setColor(checked ? ccc3(120, 255, 140) : ccc3(255, 226, 122));

        makeLabel(
            m_content,
            fmt::format("{} deaths   {}   {}", deaths, flukeLine, formatTime(seconds)),
            "bigFont.fnt", 0.29f, { 49.f, midY - 7.5f }, W - 49.f - 88.f, { 0.f, 0.5f }
        )->setColor({ 200, 208, 240 });

        // Jump uses GD's own StartPos switch, so the target must exist.
        if (target >= 0 && settings().allowJump) {
            auto* jump = makeButton(
                "Jump", "GJ_button_01.png", 0.6f, 66.f, 24.f,
                this, menu_selector(PracticePopup::onJump)
            );
            jump->setTag(target);
            this->addItem(jump, { W - 47.f, midY });
        }
    }

    if (count == 0) {
        makeLabel(m_content, "No StartPos objects in this level", "bigFont.fnt", 0.45f,
                  { W / 2.f, H / 2.f + 10.f }, W - 60.f)->setColor({ 255, 130, 130 });
    }

    /* ---------------- footer: page switcher ---------------- */
    if (pages > 1) {
        auto* prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        prevSpr->setScale(0.42f);
        this->addItem(
            CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(PracticePopup::onPrevPage)),
            { W / 2.f - 62.f, layout::pageY }
        );

        auto* nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        nextSpr->setScale(0.42f);
        nextSpr->setFlipX(true);
        this->addItem(
            CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(PracticePopup::onNextPage)),
            { W / 2.f + 62.f, layout::pageY }
        );

        makeLabel(m_content, fmt::format("Page {}/{}", m_page + 1, pages), "bigFont.fnt",
                  0.36f, { W / 2.f, layout::pageY }, 72.f);
    }

    /* ---------------- footer: overall totals ---------------- */
    int done = 0;
    for (auto const& [r, list] : tracker.runs()) {
        if (!list.empty() && list[0].checked) ++done;
    }
    makeLabel(
        m_content,
        fmt::format(
            "{} / {} Runs done   |   {} deaths, {}",
            done, total, tracker.allRunsDeaths(), formatTime(tracker.allRunsSeconds())
        ),
        "bigFont.fnt", 0.33f, { W / 2.f, layout::totalsY }, W - 40.f
    )->setColor({ 255, 226, 122 });

    /* ---------------- footer: Track | Prev Run | Next Run | Reset ---------------- */
    auto* track = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(PracticePopup::onTrack), 0.48f
    );
    track->toggle(tracking);
    this->addItem(track, { 26.f, layout::bottomY });
    makeLabel(m_content, "Track", "bigFont.fnt", 0.33f, { 40.f, layout::bottomY }, 48.f, { 0.f, 0.5f });

    auto* prevRunBtn = makeButton(
        "Prev Run", "GJ_button_04.png", 0.52f, 80.f, 22.f,
        this, menu_selector(PracticePopup::onPrevRun)
    );
    if (!tracker.canPrevRun()) prevRunBtn->setOpacity(110);
    this->addItem(prevRunBtn, { 140.f, layout::bottomY });

    const bool hasNext = tracker.canNextRun();
    auto* nextRunBtn = makeButton(
        hasNext ? "Next Run" : "Final Run",
        hasNext ? "GJ_button_01.png" : "GJ_button_04.png",
        0.55f, 94.f, 23.f,
        this, menu_selector(PracticePopup::onNextRun)
    );
    if (!hasNext) nextRunBtn->setOpacity(130);
    this->addItem(nextRunBtn, { 253.f, layout::bottomY });

    auto* resetBtn = makeButton(
        "Reset", "GJ_button_06.png", 0.52f, 76.f, 22.f,
        this, menu_selector(PracticePopup::onReset)
    );
    this->addItem(resetBtn, { 374.f, layout::bottomY });
}

/* ------------------------------------------------------------------ */
/*  callbacks                                                          */
/* ------------------------------------------------------------------ */

void PracticePopup::onToggle(CCObject* sender) {
    const int thisRun = static_cast<CCNode*>(sender)->getTag();
    auto& tracker = Tracker::get();

    const int prevRun = tracker.runNumber();
    const auto res = tracker.toggleChecked(thisRun, settings().autoNextRun);
    tracker.save();

    if (res == AdvanceResult::AdvancedToNextRun) {
        m_page = 0;
        Notification::create(
            fmt::format("Run {} complete! -> Run {}", prevRun, tracker.runNumber()),
            NotificationIcon::Success
        )->show();
    } else if (res == AdvanceResult::AllRunsCompleted) {
        Notification::create(
            fmt::format("All {} Runs complete! GG!", tracker.maxRun()),
            NotificationIcon::Success
        )->show();
    }

    this->queueRebuild();
}

void PracticePopup::onTrack(CCObject*) {
    setSessionChoice(trackingActive() ? SessionChoice::Skipped : SessionChoice::Enabled);
    this->queueRebuild();
}

void PracticePopup::onJump(CCObject* sender) {
    const int index = static_cast<CCNode*>(sender)->getTag();
    if (jumpToStartPos(index)) {
        this->onClose(nullptr);
    } else {
        Notification::create("Could not jump to that StartPos")->show();
    }
}

void PracticePopup::onPrevRun(CCObject*) {
    auto& tracker = Tracker::get();
    if (!tracker.prevRun()) {
        Notification::create("Already on Run 1")->show();
        return;
    }
    tracker.save();
    m_page = std::max(0, (tracker.runNumber() - 1) / ROWS);
    Notification::create(
        fmt::format("Run {} / {}", tracker.runNumber(), tracker.maxRun()),
        NotificationIcon::Info
    )->show();
    this->queueRebuild();
}

void PracticePopup::onNextRun(CCObject*) {
    auto& tracker = Tracker::get();
    if (!tracker.nextRun()) {
        Notification::create(
            fmt::format("Already on the final Run ({}/{})", tracker.runNumber(), tracker.maxRun())
        )->show();
        return;
    }
    tracker.save();
    m_page = std::max(0, (tracker.runNumber() - 1) / ROWS);
    Notification::create(
        fmt::format("Run {} / {} - {}", tracker.runNumber(), tracker.maxRun(),
                    tracker.activeTargetIndex() >= 0 ? "from 0% to its StartPos" : "from 0% to 100%"),
        NotificationIcon::Success
    )->show();
    this->queueRebuild();
}

void PracticePopup::onReset(CCObject*) {
    Tracker::get().resetStats();
    Tracker::get().save();
    m_page = 0;
    Notification::create("Reset to Run 1")->show();
    this->queueRebuild();
}

void PracticePopup::onPrevPage(CCObject*) {
    m_page -= 1;
    this->queueRebuild();
}

void PracticePopup::onNextPage(CCObject*) {
    m_page += 1;
    this->queueRebuild();
}

void PracticePopup::onClose(CCObject* sender) {
    Tracker::get().save();
    Popup::onClose(sender);
}
}
