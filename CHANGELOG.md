# v0.10.0-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only, not in the real game.

## Added
- **Swift clicks.** The counter and the Macros page count them: a press let go again within one frame of the chosen rate.
- **The counter runs in 90 FPS frames** (setting *Simulate FPS*; 240 brings back physics steps). Rows, numbers on the markers and swift clicks
  follow it. The NaNDL precision itself is still worked out in steps of 1/240 s, as the formula asks.
- **Rows of a tenth of a frame** (0-0.1 up to 0.4-0.5, then 0.5+), chosen by themselves for levels where nothing is wider than one frame.
- Two demo levels where every timed click is under one frame at 90 FPS: a buffed Parallax Outline and *Same Room*, a new memory level.

## Fixed
- The last inputs before the end of a level were sometimes measured far too narrow, because of objects standing behind the finish line.
- Letting go any time before the next press of the same button is no longer counted as a timed input: nothing in the level asks for it.

# v0.9.0-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only, not in the real game.

## Added
- **Auto beat shows itself playing.** Instead of a page with a percentage you see the level with its own sprites, every hitbox, your icon and
  its path. It plays the solver's last try in the game at normal speed, from 8 seconds before the end, and goes on to newer ones.
- **Fix macro.** When a macro from another bot or a simulator dies, Hairline offers to repair it: each input is moved as little as possible, and
  a tap is added or left out only where that is not enough. Works in the background; the result is saved as a new macro.
- The separate GD Solver mod can be removed with one tap. Hairline asks once at the main menu, and when you press Auto beat.
- A second demo: a whole level with its repaired macro (`demo/parallax`).

## Limits
- The live view shows moving objects where they start, and leaves out triggers, particles and extra sprite layers.
- Fix macro only knows the movement of objects after an Analyse run, so it works best on levels without moving parts.

# v0.8.0-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was not run in the real game.

