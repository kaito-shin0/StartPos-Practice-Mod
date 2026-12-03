# Changelog

## v1.13.0
- **The 0% ladder now happens inside the StartPos level itself.** A level with `N` StartPos objects has `N + 1` Runs, and Run R walks the level in steps of R StartPos. The first session of every Run starts at 0% and the last session of every Run ends at 100%:
  - Run 1: `0% -> SP1`, `SP1 -> SP2`, `SP2 -> SP3`, `SP3 -> SP4`, `SP4 -> 100%`
  - Run 2: `0% -> SP2`, `SP2 -> SP4`, `SP4 -> 100%`
  - Run 3: `0% -> SP3`, `SP3 -> 100%`
  - Run 4: `0% -> SP4`, `SP4 -> 100%`
  - Run 5: `0% -> 100%`
- **Sessions show real percentages** everywhere: the menu, the overlay and the recap all print the range (e.g. `Session 2  SP1 (10%) -> SP2 (50%)`).
- **Auto-advance moves you to the next session.** Reaching a session's target ticks it and respawns you at the start of the following session, so the ladder continues on its own; the new session is only counted once you actually start there.
- **Discord recaps are back.** Optional and off by default: paste your own `https://discord.com/api/webhooks/...` URL, enable recaps, and press **Recap** in the Practice+ menu or just complete a session. Only https Discord webhooks are accepted, requests are sent one at a time, and the same session is never posted twice in a visit.
- **Removed the linked-original mode entirely:** the original level ID setting, the Profile/Open original/Back flow, level switching, the visual "repair" pass, and the auto-switch / auto-jump / keep-StartPos settings are gone. Nothing in the mod opens, switches to or edits the original level.
- **Removed the one-time "StartPos detected" pause prompt.** Tracking follows the master switch, and the **Track** tick in the menu pauses or resumes recording for a level.
- **Single pause-menu button**, right-aligned from the screen edge. The menu layout was rebuilt so the page arrows, row ticks, Jump buttons and the whole footer are laid out from one shared set of measurements and can never overlap on any screen size.
- **New attempt rule per session.** A session that starts at 0% needs a respawn with no StartPos active and the bar at 0%; a later session needs its own StartPos to be the active one. Practice test mode, ignore-damage and replay are never recorded, and platformer levels are skipped.
- A session whose target is 100% still requires the real completion callback; bar rounding is capped at 99.9% so it cannot fake a completion.
- **Jumping re-syncs the song.** Both the Jump button and the automatic ladder advance restart the level at the chosen StartPos with the music started at that point, so jumping from a late StartPos back to an early one no longer plays the wrong part of the track. Jumping now also tells you to enable practice mode when it is off, instead of silently doing nothing.
- **A session's clock stops once its target is passed.** Anything you play after that belongs to the next session's practice, so it no longer pads the time of the session you already cleared. The fluke is still recorded.
- **A changed or disabled webhook drops anything still queued**, so an old recap can never be delivered after you edit the URL or turn recaps off.
- **Fixed the "best fluke" summary reading a stale copy of the active Run**, which could show an older or missing fluke in the overlay and recap.
- Old `practice-runs-v2.txt` saves still load; their per-session rows are matched to the new sessions by both start and end StartPos, so `0% -> SP1`, `SP1 -> SP2` and the rest keep their deaths, time and flukes.
- Added regression tests for the ladder, the tracker, flukes, the menu layout and the recap wording, plus an SDK syntax check for every source file.

## v1.12.4
- **Fixed the orb repair doing nothing.** GD's authored object scale is `m_startScaleX/Y`; there is no `m_baseScale` field, so the v1.12.2 guard always skipped the orb pass. Orbs whose authored scale arrived halved are now compared and restored correctly.
- **Fixed small wave trails.** The trail's thickness is `HardStreak::m_waveSize`, which this mod never touched. It is now restored to the player-scaled default when it is zero/unset or clearly halved, and left alone when you use a custom size.
- Fixed an internal bug where the trail was type-erased to `CCNode*`, which silently skipped the thickness check.
- **Fixed the Back button overlapping Practice+.** Both buttons are now laid out right-to-left from the screen edge using their real widths instead of fixed pixel offsets, so they never overlap on any screen size.
- Orbs that render at the wrong size *without* a halved authored scale, or a pulse that still does not run, are not fixed by this. See the notes in the README.

## v1.12.3
- Fixed the GitHub Actions build failing before it compiled anything: the build action tried to install `sccache` and `tar` received a 431-byte error page instead of the archive ("This does not look like a tar archive"). The workflow now sets `ccache-variant: ""`, which skips that download step entirely.
- This was a CI/tooling failure, not a mod source error. No mod code changed in this version.

