#include "PracticePopup.hpp"

#include "../Mod.hpp"
#include "../Tracker.hpp"
#include "AutoSwitchPopup.hpp"
#include "PracticeLayout.hpp"
#include "../AutoSwitch.hpp"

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

    // Open on the page containing the active StartPos session (or the last
    // session of the current Run if none is active yet).
    const int active = Tracker::get().originalMode() ? Tracker::get().runNumber() - 1 : activeStartPosIndex();
    if (active >= 0) {
        m_page = active / ROWS;
    }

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

    auto& tracker        = Tracker::get();
    const bool original = autoswitch::inOriginal();
    const auto overview = original ? tracker.originalOverview() : std::vector<Session>{};
    auto const& sessions = original ? overview : tracker.sessions();
    const int count      = static_cast<int>(sessions.size());
    const int pages      = std::max(1, (count + ROWS - 1) / ROWS);
    m_page               = std::clamp(m_page, 0, pages - 1);
    const int active     = original ? tracker.runNumber() - 1 : activeStartPosIndex();
    const bool tracking  = trackingActive();
    const int run        = tracker.runNumber();
    const int maxRun     = tracker.maxRun();
    const int skip       = run - 1;

    /* ---------------- header ---------------- */
    auto headerStr = original ? fmt::format("ORIGINAL | From 0% | Target {}/{}", run, maxRun) : skip > 0
        ? fmt::format("Run {}/{} (skip {})  |  {} sessions  |  {}/{} done",
                      run, maxRun, skip, count, tracker.checkedCount(), count)
        : fmt::format("Run {}/{}  |  {} sessions  |  {}/{} done",
                      run, maxRun, count, tracker.checkedCount(), count);

    makeLabel(
        m_content, headerStr, "bigFont.fnt", 0.42f, { W / 2.f, H - 41.f }, W - 56.f
    )->setColor({ 150, 255, 160 });

    makeLabel(
        m_content,
        original ? "Read-only goals | Jump locked | Restart from 0% to change target"
            : !settings().enabled ? "Tracking is disabled in mod settings"
            : tracking ? "Tracking ON - finish all sessions or tap Next Run"
                       : "Tracking OFF - tick Track below to record stats",
        "goldFont.fnt", 0.38f, { W / 2.f, H - 56.f }, W - 56.f
    );

    /* ---------------- session rows ---------------- */
    for (int row = 0; row < ROWS; ++row) {
        const int index = m_page * ROWS + row;
        if (index >= count) break;

        auto const& session = sessions[index];
        const float y       = LIST_TOP - (row + 1) * ROW_H;
        const float midY    = y + ROW_H / 2.f;

        auto* bg = CCLayerColor::create(
            index == active ? ccc4(40, 110, 160, 115) : ccc4(0, 0, 0, row % 2 ? 50 : 85),
            W - 28.f, ROW_H - 3.f
        );
        bg->setPosition({ 14.f, y + 1.5f });
        m_content->addChild(bg);

        // completion checkbox
        if (!original) {
            auto* check = CCMenuItemToggler::createWithStandardSprites(
                this, menu_selector(PracticePopup::onToggle), 0.56f);
            check->setTag(index);
            check->toggle(session.checked);
            this->addItem(check, {31.f, midY});
        } else {
            makeLabel(m_content, session.checked ? "OK" : "-", "bigFont.fnt", 0.35f,
                      {31.f, midY}, 26.f)->setColor(session.checked ? ccc3(120,255,140) : ccc3(190,200,235));
        }

        // "Session 3   50% - 90%   (SP3->SP5)"
        makeLabel(
            m_content,
            fmt::format(
                "Session {}   {}   ({}){}",
                original ? session.endStartPos + 1 : session.startPosIndex + 1,
                percentRange(tracker.displayFrom(session), tracker.displayTo(session)),
                sessionLinkLabel(session),
                index == active ? "  [active]" : ""
            ),
            "bigFont.fnt", 0.37f, { 49.f, midY + 6.5f }, W - 49.f - 88.f, { 0.f, 0.5f }
        )->setColor(session.checked ? ccc3(120, 255, 140) : ccc3(255, 226, 122));

        // One short line, readable on Android: deaths, best fluke (+span) and time.
        const float fromPct = tracker.displayFrom(session);
        makeLabel(
            m_content,
            fmt::format("{} deaths   {}   {}", session.deaths,
                        hasFluke(session)
                            ? "fluke " + flukeText(fromPct, session.bestFluke) + " (" + pctText(flukeSpan(fromPct, session.bestFluke)) + ")"
                            : std::string("no fluke yet"),
                        formatTime(session.seconds)),
            "bigFont.fnt", 0.29f, { 49.f, midY - 7.5f }, W - 49.f - 88.f, { 0.f, 0.5f }
        )->setColor({ 200, 208, 240 });

        if (original) {
            auto* select = makeButton(index == active ? "Selected" : "Track", "GJ_button_02.png",
                                      0.55f, 66.f, 26.f, this, menu_selector(PracticePopup::onSelectTarget));
            select->setTag(index + 1);
            this->addItem(select, {W - 47.f, midY});
        } else if (settings().allowJump) {
            auto* jump = makeButton(
                "Jump", "GJ_button_01.png", 0.6f, 66.f, 24.f,
                this, menu_selector(PracticePopup::onJump)
            );
            jump->setTag(index);
            this->addItem(jump, { W - 47.f, midY });
        }
    }

    if (count == 0) {
        makeLabel(m_content, original ? "Open your clone and save its Profile first" : "No StartPos objects in this level", "bigFont.fnt", 0.45f,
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

    /* ---------------- footer: run + overall totals ---------------- */
    makeLabel(
        m_content,
        fmt::format(
            "Run {}: {} deaths, {}   |   All runs: {} deaths, {}",
            run, tracker.totalDeaths(), formatTime(tracker.totalSeconds()),
            tracker.allRunsDeaths(), formatTime(tracker.allRunsSeconds())
        ),
        "bigFont.fnt", 0.33f, { W / 2.f, layout::totalsY }, W - 40.f
    )->setColor({ 255, 226, 122 });

    /* ---------------- footer: Auto-jump | Profile | Send recap ---------------- */
    const bool autoJump = settings().autoJumpSession;
    const bool forward  = settings().autoJumpForward;
    auto* autoButton = makeButton(
            original ? "Jump locked" : !autoJump ? "Auto: Off" : (forward ? "Auto: 5->6" : "Auto: 10->9"),
            !autoJump ? "GJ_button_04.png" : (forward ? "GJ_button_02.png" : "GJ_button_01.png"),
            0.5f, 98.f, 22.f,
            this, menu_selector(PracticePopup::onAutoJump)
        );
    if (original) { autoButton->setEnabled(false); autoButton->setOpacity(130); }
    this->addItem(autoButton, {80.f, layout::actionsY});

    // Clone -> original level profiles (per level, with its own original ID).
    this->addItem(
        makeButton("Profile", "GJ_button_02.png", 0.5f, 84.f, 22.f,
                   this, menu_selector(PracticePopup::onProfile)),
        { 220.f, layout::actionsY }
    );

    this->addItem(
        makeButton("Send recap", "GJ_button_02.png", 0.5f, 100.f, 22.f,
                   this, menu_selector(PracticePopup::onRecap)),
        { 360.f, layout::actionsY }
    );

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
    if (!tracker.canPrevRun()) {
        prevRunBtn->setOpacity(110);
    }
    this->addItem(prevRunBtn, { 140.f, layout::bottomY });

    const bool hasNext = tracker.canNextRun();
    auto* nextRunBtn = makeButton(
        hasNext ? "Next Run" : "Final Run",
        hasNext ? "GJ_button_01.png" : "GJ_button_04.png",
        0.55f, 94.f, 23.f,
        this, menu_selector(PracticePopup::onNextRun)
    );
    if (!hasNext) {
        nextRunBtn->setOpacity(130);
    }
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
    if (autoswitch::inOriginal()) return;
    const int index = static_cast<CCNode*>(sender)->getTag();
    auto& tracker   = Tracker::get();
    if (index < 0 || index >= static_cast<int>(tracker.sessions().size())) return;

    const int prevRun = tracker.runNumber();
    const auto res = tracker.toggleChecked(index, settings().autoNextRun);
    tracker.save();

    if (res == AdvanceResult::AdvancedToNextRun) {
        syncTargetForCurrentRun();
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
    if (autoswitch::inOriginal()) return;
    const int index = static_cast<CCNode*>(sender)->getTag();
    if (jumpToStartPos(index)) {
        this->onClose(nullptr);
    } else {
        Notification::create("Could not jump to that StartPos")->show();
    }
}

void PracticePopup::onSelectTarget(CCObject* sender) {
    if (!autoswitch::inOriginal()) return;
    auto& tracker = Tracker::get();
    if (!tracker.selectRun(static_cast<CCNode*>(sender)->getTag())) return;
    tracker.save();
    autoswitch::saveOriginalRun(tracker.runNumber());
    Notification::create("Target selected. Restart from 0% to track it.", NotificationIcon::Info)->show();
    this->queueRebuild();
}

void PracticePopup::onPrevRun(CCObject*) {
    auto& tracker = Tracker::get();
    if (!tracker.prevRun()) {
        Notification::create("Already on Run 1")->show();
        return;
    }
    tracker.save();
    syncTargetForCurrentRun();
    m_page = 0;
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
    syncTargetForCurrentRun();
    m_page = 0;
    Notification::create(
        autoswitch::inOriginal() ? fmt::format("Target {}: restart from 0% to track it.", tracker.runNumber())
            : fmt::format("Run {} / {} (skipping {})", tracker.runNumber(), tracker.maxRun(), tracker.runNumber() - 1),
        NotificationIcon::Success
    )->show();
    this->queueRebuild();
}

void PracticePopup::onReset(CCObject*) {
    Tracker::get().resetStats();
    Tracker::get().save();
    if (autoswitch::inOriginal()) autoswitch::saveOriginalRun(1);
    m_page = 0;
    Notification::create("Reset to Run 1")->show();
    this->queueRebuild();
}

void PracticePopup::onRecap(CCObject*) {
    sendRecapNow();
}

void PracticePopup::onProfile(CCObject*) {
    AutoSwitchPopup::open();
}

void PracticePopup::onAutoJump(CCObject*) {
    if (autoswitch::inOriginal()) {
        Notification::create("Original mode is read-only. Jump and auto-jump are locked.")->show();
        return;
    }
    cycleAutoJumpMode();
    auto const& st = settings();
    Notification::create(
        !st.autoJumpSession ? "Auto-jump: Off"
            : (st.autoJumpForward ? "Auto-jump: Forward (5 -> 6 -> 7)"
                                  : "Auto-jump: Backward (10 -> 9 -> 8)"),
        NotificationIcon::Info
    )->show();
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
