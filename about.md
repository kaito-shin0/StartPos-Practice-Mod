## StartPos Practice+

**by KaitoShin0** - focused on Android 64-bit.

A StartPos practice assistant with **Blitzkrieg-style Run progression** and a
**goal indicator** for Geometry Dash 2.2091 (Geode 6.0.0).

### v1.12.0 - visual fix and Back button

* **Orbs and wave trail look normal again after a switch.** The new level used to
  be built while the old one was still fading, so the object layer, scene, player
  and wave trail kept the transition's half transform and orbs never started
  their pulse. A short repair pass now runs only on levels entered by a switch.
* **Back button** in the pause menu of a linked original reopens your StartPos
  copy in a fresh level, so it starts clean instead of restoring a mid-level state.
* **Leaderboard safety** is unchanged: nothing is submitted or simulated on the
  original, and only attempts that started at 0% without StartPos/practice/test
  mode/replay/ignore-damage are recorded.

### How Runs & Sessions Work

**Linked original mode:** save the original ID in the clone's Profile popup.
Checkpoint metadata persists, so the original recognizes goals even without
StartPos objects: Session 1 is **0% -> SP1**, Session 2 is **0% -> SP2**, etc.
Select a goal, restart from 0%, and play normally. No StartPos is inserted.
Jump, auto-jump and native StartPos switching are locked on linked originals.

The original guard rejects known assisted attempts and requests native test
mode for them. It is **not a leaderboard or ban guarantee**; disable other cheats.

**Clone practice mode (unchanged):**

Suppose your level has **5 StartPos** objects (`SP1` .. `SP5`):

* **Always starts on Run 1** (`skip 0`, 1 link per session):
  `SP1 -> SP2`, `SP2 -> SP3`, `SP3 -> SP4`, `SP4 -> SP5`, `SP5 -> 100%`
* **Run 2** (`skip 1`, 2 links per session):
  `SP1 -> SP3`, `SP2 -> SP4`, `SP3 -> SP5`, `SP4 -> 100%`
* Each next Run skips **1 more StartPos** per session, all the way to **Run 5** (`SP1 -> 100%`).

### Goal indicator

A marker on the progress bar shows where the current session ends. In
Session 1 (`10% - 20%`) it sits at **20%**, where StartPos 2 is, with a
**Goal!** label under it. Change the text and the color in the mod settings;
the default color is the same gold as the info overlay.

### Features

* **Best flukes (ranked by % in between)** - SP8 (`80% -> 100%`, 20%) is beaten by SP7 (`70% -> 100%`, 30%), and SP1 (`10% -> 70%`, 60%) beats both. Shown in the in-game sidebar, the practice menu and Discord.
* **Manual all-runs Discord recap** - open the `Practice+` pause menu and tap **Send recap** whenever you want a full recap of every tracked Run sent to Discord. Completing a Run also posts automatically, with short in-game status messages.
* **Private by default** - no URL or messages until you opt in. Treat your webhook URL as a password; Geode stores it locally, not encrypted.
* **Auto-advance & Next Run button** - complete every session in a Run to move to the next Run, or tap **Next Run** / **Prev Run** in the `Practice+` pause menu.
* **Gameplay auto-check** - reaching a session's goal marks it completed.
* **Run auto-switch** - on a clone from 0%, Run N targets StartPos #N; reach it and your configured original rated level opens. Each level keeps its own profile (original ID + run target), editable with a clean in-game **Profile** popup.
* **Music-synced Jump & Auto-Jump** - jumping between any StartPos (e.g. StartPos 10 back to StartPos 1) recalculates song triggers and syncs the music immediately. Completing a session automatically teleports you to the next session when you die (`10 -> 9 -> 8` backward by default, or `5 -> 6 -> 7` forward).
* **Per-Run & All-Runs stats** - attempts, deaths, time, best flukes and the checklist, saved per level.

Made with the [Geode SDK](https://geode-sdk.org). Not affiliated with RobTop Games.
