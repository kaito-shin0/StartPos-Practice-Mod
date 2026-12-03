#include "PracticePopup.hpp"

#include "../Discord.hpp"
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

    // Open on the page containing the active session.
    m_page = (Tracker::get().activeSession() - 1) / ROWS;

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
    if (startPosCount <= 0) {
        makeLabel(m_content, "No StartPos objects in this level", "bigFont.fnt", 0.45f,
                  { W / 2.f, H / 2.f + 10.f }, W - 60.f)->setColor({ 255, 130, 130 });
        return;
    }

    const int run        = tracker.runNumber();
    const int totalRuns  = tracker.maxRun();
    const int sessionNo  = tracker.sessionNumber();
    const int sessionMax = tracker.sessionCount();
    const int pages      = std::max(1, (sessionMax + ROWS - 1) / ROWS);
    m_page               = std::clamp(m_page, 0, pages - 1);
    const bool tracking  = trackingActive();

    /* ---------------- header ---------------- */
    makeLabel(
        m_content,
        fmt::format("Run {}/{}  |  step {}  |  session {}/{}",
                    run, totalRuns, zero::runStep(run, startPosCount), sessionNo, sessionMax),
        "bigFont.fnt", 0.42f, { W / 2.f, H - 40.f }, W - 56.f
    )->setColor({ 150, 255, 160 });

    makeLabel(
        m_content,
        !settings().enabled ? "Tracking is disabled in mod settings"
            : tracking ? "Every session starts where its StartPos is - Run 1 starts at 0%"
                       : "Tracking OFF - tick Track below to record stats",
        "goldFont.fnt", 0.36f, { W / 2.f, H - 56.f }, W - 56.f
    );

    /* ---------------- session rows ---------------- */
    auto const& sessions = tracker.sessions();
    for (int row = 0; row < ROWS; ++row) {
        const int index = m_page * ROWS + row;      // 0-based session index
        if (index >= static_cast<int>(sessions.size())) break;

        const int sessionNoThis = index + 1;
        const auto& s = sessions[index];
        const bool active = sessionNoThis == sessionNo;

        const auto band = layout::rowBand(row);
        const float midY = layout::rowMid(row);

        auto* bg = CCLayerColor::create(
            active ? ccc4(40, 110, 160, 115) : ccc4(0, 0, 0, row % 2 ? 50 : 85),
            band.w, band.h
        );
        bg->setPosition({ band.x, band.y });
        m_content->addChild(bg);

        auto* check = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(PracticePopup::onToggle), 0.56f);
        check->setTag(sessionNoThis);
        check->toggle(s.checked);
        this->addItem(check, { layout::tickCx, midY });

        const std::string range = pctText(tracker.displayFrom(s)) + " -> "
                                + pctText(tracker.displayTo(s));

        makeLabel(
            m_content,
            fmt::format("Session {}  {}", sessionNoThis, range) + (active ? "   [current]" : ""),
            "bigFont.fnt", 0.37f, { layout::textLeft, midY + 6.5f },
            layout::rowTextWidth, { 0.f, 0.5f }
        )->setColor(s.checked ? ccc3(120, 255, 140) : ccc3(255, 226, 122));

        std::string stats = fmt::format("{} deaths   {}", s.deaths, formatTime(s.seconds));
        if (hasFluke(s)) {
            stats = fmt::format("{} deaths   fluke {} ({})   {}",
                                s.deaths, flukeText(s.from, s.bestFluke),
                                pctText(flukeSpan(s.from, s.bestFluke)), formatTime(s.seconds));
        }
        makeLabel(
            m_content, stats, "bigFont.fnt", 0.28f,
            { layout::textLeft, midY - 7.5f }, layout::rowTextWidth, { 0.f, 0.5f }
        )->setColor({ 200, 208, 240 });

        // Jump needs the session's own StartPos; the 0% sessions have none.
        if (settings().allowJump && s.startPosIndex >= 0) {
            auto* jump = makeButton(
                "Jump", "GJ_button_01.png", 0.6f,
                layout::jumpW, layout::jumpMaxH,
                this, menu_selector(PracticePopup::onJump)
            );
            jump->setTag(s.startPosIndex);
            this->addItem(jump, { layout::jumpCx, midY });
        } else if (settings().allowJump) {
            auto* fromZero = makeButton(
                "0%", "GJ_button_05.png", 0.6f,
                layout::jumpW, layout::jumpMaxH,
                this, menu_selector(PracticePopup::onJump)
            );
            fromZero->setTag(-1);                 // -1 = restart at the level start
            this->addItem(fromZero, { layout::jumpCx, midY });
        }
    }

    /* ---------------- footer: page switcher ---------------- */
    if (pages > 1) {
        auto* prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        prevSpr->setScale(0.42f);
        this->addItem(
            CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(PracticePopup::onPrevPage)),
            { layout::pagePrev.cx, layout::pagePrev.cy }
        );

        auto* nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        nextSpr->setScale(0.42f);
        nextSpr->setFlipX(true);
        this->addItem(
            CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(PracticePopup::onNextPage)),
            { layout::pageNext.cx, layout::pageNext.cy }
        );

        makeLabel(m_content, fmt::format("Page {}/{}", m_page + 1, pages), "bigFont.fnt",
                  0.36f, { layout::pageLabel.cx, layout::pageLabel.cy }, layout::pageLabel.w);
    }

    /* ---------------- footer: overall totals ---------------- */
    int done = 0;
    for (auto const& [r, list] : tracker.runs()) {
        (void)r;
        for (auto const& s : list) done += s.checked ? 1 : 0;
    }
    makeLabel(
        m_content,
        fmt::format(
            "{} done   |   {} deaths, {}",
            done, tracker.allRunsDeaths(), formatTime(tracker.allRunsSeconds())
        ),
        "bigFont.fnt", 0.33f, { W / 2.f, layout::totalsY }, W - 40.f
    )->setColor({ 255, 226, 122 });

    /* ---------------- footer: Track | Prev Run | Next Run | Recap | Reset ------- */
    auto* track = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(PracticePopup::onTrack), 0.48f
    );
    track->toggle(tracking);
    this->addItem(track, { layout::trackTick.cx, layout::trackTick.cy });
    makeLabel(m_content, "Track", "bigFont.fnt", 0.33f,
              { layout::trackLabel.cx - layout::trackLabel.w / 2.f, layout::trackLabel.cy },
              layout::trackLabel.w, { 0.f, 0.5f });

    auto const tracked = tracker.canPrevRun();
    auto* prevRunBtn = makeButton(
        "Prev Run", "GJ_button_04.png", 0.52f, layout::prevRun.w, layout::prevRun.h,
        this, menu_selector(PracticePopup::onPrevRun)
    );
    if (!tracked) prevRunBtn->setOpacity(110);
    this->addItem(prevRunBtn, { layout::prevRun.cx, layout::prevRun.cy });

    const bool hasNext = tracker.canNextRun();
    auto* nextRunBtn = makeButton(
        hasNext ? "Next Run" : "Final Run",
        hasNext ? "GJ_button_01.png" : "GJ_button_04.png",
        0.55f, layout::nextRun.w, layout::nextRun.h,
        this, menu_selector(PracticePopup::onNextRun)
    );
    if (!hasNext) nextRunBtn->setOpacity(130);
    this->addItem(nextRunBtn, { layout::nextRun.cx, layout::nextRun.cy });

    auto* recapBtn = makeButton(
        "Recap", "GJ_button_02.png", 0.52f, layout::recap.w, layout::recap.h,
        this, menu_selector(PracticePopup::onRecap)
    );
    this->addItem(recapBtn, { layout::recap.cx, layout::recap.cy });

    auto* resetBtn = makeButton(
        "Reset", "GJ_button_06.png", 0.52f, layout::reset.w, layout::reset.h,
        this, menu_selector(PracticePopup::onReset)
    );
    this->addItem(resetBtn, { layout::reset.cx, layout::reset.cy });
}

