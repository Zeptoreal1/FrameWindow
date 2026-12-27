# Hairline (Geode mod, GD 2.2091, Android 64 and 32-bit)

**Beta. This version was compiled and tested outside the game only. v0.3 to v0.5 have run inside Geometry Dash; this one has not yet.**

Called *NaN Precision* before v0.6. Its id is unchanged, so macros and settings carry over.

## Use
Install `dist/local.nan-precision.geode` through Geode (needs `geode.node-ids`). To try it, see `demo/README.md`. Back up your levels first.

- **Level:** pause > the round target button. *Record*, play (practice mode and deaths are fine), then finish the level or press Stop.
  The macro is saved by itself. With *Auto analyse* on, its frame windows are worked out straight away; off, press Analyse later.
- **Macros page:** Record, Play, Analyse, Edit, Rename, Copy, Import, Export, Delete. Edit moves, adds, flips and deletes single
  inputs, attaches a comment to one, or re-records a section: the macro plays up to it, then hands over to you.
  Runs a macro has played in are test attempts and cannot count as progress.
  When a macro ends you keep the attempt and play on from there; nothing restarts by itself and nothing is saved as progress.
  If a playback stops matching its recording, you get the exact percent and tick, and whether position, speed, gravity or mode differed.
- **Help:** hold any button for half a second to read what it does. Every setting has a description as well.
- **Sounds:** a bell for hard inputs, a buzzer for impossible ones (setting *Sounds*).
- **Analyse** asks how precise: Real game, Quick, Precise or Max.
- **Real game** (levels only): the game itself plays every input again, a frame earlier or later each time, until the player dies. The
  windows are then the game's and not a simulation's. It runs as fast as the phone can with the level hidden, and takes minutes.
  Pause stops it and keeps the finished inputs; the results are saved and come back when the same run is analysed again.
  Switch other bots, noclip and speedhacks off for it.
