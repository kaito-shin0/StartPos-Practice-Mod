#include "AutoSwitch.hpp"
#include "Mod.hpp"
#include "NavPolicy.hpp"
#include "Tracker.hpp"
#include <Geode/Geode.hpp>
#include <Geode/utils/async.hpp>
#if __has_include(<Geode/binding/LocalLevelManager.hpp>)
#include <Geode/binding/LocalLevelManager.hpp>
#define SP_HAS_LOCAL_LEVELS 1
#else
#define SP_HAS_LOCAL_LEVELS 0
#endif
#include <arc/time/Sleep.hpp>

using namespace geode::prelude;

namespace sp::autoswitch { static bool handOff(PlayLayer*, GJGameLevel*, std::string const&); }

namespace sp::autoswitch {
namespace {

    bool g_busy = false;
    bool g_original = false;
    std::uint64_t g_generation = 0;
    std::string g_activeKey;
    bool g_switchedEntry = false; // the next PlayLayer was opened by a hand-off
    async::TaskHolder<void> g_poll;

    bool editable(GJGameLevel* level) {
        return level && (level->m_isEditable || level->m_levelType == GJLevelType::Editor);
    }

    std::string cloneKey(GJGameLevel* level) {
        if (!editable(level)) return sp::levelKey(level);
        return "clone-local-" + std::to_string(level->m_levelIndex) + "-" + encodeName(level->m_levelName);
    }

    void fail(std::string const& text) {
        g_busy = false;
        Notification::create(text, NotificationIcon::Warning)->show();
    }

/// Records the StartPos copy this original belongs to, so the Back button can
/// reopen it. Stores values only (id or name), never a live GJGameLevel.
static void rememberCloneOrigin(GJGameLevel* clone) {
    if (!clone || g_activeKey.empty()) return;
    const int id = editable(clone) ? 0 : static_cast<int>(clone->m_levelID);
    auto& store = ProfileStore::get();
    if (store.rememberOrigin(g_activeKey, id > 0 ? id : 0, clone->m_levelName)) store.save();
}

    // Every invocation and completion runs on the main thread. Only the timer
    // is asynchronous; raw game pointers never cross into worker code.
    void pollLevel(Ref<PlayLayer> source, Ref<CCScene> oldScene, std::string sourceKey,
                   int levelID, std::uint64_t generation, int tries, bool requested) {
        if (generation != g_generation || !g_busy) return;
        if (PlayLayer::get() != source.data() || CCDirector::get()->getRunningScene() != oldScene.data()) {
            g_busy = false;
            return; // Do not open a late download after the player left the clone.
        }
        auto* manager = GameLevelManager::sharedState();
        auto* level = manager->getSavedLevel(levelID);
        if (level && static_cast<int>(level->m_levelID) == levelID && !level->m_levelString.empty()) {
            if (editable(level) || static_cast<int>(level->m_stars) <= 0 || static_cast<int>(level->m_demon) == 0) {
                fail("The target must be a downloaded rated Demon original.");
                return;
            }
            auto& store = ProfileStore::get();
            auto* profile = store.find(sourceKey);
            if (!profile || profile->originalLevelID != levelID || profile->checkpoints.empty()) {
                fail("Save the clone checkpoints and original ID first.");
                return;
            }
            store.link(sourceKey, levelID);
            ++profile->switches;
            rememberCloneOrigin(source->m_level);
            store.save();
            // Freeze the old visit, then build the new scene. No stats, objects,
            // flags or transforms are carried across (see handOff).
            handOff(source, level, "Original mode: tracking from 0%. Jump locked.");
            return;
        }
        if (tries >= 50) {
            fail("Original download timed out. Check the ID and connection.");
            return;
        }
        // Do not replace another layer's delegate, or hammer the endpoint.
        if (!requested && manager->m_levelDownloadDelegate == nullptr) {
            manager->downloadLevel(levelID, false, 0);
            requested = true;
        }
        g_poll.spawn("Original level download", arc::sleep(asp::Duration::fromMillis(300)),
            [source, oldScene, sourceKey, levelID, generation, tries, requested] {
                pollLevel(source, oldScene, sourceKey, levelID, generation, tries + 1, requested);
            });
    }
}

