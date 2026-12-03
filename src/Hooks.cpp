// Hooks: PlayLayer (StartPos scanning, session tracking, auto-completion,
// goal indicator, overlay) and PauseLayer (the Practice+ button).
//
// v1.13: everything happens inside this StartPos level. A level with N StartPos
// has N+1 Runs; Run R walks the level in steps of R StartPos and its first
// session always starts at 0%. Nothing here opens or edits another level.

#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

#include "Discord.hpp"
#include "GoalIndicator.hpp"
#include "Mod.hpp"
#include "StartPos.hpp"
#include "Tracker.hpp"
#include "UI/PracticeLayout.hpp"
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
        bool        reachedGoal          = false; // passed the active session's end
        bool        completedThisAttempt = false;
        int         pendingStartPos = -1;   // session start to apply on respawn
        bool        hasPendingStartPos = false;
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

    sp::zero::AttemptSignals attemptSignals() {
        sp::zero::AttemptSignals signals;
        signals.spawnedAtStartPos = m_startPosObject != nullptr;
        signals.testMode     = m_isTestMode;
        signals.ignoreDamage = m_ignoreDamage || m_isIgnoreDamageEnabled;
        signals.replay       = m_useReplay;
        signals.platformer   = m_isPlatformer;
        signals.entryPercent = m_fields->entryPercent;
        return signals;
    }

    /// True when this respawn began exactly where the active session begins:
    /// at 0% for a Run's first session, or at that session's StartPos.
    bool atSessionStart() {
        auto const& tracker = sp::Tracker::get();
        auto const* session = tracker.activeSessionPtr();
        if (!session) return false;

        const bool startsAtZero = session->startPosIndex < 0;
        if (startsAtZero) return sp::zero::eligibleAttempt(this->attemptSignals(), true);

        // A later session is practised from its own StartPos, which GD only
        // applies in practice mode; require the exact object to be active.
        auto const& poses = tracker.startPoses();
        const int idx = session->startPosIndex;
        if (idx < 0 || idx >= static_cast<int>(poses.size())) return false;
        return m_startPosObject == poses[idx].object;
    }

    void observeAttempt() {
        if (!m_fields->entered || !sp::trackingActive() || !m_player1 ||
            m_player1->m_isDead || m_isPaused || m_fields->completedThisAttempt) return;
        auto& tracker = sp::Tracker::get();
        if (tracker.sessions().empty()) return;
        if (!this->atSessionStart()) return;

        const int index = tracker.activeSession() - 1;
        auto const& session = tracker.sessions()[index];
        if (m_fields->attempt.begin(tracker.epoch(), tracker.runNumber(), index, session.best))
            tracker.addAttempt(index, tracker.runNumber());
    }

    sp::Session const* attemptSession() {
        auto const& tracker = sp::Tracker::get();
        auto const& attempt = m_fields->attempt;
        if (!attempt.counted || attempt.epoch != tracker.epoch()) return nullptr;
        if (attempt.run != tracker.runNumber()) return nullptr;
        if (attempt.session < 0 || attempt.session >= static_cast<int>(tracker.sessions().size()))
            return nullptr;
        return &tracker.sessions()[attempt.session];
    }

    void finishTrackedAttempt(float percent, bool died = false) {
        if (!m_fields->entered) return;
        auto& tracker = sp::Tracker::get();
        auto& attempt = m_fields->attempt;
        if (!attempt.counted || attempt.epoch != tracker.epoch()) return;
        if (sp::trackingActive()) tracker.finishAttempt(attempt, percent, died);
        else attempt.finish();
    }

    /// Records the active session as reached, then advances if enabled.
    void handleTargetReached() {
        auto& tracker = sp::Tracker::get();
        const int oldRun = tracker.runNumber();
        const int oldSession = tracker.sessionNumber();
        const auto res = tracker.completeSession(sp::settings().autoNextRun);
        tracker.save();
        m_fields->advancedThisAttempt = true;

        switch (res) {
            case sp::AdvanceResult::SessionCompleted:
                Notification::create(
                    fmt::format("Run {} session {}/{} done!", oldRun, oldSession,
                                tracker.sessionCount()),
                    NotificationIcon::Success
                )->show();
                break;
            case sp::AdvanceResult::AdvancedToNextRun:
                Notification::create(
                    fmt::format("Run {} done! -> Run {}/{}", oldRun, tracker.runNumber(),
                                tracker.maxRun()),
                    NotificationIcon::Success
                )->show();
                break;
            case sp::AdvanceResult::AllRunsCompleted:
                Notification::create(
                    fmt::format("All {} Runs done! GG!", tracker.maxRun()),
                    NotificationIcon::Success
                )->show();
                break;
            default:
                break;
        }

        // Post the recap for the completed session, unless it was already sent.
        sp::discord::sendRunRecap(m_fields->loadedLevelKey);

        // Put the player at the start of the session that just became active,
        // so the ladder continues from where the new session says it begins.
        this->queueSessionStartMove(oldRun, res);
    }

    /// After a completed session, note that the next respawn should begin at the
    /// start of the session that just became active. The move is deferred to the
    /// respawn so the player can still carry on past the target for a fluke.
    void queueSessionStartMove(int previousRun, sp::AdvanceResult res) {
        if (res != sp::AdvanceResult::SessionCompleted &&
            res != sp::AdvanceResult::AdvancedToNextRun) return;

        auto const& tracker = sp::Tracker::get();
        auto const* next = tracker.activeSessionPtr();
        if (!next) return;

        // Switching StartPos resets the level, so it needs practice mode, where
        // GD applies StartPos objects at all.
        if (!sp::settings().allowJump || !sp::settings().autoNextRun) return;
        if (tracker.runNumber() < previousRun) return;

        m_fields->pendingStartPos = next->startPosIndex;
        m_fields->hasPendingStartPos = true;
    }

    /// Applies a queued session start on the next respawn. The new session is
    /// only counted once the player really starts there, so nothing phantom is
    /// ever recorded.
    void applyPendingSessionStart() {
        if (!m_fields->hasPendingStartPos) return;
        m_fields->hasPendingStartPos = false;

        if (!m_isPracticeMode || !m_level) return;
        const int wanted = m_fields->pendingStartPos;
        auto const& poses = sp::Tracker::get().startPoses();
        if (wanted >= static_cast<int>(poses.size())) return;
        StartPosObject* object = wanted >= 0 ? poses[wanted].object : nullptr;
        if (wanted >= 0 && object == nullptr) return;

        // Already standing where the new session begins.
        if (object == m_startPosObject) return;

        const int levelId = static_cast<int>(m_level->m_levelID);
        geode::Loader::get()->queueInMainThread([object, levelId]() {
            auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
            if (!layer || !layer->m_level) return;
            if (static_cast<int>(layer->m_level->m_levelID) != levelId) return;
            layer->switchToStartPos(object);
        });
    }

    /// Restarts the level at a StartPos with the song re-synced to it, so a jump
    /// from a late StartPos back to an early one does not play the wrong part of
    /// the track. Shared by the menu button and the automatic ladder advance.
    void switchToStartPos(StartPosObject* object) {
        this->setActiveStartPosObject(object);
        this->resetLevelFromStart();
        this->startMusic();
    }

    /// Shows the goal marker for the active session.
    void syncGoal() {
        auto const& st = sp::settings();
        auto& tracker  = sp::Tracker::get();

        sp::Session const* session = this->attemptSession();
        if (!session) session = tracker.activeSessionPtr();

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

        const int run        = tracker.runNumber();
        const int maxRun     = tracker.maxRun();
        const int sessionNo  = tracker.sessionNumber();
        const int sessionMax = tracker.sessionCount();

        if (m_fields->flukeTick++ % 6 == 0) {
            auto best = tracker.bestFluke();
            m_fields->flukeLine = best
                ? "BEST FLUKE " + upper(sp::flukeText(best->from, best->reached))
                  + " (" + sp::pctText(sp::flukeSpan(best->from, best->reached)) + ")"
                : std::string("BEST FLUKE --");
        }

        sp::Session const* session = this->attemptSession();
        if (!session) session = tracker.activeSessionPtr();

        std::string range = "--";
        std::string goal;
        int deaths = 0;
        double seconds = 0.0;
        if (session) {
            range = sp::pctText(tracker.displayFrom(*session)) + " -> "
                  + sp::pctText(tracker.displayTo(*session));
            goal = "S" + std::to_string(sessionNo) + "/" + std::to_string(sessionMax);
            deaths = session->deaths;
            seconds = session->seconds;
        }

        if (!this->atSessionStart() && sp::trackingActive()) {
            label->setString(fmt::format(
                "RUN {}/{}  S{}/{}\n{}\nStart where the session begins to record",
                run, maxRun, sessionNo, sessionMax, range
            ).c_str());
            m_fields->overlayText.clear();
        } else {
            const std::string text = fmt::format(
                "RUN {}/{}  S{}/{}  {}\nDEATHS {} | {}\n{}",
                run, maxRun, sessionNo, sessionMax, range,
                deaths, sp::formatTime(seconds), m_fields->flukeLine
            );
            if (text != m_fields->overlayText) {
                label->setString(text.c_str());
                m_fields->overlayText = text;
            }
        }

        const auto win   = CCDirector::get()->getWinSize();
        const bool top   = settings.overlayCorner.rfind("top", 0) == 0;
        const bool right = settings.overlayCorner.find("right") != std::string::npos;
        const float scale = std::clamp(settings.overlayScale, 0.5f, 2.f) * 0.5f;
        label->setScale(scale);

        const CCSize size = label->getContentSize();
        const float margin = 8.f;
        const float x = right ? win.width - size.width * scale / 2.f - margin
                              : size.width * scale / 2.f + margin;
        const float y = top ? win.height - size.height * scale / 2.f - margin - 26.f
                            : size.height * scale / 2.f + margin + 26.f;
        label->setPosition({ x, y });
        label->setAlignment(right ? kCCTextAlignmentRight : kCCTextAlignmentLeft);

        // Keep the overlay clear of the goal label.
        if (m_fields->goal && m_fields->goal->isVisible()) {
            auto* parent = label->getParent();
            if (parent) {
                const CCRect goalBox = m_fields->goal->worldBounds();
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

            auto const* observed = this->attemptSession();
            if (observed && !attempt.ended && !m_fields->reachedGoal) {
                const sp::Session s = *observed;
                const float px = m_player1->getPositionX();
                const bool reached = s.endStartPos >= 0 && s.toX > s.fromX + 1.f
                    ? px >= s.toX
                    : pct >= s.to;
                if (reached) {
                    m_fields->reachedGoal = true;
                    attempt.goalReached = true;
                    attempt.crossedTarget = true;
                    if (s.endStartPos >= 0) tracker.calibrate(s.toX, pct, s.to);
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
        auto const* session = this->attemptSession();
        if (!session) return;

        if (!m_fields->reachedGoal) {
            m_fields->reachedGoal = true;
            if (m_fields->goal) m_fields->goal->celebrate();
        }

        if (!sp::trackingActive()) return;
        if (!attempt.counted || attempt.ended || attempt.epoch != tracker.epoch()) return;
        // Only a session that ends the level is completed by finishing it.
        if (session->endStartPos >= 0) return;

        attempt.finishedLevel = true;
        attempt.goalReached = true;
        attempt.crossedTarget = true;
        tracker.trackAttempt(attempt, 100.f);
        if (!m_fields->advancedThisAttempt) this->handleTargetReached();
        this->finishTrackedAttempt(100.f);
        tracker.save();
        m_fields->flukeTick = 0;
        this->syncGoal();
        this->syncOverlay();
    }

    // Runs on every respawn (death, level completion replay, manual restart).
    void resetLevel() {
        if (m_fields->entered && m_fields->attempt.counted && !m_fields->attempt.ended) {
            this->finishTrackedAttempt(this->getCurrentPercent());
            sp::Tracker::get().save();
        }

        PlayLayer::resetLevel();

        // Measure where this respawn actually starts, so a mid-level respawn can
        // never be mistaken for the beginning of a session.
        m_fields->entryPercent = this->getCurrentPercent();
        m_fields->advancedThisAttempt  = false;
        m_fields->reachedGoal          = false;
        m_fields->completedThisAttempt = false;
        m_fields->attempt              = {};

        // Continue the ladder: if a session was just completed, this respawn
        // starts the next one from its own StartPos.
        this->applyPendingSessionStart();
    }
};

/* ------------------------------------------------------------------ */
/*  API used by PracticePopup                                          */
/* ------------------------------------------------------------------ */

bool sp::jumpToStartPos(int index) {
    auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
    if (!layer || !sp::settings().allowJump) return false;

    // GD only applies StartPos objects in practice mode; outside it the switch
    // would silently do nothing, so refuse and let the menu say why.
    if (!layer->m_isPracticeMode) {
        Notification::create("Enable practice mode to jump to a StartPos")->show();
        return false;
    }

    auto& tracker = sp::Tracker::get();
    // index < 0 means "from 0%", i.e. no active StartPos.
    StartPosObject* object = nullptr;
    if (index >= 0) {
        auto const& poses = tracker.startPoses();
        if (index >= static_cast<int>(poses.size())) return false;
        object = poses[index].object;
        if (!object) return false;
    }

    // Finish before switching so Jump cannot invent a fluke on the old attempt.
    layer->finishTrackedAttempt(layer->getCurrentPercent());
    tracker.save();

    // GD's own switch keeps the level, song and physics untouched.
    layer->switchToStartPos(object);
    return true;
}

int sp::activeSessionNumber() {
    return sp::Tracker::get().sessionNumber();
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
            const float buttonScale = sp::layout::pauseButtonScale;

            auto* menu = CCMenu::create();
            menu->setPosition({ 0.f, 0.f });
            menu->setID("practice-menu"_spr);

            auto* button = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Practice+", "goldFont.fnt", "GJ_button_01.png", buttonScale),
                this, menu_selector(SPPauseLayer::onOpenPractice)
            );
            // Single button, anchored to the right edge with a margin.
            const float width = button->getContentSize().width * buttonScale;
            button->setPosition({
                win.width - sp::layout::pauseMargin - width / 2.f,
                sp::layout::pauseButtonHeight,
            });
            menu->addChild(button);

            m_mainLayer->addChild(menu, 20);
        }

    }

    void onOpenPractice(CCObject*) {
        sp::PracticePopup::open();
    }
};