## v1.12.2
- Fixed the second build failure: the orb-scale guard used `if constexpr` inside **non-template** functions, so the compiler still checked `GameObject::m_baseScale`, which this SDK revision does not expose.
- The accessors are now genuine templates (`baseScaleOf`, `waveTrailOf`, `canJudgeOrbScale`) whose `if constexpr` really discards the branch. Verified by compiling the file both with and without those members.
- When the SDK has no authored-scale field, the orb pass is skipped instead of guessing, and the container/trail/scheduler repairs still run.

## v1.12.1
- Fixed the Android64 build failure in v1.12.0: the Back button looked up local copies through `GameLevelManager::getMainLevels()`, which does not exist in the 2.2091 bindings. It now uses `LocalLevelManager::m_localLevels`, behind `__has_include` and a `requires` guard.
- The rest of the v1.12.0 changes below are unchanged.

## v1.12.0
- **Fixed small / frozen orbs and a small wave trail after switching levels.** Entering the original from the StartPos copy (or going back) built the new scene while the old one was still fading out, so the object layer, scene, player and wave trail inherited the transition's half transform and orbs were created with a halved base scale. GD never re-applies those values, so the level stayed broken until it was re-entered.
- Added a one-shot visual repair pass that runs for a few frames **only on levels entered by a switch**: it restores the object layer and scene scale to 1.0, re-matches the wave trail to the player (mini players keep their smaller trail), and rewinds orbs whose base scale was halved so their pulse animates again. Positions, physics, hitboxes and level data are never touched, and normal entries are left completely alone.
- **New Back button** in the pause menu while playing a linked original: it reopens the StartPos copy in a fresh PlayLayer, so the copy starts clean from its own 0% instead of restoring a mid-level state.
- The profile now remembers which StartPos copy it was linked from (uploaded ID or local level name), saved in `auto-switch-profiles.txt`. Old profile files still load; the Back button appears once a link is saved again.
- **Leaderboard safety:** both directions use one shared hand-off that pauses and freezes the old visit, opens a new scene with `PlayLayer::scene`, and copies no stats, objects, flags or transforms. The original guard is unchanged: an attempt is only recorded when it started at 0% with no StartPos, practice, test mode, replay or ignore-damage, and it never calls a completion or submission function. This is still not a ban guarantee.
- Direction switches are guarded against late downloads, duplicate triggers, self-opening the level you are already in, and local copies that no longer exist.
- Fixed the build: the local-copy lookup used a non-existent `GameLevelManager::getMainLevels()`; it now reads `LocalLevelManager::m_localLevels`, guarded by `__has_include` and a `requires` check so a future binding rename cannot break the build.

## v1.11.0
- Discord messages now say where the run started: **Run N complete - StartPos** vs **Run N complete - from 0% to StartPos**, instead of two identical "Run N complete" titles.
- **Send recap** is now a true all-runs recap: on a linked clone it adds the original's from-0% runs, and on a linked original it adds the clone's StartPos runs. Title: **All-runs recap - StartPos + from 0%**.
- Combined recaps list both level names/IDs, keep StartPos runs and from-0% runs in separate labelled groups, and rank flukes from both sides together with a `StartPos` / `from 0%` tag.
- The linked clone's practice save key is stored with the profile so its runs can be found from the original side.

## v1.10.0
- Fixed the mobile popup overlap: separate rows for page navigation, Profile/Auto/Recap, and run controls; three readable sessions per page and viewport scaling.
- Save an original ID with the clone's checkpoint metadata. Linked originals now use independent 0% -> SP1, 0% -> SP2, ... targets without inserting StartPos objects.
- Original-mode Jump, auto-jump and native StartPos switching are locked at UI and runtime entry points. Targets only change tracking, not player position.
- Added an original-attempt safety latch: known practice/test/StartPos/replay/ignore-damage attempts are not recorded, and detected assisted attempts request native test mode. This cannot guarantee leaderboard eligibility or ban prevention.
- Original and clone history remain isolated. Existing saves and mod ID are preserved; v1.9 users should reopen the clone and save their Profile once.
- Safer clone-to-original handoff: one download request, full-data and rating checks, source-scene validation, no premature run advancement.

## v1.9.0
- Added clone -> original **run auto-switch**: playing from 0%, Run N targets StartPos #N; reaching it opens the configured rated original level in a fresh PlayLayer.
- Added **per-level profiles** (own original level ID, run target, on/off) saved separately in `auto-switch-profiles.txt`.
- Added a clean in-game **Profile** popup (Practice+ menu) with ID input, run -1/+1, reset, on/off and a manual **Switch now** test.
- Added global settings `auto-switch-enabled` and `auto-switch-original-id` (fallback for first visit).
- Guards: invalid/empty IDs, missing StartPos #N, not-from-0%, dead/paused, duplicate triggers during transitions, failed downloads.
- All existing features (practice menu, auto-jump, music sync, flukes, goal marker, manual Discord recap) are unchanged.

