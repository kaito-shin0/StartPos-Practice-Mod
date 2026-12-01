#pragma once
#include "RunReports.hpp"
#include "WebhookPolicy.hpp"
#include <string>

namespace sp::discord {
    // Main-thread entry points. The service outlives PlayLayer and owns its tasks.
    void configure(bool enabled, std::string const& url);

    /// Queues a recap. `force` skips the "identical recap already sent" check
    /// (used by the manual Send recap button). Silent: see notify().
    EnqueueResult enqueue(ProgressReport report, bool force = false);

    /// Shows a short toast when a recap was skipped or could not be queued.
    /// Deferred to the next frame, so it is safe while a level is being destroyed.
    void notify(EnqueueResult result);
}
