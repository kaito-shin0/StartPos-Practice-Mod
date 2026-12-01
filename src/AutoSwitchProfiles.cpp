#include "AutoSwitchProfiles.hpp"
#include "AutoSwitchStorage.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

namespace sp::autoswitch {
namespace {
    std::string trim(std::string text) {
        const auto begin = text.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos) return "";
        const auto end = text.find_last_not_of(" \t\r\n");
        return text.substr(begin, end - begin + 1);
    }

    int hexValue(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }
}

std::optional<long long> parseLevelID(std::string const& text) {
    const auto value = trim(text);
    if (value.empty() || value.size() > 10) return std::nullopt;
    if (value.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
    try {
        const long long id = std::stoll(value);
        if (id < 1 || id > 2000000000LL) return std::nullopt;
        return id;
    } catch (...) {
        return std::nullopt;
    }
}

std::string levelIDError(std::string const& text) {
    if (trim(text).empty()) return "Enter the original level ID first.";
    if (!parseLevelID(text)) return "Level ID must be a whole number from 1 to 2,000,000,000.";
    return "";
}

Target resolveTarget(Profile const& profile, std::vector<StartPosInfo> const& poses) {
    Target out;
    out.run = std::max(1, profile.nextRun);
    if (poses.empty()) {
        out.reason = "This level has no StartPos objects.";
        return out;
    }
    if (out.run > static_cast<int>(poses.size())) {
        out.reason = "Run " + std::to_string(out.run) + " needs StartPos #" + std::to_string(out.run) +
                     ", but this level only has " + std::to_string(poses.size()) + ".";
        return out;
    }
    out.ok             = true;
    out.startPosIndex  = out.run - 1;
    out.startPosNumber = poses[out.startPosIndex].index + 1;
    out.percent        = poses[out.startPosIndex].percent;
    return out;
}

Decision evaluate(Profile const& profile,
                  std::vector<StartPosInfo> const& poses,
                  bool globallyEnabled,
                  bool fromZero,
                  bool alreadyTriggered,
                  bool transitionBusy,
                  bool alive,
                  bool paused,
                  float playerX,
                  float spawnX) {
    Decision out;
    out.target = resolveTarget(profile, poses);

    if (!globallyEnabled) { out.reason = "Auto-switch is disabled in settings."; return out; }
    if (!profile.enabled) { out.reason = "This profile's auto-switch is off."; return out; }
    if (transitionBusy) { out.reason = "A level switch is already in progress."; return out; }
    if (alreadyTriggered) { out.reason = "Already switched on this attempt."; return out; }
    if (!fromZero) { out.reason = "Only triggers when playing from 0% (no StartPos)."; return out; }
    if (!alive) { out.reason = "Player is not alive."; return out; }
    if (paused) { out.reason = "Paused."; return out; }
    if (profile.originalLevelID <= 0) { out.reason = "No original level ID set for this profile."; return out; }
    if (!out.target.ok) { out.reason = out.target.reason; return out; }

    const auto& pose = poses[out.target.startPosIndex];
    if (pose.x <= spawnX + 10.f) {
        out.reason = "Target StartPos is at the spawn point; nothing to switch on.";
        return out;
    }
    if (spawnX > pose.x + 2.f) {
        out.reason = "Spawned after the target StartPos; play from 0% to trigger it.";
        return out;
    }
    if (playerX + 2.f < pose.x) {
        out.reason = "Target StartPos #" + std::to_string(out.target.startPosNumber) + " not reached yet.";
        return out;
    }

    out.trigger = true;
    out.originalLevelID = profile.originalLevelID;
    out.reason = "Reached StartPos #" + std::to_string(out.target.startPosNumber) + ".";
    return out;
}

std::string cloneStatsKey(Profile const& profile) {
    return profile.statsKey.empty() ? profile.key : profile.statsKey;
}

void advanceAfterSwitch(Profile& profile) {
    profile.nextRun = std::min(profile.nextRun + 1, 2000000000);
    ++profile.switches;
}

std::string encodeName(std::string const& name) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (std::isalnum(c) || c == '.' || c == '_' || c == '-') {
            out.push_back(static_cast<char>(c));
        } else {
            static constexpr char HEX[] = "0123456789ABCDEF";
            out.push_back('%');
            out.push_back(HEX[c >> 4]);
            out.push_back(HEX[c & 0x0F]);
        }
    }
    return out.empty() ? "_" : out;
}

