// Hooks: PlayLayer (StartPos scanning, from-0% Run tracking, auto-completion,
// auto-restart, goal indicator, overlay) and PauseLayer (Practice+ button and
// the one-time "StartPos detected" prompt).
//
// v1.13: the "linked original" mode is gone. Every Run is played from 0%
// inside this StartPos level; nothing here ever switches levels, edits the
// original level, or touches the level's authored objects.

#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

#include "GoalIndicator.hpp"
#include "Mod.hpp"
#include "StartPos.hpp"
#include "Tracker.hpp"
#include "UI/PracticePopup.hpp"
#include "ZeroMode.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

using namespace geode::prelude;

namespace {
    std::string upper(std::string text) {
        for (auto& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return text;
    }

    /// Saves the active attempt when a PlayLayer is torn down.
    void saveOnDestroy(std::string const& levelKey, sp::AttemptState& attempt, float percent) {
        if (!sp::settings().enabled) return;
        auto& tracker = sp::Tracker::get();
        if (!tracker.belongsTo(levelKey) || !tracker.hasStartPos()) return;

        if (attempt.counted && !attempt.ended && attempt.epoch == tracker.epoch()) {
            if (sp::trackingActive()) tracker.finishAttempt(attempt, percent, false);
            else attempt.finish();
        }
        tracker.save();
    }
}

/* ------------------------------------------------------------------ */
/*  PlayLayer                                                          */
/* ------------------------------------------------------------------ */

class $modify(SPPlayLayer, PlayLayer) {
    struct Fields {
        bool        entered      = false;
        int         rescanTicks  = 0;
        float       entryPercent = 0.f;    // percent shown right after respawn
        bool        advancedThisAttempt  = false;
        bool        reachedGoal          = false; // passed this Run's target
        bool        completedThisAttempt = false;
        std::string loadedLevelKey;
        float           lastPercent = 0.f;     // last percent seen while playing
        unsigned        flukeTick   = 0;
        std::string     flukeLine   = "BEST FLUKE --";
        sp::AttemptState attempt;
        Ref<CCLabelBMFont>     overlay;
        std::string            overlayText;
        Ref<sp::GoalIndicator> goal;

        ~Fields() {
            if (entered) {
                saveOnDestroy(loadedLevelKey, attempt, lastPercent);
            }
        }
    };

    /// Detects StartPos objects and starts tracking. Never edits the level.
    void ensureLevel(bool rescanNow = false) {
        auto& tracker = sp::Tracker::get();
        if (!m_fields->entered) {
            m_fields->entered = true;
            m_fields->loadedLevelKey = sp::levelKey(m_level);
            tracker.load(m_fields->loadedLevelKey,
                         m_level ? m_level->m_levelName : "",
                         m_level ? static_cast<int>(m_level->m_levelID) : 0);
            tracker.setStartPoses(sp::scanStartPoses(this));
            sp::setSessionChoice(sp::SessionChoice::Unanswered);
            tracker.save();

            m_fields->entryPercent = 0.f;
            m_fields->advancedThisAttempt = false;
            m_fields->reachedGoal = false;
            return;
        }
        if (!tracker.hasStartPos() && (rescanNow || ++m_fields->rescanTicks >= 120)) {
            m_fields->rescanTicks = 0;
            auto poses = sp::scanStartPoses(this);
            if (!poses.empty()) {
                tracker.setStartPoses(poses);
                tracker.save();
            }
        }
    }

    /// True when this respawn really is a from-0% start of the level: no
    /// StartPos, no assist, and the bar is at (or essentially at) 0%.
    bool fromZeroEligible() {
        sp::zero::AttemptSignals signals;
        signals.spawnedAtStartPos = m_startPosObject != nullptr;
        signals.testMode     = m_isTestMode;
        signals.ignoreDamage = m_ignoreDamage || m_isIgnoreDamageEnabled;
        signals.replay       = m_useReplay;
        signals.platformer   = m_isPlatformer;
        signals.entryPercent = m_fields->entryPercent;
        return sp::zero::eligibleFromZero(signals);
    }

    void observeAttempt() {
        if (!m_fields->entered || !sp::trackingActive() || !m_player1 ||
            m_player1->m_isDead || m_isPaused || m_fields->completedThisAttempt) return;
        auto& tracker = sp::Tracker::get();
        if (tracker.sessions().empty()) return;
        if (!this->fromZeroEligible()) return;

        auto const& session = tracker.sessions()[0];
        if (m_fields->attempt.begin(tracker.epoch(), tracker.runNumber(), 0, session.best))
            tracker.addAttempt(0, tracker.runNumber());
    }

