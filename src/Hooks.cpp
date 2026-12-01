// Hooks: PlayLayer (scanning, run/session tracking, auto-completion, auto-jump,
// music-synced StartPos switching, goal indicator, overlay) and PauseLayer
// (Practice+ button, one-time prompt, and post-Jump music sync on resume).

#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

#include "GoalIndicator.hpp"
#include "DiscordWebhook.hpp"
#include "Mod.hpp"
#include "StartPos.hpp"
#include "Tracker.hpp"
#include "UI/PracticePopup.hpp"
#include "WebhookPolicy.hpp"
#include "AutoSwitch.hpp"
#include "OriginalSafety.hpp"
#include "VisualRepair.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

using namespace geode::prelude;

namespace {
    std::string upper(std::string text) {
        for (auto& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return text;
    }

    /// Saves the active attempt and flushes any pending gameplay Run completion
    /// when a PlayLayer is torn down. Full all-runs recaps are sent manually via
    /// the "Send recap" button in the Practice+ menu.
    void saveOnDestroy(std::string const& levelKey, sp::AttemptState& attempt, float percent) {
        if (!sp::settings().enabled) return;
        auto& tracker = sp::Tracker::get();
        if (!tracker.belongsTo(levelKey) || !tracker.hasStartPos()) return;

        if (attempt.counted && !attempt.ended && attempt.epoch == tracker.epoch()) {
            if (sp::trackingActive()) tracker.finishAttempt(attempt, percent, false);
            else {
                attempt.finish();
                tracker.flushPendingCompletions(attempt.run);
            }
        }
        tracker.flushPendingCompletions();
        tracker.save();
    }
}

/* ------------------------------------------------------------------ */
/*  PlayLayer                                                          */
/* ------------------------------------------------------------------ */

class $modify(SPPlayLayer, PlayLayer) {
    struct Fields {
        bool               entered              = false;
        int                rescanTicks          = 0;
        StartPosObject*    target               = nullptr; // StartPos kept across deaths/completion
        StartPosObject*    lastApplied          = nullptr; // StartPos active after last reset
        StartPosObject*    pendingAutoJumpTarget = nullptr; // queued next session StartPos for next respawn
        int                pendingAutoJumpSessNum = 0;
        std::string        pendingAutoJumpRange;
        bool               switchingStartPos    = false;   // re-entrancy guard inside resetLevelFromStart
        bool               jumpedWhilePaused    = false;   // re-sync music when PauseLayer resumes
        float              spawnX               = 0.f;     // player X right after respawn
        bool               advancedThisAttempt  = false;
        bool               reachedGoal          = false;   // passed the goal this attempt
        bool               completedThisAttempt = false;
        bool               autoSwitchTriggered = false;
        sp::OriginalSafety originalSafety;
        sp::visual::VisualRepair visuals; // one-shot restore after a level switch
        bool               switchedEntry = false; // arrived here from another level
        bool               safetyWarned = false;
        std::string        loadedLevelKey;
        float              lastPercent          = 0.f;     // last percent seen while playing
        unsigned           flukeTick            = 0;
        std::string        flukeLine            = "BEST FLUKE --";
        sp::AttemptState   attempt;
        Ref<CCLabelBMFont>     overlay;
        std::string            overlayText;
        Ref<sp::GoalIndicator> goal;

        ~Fields() {
            if (entered) {
                saveOnDestroy(loadedLevelKey, attempt, lastPercent);
            }
        }
    };

    /// Switches to `object` and forces GD to recalculate song/speed triggers from
    /// 0% up to `object` (`resetLevelFromStart()`) and seek FMOD music to `object`
    /// (`startMusic()`), preventing music desync when jumping between StartPos.
    void switchToStartPosAndSyncMusic(StartPosObject* object) {
        if (!object || this->originalLocked()) return;
        const bool wasPaused = m_isPaused;
        m_fields->switchingStartPos = true;
        m_fields->target            = object;
        m_fields->lastApplied       = object;

        if (m_isPracticeMode) {
            this->removeAllCheckpoints();
        }

        this->setActiveStartPosObject(object);
        this->resetLevelFromStart();
        this->updateVisibility(0.f);
        this->updateCamera(0.f);
        this->updateTestModeLabel();
        this->startMusic();

        if (wasPaused) {
            m_isPaused = true;
            this->pauseAudio();
            m_fields->jumpedWhilePaused = true;
        }

        m_fields->switchingStartPos    = false;
        m_fields->switchedEntry        = false;
        m_fields->lastApplied          = m_startPosObject;
        m_fields->spawnX               = m_player1 ? m_player1->getPositionX() : 0.f;
        m_fields->advancedThisAttempt  = false;
        m_fields->reachedGoal          = false;
        m_fields->attempt              = {};
        m_fields->completedThisAttempt = false;
    }

