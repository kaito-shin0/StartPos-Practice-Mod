# StartPos Practice+ (v1.13.0)

**by KaitoShin0. Android64-first.** The internal ID stays
`waffleworks.startpos-practice` so this replaces the existing mod and keeps its
saved practice history. Do not rename the package ID.

A StartPos practice assistant for Geometry Dash 2.2091 (Geode 6.0.0): every Run
starts at **0% inside the StartPos level itself**, and each Run gets you one
StartPos further into the level.

## The ladder

With `N` StartPos objects in the level there are `N + 1` Runs, and **Run R walks
the level in steps of R StartPos**. The first session of *every* Run starts at
0%; the last session of every Run ends at 100%.

Four StartPos objects (`SP1`..`SP4`) give this ladder:

| Run | Step | Sessions |
| --- | --- | --- |
| 1 | 1 | `0% -> SP1`, `SP1 -> SP2`, `SP2 -> SP3`, `SP3 -> SP4`, `SP4 -> 100%` |
| 2 | 2 | `0% -> SP2`, `SP2 -> SP4`, `SP4 -> 100%` |
| 3 | 3 | `0% -> SP3`, `SP3 -> 100%` |
| 4 | 4 | `0% -> SP4`, `SP4 -> 100%` |
| 5 | - | `0% -> 100%` |

So Run 1 is the plain StartPos ladder from the beginning of the level, Run 2
skips every other StartPos, Run 3 every third, and the final Run is one clean
pass from 0% to 100%.

Every session in the menu shows its own range with real percentages, for example
`Session 2  SP1 (10%) -> SP2 (50%)`.

## Using it

1. Open the StartPos level and practise normally from 0%. Nothing to configure.
2. Pause and press **Practice+**. The menu lists the sessions of the current
   Run with a tick, deaths, time and best fluke for each.
3. Reach the current session's target. The session is ticked, its clock stops,
   and with **Auto-advance** on (the default) your next respawn begins at the
   start of the following session, so the ladder continues on its own. You can
   keep playing past the target if you want to fluke a bit further first.
4. Use **Jump** to return to a session's StartPos, **Prev Run** / **Next Run** to
   change Run, and **Track** to pause or resume recording for this level. Jumping
   and the automatic advance restart at the chosen StartPos with the song synced
   to it, so they need practice mode, where GD applies StartPos objects.

The mod never edits the level, never opens another level and never submits
anything.

## The original level is not involved

There is no linked-original mode: no original level ID, no Profile popup, no
Back button and no level switching. Opening, playing or completing the original
level is exactly as it was before the mod was installed.

## What counts as a tracked attempt

A session is only recorded when the attempt really begins where the session
begins:

- a session that starts at 0% needs a respawn with **no StartPos active** and
  the bar at 0% (up to 0.5% start-up tolerance);
- a later session needs its own exact StartPos to be the active one;
- GD's practice **test mode**, **ignore damage** and **replay** must be off;
- the level must not be a platformer.

A respawn in the middle of the level is therefore never mistaken for the start of
a session, and a practice respawn is never saved as a 0% run.

A session whose target is 100% requires the real level-completion callback.
Progress that merely rounds to 100% on the bar is capped at 99.9%, so it cannot
fake a completion.

## Best flukes

A fluke is how far you got **past** a session's target while still alive,
measured from that session's start. It appears as the span covered:

- Session 1 of Run 1 (`0% -> SP1`), you reach 70%: `0% -> 70% (70%)`.
- Session 2 of Run 1 (`SP1 -> SP2`), you reach 70%: `10% -> 70% (60%)`.
- A later, shorter attempt never erases a better one.
- Merely reaching a target is not a fluke; `no fluke yet` means none recorded.
- A 100% fluke needs the level-completion callback, not bar rounding.

## Goal indicator

A marker on the progress bar shows where the current session ends, with a label
under it (default `Goal!`). It uses the real progress-bar percentage recorded the
first time you pass that StartPos, so it stays aligned even in time-based
levels.

| Setting | Default |
| --- | --- |
| Show goal indicator | on |
| Goal text | `Goal!` (empty = marker only) |
| Goal colour | `#FFC828`, the gold of the overlay |

## Discord recaps

Recaps are opt-in and off by default. Paste your own webhook URL in the mod
settings (`https://discord.com/api/webhooks/<id>/<token>`), turn on **Send
Discord recaps**, and press **Recap** in the Practice+ menu whenever you want a
summary. A recap is also posted automatically when a session is completed.

Only an `https://` Discord webhook is accepted, requests are sent one at a time,
and the same session is never posted twice in one visit. Nothing is sent unless
you configure it.

## Settings

| Setting | Default | Meaning |
| --- | --- | --- |
| Enable StartPos practice tracking | on | Master switch for tracking, button and overlay |
| Auto-advance to the next session | on | Move to the next session (and Run) when a target is reached |
| Allow jumping to a session's StartPos | on | Shows the **Jump** / **0%** buttons |
| Show goal indicator | on | Progress-bar marker |
| Show overlay while playing | on | Run, session, deaths, time and best fluke |
| Overlay corner / scale | top-right, 1.0 | Placement and size of the overlay |
| Send Discord recaps | off | Posts recaps to your webhook |
| Discord webhook URL | empty | Your own webhook address |
| Show Discord status toasts | on | Confirms sends and reports a bad URL |

## Saved data

Per-level progress is stored in `practice-runs-v2.txt` in the mod's save
directory: current Run and session, per-session deaths, time, best progress, best
fluke and tick state, plus the progress-bar percentages learned at each StartPos.

Saves from v1.12.x load normally. Old per-session rows are matched to the new
sessions by **both** their start and end StartPos, so `SP1 -> SP2`, `SP2 -> SP3`
and the rest keep their deaths, time and flukes.

## Install (Android 64-bit)

Copy `waffleworks.startpos-practice.geode` into:

    /storage/emulated/0/Android/media/com.geode.launcher/game/geode/mods/

and restart Geometry Dash through the Geode Launcher.

## Build

    geode sdk install
    geode sdk update v6.0.0
    geode sdk install-binaries --platform android64
    geode build -p android64 --ndk /path/to/android-ndk-r29 --config Release

## Tests

`tests/run-tests.sh` runs the SDK-free suites (ladder, tracker and reload,
flukes, menu layout, recap wording) and writes `test-results/junit.xml`.
`tests/compile-check.sh` syntax-checks every source against the Geode headers.
