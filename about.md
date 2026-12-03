## StartPos Practice+

**by KaitoShin0** - focused on Android 64-bit.

A StartPos practice assistant where **every Run starts at 0% inside the StartPos
level itself**, with a session ladder that gets one StartPos further each Run,
plus a **goal indicator**. For Geometry Dash 2.2091 (Geode 6.0.0).

### v1.13.0 - the ladder happens in this level

No second level, no ID to type in, nothing linked to the original. A level with
`N` StartPos objects has `N + 1` Runs, and Run R walks the level in steps of R
StartPos. With four StartPos objects:

| Run | Sessions |
| --- | --- |
| 1 | `0% -> SP1`, `SP1 -> SP2`, `SP2 -> SP3`, `SP3 -> SP4`, `SP4 -> 100%` |
| 2 | `0% -> SP2`, `SP2 -> SP4`, `SP4 -> 100%` |
| 3 | `0% -> SP3`, `SP3 -> 100%` |
| 4 | `0% -> SP4`, `SP4 -> 100%` |
| 5 | `0% -> 100%` |

So Run 2 is Run 1 with every other StartPos, Run 3 every third, and the last Run
is a single pass from 0% to 100%. Every session shows its own percentages in the
menu, like `Session 2  SP1 (10%) -> SP2 (50%)`.

* **The original level is never opened, switched to or edited.** The old
  "linked original" mode is gone, along with its Profile popup and the Back
  button.
* **Jump** moves you to a session's own StartPos with GD's own switcher; the
  session that starts at 0% has a **0%** button instead. **Next Run** /
  **Prev Run** change which Run you are practising.
* When you reach a session's target it is ticked, its clock stops, and with
  **Auto-advance** on your next respawn starts at the beginning of the following
  session, so the ladder continues by itself.
* Each session records its own deaths, time and best fluke, for example
  `10% -> 70% (60%)` for a session that started at SP1.

### How a session is recorded

1. The level must contain StartPos objects.
2. A session that starts at 0% is recorded only when you respawn at the real
   start: no StartPos active, bar at 0%, and practice test mode, ignore-damage
   and replay all off. A practice respawn is never saved as a 0% run.
3. A later session needs its own StartPos to be the active one.
4. A session whose target is 100% needs a real level completion; a bar that
   merely rounds up to 100% is capped at 99.9% and not accepted.

### Discord recaps

Optional and off by default. Paste your own webhook URL in the settings, enable
recaps, and press **Recap** in the Practice+ menu (or just complete a session).
Only https Discord webhooks are accepted, one request at a time, and the same
session is never posted twice.

### Goal indicator

A marker on the progress bar shows where the current session ends, with a
**Goal!** label under it. Change the text and colour in the mod settings; the
default colour is the same gold as the overlay.

### Features

* **A full from-0% ladder in the StartPos level** - one Run per StartPos step,
  plus a final Run to 100%.
* **Best flukes** - the furthest you got past a target, ranked by the span
  covered (`0% -> 70%` is 70%), shown in the sidebar, the menu and recaps.
* **Live overlay** - current Run, session, deaths, time and best fluke, in any
  corner.
* **Practice+ menu** - sessions with ticks, stats, **Jump**/**0%**, **Prev Run**,
  **Next Run**, **Recap**, **Reset** and paging.
* **Per-session and per-Run stats** saved per level in `practice-runs-v2.txt`.
* **Nothing is submitted.** Reaching a target is a practice milestone, not a
  level completion; this mod never calls GD's completion or leaderboard
  functions.

Made with the [Geode SDK](https://geode-sdk.org). Not affiliated with RobTop Games.
