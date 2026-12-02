# StartPos Practice+ (v1.13.0)

**by KaitoShin0. Android64-first.** The internal ID stays
`waffleworks.startpos-practice` so this replaces the existing mod and keeps its
saved practice history. Do not rename the package ID.

A StartPos practice assistant for Geometry Dash 2.2091 (Geode 6.0.0): every Run
starts at **0% inside the StartPos level itself**.

## What a Run is

With `N` StartPos objects in the level there are `N + 1` Runs:

| Run | Plays from | Ends at |
| --- | --- | --- |
| 1 | 0% | StartPos 1 |
| 2 | 0% | StartPos 2 |
| ... | 0% | ... |
| N | 0% | StartPos N |
| N+1 | 0% | 100% |

So you practise the StartPos level from its real beginning each time, and each
Run gets you one StartPos further. If your level has one StartPos, Run 1 goes
`0% -> SP1` and Run 2 goes `0% -> 100%`.

The same table is what the `Practice+` menu lists, with each Run's tick, deaths,
time and best fluke, plus **Jump**, **Prev Run**, **Next Run** and **Reset**.

## Using it

1. Open the StartPos level and pause. Practice+ asks once whether to track this
   level; choose **Enable**. (You can turn tracking on or off later with the
   **Track** checkbox in the menu.)
2. Start the level normally from 0%. That attempt counts for the current Run.
3. Reach the Run's StartPos. The Run is ticked; with **Auto-advance** enabled
   (default) the next Run becomes current, so your next respawn aims at the
   following StartPos.
4. Use **Jump** to return to a Run's StartPos, or **Next Run** / **Prev Run** to
   change which Run you are working on.

The mod never teleports you by itself, never edits the level and never switches
levels.

## The original level is not involved

v1.13.0 removed the linked-original mode completely: there is no original level
ID to enter, no Profile popup, no Back button, no level switching and no Discord
webhook. Opening, playing or completing the original level is exactly as it was
before the mod was installed.

There is also **nothing to submit**: reaching a Run's target records a practice
milestone only. This mod never calls GD's level-completion or leaderboard
functions.

## What counts as a tracked attempt

An attempt is recorded only when it really starts at 0% of the level:

- no StartPos was active when you respawned,
- GD's practice **test mode**, **ignore damage** and **replay** are off,
- the level is not a platformer,
- the progress bar is at 0% (up to 0.5% start-up tolerance).

Starting from a StartPos in GD's own practice mode is therefore never saved as a
0% run, and a respawn in the middle of the level is never mistaken for one.

A Run whose target is 100% requires the real completion callback. Progress that
merely rounds to 100% on the bar is capped at 99.9%, so it cannot fake a
completion.

## Best flukes

A fluke is how far you got **past** a Run's target while still alive, measured
from 0%. In the menu and overlay it appears as the span covered:

- Run 1 (`0% -> SP1`), you reach 70%: `0% -> 70% (70%)`.
- A later, shorter attempt never erases a better one.
- Merely reaching a target is not a fluke; `no fluke yet` means none recorded.
- A 100% fluke needs the level-completion callback, not bar rounding.

## Goal indicator

A marker on the progress bar shows where the current Run ends, with a label
under it (default `Goal!`). It uses the real progress-bar percentage recorded
the first time you pass that StartPos, so it stays aligned even in time-based
levels.

| Setting | Default |
| --- | --- |
| Show goal indicator | on |
| Goal text | `Goal!` (empty = marker only) |
| Goal colour | `#FFC828`, the gold of the overlay |

## Settings

| Setting | Default | Meaning |
| --- | --- | --- |
| Enable StartPos practice tracking | on | Master switch for tracking, button and overlay |
| Auto-advance to the next Run | on | Move to the next Run when a target is reached |
| Ask when the pause menu opens | on | One-time per-level prompt about tracking |
| Allow jumping to a Run's StartPos | on | Shows the **Jump** button |
| Show goal indicator | on | Progress-bar marker |
| Show overlay while playing | on | Run, deaths, time and best fluke |
| Overlay corner / scale | top-right, 1.0 | Placement and size of the overlay |

## Saved data

Per-level progress is stored in `practice-runs-v2.txt` in the mod's save
directory: current Run, per-Run deaths, time, best progress, best fluke and tick
state, plus the progress-bar percentages learned at each StartPos.

Saves from v1.12.x load normally. Old per-session rows are matched to the new
one-Run-per-StartPos layout by their target StartPos, so you keep your deaths,
time and flukes.

## Install (Android 64-bit)

Copy `waffleworks.startpos-practice.geode` into:

    /storage/emulated/0/Android/media/com.geode.launcher/game/geode/mods/

and restart Geometry Dash through the Geode Launcher.

## Build

    geode sdk install
    geode sdk update v6.0.0
    geode sdk install-binaries --platform android64
    geode build -p android64 --ndk /path/to/android-ndk-r29 --config Release
