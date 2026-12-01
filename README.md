# StartPos Practice+ (v1.12.4)

**by KaitoShin0. Android64-first.** The internal ID stays
`waffleworks.startpos-practice` so this replaces the existing mod and keeps its
settings, webhook URL and practice history. Do not rename the package ID.

A StartPos practice assistant with Blitzkrieg-style **Run progression** and a
**goal indicator** for Geometry Dash 2.2091 (Geode 6.0.0).

## Original-level tracking: every session starts at 0%

1. Open the StartPos copy, pause, and choose **Practice+ / Profile**.
2. Enter the rated original's level ID and tap **Save link**. This saves the
   clone's checkpoint positions/percentages with the ID. For a v1.9 profile,
   revisit the clone and save the link once to create the missing checkpoint map.
3. Tap **Open original**, or open that original normally later.
4. The original is recognized by ID. Its menu shows **Session 1: 0% -> SP1**,
   **Session 2: 0% -> SP2**, through **Session N: 0% -> SPN**. Select any target
   with **Track**, then restart normally from 0%. Selection does not teleport.

One target belongs to each physical attempt. Reaching it can select the next Run
for the next attempt, but the current attempt continues normally and can record
a fluke. Original targets are percentages copied from the clone, not injected
StartPos objects. Use a clone with matching layout/timing. Percentages remain
estimates unless calibrated in the clone; edited copies may not align perfectly.

Original stats use their own `original-zero-<id>-<profile>` key. Clone stats and
existing checklists are preserved. Multiple clones keep separate maps; the last
explicitly saved link selects which clone map an original uses. Re-save another
clone's link to select it. Ambiguous legacy links are not silently merged.

## Visual fix and Back button (v1.12.0)

A level switch now runs a one-shot visual repair pass on the new level: object
layer and scene scale back to 1.0, wave trail re-matched to the player, and orbs
whose base scale arrived halved are rewound so they pulse again. It runs for a
few frames only on switched entries, and never changes positions, physics,
hitboxes or level data.

While playing a linked original, the pause menu shows **Back**. It reopens the
StartPos copy in a fresh `PlayLayer`, so the copy starts from its own 0% instead
of restoring a mid-level state. The copy is remembered per profile (uploaded ID
or local name) in `auto-switch-profiles.txt`; older profile files still load, and
Back appears once a link has been saved again.

### Known limit of the orb fix

The repair restores three things it can measure: the level's object-layer/scene
scale, the wave trail's scale and thickness, and orbs whose **authored** scale
(`m_startScaleX/Y`) arrived halved. If your orbs still look small and still do
not pulse after v1.12.4, then the cause is not one of those values and this
repair cannot reach it. In that case the honest answer is that this mod does not
fix your orb problem, and it should be left disabled rather than guessed at:
forcing arbitrary scales onto objects risks changing hitboxes and gameplay.

## Original guard (not a ban guarantee)

- On linked originals, this mod's Jump, auto-jump and StartPos switching are
  locked in both the UI and runtime handlers, including native switcher entry points.
- The original level string, physics, song, spawn and normal completions are
  not edited. Clone transitions create a fresh original PlayLayer.
- Recording requires a normal attempt observed at 0% (up to 0.5% initialization
  tolerance), with no StartPos, practice, test mode, replay or ignore-damage flag.
  Platformer progress is not recorded by this from-zero mode.
- Known assisted attempts are latched invalid; turning a cheat off mid-attempt
  does not make that attempt eligible. The guard requests GD's native test mode
  for detected assisted attempts and never clears that flag to force eligibility.
- **No mod can guarantee you will not be banned.** Unknown third-party cheats,
  speedhacks and server-side rules are outside this guard's control. Disable other
  cheats and begin a fresh normal attempt (re-enter the original if needed).
- Session goals are tracker milestones, not actual level completions. They do
  not call the game's completion or leaderboard-submission functions.

## Mobile menu

Three larger rows per page. Page arrows and the page label have their own row.
Auto/Profile/Send recap use a second row; Track/Prev/Next/Reset use a third.
Buttons have bounded dimensions and the popup scales to fit the screen.
On originals, a read-only goal overview replaces Jump controls and manual
checkboxes. Clone-only tools remain available on the copy.