- **Auto beat** (Macros page): finds a run through the level by itself and adds it to your macros. The solver is
  [GD Solver](https://github.com/gdsolver/gdsolver) (MIT), built in; no second mod is needed. It works in the background while you use the
  menus: a card top left shows how far it is and offers **Play?** when the level is beaten. Opening a level or the editor stops it, and it
  goes on from its best run later (levels with an ID only). The game is silent while it works. 64-bit only, not for platformer levels;
  hard levels can take hours and some are not beaten.
- **MAX:** the furthest search, on a thread of its own at low priority. Quick numbers
  come first; go on playing or leave the level meanwhile. When it is done a card comes up top left with **Play?** and 20 seconds on
  the clock. During an attempt the card only shows for a moment and the clock waits until you pause. If you let it run out, the
  result is still there the next time you open the level, until the game is closed or another MAX analysis is started.
- **Instant checks** (off by default): every press of the checkpoint button places a checkpoint, with no cooldown.
  The Macros page shows how long they take on your phone.
- **Editor:** round button > Quick / Precise / Max / Set Goal. Playtest a run or load a macro first; Set Goal needs neither.
- **Fix macro**: a macro that was made for slightly different physics and dies is re-timed until it gets through, and saved as a new one.
- Import: `.gdr2`, `.gdr`, `.json`, `.cml` (not tried with a real file), `frame down p2` text, GD Solver solutions. Not `.slc`.

## What the numbers mean
Pink = under one frame, such as `0.25`. `-` behind the number = release, no sign = click. Grey `x` = no tested timing survives. `+` reached the search limit. `~` has other, separate
windows. `^` budget ran out, so this is a lower bound. `?` the simulation did not match the game here: do not trust it. `?` alone: there is no usable number.

**Frames.** The counter counts in frames of the rate set as *Simulate FPS*, 90 unless you change it: one of them is 2.67 physics steps. Set it to 240 for
physics steps. The precision figure always uses 1/240 s. **Swift** counts clicks let go within one such frame.

**Frame style.** With *Simulate FPS* at 240, one frame is 1/240 s. *Whole frames* counts 1, 2, 3, 4, 5-6... as the unmodified game does. *Sub-frame (CBF)* measures
continuous time (0-1, 1-2...) for Click Between Frames. On *Auto*, a level whose timings are all under two frames gets half-frame rows
(0-0.5, 0.5-1, 1-1.5, 1.5-2), and one with nothing under nine frames gets rows from 9+ to 50+, each counting up to the next. *Simulate FPS* on the Options page counts how many inputs a frame rate can miss. Screen Hz does not change a window, only how likely a touch is to land in it.

A timing counts as successful if the player survives through the following inputs, which may themselves be re-timed slightly
(Quick: 2 inputs by 5 ticks; Precise: 3 inputs by 5 ticks, adjustable; Max: 4 inputs by 6 ticks). Where the recorded run itself ended,
getting as far as it did is enough. The last input before that end gets no number: nothing shows which timing would have worked. Inputs that can happen anywhere in the search
range are left out of the precision figure.

## Known limits
- *Real game* has so far only been run against a stand-in for the game (`tests/measured.hpp`), whose hitboxes were different from
  what the simulation believed. Of the windows of 8 frames or less there, 33 of 40 came out exactly and 38 within one frame; the
  simulation alone got none. When a moved input needs unusual re-timing afterwards, the window can come out narrower than a full search finds.
  An input is only measured if the game first repeats the unmoved run from a checkpoint; otherwise the simulated number stays.
- Quick, Precise and Max: timings come from a re-implementation of GD physics (`core/sim.cpp`), started from the game's recorded state in levels.
  Its rules and constants follow published reconstructions of the 2.2091 game code (see `LICENSES.md`): all eight modes, both
  sizes, five speeds, orbs, pads, portals, slopes, dashes, dual, the special blocks, teleport orbs, gravity triggers, force blocks,
  reversed and rotated gameplay, and platformer movement. The numbers are checked by hand
  arithmetic in `tests/`. A mistake in the rewrite is still possible.
- Checked against the real game through gdsolver's recorded solutions of RobTop's levels: levels 1 to 18 are cleared here with the very
  same inputs. Level 19 gets to 94%, 20 (Deadlocked) to 8% (21% with one pad 0.03 units narrower), 21 to 54% and 22 to 5%. Up to those points
  nearly every step compared equals gdsolver's port of the game code, which stops there too, so the check's copy of the level (hitbox sizes, moving
  parts) is the likely cause; the mod itself takes those from the game. The port has no dual mode: the only 4 steps that differed in all
  22 levels are at dual portals in level 16. Over those runs 25,590
  working inputs were measured and none was called impossible or unknown (`tools/dev/replay_level.cpp`; level data is not included).
- Compared step by step with gdsolver's port of the same code in random levels (`tests/compare_gdsolver.cpp`). What still differs: nearly
  all of it spider jumps close to slopes or portals, and rarely a second pad touched in the same step after a large change of height.
- Spawn triggers (chains, delays, ordered), teleport triggers and time warp are simulated. A teleport with several exits uses the exit
  the recorded run took. Triggers reached in another way (random, sequence, count, touch-and-remap) go off at the moment they did in the
  recording, even for a timing that would have changed it. Before a run is recorded, the first exit is assumed and those stay silent.
- Not simulated: an analysis of two-player platformer.
- Every recorded step is compared with one simulated step. Where they differ, the difference is added to timings that pass the same place
  in the same state. Where that is not possible the window gets `?`. Export lists the step with the object involved (`simulationCheck`).
- Clicks inside a step (Click Between Frames) are played back at the same point of the step. How that goes together with every other
  physics mod has not been tried.
- Drift-proof playback cancels differences up to 4 units. It does not hide a failed run. Files from other bots, and `.npm` files made
  before v0.3, hold less to compare with; record again for the best result.
- Random triggers: the seed is saved with new recordings. Other mods that also draw random numbers can still change the outcome.
- If you hold the button while respawning during a recording, the recorder may press it again for you, so that the macro replays the same.
- Moving and toggled objects use positions recorded during the replay. Moving objects that depend on the player's input
  (touch triggers, follow Y) are therefore only right for the recorded run. Set Goal treats all objects as still. In levels that turn back or are rotated its routes do not look for portals yet.
- The state recording used for analysis is limited to 72 MB; the macro itself does not, and Analyse can replay it.
- Checkpoints are the game's own objects, so a slow one is the game saving a heavy level.

## Build and test
Comparison: `g++ -std=c++20 -O1 -I <gdsolver>/dp/src tests/compare_gdsolver.cpp core/sim.cpp`, then `<program> <scenario> <from> <to>`.
`GEODE_SDK=... cmake` with NDK r29 (see `CMakeLists.txt`). Tests: `tests/run.sh <GDReplayFormat/include> <official calculator.js>`.
`tests/scenes.cpp` + `tests/render.mjs` make the demo footage from the analysis code.
