#pragma once

#include "RunReports.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace sp::discord {
    inline bool sameHeader(std::string_view a, std::string_view b) {
        if (a.size() != b.size()) return false;
        auto lower = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
        for (std::size_t i = 0; i < a.size(); ++i) if (lower(a[i]) != lower(b[i])) return false;
        return true;
    }

    inline bool digits(std::string_view text) {
        return !text.empty() && text.size() <= 24 && text.find_first_not_of("0123456789") == text.npos;
    }

    // Allow Discord incoming webhooks only. A token must never be forwarded
    // through an arbitrary host, user-info URL, redirect, or local-network URL.
    inline std::optional<std::string> normalizeWebhook(std::string text) {
        auto begin = text.find_first_not_of(" \t\r\n");
        if (begin == text.npos) return std::nullopt;
        text = text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
        if (text.size() > 2048 || !text.starts_with("https://") || text.find_first_of("\r\n\t #\\") != text.npos)
            return std::nullopt;
        auto hostEnd = text.find('/', 8);
        if (hostEnd == text.npos) return std::nullopt;
        const auto host = text.substr(8, hostEnd - 8);
        if (host != "discord.com" && host != "discordapp.com" &&
            host != "canary.discord.com" && host != "ptb.discord.com") return std::nullopt;
        auto path = text.substr(hostEnd);
        std::string query;
        if (auto q = path.find('?'); q != path.npos) {
            query = path.substr(q + 1);
            path.resize(q);
        }
        if (path.ends_with('/')) path.pop_back();
        if (!path.starts_with("/api/")) return std::nullopt;
        path.erase(0, 5);
        if (path.starts_with('v')) {
            const auto slash = path.find('/');
            if (slash == path.npos || !digits(path.substr(1, slash - 1))) return std::nullopt;
            path.erase(0, slash + 1);
        }
        if (!path.starts_with("webhooks/")) return std::nullopt;
        path.erase(0, 9);
        auto slash = path.find('/');
        if (slash == path.npos || !digits(path.substr(0, slash))) return std::nullopt;
        const auto token = path.substr(slash + 1);
        if (token.empty() || token.size() > 256 ||
            token.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.") != token.npos)
            return std::nullopt;

        std::string thread;
        std::istringstream parts(query);
        std::string part;
        while (std::getline(parts, part, '&')) {
            if (part == "wait=true" || part == "wait=false" || part.empty()) continue;
            if (part.starts_with("thread_id=") && thread.empty() && digits(part.substr(10))) {
                thread = part.substr(10);
            } else return std::nullopt;
        }
        return "https://discord.com/api/v10/webhooks/" + path + "?wait=true" +
               (thread.empty() ? "" : "&thread_id=" + thread);
    }

    struct DeliveryPlan {
        bool retry = false;
        bool suspend = false;       // the URL itself is wrong: stop until the user fixes it
        bool forget = false;        // the recap was NOT delivered: allow sending it again later
        double delaySeconds = 2.0;  // app pacing, not an assumed Discord limit
    };

    inline DeliveryPlan planResponse(int code, int retries, double retryAfter, double resetAfter, bool exhausted) {
        DeliveryPlan out;
        if (exhausted && std::isfinite(resetAfter) && resetAfter > 0.0)
            out.delaySeconds = std::max(out.delaySeconds, resetAfter + 0.25);
        if (code >= 200 && code < 300) return out;

        // Whatever went wrong, a recap that was not delivered must never block
        // the same recap from being sent again later.
        out.forget = true;
        if (code == 429) {
            if (!std::isfinite(retryAfter) || retryAfter <= 0.0) retryAfter = 5.0;
            out.delaySeconds = std::max(out.delaySeconds, retryAfter + 0.25);
            out.retry = retries < 2;
            out.forget = !out.retry;
        } else if (code == 401 || code == 403 || code == 404 || (code >= 300 && code < 400)) {
            out.suspend = true;
        } else if (code >= 400 && code < 500) {
            // 400 / 413 / 422: only THIS payload was refused. Drop it and keep
            // the sender alive, instead of silencing every later recap.
        } else {
            // Timeout, no response or 5xx: Discord may or may not have created
            // the message. Do not blindly repeat an ambiguous POST.
            out.delaySeconds = std::max(out.delaySeconds, 5.0);
        }
        if (out.delaySeconds > 3600.0) { out.suspend = true; out.retry = false; }
        return out;
    }

    /// Text for a toast after a failed delivery. Never contains the URL.
    inline std::string failureText(int code) {
        const auto http = std::to_string(code);
        if (code == 401 || code == 403 || code == 404)
            return "Discord rejected the webhook (HTTP " + http + "). Check the URL in the mod settings.";
        if (code == 429) return "Discord rate limit hit. Recap not sent.";
        if (code >= 400 && code < 500) return "Discord rejected the recap (HTTP " + http + ").";
        if (code >= 500) return "Discord had a server error (HTTP " + http + "). Recap not sent.";
        if (code >= 300) return "Discord redirected the request (HTTP " + http + "). Check the URL.";
        return "Could not reach Discord. Check your connection. Recap not sent.";
    }

    inline std::string reportFingerprint(ProgressReport const& r) {
        std::ostringstream out;
        out << static_cast<int>(r.event) << ':' << r.levelKey << ':' << r.runNumber << ':' << r.linkedName << ':';
        auto addRuns = [&](std::vector<RunReport> const& runs) {
            out << '[';
            for (auto const& run : runs) {
                auto const& t = run.totals;
                out << run.number << '/' << t.attempts << '/' << t.deaths << '/' << t.seconds
                    << '/' << t.bestFluke << '/' << t.completed << '/' << t.manualChecks << ';';
                for (auto const& fluke : run.flukes) {
                    out << fluke.startPosIndex << '/' << fluke.from << '/' << fluke.goal << '/' << fluke.reached << ';';
                }
            }
            out << ']';
        };
        addRuns(r.runs);
        addRuns(r.linkedRuns);
        return out.str();
    }

    enum class Seen { New, RecentDuplicate, OldDuplicate };

    class RecentReports {
        struct Entry { std::string key; double at; };
        std::deque<Entry> m_entries;
    public:
        /// `now` is seconds from any monotonic clock. A duplicate within `quiet`
        /// seconds is the same exit reported by several hooks (stay silent); an
        /// older duplicate means "nothing new since the last recap".
        Seen accept(std::string key, double now, double quiet = 20.0) {
            for (auto const& e : m_entries) {
                if (e.key == key) return now - e.at <= quiet ? Seen::RecentDuplicate : Seen::OldDuplicate;
            }
            if (m_entries.size() == 128) m_entries.pop_front();
            m_entries.push_back({std::move(key), now});
            return Seen::New;
        }
        void forget(std::string const& key) {
            m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
                [&](Entry const& e) { return e.key == key; }), m_entries.end());
        }
        void clear() { m_entries.clear(); }
    };

    enum class EnqueueResult { Queued, Disabled, BadUrl, Paused, Empty, QueueFull, DuplicateRecent, DuplicateOld };

    /// What to tell the player when a recap was not queued. Empty = say nothing.
    /// `manual` is the Send recap button, which gets an answer in every case.
    inline std::string describe(EnqueueResult result, bool manual) {
        switch (result) {
            case EnqueueResult::Queued:
                return manual ? "Sending the recap to Discord..." : "";
            case EnqueueResult::Disabled:
                return manual ? "Turn on Discord notifications in the mod settings first." : "";
            case EnqueueResult::BadUrl:
                return "Discord webhook URL is missing or invalid. Check the mod settings.";
            case EnqueueResult::Paused:
                return "Discord is paused after a webhook error. Fix the URL, then toggle notifications.";
            case EnqueueResult::Empty:
                return manual ? "No tracked runs yet - nothing to send." : "Discord recap skipped: no tracked runs yet.";
            case EnqueueResult::QueueFull:
                return "Discord queue is full. This recap was dropped.";
            case EnqueueResult::DuplicateRecent:
                return "";
            case EnqueueResult::DuplicateOld:
                return "Discord recap skipped: nothing new since the last one.";
        }
        return "";
    }
}