## Clone run progression (5-StartPos example)

- **Run 1** (skip 0): `SP1->SP2`, `SP2->SP3`, `SP3->SP4`, `SP4->SP5`, `SP5->100%`
- **Run 2** (skip 1): `SP1->SP3`, `SP2->SP4`, `SP3->SP5`, `SP4->100%`
- **Run 3** (skip 2): `SP1->SP4`, `SP2->SP5`, `SP3->100%`
- **Run 4** (skip 3): `SP1->SP5`, `SP2->100%`
- **Run 5** (skip 4): `SP1->100%`

Advance with **Next Run** in the `Practice+` pause menu, or automatically by
completing every session in the current Run.

## Run auto-switch (clone -> original)

For a modified / clone level (such as a Blitzkrieg clone) played **from 0%**:

- **Run 1 targets StartPos #1**, Run 2 targets StartPos #2, Run N targets StartPos #N.
- When you reach/pass that StartPos, the configured **original rated level** opens in a
  fresh `PlayLayer` scene. The imported original tracking runs only from 0%.
  Switching does not advance the target by itself.

Profiles are **per level** and stored separately in
`auto-switch-profiles.txt`, so two clones never share or overwrite run targets or IDs:

| Where | What |
| --- | --- |
| Mod settings | `auto-switch-enabled`, default original level ID (used on first visit) |
| Pause -> Practice+ -> **Profile** | Save original ID + checkpoint map, choose target, enable profile, **Open original** |

Guards: empty/invalid IDs (must be 1-2,000,000,000), missing StartPos #N,
playing from a StartPos (not 0%), death/pause, one trigger per attempt, and
overlapping transitions are all ignored. One download request is made and its
cached result is polled asynchronously; incomplete level data is not launched.
The target must be a rated Demon. Leaving the source scene cancels a late handoff.
A failed load does not advance the target or mix clone/original statistics.

## Auto-Jump Between Sessions & Music Sync

These tools are **clone-only**. They cannot execute on a linked original.

- **Auto-Jump on session completion:** when you complete a session (e.g. Session 10), you keep playing your attempt to get the best fluke you can. As soon as you die (or respawn), the mod automatically teleports you to the next session:
  - **Backward (`10 -> 9 -> 8`, default):** `Session 10 -> Session 9 -> Session 8 -> ...`
  - **Forward (`5 -> 6 -> 7`):** `Session 5 -> Session 6 -> Session 7 -> ...`
- Toggle between **Backward (`Auto: 10->9`)**, **Forward (`Auto: 5->6`)**, and **Off (`Auto: Off`)** directly inside the `Practice+` pause menu or in Geode's mod settings (`auto-jump-session` and `auto-jump-direction`).
- **Music Sync on Jump:** jumping from a late StartPos (like StartPos 10) back to StartPos 1 runs `setActiveStartPosObject` + `resetLevelFromStart()` + `startMusic()` and re-verifies when `PauseLayer` resumes, so the song always plays from the new StartPos's exact offset instead of continuing from the old StartPos.

## Goal indicator

A marker on the progress bar at the end of the current session, with a label
under it. Settings:

| Setting | Default |
| --- | --- |
| Show goal indicator | on |
| Goal text | `Goal!` (empty = marker only) |
| Goal color | `#FFC828`, the gold of the info overlay |

The marker uses the exact progress-bar percent at each StartPos once you have
passed it, so it lines up with the bar even in levels where the bar is time
based.

## Install (Android 64-bit)

Copy `waffleworks.startpos-practice.geode` into:

    /storage/emulated/0/Android/media/com.geode.launcher/game/geode/mods/

and restart Geometry Dash through the Geode Launcher.

## Build

    geode sdk install
    geode sdk update v6.0.0
    geode sdk install-binaries --platform android64
    geode build -p android64 --ndk /path/to/android-ndk-r29 --config Release

## Discord setup

1. Create an incoming webhook in Discord: Server Settings / Integrations / Webhooks.
2. Open StartPos Practice+ / Settings / Discord progress updates in Geode.
3. Paste it into `discord-webhook-url` and enable `discord-webhook-enabled`.