/* ------------------------------------------------------------------ */
/*  callbacks                                                          */
/* ------------------------------------------------------------------ */

void PracticePopup::onToggle(CCObject* sender) {
    const int session = static_cast<CCNode*>(sender)->getTag();
    auto& tracker = Tracker::get();

    const int prevRun = tracker.runNumber();
    const int prevSession = tracker.sessionNumber();
    const auto res = tracker.toggleChecked(tracker.runNumber(), session, settings().autoNextRun);
    tracker.save();

    switch (res) {
        case AdvanceResult::SessionCompleted:
            if (tracker.runNumber() != prevRun || tracker.sessionNumber() != prevSession) {
                Notification::create(
                    fmt::format("Session {} done! -> {}/{}", prevSession,
                                tracker.sessionNumber(), tracker.sessionCount()),
                    NotificationIcon::Success
                )->show();
            }
            break;
        case AdvanceResult::AdvancedToNextRun:
            m_page = 0;
            Notification::create(
                fmt::format("Run {} complete! -> Run {}", prevRun, tracker.runNumber()),
                NotificationIcon::Success
            )->show();
            break;
        case AdvanceResult::AllRunsCompleted:
            Notification::create(
                fmt::format("All {} Runs complete! GG!", tracker.maxRun()),
                NotificationIcon::Success
            )->show();
            break;
        default:
            break;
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
        if (!PlayLayer::get() || !PlayLayer::get()->m_isPracticeMode) {
            Notification::create("Enable practice mode to jump to a StartPos")->show();
        } else {
            Notification::create("Could not jump to that StartPos")->show();
        }
    }
}

void PracticePopup::onPrevRun(CCObject*) {
    auto& tracker = Tracker::get();
    if (!tracker.prevRun()) {
        Notification::create("Already on Run 1")->show();
        return;
    }
    tracker.save();
    m_page = 0;
    Notification::create(
        fmt::format("Run {} / {} - {}", tracker.runNumber(), tracker.maxRun(),
                    zero::label(tracker.runNumber(), static_cast<int>(tracker.startPoses().size()))),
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
    m_page = 0;
    Notification::create(
        fmt::format("Run {} / {} - {}", tracker.runNumber(), tracker.maxRun(),
                    zero::label(tracker.runNumber(), static_cast<int>(tracker.startPoses().size()))),
        NotificationIcon::Success
    )->show();
    this->queueRebuild();
}

void PracticePopup::onRecap(CCObject*) {
    if (!settings().discordEnabled) {
        Notification::create("Enable Discord recaps in mod settings first")->show();
        return;
    }
    if (discord::sendRunRecap(Tracker::get().levelKey(), true)) {
        Notification::create("Discord recap queued")->show();
    }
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