    sp::Session const* attemptSession() {
        auto const& tracker = sp::Tracker::get();
        auto const& attempt = m_fields->attempt;
        if (!attempt.counted || attempt.epoch != tracker.epoch()) return nullptr;
        if (attempt.run != tracker.runNumber()) return nullptr;
        return tracker.sessions().empty() ? nullptr : &tracker.sessions()[0];
    }

    void finishTrackedAttempt(float percent, bool died = false) {
        if (!m_fields->entered) return;
        auto& tracker = sp::Tracker::get();
        auto& attempt = m_fields->attempt;
        if (!attempt.counted || attempt.epoch != tracker.epoch()) return;
        if (sp::trackingActive()) tracker.finishAttempt(attempt, percent, died);
        else attempt.finish();
    }

    /// Records this Run's target as reached, then auto-advances if enabled.
    void handleTargetReached() {
        auto& tracker = sp::Tracker::get();
        const int oldRun = tracker.runNumber();
        const auto res = tracker.completeTarget(sp::settings().autoNextRun);
        tracker.save();
        m_fields->advancedThisAttempt = true;

        if (res == sp::AdvanceResult::AdvancedToNextRun) {
            Notification::create(
                fmt::format("Run {} done! -> Run {}/{}", oldRun, tracker.runNumber(), tracker.maxRun()),
                NotificationIcon::Success
            )->show();
        } else if (res == sp::AdvanceResult::AllRunsCompleted) {
            Notification::create(
                fmt::format("All {} Runs done! GG!", tracker.maxRun()),
                NotificationIcon::Success
            )->show();
        } else {
            Notification::create(
                fmt::format("Run {} target reached!", oldRun),
                NotificationIcon::Success
            )->show();
        }
    }

    /// Shows the goal marker on the progress bar for the active Run.
    void syncGoal() {
        auto const& st = sp::settings();
        auto& tracker  = sp::Tracker::get();

        sp::Session const* session = nullptr;
        if (auto const* observed = attemptSession()) session = observed;
        else if (!tracker.sessions().empty()) session = &tracker.sessions()[0];

        const bool want = st.enabled && st.showGoal && sp::trackingActive() && !m_isPlatformer
                          && session;
        if (!want) {
            if (m_fields->goal) m_fields->goal->setVisible(false);
            return;
        }

        if (!m_fields->goal) {
            m_fields->goal = sp::GoalIndicator::create();
        }
        m_fields->goal->configure(st.goalText, st.goalColor, st.goalColorIsDefault);
        m_fields->goal->sync(this, tracker.displayTo(*session));
    }

