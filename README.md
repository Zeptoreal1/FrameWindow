# NaN Precision (Geode mod, GD 2.2091, Android 64 and 32-bit)

**Beta. This version was compiled and tested outside the game only. v0.3 and v0.4 have run inside Geometry Dash; this one has not yet.**

## Use
Install `dist/local.nan-precision.geode` through Geode (needs `geode.node-ids`). Back up your levels first.

- **Level:** pause > round **NaN** button. *Record*, play (practice mode and deaths are fine), then finish the level or press Stop.
  The macro is saved by itself. With *Auto send to NaN* on, its frame windows are worked out straight away; off, press Analyse later.
- **Macros page:** Record, Play, Analyse, Edit, Rename, Copy, Import, Export, Delete. Edit moves, adds, flips and deletes single
  inputs, attaches a comment to one, or re-records a section: the macro plays up to it, then hands over to you.
  Runs a macro has played in are test attempts and cannot count as progress.
  When a macro ends you keep the attempt and play on from there; nothing restarts by itself and nothing is saved as progress.
  If a playback stops matching its recording, you get the exact percent and tick, and whether position, speed, gravity or mode differed.
- **Help:** hold any button for half a second to read what it does. Every setting has a description as well.
- **Sounds:** a bell for hard inputs, a buzzer for impossible ones (setting *Sounds*).
- **Instant checks** (off by default): every press of the checkpoint button places a checkpoint, with no cooldown.
  The Macros page shows how long they take on your phone.
- **Editor:** round button > Quick / Precise / Set Goal. Playtest a run or load a macro first; Set Goal needs neither.
- Import: `.gdr2`, `.gdr`, `.json`, `.cml` (not tried with a real file), `frame down p2` text. Not `.slc`.

## What the numbers mean
Pink = under one frame, such as `0.25`. `-` behind the number = release, no sign = click. Grey `x` = no tested timing survives. `+` reached the search limit. `~` has other, separate
windows. `^` budget ran out, so this is a lower bound. `?` the simulation did not match the game here: do not trust it. `?` alone: there is no usable number.

**Frame style.** One frame is 1/240 s. *Whole frames* counts 1, 2, 3, 4, 5-6... as the unmodified game does. *Sub-frame (CBF)* measures
continuous time (0-1, 1-2...) for Click Between Frames. On *Auto*, a level whose timings are all under two frames gets half-frame rows
(0-0.5, 0.5-1, 1-1.5, 1.5-2), and one with nothing under nine frames gets rows from 9+ to 50+, each counting up to the next. *Simulate FPS* on the Options page counts how many inputs a frame rate can miss. Screen Hz does not change a window, only how likely a touch is to land in it.

A timing counts as successful if the player survives through the following inputs, which may themselves be re-timed slightly
(Quick: 1 input by 2 ticks; Precise: 3 inputs by 5 ticks, adjustable). Inputs that can happen anywhere in the search
range are left out of the precision figure.

## Known limits
- Timings come from a re-implementation of GD physics (`core/sim.cpp`), started from the game's recorded state in levels.
  Its rules and constants follow published reconstructions of the 2.2091 game code (see `LICENSES.md`): all eight modes, both
  sizes, five speeds, orbs, pads, portals, slopes, dashes, dual, the special blocks, teleport orbs, gravity triggers, force blocks,
  reversed and rotated gameplay, and platformer movement. The numbers are checked by hand
  arithmetic in `tests/`. They have not been compared with the running game, so a mistake in the rewrite is still possible.
- Compared step by step with gdsolver's port of the same code in random levels (`tests/compare_gdsolver.cpp`). What still differs: nearly
  all of it spider jumps close to slopes or portals, and rarely a second pad touched in the same step after a large change of height.
- Spawn triggers (chains, delays, ordered), teleport triggers and time warp are simulated. A teleport with several exits uses the exit
  the recorded run took. Triggers reached in another way (random, sequence, count, touch-and-remap) go off at the moment they did in the
  recording, even for a timing that would have changed it. Before a run is recorded, the first exit is assumed and those stay silent.
- Not simulated: an analysis of two-player platformer.
- Every recorded step is compared with one simulated step. Where they differ, the difference is added to timings that pass the same place
  in the same state, windows crossing it get `?`, and Export lists the step with the object involved (`simulationCheck`).
- Clicks inside a step (Click Between Frames) are played back at the same point of the step. How that goes together with every other
  physics mod has not been tried.
- Drift-proof playback cancels differences up to 4 units. It does not hide a failed run. Files from other bots, and `.npm` files made
  before v0.3, hold less to compare with; record again for the best result.
- Random triggers: the seed is saved with new recordings. Other mods that also draw random numbers can still change the outcome.
- If you hold the button while respawning during a recording, the recorder may press it again for you, so that the macro replays the same.
- Moving and toggled objects use positions recorded during the replay. Moving objects that depend on the player's input
  (touch triggers, follow Y) are therefore only right for the recorded run. Set Goal treats all objects as still.
- The state recording used for analysis is limited to 72 MB; the macro itself does not, and Analyse can replay it.
- Checkpoints are the game's own objects, so a slow one is the game saving a heavy level.

## Build and test
Comparison: `g++ -std=c++20 -O1 -I <gdsolver>/dp/src tests/compare_gdsolver.cpp core/sim.cpp`, then `<program> <scenario> <from> <to>`.
`GEODE_SDK=... cmake` with NDK r29 (see `CMakeLists.txt`). Tests: `tests/run.sh <GDReplayFormat/include> <official calculator.js>`.
`tests/scenes.cpp` + `tests/render.mjs` make the demo footage from the analysis code.