    /// Back button download poll. Same rules as the forward switch: one request,
    /// one generation, abort if the player left the original meanwhile.
    static void pollBackDownload(Ref<PlayLayer> source, Ref<CCScene> oldScene, int levelID,
                                 std::uint64_t generation, int tries, bool requested) {
        if (generation != g_generation || !g_busy) return;
        if (PlayLayer::get() != source.data() || CCDirector::get()->getRunningScene() != oldScene.data()) {
            g_busy = false;
            return;
        }
        auto* manager = GameLevelManager::sharedState();
        auto* level = manager->getSavedLevel(levelID);
        if (level && static_cast<int>(level->m_levelID) == levelID && !level->m_levelString.empty()) {
            handOff(source, level, "Back to StartPos copy.");
            return;
        }
        if (tries >= 50) {
            fail("StartPos copy download timed out. Check the ID and connection.");
            return;
        }
        if (!requested && manager->m_levelDownloadDelegate == nullptr) {
            manager->downloadLevel(levelID, false, 0);
            requested = true;
        }
        g_poll.spawn("StartPos copy download", arc::sleep(asp::Duration::fromMillis(300)),
            [source, oldScene, levelID, generation, tries, requested] {
                pollBackDownload(source, oldScene, levelID, generation, tries + 1, requested);
            });
    }

/// Local/editor copies are not in GameLevelManager; they live in
/// LocalLevelManager::m_localLevels. Guarded so the mod still builds if a
/// binding revision renames the field: then Back just reports the copy as gone.
static GJGameLevel* findLocalCopy(std::string const& name, GJGameLevel* exclude) {
#if SP_HAS_LOCAL_LEVELS
    auto* manager = LocalLevelManager::sharedState();
    if (!manager) return nullptr;
    if constexpr (requires { manager->m_localLevels; }) {
        auto* list = manager->m_localLevels;
        if (!list) return nullptr;
        for (auto* level : CCArrayExt<GJGameLevel*>(list)) {
            if (!level || level == exclude) continue;
            if (level->m_levelName == name) return level;
        }
    }
#else
    (void)name;
    (void)exclude;
#endif
    return nullptr;
}

/// Finishes the current visit and swaps in a brand new scene for `level`.
/// Nothing is copied between the two levels: no stats, no objects, no flags.
/// The caller must have validated that `source` is still the live PlayLayer.
static bool handOff(PlayLayer* source, GJGameLevel* level, std::string const& toast) {
    if (!source || !level) return false;
    auto& tracker = sp::Tracker::get();
    tracker.flushPendingCompletions();
    tracker.save();
    source->pauseAudio();
    auto* scene = PlayLayer::scene(level, false);
    if (!scene) {
        source->resumeAudio();
        fail("Could not open that level.");
        return false;
    }
    g_busy = false;
    g_switchedEntry = true; // tells the next PlayLayer to run the visual pass
    Notification::create(toast, NotificationIcon::Info)->show();
    CCDirector::get()->replaceScene(CCTransitionFade::create(0.35f, scene));
    return true;
}

bool isOriginalLevel(GJGameLevel* level) {
    return level && !editable(level) && ProfileStore::get().hasOriginal(static_cast<int>(level->m_levelID));
}

bool inOriginal() { return g_original; }

bool consumeSwitchedEntry() {
    const bool value = g_switchedEntry;
    g_switchedEntry = false;
    return value;
}
bool transitionBusy() { return g_busy; }
bool canReturnToClone() {
    if (!g_original || g_busy) return false;
    auto* profile = activeProfile();
    return profile && (profile->backLevelID > 0 || !profile->backName.empty());
}

/// Opens the StartPos copy saved with this profile. Uses a fresh PlayLayer so
/// the copy starts from its own 0% like any normal entry; only the copy's own
/// StartPos objects can then place the player, exactly as before.
void requestReturnToClone() {
    if (!g_original) {
        Notification::create("Open the original to use Back.")->show();
        return;
    }
    if (g_busy) return;
    auto* source = PlayLayer::get();
    auto* current = source ? source->m_level : nullptr;
    auto* profile = activeProfile();
    if (!source || !current || !profile) { fail("No linked StartPos copy for this original."); return; }

    // A named local copy is looked up in the player's levels below, so it counts
    // as a live target here; an uploaded copy is addressed by ID.
    const auto target = sp::nav::resolve(
        profile->backLevelID > 0 ? "level-" + std::to_string(profile->backLevelID) : std::string(),
        profile->backName,
        profile->backLevelID <= 0 && !profile->backName.empty());
    if (target.kind == sp::nav::BackTarget::Kind::None) { fail(target.reason); return; }
    if (target.kind == sp::nav::BackTarget::Kind::LevelID &&
        sp::nav::selfTarget(target, static_cast<int>(current->m_levelID), editable(current))) {
        fail("That is the level you are already in.");
        return;
    }

    // Uploaded copy: use the copy GD already has, otherwise download it once.
    if (target.kind == sp::nav::BackTarget::Kind::LevelID) {
        auto* manager = GameLevelManager::sharedState();
        auto* level = manager->getSavedLevel(target.levelID);
        if (level && static_cast<int>(level->m_levelID) == target.levelID && !level->m_levelString.empty()) {
            handOff(source, level, "Back to StartPos copy.");
            return;
        }
        g_busy = true;
        const auto generation = ++g_generation;
        Ref<PlayLayer> keepSource(source);
        Ref<CCScene> oldScene(CCDirector::get()->getRunningScene());
        const int id = target.levelID;
        Loader::get()->queueInMainThread([keepSource, oldScene, id, generation] {
            pollBackDownload(keepSource, oldScene, id, generation, 0, false);
        });
        return;
    }

    // Local/editor copy: reopen it by name from the player's own levels.
    auto* match = findLocalCopy(profile->backName, current);
    if (!match) {
        fail("Could not find that local StartPos copy. Open it once from the editor.");
        return;
    }
    handOff(source, match, "Back to StartPos copy.");
}

Profile* activeProfile() { return g_activeKey.empty() ? nullptr : ProfileStore::get().find(g_activeKey); }
std::string const& activeProfileKey() { return g_activeKey; }

void onLevelEnter(GJGameLevel* level) {
    ++g_generation;
    g_poll.cancel();
    g_busy = false;
    g_activeKey.clear();
    g_original = isOriginalLevel(level);
    if (!level) return;
    auto& store = ProfileStore::get();
    if (g_original) {
        if (auto* p = store.forOriginal(static_cast<int>(level->m_levelID))) g_activeKey = p->key;
        return;
    }
    const auto key = cloneKey(level);
    if (!store.find(key)) {
        // Adopt legacy profile metadata only; clone and original run stats stay separate.
        const auto legacyKey = sp::levelKey(level);
        if (auto* old = store.find(legacyKey); old && old->name == level->m_levelName) {
            Profile copy = *old;
            auto& migrated = store.forLevel(key, level->m_levelName);
            migrated = std::move(copy);
            migrated.key = key;
        }
    }
    g_activeKey = key;
    auto& p = store.forLevel(key, level->m_levelName);
    // Practice stats for this clone live under the normal level key.
    p.statsKey = sp::levelKey(level);
    if (p.originalLevelID <= 0) {
        if (auto id = parseLevelID(Mod::get()->getSettingValue<std::string>("auto-switch-original-id"))) {
            if (editable(level) || *id != static_cast<int>(level->m_levelID)) store.link(key, static_cast<int>(*id));
        }
    }
}

void captureClone(std::vector<StartPosInfo> const& poses) {
    if (g_original || g_activeKey.empty()) return;
    auto& store = ProfileStore::get();
    auto points = poses;
    for (auto& p : points) p.percent = sp::Tracker::get().exactPercentAt(p.x, p.percent);
    if (store.capture(g_activeKey, points)) store.save();
}

bool saveOriginalID(int id) {
    if (g_original || !parseLevelID(std::to_string(id))) return false;
    auto* current = PlayLayer::get();
    if (!current || (!editable(current->m_level) && id == static_cast<int>(current->m_level->m_levelID))) return false;
    auto& store = ProfileStore::get();
    if (!store.link(g_activeKey, id)) return false;
    captureClone(sp::Tracker::get().startPoses());
    rememberCloneOrigin(current->m_level);
    store.save();
    return true;
}

void saveOriginalRun(int run) {
    if (!g_original) return;
    if (auto* p = activeProfile(); p && p->nextRun != run) {
        p->nextRun = std::max(1, run);
        ProfileStore::get().save();
    }
}

std::string currentTrackingKey() {
    if (g_original) {
        if (auto* p = activeProfile()) return ProfileStore::get().originalStatsKey(*p);
        return "original-unlinked";
    }
    auto* layer = PlayLayer::get();
    return sp::levelKey(layer ? layer->m_level : nullptr);
}

bool tryAutoSwitch(PlayLayer* layer, StartPosObject* start, PlayerObject* player, float spawnX, bool& triggered) {
    if (!layer || g_original || !sp::settings().enabled || layer->m_isPracticeMode || layer->m_useReplay || layer->m_ignoreDamage) return false;
    auto* profile = activeProfile();
    if (!profile) return false;
    auto decision = evaluate(*profile, sp::Tracker::get().startPoses(), sp::settings().autoSwitchEnabled,
        start == nullptr, triggered, g_busy, player && !player->m_isDead, layer->m_isPaused,
        player ? player->getPositionX() : 0.f, spawnX);
    if (!decision.trigger) return false;
    triggered = true;
    // Opening the original does not complete or advance its zero-start target.
    requestSwitchToOriginal(decision.originalLevelID, false);
    return true;
}

void requestSwitchToOriginal(int id, bool manual) {
    if (g_original) {
        if (manual) Notification::create("Already on the original. Play from 0%.")->show();
        return;
    }
    auto* source = PlayLayer::get();
    auto* profile = activeProfile();
    if (!source || !profile || !parseLevelID(std::to_string(id))) { fail("Save a valid original level ID first."); return; }
    captureClone(sp::Tracker::get().startPoses());
    if (profile->checkpoints.empty()) { fail("No clone checkpoints found. Enter the StartPos copy first."); return; }
    if (!editable(source->m_level) && id == static_cast<int>(source->m_level->m_levelID)) { fail("Original ID cannot be this clone's ID."); return; }
    if (g_busy) return;
    if (!ProfileStore::get().link(g_activeKey, id)) return;
    ProfileStore::get().save();
    g_busy = true;
    const auto generation = ++g_generation;
    Ref<PlayLayer> keepSource(source);
    Ref<CCScene> oldScene(CCDirector::get()->getRunningScene());
    auto sourceKey = g_activeKey;
    Loader::get()->queueInMainThread([keepSource, oldScene, sourceKey, id, generation] {
        pollLevel(keepSource, oldScene, sourceKey, id, generation, 0, false);
    });
}
}