    /// If the current StartPos (or target) is skipped in the newly active Run,
    /// point m_fields->target at the appropriate session of the active Run so
    /// the next respawn starts on a valid session.
    void clampTargetIfSkipped() {
        if (this->originalLocked()) return;
        auto& tracker        = sp::Tracker::get();
        auto const& sessions = tracker.sessions();
        auto const& poses    = tracker.startPoses();
        if (sessions.empty() || poses.empty()) return;

        StartPosObject* checkObj = m_fields->target ? m_fields->target : m_startPosObject;
        if (!checkObj) return;

        if (tracker.sessionForStartPos(checkObj) < 0) {
            const auto& pick = sp::settings().autoJumpForward ? sessions.front() : sessions.back();
            const int fallbackPoseIdx = pick.startPosIndex;
            if (fallbackPoseIdx >= 0 && fallbackPoseIdx < static_cast<int>(poses.size())) {
                m_fields->target      = poses[fallbackPoseIdx].object;
                m_fields->lastApplied = m_startPosObject;
            }
        }
    }

    bool originalLocked() {
        return sp::autoswitch::isOriginalLevel(m_level);
    }

    bool originalAttemptAllowed() {
        if (!this->originalLocked()) return true;
        if (m_fields->attempt.counted && m_fields->attempt.epoch != sp::Tracker::get().epoch()) {
            // Resetting tracker stats mid-run must not turn the remaining tail
            // of that attempt into a newly recorded "from 0%" attempt.
            m_fields->originalSafety = {};
        }
        sp::OriginalSignals flags;
        flags.startPos = m_startPosObject != nullptr;
        flags.practice = m_isPracticeMode;
        flags.testMode = m_isTestMode;
        flags.ignoreDamage = m_ignoreDamage || m_isIgnoreDamageEnabled;
        flags.replay = m_useReplay;
        flags.platformer = m_isPlatformer;
        const bool allowed = m_fields->originalSafety.observe(this->getCurrentPercent(), flags);
        if (!allowed && m_fields->attempt.counted) m_fields->attempt.finish();
        if (m_fields->originalSafety.tainted) {
            // Native test-mode guard, never cleared by this mod to make a score
            // eligible. This cannot detect all third-party cheats or promise bans away.
            m_isTestMode = true;
            if (!m_fields->safetyWarned) {
                m_fields->safetyWarned = true;
                Notification::create("Original guard: assisted attempt not tracked.", NotificationIcon::Warning)->show();
            }
        }
        return allowed;
    }

    void captureCloneCheckpoints() {
        if (this->originalLocked()) return;
        auto points = sp::Tracker::get().startPoses();
        for (auto& p : points) p.percent = sp::Tracker::get().exactPercentAt(p.x, p.percent);
        sp::autoswitch::captureClone(points);
    }

