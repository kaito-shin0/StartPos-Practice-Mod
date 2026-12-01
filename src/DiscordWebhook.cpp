#include "DiscordWebhook.hpp"
#include "Mod.hpp"
#include "WebhookPayload.hpp"
#include "WebhookPolicy.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <arc/time/Sleep.hpp>
#include <chrono>
#include <deque>

using namespace geode::prelude;

namespace sp::discord {
namespace {
    double nowSeconds() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

    /// Short in-game message. Deferred to the next frame so it is safe to call
    /// while a level is being torn down. It never contains the webhook URL.
    void toast(std::string text, NotificationIcon icon) {
        if (!sp::settings().discordToasts || text.empty()) return;
        Loader::get()->queueInMainThread([text = std::move(text), icon] {
            Notification::create(text, icon, 4.f)->show();
        });
    }

    std::optional<std::string> responseHeader(web::WebResponse const& response, std::string_view key) {
        // SDK 6.0.0 preserves header casing; HTTP/2 normally returns lowercase.
        if (auto value = response.header(key)) return std::string(*value);
        for (auto const& name : response.headers()) {
            if (sameHeader(name, key)) {
                if (auto value = response.header(name)) return std::string(*value);
            }
        }
        return std::nullopt;
    }

    double headerNumber(web::WebResponse const& response, std::string_view key) {
        auto value = responseHeader(response, key);
        if (!value) return 0.0;
        try {
            const double n = std::stod(*value);
            return std::isfinite(n) && n >= 0.0 ? n : 0.0;
        } catch (...) { return 0.0; }
    }

    struct Job {
        ProgressReport report;
        std::string key;
        int retries = 0;
    };

    class Sender {
        static constexpr std::size_t QUEUE_LIMIT = 16;
        std::string m_url;
        bool m_wanted = false;      // the player switched notifications on
        bool m_enabled = false;     // ...and the URL is valid
        bool m_suspended = false;   // the webhook itself was rejected
        bool m_busy = false;
        std::uint64_t m_generation = 0;
        std::deque<Job> m_queue;
        RecentReports m_recent;
        async::TaskHolder<web::WebResponse> m_request;
        async::TaskHolder<void> m_delay;

        void pump() {
            if (!m_enabled || m_suspended || m_busy || m_queue.empty()) return;
            m_busy = true;
            const auto generation = m_generation;
            const auto url = m_url;
            const auto report = m_queue.front().report;

            // Geode runs this coroutine off the GD thread. It owns value
            // snapshots only: no PlayLayer/Tracker/CCNode access after exit.
            m_request.spawn("StartPos Discord POST", [url, report]() -> arc::Future<web::WebResponse> {
                auto request = web::WebRequest();
                request.timeout(asp::Duration::fromSecs(15));
                request.certVerification(true);
                request.followRedirects(false);
                request.header("Content-Type", "application/json");
                request.bodyJSON(buildPayload(report));
                co_return co_await request.post(url);
            }, [this, generation](web::WebResponse response) {
                // TaskHolder invokes this on the main thread, even after a
                // scene change. Settings changes invalidate stale callbacks.
                if (generation != m_generation) return;
                if (m_queue.empty()) { m_busy = false; return; }

                const int code = response.code();
                double retryAfter = headerNumber(response, "Retry-After");
                if (code == 429) {
                    if (auto json = response.json(); json.isOk()) {
                        auto retry = json.unwrap().get("retry_after");
                        if (retry.isOk()) retryAfter = std::max(retryAfter, retry.unwrap().asDouble().unwrapOr(0.0));
                    }
                }
                const bool exhausted = responseHeader(response, "X-RateLimit-Remaining").value_or("1") == "0";
                auto plan = planResponse(code, m_queue.front().retries, retryAfter,
                    headerNumber(response, "X-RateLimit-Reset-After"), exhausted);
                const bool wasManual = m_queue.front().report.event == ReportEvent::ManualRecap;
                const std::string key = m_queue.front().key;

                if (response.ok()) {
                    log::info("[StartPos Discord] Recap delivered (HTTP {})", code);
                    toast(wasManual ? "Discord recap sent." : "Discord run summary sent.", NotificationIcon::Success);
                } else {
                    // Never log the URL, token, payload or response body.
                    log::warn("[StartPos Discord] Delivery returned HTTP {}; {}", code,
                        plan.retry ? "retry scheduled" : "not retrying this recap");
                    if (!plan.retry) toast(failureText(code), NotificationIcon::Error);
                    if (plan.forget) m_recent.forget(key);
                }

                if (plan.retry) ++m_queue.front().retries;
                else m_queue.pop_front();

                if (plan.suspend) {
                    m_suspended = true;
                    m_queue.clear();
                    m_busy = false;
                    log::warn("[StartPos Discord] Delivery paused; fix the URL and toggle notifications to resume");
                    return;
                }
                const auto delay = static_cast<std::uint64_t>(std::ceil(plan.delaySeconds * 1000.0));
                m_delay.spawn("StartPos Discord cooldown", arc::sleep(asp::Duration::fromMillis(delay)), [this, generation] {
                    if (generation != m_generation) return;
                    m_busy = false;
                    pump();
                });
            });
        }

    public:
        void configure(bool wanted, std::string const& raw) {
            auto normalized = normalizeWebhook(raw);
            const bool active = wanted && normalized.has_value();
            const auto nextURL = active ? *normalized : std::string();
            m_wanted = wanted;
            if (active == m_enabled && nextURL == m_url) return;

            ++m_generation;
            m_request.cancel();
            m_delay.cancel();
            m_queue.clear();
            m_recent.clear();
            m_busy = false;
            m_suspended = false;
            m_enabled = active;
            m_url = nextURL;
        }

        EnqueueResult enqueue(ProgressReport report, bool force) {
            if (!m_wanted) return EnqueueResult::Disabled;
            if (!m_enabled) return EnqueueResult::BadUrl;
            if (m_suspended) return EnqueueResult::Paused;
            if (report.runs.empty()) return EnqueueResult::Empty;
            if (m_queue.size() >= QUEUE_LIMIT) {
                log::warn("[StartPos Discord] Queue full; recap dropped");
                return EnqueueResult::QueueFull;
            }

            auto key = reportFingerprint(report);
            const auto seen = m_recent.accept(key, nowSeconds());
            if (seen != Seen::New && !force) {
                return seen == Seen::RecentDuplicate ? EnqueueResult::DuplicateRecent
                                                     : EnqueueResult::DuplicateOld;
            }
            m_queue.push_back({std::move(report), std::move(key), 0});
            pump();
            return EnqueueResult::Queued;
        }
    };

    Sender& sender() {
        static Sender instance;
        return instance;
    }
}

void configure(bool enabled, std::string const& url) { sender().configure(enabled, url); }

EnqueueResult enqueue(ProgressReport report, bool force) {
    return sender().enqueue(std::move(report), force);
}

void notify(EnqueueResult result) {
    const bool soft = result == EnqueueResult::DuplicateOld || result == EnqueueResult::Empty;
    toast(describe(result, false), soft ? NotificationIcon::Info : NotificationIcon::Warning);
}
}