Notifications default to **false** and the URL to an **empty string**. The URL is
stored in Geode's normal local settings, **not encrypted**. Treat it like a
password: it permits posting in that channel. Do not share screenshots or
settings files containing it. The website asks for no URL and sends no webhooks.

Only official HTTPS Discord incoming webhook URLs are accepted. Versioned and
unversioned URLs work; an optional `thread_id` query is supported. Forum/media
channels require an existing thread ID. No bot token is needed.

## Report scopes

| Trigger | Data included | Duplicate protection |
| --- | --- | --- |
| Manual **Send recap** button (`Practice+` menu) | ALL tracked Runs in this level, plus the level linked by your saved original ID | Always sends on tap (queued & rate-limited) |
| Run completion | All tracked Runs, including the finished attempt's fluke | First completion per Run until Reset, persisted across restarts |

### Titles: StartPos vs from 0%

Each message says where the run started, so the StartPos copy and the original
played from 0% are never confused:

- `Run 3 complete - StartPos`: a normal StartPos session run.
- `Run 3 complete - from 0% to StartPos`: a linked-original run that starts at 0%.
- `All-runs recap - StartPos` / `All-runs recap - from 0% to StartPos`: a recap of
  one side only.
- `All-runs recap - StartPos + from 0%`: both sides combined (see below).

### Manual all-runs recap (both sides)

All-runs recaps are triggered manually: pause the level, open **Practice+**, and
tap **Send recap**. There is no automatic webhook on level exit, so leaving a
level quietly saves your progress without posting anything until you press the
button (or finish a Run).

If the level is linked to an original ID (Practice+ -> Profile), the recap also
includes every Run saved on the other side: on a clone it adds the original's
from-0% runs, and on the original it adds the clone's StartPos runs. The totals
are added together, both level names/IDs are listed, and the Runs field keeps two
labelled groups (`StartPos runs` and `from 0% runs`) so two different "Run 1"
entries never look like the same run. Best flukes from both sides are ranked
together, each tagged `StartPos` or `from 0%`.

### Why a recap might be skipped (you will be told)

With "Show Discord status messages" on (default), a short in-game message says
what happened: `Discord level recap sent.`, `Discord recap skipped: nothing new
since the last one.`, `Discord recap skipped: no tracked runs yet.` (you chose
Skip or never enabled tracking), `Discord webhook URL is missing or invalid.`,
or the HTTP problem if Discord refused it. Messages never contain your URL.

Run progression happens when the last session becomes checked. Gameplay webhook
delivery waits until that physical attempt ends (death, level finish, restart,
Jump or exit), allowing a beyond-goal fluke to be captured. This does not delay
auto-next or gameplay. Checklist completions are sent immediately and labelled manual.
Next Run is a skip, not a clear: no completion is sent. Unchecking/rechecking a
completed Run cannot resend it. Reset clears that level's completion history.
Past completions are never posted retroactively.

## Counting and migration

Attempts count once when enabled tracking observes gameplay from a valid
StartPos. Each respawn clears the attempt latch; duplicate/dual-player death
callbacks cannot count again. Attempts retain their original Run identity if
Run progression changes mid-attempt. Paused/dead/completed frames add no time.

Old `practice-runs-v2.txt` saves keep their deaths, time, best %, checklist and
calibration. Historical attempt counts never existed, so reports label new
attempt counts as partial instead of assuming `attempts = deaths + 1`.

## Best flukes

Best flukes are ranked by **how many % are in between (`reached - from`)**:

- Start at SP8 (80%) and finish to 100% -> **20% in between** (`from 80% to 100% (20%)`).
- Start at SP7 (70%) and finish to 100% -> **30% in between** (`from 70% to 100% (30%)`) -> **new best fluke!**
- Start at SP1 (10%), pass your goal and reach 70% alive -> **60% in between** (`from 10% to 70% (60%)`) -> **beats both!**
- A lower later attempt never erases a higher record.
- The "from" value is the StartPos's exact progress-bar percent once you have
  passed it (otherwise the estimate).
- Merely reaching the goal is not a fluke. `--` means none recorded.
- A 100% fluke requires the level-completion callback, not progress-bar rounding.
- Goal markers and the live HUD remain attached to the original attempt until
  it respawns. Manual checkboxes and Jump cannot fabricate flukes.

