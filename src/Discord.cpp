#include "Discord.hpp"

#include "Mod.hpp"
#include "RunReports.hpp"
#include "Tracker.hpp"
#include "UI/RecapText.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>

#include <algorithm>
#include <cctype>
#include <deque>
#include <map>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace sp::discord {
namespace {
    struct Job {
        std::string content;
        std::string dedupe;    // non-empty: skip when this key was already sent
        bool        force = false;
    };

    std::deque<Job>          g_queue;
    bool                     g_busy = false;
    std::vector<std::string> g_sentKeys;

    std::string trim(std::string s) {
        auto notSpace = [](unsigned char c) { return !std::isspace(c); };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
        s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
        return s;
    }

    void toast(std::string const& message) {
        if (!settings().discordToasts) return;
        Notification::create(message)->show();
    }

    void sendNext();

    /// Actually posts one job, then continues with the queue from the callback.
    void post(Job job) {
        g_busy = true;

        // Escape the text for JSON: quotes, backslashes and control characters.
        std::string raw = "{\"content\":\"";
        for (char c : job.content) {
            switch (c) {
                case '"':  raw += "\\\""; break;
                case '\\': raw += "\\\\"; break;
                case '\n': raw += "\\n";  break;
                case '\r': raw += "\\r";  break;
                case '\t': raw += "\\t";  break;
                default:
                    if (static_cast<unsigned char>(c) < 0x20) {
                        char buffer[8];
                        std::snprintf(buffer, sizeof buffer, "\\u%04x", c);
                        raw += buffer;
                    } else {
                        raw += c;
                    }
            }
        }
        raw += "\"}";

        ByteVector bytes(raw.begin(), raw.end());

        auto req = web::WebRequest();
        req.header("Content-Type", "application/json");
        req.timeout(asp::Duration::fromSecs(15));
        req.body(std::move(bytes));

        geode::async::spawn(
            [req = std::move(req), url = savedUrl()]() mutable {
                return req.post(url, Mod::get());
            },
            [job = std::move(job)](web::WebResponse res) mutable {
                g_busy = false;
                if (res.ok() || res.code() == 204) {
                    if (!job.dedupe.empty()) g_sentKeys.push_back(job.dedupe);
                    toast("Discord recap sent.");
                } else if (res.cancelled()) {
                    // URL changed or tracking was turned off: stay quiet.
                } else if (res.code() == 401 || res.code() == 403 || res.code() == 404) {
                    toast(fmt::format("Discord refused the webhook ({})", res.code()));
                } else {
                    toast(fmt::format("Discord recap failed ({})", res.code()));
                }
                sendNext();
            }
        );
    }

    void sendNext() {
        if (g_busy) return;
        while (!g_queue.empty()) {
            auto job = std::move(g_queue.front());
            g_queue.pop_front();

            if (!job.dedupe.empty() && !job.force) {
                const bool seen = std::find(g_sentKeys.begin(), g_sentKeys.end(), job.dedupe)
                                  != g_sentKeys.end();
                if (seen) continue;    // already reported; drop it quietly
            }

            const std::string url = savedUrl();
            if (url.empty() || !validWebhookUrl(url)) {
                toast("Discord webhook URL is missing or invalid.");
                continue;
            }
            post(std::move(job));
            return;
        }
    }
}

bool validWebhookUrl(std::string const& url) {
    const std::string clean = trim(url);
    if (clean.size() < 20 || clean.size() > 400) return false;
    // https only: an http URL would send the token in clear text.
    const std::string prefix = "https://";
    if (clean.compare(0, prefix.size(), prefix) != 0) return false;
    // Accept discord.com / discordapp.com / ptb.discord.com style hosts.
    const std::string hostAndPath = clean.substr(prefix.size());
    const std::string api = "/api/webhooks/";
    const auto apiPos = hostAndPath.find(api);
    if (apiPos == std::string::npos) return false;

    const std::string host = hostAndPath.substr(0, apiPos);
    if (host.find("discord") == std::string::npos) return false;

    // .../api/webhooks/<id>/<token> with a numeric id and a real token.
    const std::string rest = hostAndPath.substr(apiPos + api.size());
    const auto slash = rest.find('/');
    if (slash == std::string::npos) return false;
    const std::string id = rest.substr(0, slash);
    std::string token = rest.substr(slash + 1);
    // Allow an optional query string (?thread_id=...).
    if (const auto q = token.find('?'); q != std::string::npos) token = token.substr(0, q);
    if (id.size() < 5 || token.size() < 20) return false;
    if (!std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
        return false;
    if (std::any_of(token.begin(), token.end(), [](unsigned char c) { return std::isspace(c) != 0; }))
        return false;
    return true;
}

std::string savedUrl() {
    return trim(settings().discordUrl);
}

bool configured() {
    return settings().discordEnabled && validWebhookUrl(savedUrl());
}

bool sendText(std::string const& content) {
    if (!settings().discordEnabled) return false;
    if (content.empty()) return false;
    const std::string url = savedUrl();
    if (!validWebhookUrl(url)) {
        toast("Discord webhook URL is missing or invalid.");
        return false;
    }
    g_queue.push_back({ content, "", true });
    sendNext();
    return true;
}

bool sendRunRecap(std::string const& levelKey, bool force) {
    if (!settings().discordEnabled) return false;
    const std::string url = savedUrl();
    if (!validWebhookUrl(url)) {
        toast("Discord webhook URL is missing or invalid.");
        return false;
    }

    auto& tracker = Tracker::get();
    // Only recap the level the player is actually in.
    if (!levelKey.empty() && !tracker.belongsTo(levelKey)) return false;
    if (!tracker.hasStartPos()) return false;

    // Snapshot every Run. The active Run lives in sessions(), so copy it over
    // the (possibly stale) entry in runs() before adding it to the recap.
    std::vector<std::pair<int, std::vector<Session>>> runs;
    for (auto const& [run, list] : tracker.runs()) {
        if (run != tracker.runNumber()) runs.emplace_back(run, list);
    }
    runs.emplace_back(tracker.runNumber(), tracker.sessions());
    // Keep the recap in Run order, whichever Run happened to be active.
    std::sort(runs.begin(), runs.end(),
              [](auto const& a, auto const& b) { return a.first < b.first; });

    const int poses = static_cast<int>(tracker.startPoses().size());
    const std::string text = recap::levelRecap(tracker.levelName(), poses, runs);
    if (text.empty()) {
        toast("Discord recap skipped: no tracked sessions yet.");
        return false;
    }

    const std::string dedupe = fmt::format("{}#{}#{}", levelKey, tracker.runNumber(),
                                           tracker.sessionNumber());
    g_queue.push_back({ text, dedupe, force });
    sendNext();
    return true;
}

void cancelPending() {
    g_queue.clear();
    g_sentKeys.clear();
}

} // namespace sp::discord