## v1.8.0
- **Fixed StartPos Jump music desync:** jumping from a late StartPos (e.g. StartPos 10) back to an early StartPos (e.g. StartPos 1) now calls `setActiveStartPosObject` + `resetLevelFromStart()` + `startMusic()` and re-syncs when resuming from `PauseLayer`, so the song always plays from the new StartPos's exact timestamp instead of continuing from the old StartPos.
- **Added Auto-Jump to next session:** when you complete a session (e.g. Session 10), on your next respawn (when you die or finish) you are automatically teleported to **Session 9**, then **Session 8**, and so on.
- **Configurable Auto-Jump direction:** choose **Backward** (`Session 10 -> 9 -> 8`, default) or **Forward** (`Session 5 -> 6 -> 7`) in the mod settings or directly with the **`Auto: 10->9` / `Auto: 5->6` / `Auto: Off`** button inside the `Practice+` menu.

## v1.7.0
- Replaced automatic level-exit recaps with the manual **Send recap** button inside the `Practice+` pause menu (press it anytime to send a full all-runs recap to Discord).
- Ranked **Best flukes** by how many % are in between (`reached - from`): e.g. `from 70% to 100%` (30%) beats `from 80% to 100%` (20%), and `from 10% to 70%` (60%) beats both.
- Final `-> 100%` StartPos completions (like SP8 `80% -> 100%`) now record as flukes when finished legitimately from that StartPos.
- Displayed the fluke span (`(30%)`) in the in-game sidebar, practice menu and Discord recap.

## v1.6.0
- Fixed the missing level-exit recap. Android has no address for `PlayLayer::onQuit`/`onExit` in the 2.2091 bindings, so those hooks may never fire. Leaving now also triggers from the pause-menu Quit button, the finish screen's Menu button, and when the level is destroyed (covers the editor button), all sharing one guarded function.
- Fluke wording is now "from X% to Y%": **Fluke from 10% to 70%** is where the attempt started and the furthest it got alive. Used in Discord, the practice menu and the in-game sidebar.
- The in-game sidebar has a third line: `BEST FLUKE FROM 10% TO 70%` (best across all runs).
- Added **Send recap** to the Practice+ menu to send the all-runs recap on demand.
- Added in-game status messages for Discord (sent / skipped / failed); new setting `Show Discord status messages`. Never shows your URL.
- A refused payload (HTTP 400) or a network failure no longer silences later recaps; only an invalid webhook (401/403/404/redirect) pauses delivery. Failed recaps can be sent again.
- Percentages are formatted consistently (`31.5%`, never a false `100%`).

## v1.5.0
- Android64-first, mobile-readable Discord embeds: full-width fields, shorter durations, compact run totals and up to three best flukes.
- Leaving online or local/editor levels now reports ALL tracked Runs, not just the selected one.
- A goal no longer ends attempt tracking. Beyond-goal progress stays attributed to the original Run/StartPos through auto-advance and is saved at death, finish, restart or exit.
- Gameplay completion messages wait for the attempt to end so a 91% or 100% fluke is included.
- Replaced displayed Best progress with Best flukes in the HUD, practice menu and Discord report.
- Author is now KaitoShin0. Internal ID and save paths are unchanged.

## v1.4.0
- Optional Discord webhook notifications, disabled by default.
- Level exit reports only the current Run; Run completion reports all tracked Runs in the level before auto-advance.
- Async Geode v6 POST queue, rate limits, timeouts, settings cancellation and duplicate protection.
- Recorded attempts and first-clear context, with honest migration of older saves without historical attempts.
- Existing practice menu, goal marker and overlay stay available.
- Added standalone regression tests and real JSON payload tests. Live Android gameplay and Discord delivery were not tested in the build environment.

## v1.3.0
- Added the **goal indicator**: a marker on the progress bar at the end of the current session (Session 1 `10% - 20%` puts it at 20%, where StartPos 2 is), with a label under it.
- Customizable goal text (default `Goal!`, empty = marker only) and color (default: the same gold as the info overlay).
- The label bounces when you reach the goal.
- The marker uses the exact progress-bar percent at each StartPos: the first time you pass a StartPos, the mod records what the bar showed there and uses it from then on. Session ranges in the menu and overlay use the same values.
- The info overlay moves down automatically if it would cover the goal label.

## v1.2.0
- Added Blitzkrieg-style Run progression: always starts on **Run 1**, and each new Run skips 1 additional StartPos per session (e.g. Run 1: `SP4->SP5`, `SP5->100%`; Run 2: `SP3->SP5`, `SP4->100%`).
- Added **Next Run** and **Prev Run** buttons in the `Practice+` menu.
- Added automatic advancement to the next Run when all sessions in the current Run are completed.
- Added per-Run and All-Runs aggregated death and time totals, saved in `practice-runs-v2.txt`.

## v1.1.0
- Rebuilt the practice menu with fixed-coordinate paging (4 sessions per page).
- Kept `Practice+` button, live overlay, and chosen StartPos intact across deaths and level completion.

## v1.0.0
- Initial release.
