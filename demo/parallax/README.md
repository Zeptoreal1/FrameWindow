# Parallax Outline

A whole level to try Hairline on: cube, ship, robot, wave, ball, UFO and three dual parts in 94 seconds.

1. Import `Parallax Outline.gdlvl`. The nine start positions of the original are taken out, so that it begins at 0%. Nothing else was changed.
2. Open it, pause > round target button > Macros > Import: `Parallax Outline fixed.npm` (Hairline's own format) or `.gdr2` (other bots). Same inputs.
3. Select it and press Analyse.

The macro this came from was made by another simulator and dies at 2.4% with the game's physics. *Fix macro* moved 176 of its 475 inputs by
at most 14 ticks and added 9 short taps. It now gets through in Hairline's simulation; it was not played in the real game.

What *Precise* measures (in `Parallax Outline windows.json`): 12 inputs under 1 frame, 35 of 1 to 2, 51 of 2 to 3, 63 of 3 to 4, 32 of 4 to 5,
25 of 5 to 6, no impossible ones. Smallest 0.77 frames (3.19 ms). NaNDL precision 531.71.