    void ensureLevel(bool rescanNow = false) {
        auto& tracker = sp::Tracker::get();
        if (!m_fields->entered) {
            m_fields->entered = true;
            m_fields->switchedEntry = sp::autoswitch::consumeSwitchedEntry();
            sp::autoswitch::onLevelEnter(m_level);
            // Entering through a level switch is the only case that needs the
            // visual repair pass; normal entries are left completely alone.
            if (m_fields->switchedEntry) m_fields->visuals.arm();
            const bool original = this->originalLocked();
            m_fields->loadedLevelKey = original ? sp::autoswitch::currentTrackingKey() : sp::levelKey(m_level);
            tracker.load(m_fields->loadedLevelKey, m_level ? m_level->m_levelName : "",
                         m_level ? static_cast<int>(m_level->m_levelID) : 0);
            if (original) {
                auto* p = sp::autoswitch::activeProfile();
                tracker.setOriginalTargets(p ? p->checkpoints : std::vector<sp::StartPosInfo>{}, p ? p->nextRun : 1);
                sp::setSessionChoice(p && p->enabled ? sp::SessionChoice::Enabled : sp::SessionChoice::Skipped);
                this->originalAttemptAllowed();
            } else {
                tracker.setStartPoses(sp::scanStartPoses(this));
                this->captureCloneCheckpoints();
                sp::setSessionChoice(sp::SessionChoice::Unanswered);
            }
            tracker.save();
            m_fields->autoSwitchTriggered = false;
            m_fields->lastApplied = m_startPosObject;
            m_fields->spawnX = m_player1 ? m_player1->getPositionX() : 0.f;
            m_fields->advancedThisAttempt = false;
            m_fields->reachedGoal = false;
            this->clampTargetIfSkipped();
            return;
        }
        if (!tracker.hasStartPos() && !this->originalLocked() &&
            (rescanNow || ++m_fields->rescanTicks >= 120)) {
            m_fields->rescanTicks = 0;
            auto poses = sp::scanStartPoses(this);
            if (!poses.empty()) {
                tracker.setStartPoses(poses);
                this->captureCloneCheckpoints();
                tracker.save();
                this->clampTargetIfSkipped();
            }
        }
    }

    void observeAttempt() {
        if (!m_fields->entered || !sp::trackingActive() || !m_player1 ||
            m_player1->m_isDead || m_isPaused || m_fields->completedThisAttempt || !this->originalAttemptAllowed()) return;
        auto& tracker = sp::Tracker::get();
        const int index = tracker.sessionForStartPos(m_startPosObject);
        if (index < 0 || index >= static_cast<int>(tracker.sessions().size())) return;
        auto const& session = tracker.sessions()[index];
        if (m_fields->attempt.begin(tracker.epoch(), tracker.runNumber(), index, session.best))
            tracker.addAttempt(index, tracker.runNumber());
    }

    sp::Session const* attemptSession() {
        auto const& tracker = sp::Tracker::get();
        auto const& attempt = m_fields->attempt;
        if (!attempt.counted || attempt.epoch != tracker.epoch()) return nullptr;
        return tracker.sessionAt(attempt.run, attempt.session);
    }

    void finishTrackedAttempt(float percent, bool died = false) {
        if (!m_fields->entered) return;
        auto& tracker = sp::Tracker::get();
        auto& attempt = m_fields->attempt;
        if (!attempt.counted || attempt.epoch != tracker.epoch()) return;
        if (sp::trackingActive() && this->originalAttemptAllowed()) tracker.finishAttempt(attempt, percent, died);
        else {
            attempt.finish();
            tracker.flushPendingCompletions(attempt.run);
        }
    }