std::string decodeName(std::string const& encoded) {
    std::string out;
    out.reserve(encoded.size());
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '%' && i + 2 < encoded.size()) {
            const int hi = hexValue(encoded[i + 1]);
            const int lo = hexValue(encoded[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(encoded[i]);
    }
    return out == "_" ? "" : out;
}

std::string profileSavePath() {
    return autoSwitchSavePath();
}

ProfileStore& ProfileStore::get() {
    static ProfileStore instance;
    return instance;
}

void ProfileStore::loadIfNeeded() {
    if (m_loaded) return;
    m_loaded = true;

    std::ifstream file(profileSavePath());
    if (!file) return;
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream stream(line);
        std::string tag, key, encodedName, encodedStats;
        Profile profile;
        int enabled = 1;
        if (!(stream >> tag)) continue;
        if (tag == "ORIGINAL") {
            int id = 0;
            if (stream >> id >> key && id > 0) m_originalProfiles[id] = key;
            continue;
        }
        if (tag == "CHECKPOINT") {
            StartPosInfo point;
            if (stream >> key >> point.index >> point.x >> point.y >> point.percent) {
                if (auto it = m_profiles.find(key); it != m_profiles.end() && point.index >= 0 &&
                    std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.percent) &&
                    point.percent > 0.f && point.percent <= 100.f) {
                    point.object = nullptr;
                    it->second.checkpoints.push_back(point);
                }
            }
            continue;
        }
        if (tag != "PROFILE") continue;
        if (!(stream >> key >> encodedName >> profile.originalLevelID
                     >> profile.nextRun >> enabled >> profile.switches)) continue;
        profile.key     = key;
        profile.statsKey = key;
        if (stream >> encodedStats && !encodedStats.empty() && encodedStats != "_") {
            profile.statsKey = decodeName(encodedStats);
        }
        // v1.12.0 fields are optional: older profile files end after statsKey.
        std::string encodedBackName;
        int backID = 0;
        if (stream >> backID) {
            profile.backLevelID = (backID > 0 && parseLevelID(std::to_string(backID))) ? backID : 0;
            if (stream >> encodedBackName) profile.backName = decodeName(encodedBackName);
        }
        profile.name    = decodeName(encodedName);
        profile.enabled = enabled != 0;
        profile.nextRun = std::max(1, profile.nextRun);
        if (parseLevelID(std::to_string(profile.originalLevelID))) {
            m_profiles[key] = std::move(profile);
        } else {
            profile.originalLevelID = 0; // never load an invalid target
            m_profiles[key] = std::move(profile);
        }
    }
    for (auto& [key, p] : m_profiles) {
        std::stable_sort(p.checkpoints.begin(), p.checkpoints.end(), [](auto const& a, auto const& b) { return a.index < b.index; });
    }
}

Profile& ProfileStore::forLevel(std::string const& key, std::string const& name) {
    loadIfNeeded();
    auto [it, inserted] = m_profiles.try_emplace(key);
    if (inserted || (it->second.name.empty() && !name.empty())) {
        it->second.key  = key;
        it->second.name = name;
    }
    return it->second;
}

Profile* ProfileStore::find(std::string const& key) {
    loadIfNeeded();
    auto it = m_profiles.find(key);
    return it == m_profiles.end() ? nullptr : &it->second;
}

Profile* ProfileStore::forOriginal(int id) {
    loadIfNeeded();
    if (auto chosen = m_originalProfiles.find(id); chosen != m_originalProfiles.end()) {
        auto* p = find(chosen->second);
        if (p && p->originalLevelID == id) return p;
    }
    Profile* unique = nullptr;
    for (auto& [key, p] : m_profiles) {
        if (p.originalLevelID != id) continue;
        if (unique) return nullptr; // Ambiguous legacy links: never silently mix clones.
        unique = &p;
    }
    return unique;
}

bool ProfileStore::hasOriginal(int id) {
    loadIfNeeded();
    if (id <= 0) return false;
    for (auto const& [key, p] : m_profiles) if (p.originalLevelID == id) return true;
    return false;
}

bool ProfileStore::link(std::string const& key, int id) {
    auto* profile = find(key);
    if (!profile || !parseLevelID(std::to_string(id))) return false;
    const int old = profile->originalLevelID;
    if (old != id) {
        if (auto it = m_originalProfiles.find(old); it != m_originalProfiles.end() && it->second == key)
            m_originalProfiles.erase(it);
        profile->nextRun = 1;
    }
    profile->originalLevelID = id;
    m_originalProfiles[id] = key;
    return true;
}

bool ProfileStore::capture(std::string const& key, std::vector<StartPosInfo> const& poses) {
    auto* p = find(key);
    if (!p || poses.empty()) return false;
    std::vector<StartPosInfo> clean;
    for (auto point : poses) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.percent) ||
            point.percent <= 0.f || point.percent > 100.f) continue;
        point.index = static_cast<int>(clean.size());
        point.object = nullptr;
        clean.push_back(point);
    }
    if (clean.empty()) return false;
    p->checkpoints = std::move(clean);
    return true;
}

bool ProfileStore::rememberOrigin(std::string const& key, int levelID, std::string const& name) {
    auto* p = find(key);
    if (!p) return false;
    // Nothing usable to remember: leave the existing back target untouched so a
    // failed save can never wipe a working Back button.
    const bool validID = levelID > 0 && parseLevelID(std::to_string(levelID));
    if (!validID && name.empty()) return false;
    p->backLevelID = validID ? levelID : 0;
    p->backName = name;
    return true;
}

std::string ProfileStore::originalStatsKey(Profile const& p) const {
    return "original-zero-" + std::to_string(p.originalLevelID) + "-" + encodeName(p.key);
}

void ProfileStore::save() {
    loadIfNeeded();
    std::ofstream file(profileSavePath(), std::ios::trunc);
    if (!file) {
        reportAutoSwitchSaveFailure();
        return;
    }
    for (auto const& [key, profile] : m_profiles) {
        file << "PROFILE " << key << ' ' << encodeName(profile.name) << ' '
             << profile.originalLevelID << ' ' << std::max(1, profile.nextRun) << ' '
             << (profile.enabled ? 1 : 0) << ' ' << profile.switches << ' '
             << encodeName(profile.statsKey) << ' '
             << profile.backLevelID << ' ' << encodeName(profile.backName) << '\n';
        for (auto const& point : profile.checkpoints) {
            file << "CHECKPOINT " << key << ' ' << point.index << ' ' << point.x << ' ' << point.y
                 << ' ' << point.percent << '\n';
        }
    }
    for (auto const& [id, key] : m_originalProfiles) file << "ORIGINAL " << id << ' ' << key << '\n';
}

std::size_t ProfileStore::size() const {
    return m_profiles.size();
}

void ProfileStore::resetForTests() {
    m_profiles.clear();
    m_originalProfiles.clear();
    m_loaded = false;
}
}