    void syncOverlay() {
        auto const& settings = sp::settings();
        auto& tracker        = sp::Tracker::get();

        if (!m_fields->overlay) {
            m_fields->overlay = CCLabelBMFont::create("", "goldFont.fnt");
            m_fields->overlay->setZOrder(1000);
        }
        CCLabelBMFont* label = m_fields->overlay;

        if (!label->getParent()) {
            if (m_uiLayer) m_uiLayer->addChild(label);
            else this->addChild(label);
            m_fields->overlayText.clear();
        }

        const bool visible = settings.showOverlay && tracker.hasStartPos() && sp::trackingActive();
        label->setVisible(visible);
        if (!visible) return;

        const int run     = tracker.runNumber();
        const int maxRun  = tracker.maxRun();
        const int target  = tracker.activeTargetIndex();
        std::string text;

        if (m_fields->flukeTick++ % 6 == 0) {
            auto best = tracker.bestFluke();
            m_fields->flukeLine = best
                ? "BEST FLUKE " + upper(sp::flukeText(best->from, best->reached))
                  + " (" + sp::pctText(sp::flukeSpan(best->from, best->reached)) + ")"
                : std::string("BEST FLUKE --");
        }

        const auto& session = tracker.sessions().empty() ? sp::Session{} : tracker.sessions()[0];
        const std::string goal = target >= 0
            ? "SP" + std::to_string(target + 1) + " (" + sp::pctText(tracker.displayTo(session)) + ")"
            : std::string("100%");

        if (!this->fromZeroEligible() && sp::trackingActive()) {
            text = fmt::format(
                "RUN {}/{}  0% -> {}\nStart from 0% to record this Run\n{}",
                run, maxRun, goal, m_fields->flukeLine
            );
        } else {
            text = fmt::format(
                "RUN {}/{}  0% -> {}\nDEATHS {} | {}\n{}",
                run, maxRun, goal,
                session.deaths, sp::formatTime(session.seconds), m_fields->flukeLine
            );
        }

        if (text != m_fields->overlayText) {
            label->setString(text.c_str());
            m_fields->overlayText = std::move(text);
        }

        const auto win   = CCDirector::get()->getWinSize();
        const bool top   = settings.overlayCorner.rfind("top", 0) == 0;
        const bool right = settings.overlayCorner.find("right") != std::string::npos;
        const float maxScale = (win.width - 20.f) / std::max(1.f, label->getContentSize().width);
        label->setScale(std::min(0.42f * settings.overlayScale, maxScale));
        label->setAnchorPoint({ right ? 1.f : 0.f, top ? 1.f : 0.f });
        label->setPosition({ right ? win.width - 10.f : 10.f, top ? win.height - 10.f : 10.f });
        label->setAlignment(right ? kCCTextAlignmentRight : kCCTextAlignmentLeft);

        // Keep the overlay clear of the goal label under the progress bar.
        if (top && m_fields->goal && m_fields->goal->isVisible()) {
            const CCRect goalBox = m_fields->goal->worldBounds();
            auto* parent = label->getParent();
            if (goalBox.size.width > 0.f && parent) {
                const CCRect box = label->boundingBox();
                const CCPoint a  = parent->convertToWorldSpace(box.origin);
                const CCPoint b  = parent->convertToWorldSpace({ box.getMaxX(), box.getMaxY() });
                const CCRect overlayBox(
                    std::min(a.x, b.x), std::min(a.y, b.y), std::abs(b.x - a.x), std::abs(b.y - a.y)
                );
                if (overlayBox.intersectsRect(goalBox)) {
                    const float topWorld = goalBox.getMinY() - 3.f;
                    label->setPositionY(parent->convertToNodeSpace({ 0.f, topWorld }).y);
                }
            }
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        if (!sp::settings().enabled) {
            if (m_fields->goal) m_fields->goal->setVisible(false);
            if (m_fields->overlay) m_fields->overlay->setVisible(false);
            return;
        }

        this->ensureLevel();
        this->observeAttempt();

        auto& tracker   = sp::Tracker::get();
        const float pct = this->getCurrentPercent();
        m_fields->lastPercent = pct;
        const bool alive = m_player1 && !m_player1->m_isDead;

        if (alive && !m_isPaused) {
            auto& attempt = m_fields->attempt;
            if (sp::trackingActive() && attempt.counted && !attempt.ended &&
                attempt.epoch == tracker.epoch() && !m_fields->completedThisAttempt) {
                tracker.trackAttempt(attempt, pct, dt);
            }

            auto const* observed = attemptSession();
            if (observed && !attempt.ended && !m_fields->reachedGoal && observed->endStartPos >= 0) {
                const sp::Session s = *observed;
                const float px = m_player1->getPositionX();
                const bool reached = s.toX > s.fromX + 1.f ? px >= s.toX : pct >= s.to;
                if (reached) {
                    m_fields->reachedGoal = true;
                    attempt.goalReached = true;
                    tracker.calibrate(s.toX, pct, s.to);
                    if (sp::trackingActive()) tracker.trackAttempt(attempt, pct);
                    if (m_fields->goal) m_fields->goal->celebrate();
                    if (sp::trackingActive() && !m_fields->advancedThisAttempt && attempt.counted) {
                        this->handleTargetReached();
                    } else {
                        tracker.save();
                    }
                }
            }
        }

        this->syncGoal();
        this->syncOverlay();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (!m_fields->entered && m_level && sp::settings().enabled) this->ensureLevel();
        this->observeAttempt();
        const bool wasDead = m_player1 && m_player1->m_isDead;
        const float beforeDeath = this->getCurrentPercent();
        PlayLayer::destroyPlayer(player, object);
        const bool isDead = m_player1 && m_player1->m_isDead;

        if (!wasDead && isDead && sp::trackingActive()) {
            auto& tracker = sp::Tracker::get();
            this->finishTrackedAttempt(beforeDeath, true);
            tracker.save();
        }
    }

    void levelComplete() {
        this->observeAttempt();
        m_fields->completedThisAttempt = true;
        PlayLayer::levelComplete();
        if (!sp::settings().enabled) return;

        auto& tracker = sp::Tracker::get();
        auto& attempt = m_fields->attempt;
        if (!attemptSession()) return;

        // Reaching 100% completes the final Run.
        if (!m_fields->reachedGoal) {
            m_fields->reachedGoal = true;
            if (m_fields->goal) m_fields->goal->celebrate();
        }

        if (!sp::trackingActive()) return;
        if (!attempt.counted || attempt.ended || attempt.epoch != tracker.epoch()) return;

        attempt.finishedLevel = true;
        attempt.goalReached = true;
        tracker.trackAttempt(attempt, 100.f);
        if (!m_fields->advancedThisAttempt) this->handleTargetReached();
        this->finishTrackedAttempt(100.f);
        tracker.save();
        // Force immediate HUD update so the new 100% fluke appears right away.
        m_fields->flukeTick = 0;
        this->syncGoal();
        this->syncOverlay();
    }

    // Runs on every respawn (death, level completion replay, manual restart).
    // The mod only ever preserves/re-applies a StartPos that the player chose
    // with GD's own switcher; it never switches StartPos on its own.
    void resetLevel() {
        if (m_fields->entered && m_fields->attempt.counted && !m_fields->attempt.ended) {
            this->finishTrackedAttempt(this->getCurrentPercent());
            sp::Tracker::get().save();
        }

        PlayLayer::resetLevel();

        // Measure where this respawn actually starts. A from-0% attempt is only
        // recorded when the player really is at the start of the level; GD's own
        // practice StartPos respawns report their percentage here and are left
        // untracked, so they can never be saved as a 0% run.
        m_fields->entryPercent = this->getCurrentPercent();
        m_fields->advancedThisAttempt  = false;
        m_fields->reachedGoal          = false;
        m_fields->completedThisAttempt = false;
        m_fields->attempt              = {};
    }
};

/* ------------------------------------------------------------------ */
/*  API used by PracticePopup                                          */
/* ------------------------------------------------------------------ */

bool sp::jumpToStartPos(int index) {
    auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
    if (!layer || !sp::settings().allowJump) return false;

    auto& tracker = sp::Tracker::get();
    auto const& poses = tracker.startPoses();
    if (index < 0 || index >= static_cast<int>(poses.size())) return false;
    auto* object = poses[index].object;
    if (!object) return false;

    // Finish before switching so Jump cannot invent a fluke on the old attempt.
    layer->finishTrackedAttempt(layer->getCurrentPercent());
    tracker.save();

    // GD's own switch keeps the level, song and physics untouched.
    layer->switchToStartPosObject(object);
    return true;
}

int sp::activeStartPosIndex() {
    return sp::Tracker::get().activeTargetIndex();
}

int sp::rawStartPosNumber() {
    auto* layer = PlayLayer::get();
    if (!layer) return 0;
    return sp::Tracker::get().startPosNumber(layer->m_startPosObject);
}

/* ------------------------------------------------------------------ */
/*  PauseLayer                                                         */
/* ------------------------------------------------------------------ */

class $modify(SPPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (!sp::settings().enabled) return;

        auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
        if (!layer) return;

        layer->ensureLevel(true);

        auto& tracker = sp::Tracker::get();
        if (!tracker.hasStartPos()) return;
        tracker.save();

        // ---- "Practice+" button ----
        if (m_mainLayer) {
            const auto win = CCDirector::get()->getWinSize();
            const float buttonScale = 0.7f;

            auto* menu = CCMenu::create();
            menu->setPosition({ 0.f, 0.f });
            menu->setID("practice-menu"_spr);

            auto* button = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Practice+", "goldFont.fnt", "GJ_button_01.png", buttonScale),
                this, menu_selector(SPPauseLayer::onOpenPractice)
            );
            // Single button now: anchored to the right edge with a margin, so
            // there is nothing left to overlap.
            const float width = button->getContentSize().width * buttonScale;
            button->setPosition({ win.width - 10.f - width / 2.f, 34.f });
            menu->addChild(button);

            m_mainLayer->addChild(menu, 20);
        }

        // ---- one-time "StartPos detected" prompt ----
        if (sp::settings().askOnPause && sp::sessionChoice() == sp::SessionChoice::Unanswered) {
            geode::createQuickPopup(
                "StartPos Practice",
                fmt::format(
                    "Detected <cg>{}</c> StartPos object(s).\n"
                    "Track runs from <cy>0%</c> to each StartPos ({} Runs)?",
                    tracker.startPoses().size(), tracker.maxRun()
                ),
                "Skip", "Enable",
                [](FLAlertLayer*, bool enable) {
                    sp::setSessionChoice(enable ? sp::SessionChoice::Enabled
                                                : sp::SessionChoice::Skipped);
                    if (enable) sp::PracticePopup::open();
                }
            );
        }
    }

    void onOpenPractice(CCObject*) {
        sp::PracticePopup::open();
    }
};