    /// Completes a session, queues the next session for Auto-Jump on the next
    /// respawn (death/completion), and auto-advances to Next Run if all done.
    void handleSessionCompleted(int index) {
        auto& tracker = sp::Tracker::get();
        if (index < 0 || index >= static_cast<int>(tracker.sessions().size())) return;

        const int oldRun    = tracker.runNumber();
        const auto session  = tracker.sessions()[index];   // copy: the list may be rebuilt
        const int spNum     = session.startPosIndex < 0 ? session.endStartPos + 1 : session.startPosIndex + 1;
        const auto rangeStr = sp::percentRange(tracker.displayFrom(session), tracker.displayTo(session));

        const auto res = tracker.completeSession(index, sp::settings().autoNextRun,
            m_fields->attempt.previousBest);
        tracker.save();
        if (tracker.originalMode()) sp::autoswitch::saveOriginalRun(tracker.runNumber());
        // Run progression changes the menu, not the live attempt's identity.
        // Continue collecting a possible fluke until death, finish or restart.

        if (sp::settings().autoJumpSession && !this->originalLocked()) {
            const bool forward  = sp::settings().autoJumpForward;
            const bool advanced = (res == sp::AdvanceResult::AdvancedToNextRun);
            const int nextIdx   = sp::nextAutoJumpSession(tracker.sessions(), index, forward, advanced);
            auto const& poses   = tracker.startPoses();
            if (nextIdx >= 0 && nextIdx < static_cast<int>(tracker.sessions().size())) {
                auto const& nextSess = tracker.sessions()[nextIdx];
                const int poseIdx    = nextSess.startPosIndex;
                if (poseIdx >= 0 && poseIdx < static_cast<int>(poses.size()) && poses[poseIdx].object) {
                    m_fields->pendingAutoJumpTarget  = poses[poseIdx].object;
                    m_fields->pendingAutoJumpSessNum = poseIdx + 1;
                    m_fields->pendingAutoJumpRange   = sp::percentRange(
                        tracker.displayFrom(nextSess), tracker.displayTo(nextSess)
                    );
                }
            }
        }

        if (res == sp::AdvanceResult::AdvancedToNextRun) {
            m_fields->advancedThisAttempt = true;
            this->clampTargetIfSkipped();
            Notification::create(
                fmt::format("Run {} complete! -> Run {}", oldRun, tracker.runNumber()),
                NotificationIcon::Success
            )->show();
        } else if (res == sp::AdvanceResult::AllRunsCompleted) {
            m_fields->advancedThisAttempt = true;
            Notification::create(
                fmt::format("All {} Runs complete! GG!", tracker.maxRun()),
                NotificationIcon::Success
            )->show();
        } else if (res == sp::AdvanceResult::SessionCompleted) {
            Notification::create(
                fmt::format("Session {} ({}) complete!", spNum, rangeStr),
                NotificationIcon::Success
            )->show();
        }
    }

