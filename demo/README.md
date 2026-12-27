# Hairline Demo

A real level made of ordinary spikes, saws and portals. Its 29 wave turns were placed for these windows, in frames of 1/240 s:

7, 5.5, 8, 4.5, 3.6, 6.5, 2.7, 3.2, 1.8, 5.2, 9, 2.2, 1.3, 4.1, 6, 0.9, 1.6, 2.4, **0.42**, 7.5, 3.8, 1.9, 0.7, 11, 5, 2.1, **0.25**, 4.6, 8

(The very first press, off the ground, comes before these.) A ship and a cube part follow.

1. Import `Hairline Demo.gdlvl` with the game's own level import, or with Hairline: editor > round button > Set Goal > Import level.
2. Open the level, pause > round target button > Macros > Import, and pick `Hairline Demo.npm`.
3. Select it and press Analyse.

The macro holds one input inside a frame, so *Frame style: Auto* shows parts of frames. If you see whole numbers, set it to *Sub-frame (CBF)*.
Without Click Between Frames nobody can press inside a frame; the 0.25 then says how much room there is around the one frame that works.

Made by `tools/dev/make_demo.cpp` and `tools/dev/pack_level.py`. Checked in simulation, not in the game.

Other levels: `parallax` (a whole level with every kind of gameplay), `parallax-buffed` (the same one with nothing over a frame) and `same-room` (a memory level).