## Added
- **Auto beat is built in.** [GD Solver](https://github.com/gdsolver/gdsolver) (MIT) is part of the mod now. Remove the separate GD Solver
  mod: the two do not work side by side. 64-bit only.
- **It works in the background.** *Do something else* takes the level off the screen and brings the main menu, while the solver goes on. A card
  top left shows how far it is; *Open* goes back to it. When the level is beaten the card offers *Play?* for 20 seconds.
- A page of its own while it works: how much of the level is beaten, what it is doing in plain words, tries and time.
- The run it finds goes straight into the macros, also for levels of your own.

## Limits
- Opening a level or the editor stops it. For levels with an ID it goes on from the best run next time.
- The game is silent while it works, and switching between parts of a level can make the menus stutter for a moment.

# v0.7.0-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only.

## Added
- **Real game**, a fourth choice after Analyse. The game itself tries every timing, so wrong simulated physics cannot cause `x` or `?`
  any more. The method is that of [Auto Frame Window](https://github.com/declanjhaveri-cloud/auto-frame-window) (open source), with
  attempts from a checkpoint near each input instead of the start of the level, and later inputs re-timed the way a player would.
  Results are saved per run. Macros from other bots that count frames differently are tried up to 2 frames shifted.
- **Auto beat** on the Macros page: brings in the run [GD Solver](https://github.com/gdsolver/gdsolver) found, ready to play and analyse.
  New solutions are also added when the level is opened. Its solution files can be imported by hand too.

## Changed
- The overlay and counter update once per drawn frame, however often a solver steps the level in between.
- Export says which windows were measured in the game (`measuredInGame`).

# v0.6.3-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only.

## Fixed
- **`?` on ship, wave and other flying sections whose camera moves or zooms.** The floor and ceiling of those modes follow the camera. Every
  such move counted as "the game did something else". Now every timing gets the recorded floor and ceiling.
- **One difference no longer turns all wide windows before it into `?`.** The difference is already measured and carried over to every
  timing that comes by, so `?` is left for timings where that is not possible. In the test with an unknown event in the level:
  0 of 1919 windows marked (167 before), 0 wrong.
- A gravity change the rules did not expect halves the speed of the other timings too, instead of taking off a fixed amount.

## Changed
- A remaining `?` says at which frame the game differed.

# v0.6.2-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only.

## Fixed
- **Set Goal routes went past portals.** Fewest taps was all that counted, so a route could fly under a cube portal and stay a ship. Now a
  route takes every mode, gravity, size, speed, dual and teleport portal on its way whenever that is possible.
- **Moving or adding a portal** now makes the route change with it. Before, the old route stayed as long as it still reached the flag.
- Centring the timings of a route can no longer move it off a portal.
- **The demo level** had a gap above and below its wave corridor. The columns are real blocks now; its 29 windows are the same.

## Changed
- **Quick is closer to Max.** On parts of 7 official levels 2 of 47 tight windows differ from Max, before it was 12 of 54. It takes about twice as long
  as before, still a third of Precise.
- Numbers move off the path when it would run through them.
- `tools/dev/replay_level.cpp` understands rotate and stop triggers and separate X / Y scale.

# v0.6.1-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only.

## Fixed
- **Analyse again** broke the results. Objects the game let you through were remembered with the result but not with the level, so the
  level looked edited and the recording was cut at that spot, more with every press. In the editor, teleports and triggers met by the run did the same.
- Pressing Analyse again with MAX no longer replaces good numbers with quick ones while it works, or starts MAX over from 0%.

## Added
- **Analyse asks how precise:** Quick, Precise or Max. This replaces the separate accuracy button.
- **A demo level** (`demo/Hairline Demo.gdlvl`) with 29 chosen wave windows from 0.25 to 11 frames, and the macro that beats it.
- *Import level* (editor, Set Goal page) reads the game's own `.gdlvl` files as well as `.gmd`.

# v0.6.0-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only; v0.3 to v0.5 have been seen running in the game.

**New name: Hairline** (was NaN Precision). The id is the same, so macros and settings carry over.

## Fixed
- **False `x` and `?` near the end of a run.** A timing had to survive several inputs further on. If the run died before that, even the
  recorded timing "failed". Now it has to get as far as the run did. The last input before the end gets no mark.
- **False `x` on fast taps** that let go and press again within the same step.
- The tick a run dies in no longer counts as the game doing something unexpected.

## Added
- **MAX**, next to Quick and Precise: the furthest search, in the background. Play or leave meanwhile; a card top left says when it is
  done, with **Play?** and a 20 second countdown.
- `tools/dev/replay_level.cpp`: plays inputs that beat a level in the real game and measures all their windows.

# v0.5.0-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only; v0.3 and v0.4 have been seen running in the game.

## Fixed
- **Slopes were read upside down.** The solid half of every slope taken from the game was swapped, so its walls stood in the wrong place.
  This caused most `?`, false `x` and far too large windows (such as `48.0+?`) in corridors built from slopes. It was wrong in every earlier version.
- **Rotated and scaled objects:** objects turned or resized by triggers kept the hitbox they had at the start. The recording now follows it.
- **Dash orbs** mirrored by turning them sent the player the wrong way.
- **Portals:** wave and swing portals, and starting as either, do nothing in a platformer.
- **Size portals:** the old hitbox stays until the player next moves, while on the ground.
- **Squeezing** between two blocks now follows the level's own setting.
- **Object order:** objects at multiples of 100 units were checked in the wrong order, and objects reached by a jump in the middle of a step were missed.
- **Recording:** an input is recorded when the player really receives it. Other mods that hold inputs back no longer shift it.
- Where the simulation differs from the game and finds no end to a window, only `?` is shown and the input is left out of the counts.

## Added
- Top right: ms and Hz light up with every input and then fade; notes for the hardest input, runs of hard inputs, and how the input before changes the window.
- **Simulate FPS** (Options): how many inputs a chosen frame rate can miss.
- `tests/compare_gdsolver.cpp`: compares this simulator with gdsolver's step by step in random levels.

Macros recorded before can be analysed again; record again if you used a mod that delays inputs.

# v0.4.0-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. This version was tested in simulation only; v0.3 has been seen running in the game.

## Fixed
- **Macros recorded with Click Between Frames:** playback pressed at the start of a step instead of the exact point inside it. The analysis
  used the exact point, so the two disagreed. Playback now splits the step at the click.
- **Portals at a teleport's exit** were treated as already used when a recorded run was analysed.
- **`?` and `x`:** recorded steps are now compared one by one with the simulation, instead of comparing positions much later. A small
  difference no longer marks everything after it. Objects the run went through alive no longer count as deadly; those windows get `?`.

## Added
- Triggers set off by other triggers, teleport triggers, teleports with several exits, and time warp.
- Counter rows 9+ to 50+, chosen by itself when nothing in a level is under nine frames. Windows are then measured up to 60 frames each way.
- `-` behind a number means release.
- Export lists every step where the game and the simulation differ, with the object involved.

Older macros open as before. Record again to get the exits of random teleports.

# v0.3.0-beta.1

Compiled for GD 2.2091 / Geode 6.2.0. Tested in simulation only; not yet run inside Geometry Dash.

## Fixed
- **Editor NaN button:** the Quick / Precise / Set Goal menu was built but never added to the editor (the line sat behind a comment). It
  opens now, gets touches before the editor does, closes cleanly, and hides during playtests.
- **Macros dying after a pause:** pausing lets go of every button without reporting it. Recordings missed that release, and playback lost
  buttons it should have held. Both are handled.
- **Off-by-some-ticks playback:** steps in which the game does not move (after a pause or respawn) were counted as physics ticks.
- **Random triggers:** the game picks a new random seed on every attempt. The seed is now saved with a macro and set again for playback.
- **Checkpoints while recording:** restore exact position, speed, tick and random state; an old distance check could throw this away.
- **Drift-proof playback** (still on by default): compares every 4 ticks as well as at every input; touches nothing if already exact; cancels
  up to 4 units; anything more, or a different mode, speed, size, gravity or direction, is reported once with percent and tick.
- **End of playback:** stops when the recording ends, lets go of held buttons, and does not restart. A completed level ends normally in
  test mode. The game's own delayed respawn and the mod's reset can no longer both fire.
- **Analysis:** inputs made right after a pause were stored one step too late in the state the analysis starts from.

## Added
- Teleport orbs, gravity triggers, force blocks, reversed and rotated gameplay, and platformer (left/right are recorded and edited too).
- Bell for hard inputs, buzzer for impossible ones. Setting: Sounds.
- Half-frame counter rows (0-0.5, 0.5-1, 1-1.5, 1.5-2) when every timing in a level is under two frames.
- Hold any button for an explanation; every setting has a full description.

Old macros and settings keep working. Macros saved by this version do not open in v0.2.