    /// Shows the goal marker on the progress bar for the active session.
    void syncGoal() {
        auto const& st = sp::settings();
        auto& tracker  = sp::Tracker::get();
        const int index = tracker.sessionForStartPos(m_startPosObject);
        auto const* session = attemptSession();
        if (!session && index >= 0 && index < static_cast<int>(tracker.sessions().size())) {
            session = &tracker.sessions()[index];
        }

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

        const int index = tracker.sessionForStartPos(m_startPosObject);
        std::string text;

        auto const* observed = attemptSession();
        const int shownRun = observed ? m_fields->attempt.run : tracker.runNumber();
        if (!observed && index >= 0 && index < static_cast<int>(tracker.sessions().size())) {
            observed = &tracker.sessions()[index];
        }
        // Best fluke across every tracked Run, ranked by % span (reached - from).
        if (m_fields->flukeTick++ % 6 == 0) {
            auto best = tracker.bestFluke();
            m_fields->flukeLine = best
                ? "BEST FLUKE " + upper(sp::flukeText(best->from, best->reached))
                  + " (" + sp::pctText(sp::flukeSpan(best->from, best->reached)) + ")"
                : std::string("BEST FLUKE --");
        }

        if (observed) {
            auto const& session = *observed;
            text = fmt::format(
                "RUN {}/{} | S{}  {}\nDEATHS {} | {}\n{}",
                shownRun, tracker.maxRun(),
                session.startPosIndex < 0 ? session.endStartPos + 1 : session.startPosIndex + 1,
                sp::percentRange(tracker.displayFrom(session), tracker.displayTo(session)),
                session.deaths,
                sp::formatTime(session.seconds),
                m_fields->flukeLine
            );
        } else {
            const int spNum = tracker.startPosNumber(m_startPosObject);
            if (spNum > 0) {
                text = fmt::format(
                    "RUN {}/{}  |  SP #{} SKIPPED IN THIS RUN\nRestart or Pause -> Practice+ -> Jump",
                    tracker.runNumber(), tracker.maxRun(), spNum
                );
            } else {
                text = fmt::format(
                    "RUN {}/{}  |  {} SESSIONS ({}/{} DONE)\nPause -> Practice+ -> Jump to a StartPos",
                    tracker.runNumber(), tracker.maxRun(),
                    tracker.sessionCount(), tracker.checkedCount(), tracker.sessionCount()
                );
            }
            text += "\n" + m_fields->flukeLine;
        }

        if (this->originalLocked()) {
            text += m_fields->originalSafety.tainted ? "\nORIGINAL GUARD: NOT TRACKING" : "\nORIGINAL: FROM 0% / JUMP LOCKED";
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

        // Restores transforms/animations only on levels entered by a switch.
        // Runs before any tracking work and never touches gameplay state.
        if (m_fields->entered && m_fields->visuals.active()) {
            m_fields->visuals.tick(this);
        }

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
        const bool cleanOriginal = this->originalAttemptAllowed();
        const bool alive = m_player1 && !m_player1->m_isDead;

        if (alive && !m_isPaused && cleanOriginal) {
            auto& attempt = m_fields->attempt;
            if (sp::trackingActive() && attempt.counted && !attempt.ended &&
                attempt.epoch == tracker.epoch() && !m_fields->completedThisAttempt) {
                tracker.trackAttempt(attempt, pct, dt);
            }

            // Use the captured Run even if auto-next has already rebuilt the menu.
            auto const* observed = attemptSession();
            if (observed && !attempt.ended) {
                const sp::Session s = *observed;
                if (s.endStartPos >= 0 && !m_fields->reachedGoal && (tracker.originalMode() || m_fields->spawnX <= s.fromX + 25.f)) {
                    const float px = m_player1->getPositionX();
                    const bool reached = tracker.originalMode() ? (pct >= s.to) : (s.toX > s.fromX + 1.f ? px >= s.toX : pct >= s.to);
                    if (reached) {
                        m_fields->reachedGoal = true;
                        attempt.goalReached = true;
                        if (!tracker.originalMode()) tracker.calibrate(s.toX, pct, s.to);
                        if (sp::trackingActive()) tracker.trackAttempt(attempt, pct);
                        if (m_fields->goal) m_fields->goal->celebrate();
                        if (sp::trackingActive() && !s.checked && !m_fields->advancedThisAttempt &&
                            attempt.counted && attempt.run == tracker.runNumber()) {
                            this->handleSessionCompleted(attempt.session);
                        } else {
                            tracker.save();
                        }
                    }
                }
            }
        }

        this->syncGoal();
        this->syncOverlay();

        // Clone -> original auto-switch: Run N from 0% targets StartPos #N.
        if (sp::settings().enabled && !m_fields->autoSwitchTriggered) {
            sp::autoswitch::tryAutoSwitch(this, m_startPosObject, m_player1,
                m_fields->spawnX, m_fields->autoSwitchTriggered);
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (!m_fields->entered && m_level && sp::settings().enabled) this->ensureLevel();
        this->observeAttempt();
        const bool wasDead = m_player1 && m_player1->m_isDead;
        const float beforeDeath = this->getCurrentPercent();
        PlayLayer::destroyPlayer(player, object);
        const bool isDead = m_player1 && m_player1->m_isDead;

        if (!wasDead && isDead && sp::trackingActive()) {
            auto& tracker   = sp::Tracker::get();
            finishTrackedAttempt(beforeDeath, true);
            tracker.save();
        }
    }

    void levelComplete() {
        const bool cleanOriginal = this->originalAttemptAllowed();
        this->observeAttempt();
        m_fields->completedThisAttempt = true;
        PlayLayer::levelComplete();
        if (!sp::settings().enabled || !cleanOriginal) return;

        auto& tracker   = sp::Tracker::get();
        auto const* observed = attemptSession();
        if (!observed) return;
        const sp::Session s = *observed;

        // Final session (... -> 100%): the goal is the end of the level.
        if (s.endStartPos < 0 && !m_fields->reachedGoal) {
            m_fields->reachedGoal = true;
            if (m_fields->goal) m_fields->goal->celebrate();
        }

        if (!sp::trackingActive()) return;

        auto& attempt = m_fields->attempt;
        if (!attempt.counted || attempt.ended || attempt.epoch != tracker.epoch()) return;
        // Only count a 100% finish as a fluke if the attempt actually began at this StartPos.
        if (tracker.originalMode() || m_fields->spawnX <= s.fromX + 25.f) {
            attempt.finishedLevel = true;
            attempt.goalReached = true;
        }
        tracker.trackAttempt(attempt, 100.f);
        if (!s.checked && !m_fields->advancedThisAttempt && attempt.run == tracker.runNumber()
            && (tracker.originalMode() || m_fields->spawnX <= s.fromX + 25.f)) {
            this->handleSessionCompleted(attempt.session);
        }
        finishTrackedAttempt(100.f);
        tracker.save();
        // Force immediate HUD update so the new 100% fluke appears right away.
        m_fields->flukeTick = 0;
        this->syncGoal();
        this->syncOverlay();
    }

    void switchToStartPosObject(StartPosObject* object) {
        if (this->originalLocked()) {
            Notification::create("StartPos switching is locked on the original.", NotificationIcon::Warning)->show();
            return;
        }
        PlayLayer::switchToStartPosObject(object);
    }

    // Runs on every respawn (death, level completion replay, manual restart).
    // Applies queued Auto-Jump (if the previous attempt completed a session),
    // preserves the chosen StartPos, and syncs the level music when switching.
    void resetLevel() {
        if (this->originalLocked()) {
            if (m_fields->entered) { finishTrackedAttempt(this->getCurrentPercent()); sp::Tracker::get().save(); }
            m_fields->pendingAutoJumpTarget = nullptr;
            m_fields->target = nullptr;
            m_fields->jumpedWhilePaused = false;
            PlayLayer::resetLevel(); // Native 0% restart only. No music/camera/physics edits.
            m_fields->attempt = {};
            m_fields->originalSafety = {};
            m_fields->safetyWarned = false;
            m_fields->reachedGoal = false;
            m_fields->completedThisAttempt = false;
            m_fields->advancedThisAttempt = false;
            this->originalAttemptAllowed();
            return;
        }
        if (m_fields->switchingStartPos) {
            PlayLayer::resetLevel();
            return;
        }

        if (m_fields->entered && m_fields->attempt.counted && !m_fields->attempt.ended) {
            finishTrackedAttempt(this->getCurrentPercent());
            sp::Tracker::get().save();
        }

        // 1. Auto-Jump: if the completed attempt queued a next session, jump to it now!
        if (sp::settings().enabled && sp::settings().autoJumpSession && m_fields->pendingAutoJumpTarget) {
            StartPosObject* nextObj = m_fields->pendingAutoJumpTarget;
            const int nextSessNum   = m_fields->pendingAutoJumpSessNum;
            const std::string range = m_fields->pendingAutoJumpRange;
            m_fields->pendingAutoJumpTarget  = nullptr;
            m_fields->pendingAutoJumpSessNum = 0;
            m_fields->pendingAutoJumpRange.clear();

            this->switchToStartPosAndSyncMusic(nextObj);
            if (nextSessNum > 0) {
                Notification::create(
                    fmt::format("Auto-jumped to Session {} ({})", nextSessNum, range),
                    NotificationIcon::Info
                )->show();
            }
            return;
        }

        // 2. Keep chosen StartPos (and sync music if it changed or was jumped while paused).
        if (sp::settings().enabled && sp::settings().keepStartPos && m_fields->target) {
            if (m_startPosObject && m_startPosObject != m_fields->lastApplied
                && m_fields->lastApplied != nullptr) {
                // Player switched StartPos using GD's native switcher.
                m_fields->target = m_startPosObject;
            } else if (m_startPosObject != m_fields->target || m_fields->jumpedWhilePaused) {
                m_fields->jumpedWhilePaused = false;
                this->switchToStartPosAndSyncMusic(m_fields->target);
                return;
            }
        }

        PlayLayer::resetLevel();
        m_fields->switchedEntry        = false;
        m_fields->lastApplied          = m_startPosObject;
        m_fields->spawnX               = m_player1 ? m_player1->getPositionX() : 0.f;
        m_fields->advancedThisAttempt  = false;
        m_fields->reachedGoal          = false;
        m_fields->attempt              = {};
        m_fields->completedThisAttempt = false;
        m_fields->autoSwitchTriggered   = false;
    }
};

/* ------------------------------------------------------------------ */
/*  API used by PracticePopup                                          */
/* ------------------------------------------------------------------ */

bool sp::jumpToStartPos(int sessionIndex) {
    auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
    if (!layer || layer->originalLocked() || !sp::settings().allowJump) return false;

    auto const& tracker  = sp::Tracker::get();
    auto const& sessions = tracker.sessions();
    auto const& poses    = tracker.startPoses();
    if (sessionIndex < 0 || sessionIndex >= static_cast<int>(sessions.size())) return false;

    const int poseIdx = sessions[sessionIndex].startPosIndex;
    if (poseIdx < 0 || poseIdx >= static_cast<int>(poses.size())) return false;

    auto* object = poses[poseIdx].object;
    if (!object) return false;

    // Finish BEFORE switching positions, so Jump cannot invent a fluke on the
    // old session from the new spawn's percentage.
    layer->finishTrackedAttempt(layer->getCurrentPercent());
    sp::Tracker::get().save();

    // Manual Jump overrides any pending Auto-Jump.
    layer->m_fields->pendingAutoJumpTarget  = nullptr;
    layer->m_fields->pendingAutoJumpSessNum = 0;
    layer->m_fields->pendingAutoJumpRange.clear();

    layer->switchToStartPosAndSyncMusic(object);
    return true;
}

void sp::sendRecapNow() {
    auto& tracker = sp::Tracker::get();
    if (!tracker.hasStartPos()) {
        Notification::create("No StartPos objects in this level.", NotificationIcon::Info)->show();
        return;
    }
    // The player is paused, so keep the live attempt intact if they resume.
    tracker.save();
    auto report = tracker.snapshot(sp::ReportEvent::ManualRecap, false);

    // All-runs recap: add every run saved on the level linked by the original
    // ID (StartPos copy + original from 0%), whichever side we are on now.
    auto addLinked = [&](std::string const& key, std::string const& name, int id, bool fromZero) {
        if (key.empty() || key == report.levelKey) return;
        auto runs = sp::savedRunReports(key);
        if (runs.empty()) return;
        report.linkedName = name;
        report.linkedID = id;
        report.linkedFromZero = fromZero;
        report.linkedRuns = std::move(runs);
    };
    auto& store = sp::autoswitch::ProfileStore::get();
    if (tracker.originalMode()) {
        if (auto* profile = sp::autoswitch::activeProfile(); profile && profile->originalLevelID > 0) {
            addLinked(sp::autoswitch::cloneStatsKey(*profile), profile->name, 0, false);
        }
    } else if (auto* profile = sp::autoswitch::activeProfile(); profile && profile->originalLevelID > 0) {
        addLinked(store.originalStatsKey(*profile), "Original " + std::to_string(profile->originalLevelID),
                  profile->originalLevelID, true);
    }

    const auto result = sp::discord::enqueue(std::move(report), true);
    const std::string text = sp::discord::describe(result, true);
    Notification::create(text, result == sp::discord::EnqueueResult::Queued
        ? NotificationIcon::Info : NotificationIcon::Warning)->show();
}

int sp::activeStartPosIndex() {
    auto* layer = PlayLayer::get();
    if (!layer) return -1;
    return sp::Tracker::get().sessionForStartPos(layer->m_startPosObject);
}

int sp::rawStartPosNumber() {
    auto* layer = PlayLayer::get();
    if (!layer) return 0;
    return sp::Tracker::get().startPosNumber(layer->m_startPosObject);
}

void sp::syncTargetForCurrentRun() {
    auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
    if (!layer) return;
    if (layer->originalLocked()) {
        sp::autoswitch::saveOriginalRun(sp::Tracker::get().runNumber());
        return;
    }
    layer->m_fields->pendingAutoJumpTarget  = nullptr;
    layer->m_fields->pendingAutoJumpSessNum = 0;
    layer->m_fields->pendingAutoJumpRange.clear();
    layer->clampTargetIfSkipped();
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
        if (!tracker.hasStartPos() && !layer->originalLocked()) return;
        tracker.save();

        // ---- Practice+ / Back buttons ----
        // Laid out right-to-left from the screen edge using each sprite's real
        // width, so the two never overlap on any screen size. Fixed pixel
        // offsets previously made a wide "Practice+" label sit on top of "Back".
        if (m_mainLayer) {
            const auto win = CCDirector::get()->getWinSize();
            const float buttonScale = 0.7f;
            const float gap = 8.f;
            const float margin = 10.f;

            auto* menu = CCMenu::create();
            menu->setPosition({ 0.f, 0.f });
            menu->setID("practice-menu"_spr);

            float rightEdge = win.width - margin;

            if (layer->originalLocked() && sp::autoswitch::canReturnToClone()) {
                auto* back = CCMenuItemSpriteExtra::create(
                    ButtonSprite::create("Back", "goldFont.fnt", "GJ_button_02.png", buttonScale),
                    this, menu_selector(SPPauseLayer::onBackToStartPos)
                );
                const float width = back->getContentSize().width * buttonScale;
                back->setPosition({ rightEdge - width / 2.f, 34.f });
                rightEdge -= width + gap;
                menu->addChild(back);
            }

            auto* button = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Practice+", "goldFont.fnt", "GJ_button_01.png", buttonScale),
                this, menu_selector(SPPauseLayer::onOpenPractice)
            );
            const float width = button->getContentSize().width * buttonScale;
            button->setPosition({ rightEdge - width / 2.f, 34.f });
            menu->addChild(button);

            m_mainLayer->addChild(menu, 20);
        }

        // ---- one-time "StartPos detected" prompt ----
        if (!layer->originalLocked() && sp::settings().askOnPause && sp::sessionChoice() == sp::SessionChoice::Unanswered) {
            geode::createQuickPopup(
                "StartPos Practice",
                fmt::format(
                    "Detected <cg>{}</c> StartPos object(s) (currently on <cy>Run {}/{}</c>).\n"
                    "Enable StartPos session & run tracking?",
                    tracker.startPoses().size(), tracker.runNumber(), tracker.maxRun()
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

    // When resuming after clicking Jump in Practice+, PauseLayer::onResume
    // unpauses the game and may otherwise resume the old paused audio stream.
    // Re-running switchToStartPosAndSyncMusic here while unpaused guarantees
    // the song starts at the newly jumped StartPos's exact offset.
    void onResume(CCObject* sender) {
        auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
        const bool jumped = layer && !layer->originalLocked() && layer->m_fields->jumpedWhilePaused;
        StartPosObject* target = layer ? layer->m_fields->target : nullptr;

        if (jumped && target && m_startPositions) {
            const unsigned idx = m_startPositions->indexOfObject(target);
            if (idx != UINT_MAX) {
                m_startPosIndex = static_cast<int>(idx) + 1;
            }
        }

        PauseLayer::onResume(sender);

        if (layer && jumped && target) {
            layer->m_fields->jumpedWhilePaused = false;
            layer->switchToStartPosAndSyncMusic(target);
        }
    }

    void onChangeStartpos(CCObject* sender) {
        auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
        if (layer && layer->originalLocked()) {
            Notification::create("Original mode: play from 0%. StartPos switching is locked.")->show();
            return;
        }
        PauseLayer::onChangeStartpos(sender);
    }

    void startPosSelected(StartPosBrowser* browser, int index, StartPosObject* object) {
        auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
        if (layer && layer->originalLocked()) return;
        PauseLayer::startPosSelected(browser, index, object);
    }

    void onOpenPractice(CCObject*) {
        sp::PracticePopup::open();
    }

    /// Reopens the linked StartPos copy in a fresh PlayLayer. The pause menu is
    /// closed first so the scene swap happens from a clean state.
    void onBackToStartPos(CCObject*) {
        // Re-check here as well: the button only exists on linked originals, and
        // the handler must never run a switch from any other level.
        auto* layer = static_cast<SPPlayLayer*>(PlayLayer::get());
        if (!layer || !layer->originalLocked() || !sp::autoswitch::canReturnToClone()) {
            Notification::create("Back is only available on a linked original.")->show();
            return;
        }
        this->setKeypadEnabled(false);
        this->removeFromParentAndCleanup(true);
        sp::autoswitch::requestReturnToClone();
    }
};
