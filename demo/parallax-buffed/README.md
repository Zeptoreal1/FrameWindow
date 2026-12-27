# Parallax Buffed

`demo/parallax` made much harder: the same route and semi layout, plain spikes only, and no timed input over one frame at 90 FPS.

1. Import `Parallax Buffed.gdlvl`.
2. Open it, pause > round target button > Macros > Import: `Parallax Buffed 100%.npm` or `.gdr2`. Same inputs.
3. Select it and press Analyse.

What *Precise* measures (in `Parallax Buffed windows.json`, which counts steps of 1/240 s; one 90 FPS frame is 2.67 of them): 337 timed inputs,
the widest 2.63 steps (0.99 of a frame), the narrowest 0.20 (0.07 of a frame), 1.06 on average. None is impossible. 156 swift clicks.
Another 156 inputs, nearly all of them letting go, can happen anywhere in the search range and are not counted. *Max* searches further and gives
three of those, in the first cube part, a width of about 20 frames: letting go any time before the next landing.

What changed in the layout: the ground and the ceiling are one closed body each with a single outline, blocks and spikes that floated or stuck in
a wall are gone, and the last dual ends at 81% instead of 94%. With two mirrored players, a spike could only stop a click there by floating
between them. A few orbs and portals of the second player went with it.

Made by `tools/dev/smooth.py` and `tools/dev/buff.cpp`. It gets through in Hairline's simulation; it was not played in the real game. With room this
small, a tiny difference to the game is enough for the macro to die. *Fix macro* and *Real game* help there.
