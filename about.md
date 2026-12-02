## StartPos Practice+

**by KaitoShin0** - focused on Android 64-bit.

A StartPos practice assistant with **one Run per StartPos** and a **goal
indicator** for Geometry Dash 2.2091 (Geode 6.0.0).

### v1.13.0 - 0% happens inside the StartPos level

Every Run is now played from **0% in this level**, so you no longer need a second
level, an ID to type in, or anything linked to the original:

| Run | Plays from | Ends at |
| --- | --- | --- |
| Run 1 | 0% | StartPos 1 |
| Run 2 | 0% | StartPos 2 |
| ... | 0% | ... |
| Run N | 0% | StartPos N |
| Run N+1 | 0% | 100% |

* **The original level is never opened, switched to or edited.** The old
  "linked original" mode is gone, along with its Profile popup, the Back button
  and the Discord webhook.
* **Jump** moves you to a Run's StartPos with GD's own switcher, and **Next Run**
  / **Prev Run** change which Run you are practising.
* Each Run records its own deaths, time and best fluke (for example
  `0% -> 70% (70%)`), with a tick when you reach the target.

### How a Run works

1. The level must contain StartPos objects. On the first pause, Practice+ asks
   once whether to track this level; choose **Enable**.
2. Start the level normally (from 0%, not from a StartPos, and with practice
   test mode, replay and ignore-damage off). That attempt counts for the
   current Run.
3. Reach the Run's StartPos. The Run is ticked and, with **Auto-advance** on,
   the next Run becomes current, so your next respawn starts working toward the
   following StartPos.
4. A Run whose target is 100% needs a real level completion; a progress bar that
   merely rounds up to 100% is not accepted.

Starting an attempt from a StartPos in GD's practice mode is never recorded as a
0% run, so practice respawns cannot pollute your stats.

### Goal indicator

A marker on the progress bar shows where the current Run ends, with a **Goal!**
label under it. Change the text and colour in the mod settings; the default
colour is the same gold as the overlay.

### Features

* **One Run per StartPos, all from 0%** - the last Run goes all the way to 100%.
* **Best flukes** - the furthest you got past a Run's target, ranked by the span
  covered (`0% -> 70%` is 70%), shown in the sidebar and the practice menu.
* **Live overlay** - current Run, deaths, time and best fluke, in any corner.
* **Jump / Next Run / Prev Run / Reset** and a per-Run tick list in the
  `Practice+` pause menu.
* **Per-Run and total stats** saved per level in `practice-runs-v2.txt`.
* **Nothing is submitted.** Reaching a Run target is a practice milestone, not a
  level completion; this mod never calls GD's completion or leaderboard
  functions.

Made with the [Geode SDK](https://geode-sdk.org). Not affiliated with RobTop Games.