Verified v1.4 gameplay bests beyond their targets migrate into best-fluke records.
Older unverified bests remain saved but are not guessed into new flukes. Each new
record and its target are saved in the existing practice data file.

## Where flukes are shown

- **In-game sidebar** (top right): the third line is `BEST FLUKE FROM 10% TO 70%`,
  the best fluke across every tracked Run of the level, or `BEST FLUKE --`.
- **Practice menu**: each session row shows `fluke from 10% to 70%` or `no fluke yet`.
- **Discord**: the `Best flukes` block lists the top three as **Fluke from 10% to
  70%** with a detail line (`SP1 | Run 3 | goal SP4 (40%)`).
- **Send recap** button (Practice+ menu): sends the all-runs recap immediately,
  without leaving the level and even if an identical recap was sent before. Use
  it to check your webhook.

## Mobile Discord layout

Both report types use short, full-width fields: all-run totals, up to three best
flukes with their StartPos/target, and a compact per-run breakdown. No dense
slash-separated session dump, no old "Best progress" field, and no unnecessary
`0h 0m` prefixes. Large profiles keep complete totals even if detail exceeds
Discord's display budget. Manual/legacy-count notes appear only when relevant.

## Async delivery

`src/main.cpp` registers settings and the completion observer. `DiscordWebhook.cpp`
owns a mod-lifetime `async::TaskHolder<web::WebResponse>` and timer, independent
of PlayLayer. Coroutines own value-only snapshots, not game-node pointers.
JSON construction and `web::WebRequest::post` run off the gameplay thread;
Geode dispatches response callbacks on the main thread. There are no synchronous
web calls, detached threads, main-thread sleeps or busy waits.

- One in-flight request; a queue of at most 16 events, plus duplicate guards.
- `wait=true` requests server confirmation; TLS checks stay enabled and redirects
  are disabled. No URL/token/payload/response-body logging by this integration.
- Payloads disable mentions and obey Discord embed limits. Long lists are
  truncated; totals still include every tracked Run/session.
- Discord rate-limit headers and 429 `retry_after` are respected. A 429 can be
  retried at most twice. The app also paces messages with a short cooldown.
- Timeout/5xx POSTs are not blindly retried because Discord may already have
  created a message. Exactly-once remote delivery cannot be guaranteed.
- Only an invalid/deleted/redirecting webhook (HTTP 401, 403, 404, 3xx) pauses
  delivery; correct the URL or toggle off/on to resume. A refused payload
  (HTTP 400) or a network failure drops just that recap, shows a message, and
  lets the same recap be sent again later.
- Disabling notifications/changing the URL cancels queued and in-flight work.
  Already-posted messages cannot be recalled. Queues are memory-only and are
  discarded when the game exits; no backlog is sent on startup.

## Tests and source

Run `bash tests/run-tests.sh` with a desktop C++ compiler. It tests the actual
Tracker, snapshot scopes, auto-advance, attempts, persistence, legacy migration,
URL allowlist, duplicate guards and retry policy without requiring GD.

Payload tests use the same matjson source resolved by Geode SDK 6.0.0:

    cmake -S tests -B build-tests -DMATJSON_SOURCE=/path/to/cpm-cache/json/hash
    cmake --build build-tests
    ./build-tests/payload-tests

The website's sample JSON is generated by that C++ test, not hand-authored.
Native build and offline tests are not an on-device GD test or real Discord
delivery test. No live webhook token is included in the project.

| File | Purpose |
| --- | --- |
| `src/main.cpp` | Startup and event registration |
| `src/Hooks.cpp` | Android HUD, original-attempt flukes and local/online exit capture |
| `src/Tracker.*` | All-run snapshots, best flukes and deferred completion reports |
| `src/RunReports.hpp` | Data-only report model and per-attempt latch |
| `src/DiscordWebhook.*` | Async queue, POSTs, timeouts and cancellation |
| `src/WebhookPayload.*` | Bounded JSON embeds |
| `src/WebhookPolicy.hpp` | URL validation, retry policy and deduplication |

Update by replacing the `.geode` package and restarting through Geode. Keep the
mod's save directory. Builds for platforms other than Android64 are unverified.
