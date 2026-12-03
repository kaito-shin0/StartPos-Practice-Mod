#pragma once

// Discord progress recaps.
//
// Recaps are opt-in: with no webhook URL saved nothing is ever sent. The URL is
// validated before use (https, discord.com/api/webhooks/...), and posts are
// queued one at a time so a slow network cannot flood or reorder them.

#include <string>

namespace sp::discord {
    /// True when a usable https Discord webhook URL is saved in the settings.
    bool configured();

    /// Checks that `url` looks like a Discord incoming webhook we may post to.
    /// Rejects http, other hosts, empty ids and anything with whitespace.
    bool validWebhookUrl(std::string const& url);

    /// The saved URL, trimmed of surrounding whitespace, or "" when unset.
    std::string savedUrl();

    /// Queues a recap of this level's tracked Runs. `force` sends even when the
    /// same recap was already sent for this Run/level; without it, duplicate
    /// completions are dropped. Returns false when nothing was queued (disabled,
    /// no URL, or invalid URL).
    bool sendRunRecap(std::string const& levelKey, bool force = false);

    /// Queues a short plain notification, e.g. "Run 2 complete".
    bool sendText(std::string const& content);

    /// Drops anything still queued. Called when the URL changes or tracking is
    /// turned off, so a stale recap can never be delivered later.
    void cancelPending();
}
