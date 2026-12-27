# Same Room

A memory level for the wave, made for Hairline. Forty seconds, 437 timed clicks, and the same three rooms eight times each.

Threads hang from the ceiling to the floor with bars on them, and several ways lead through the holes. All of them look right and all of them
are equally tight. Only one is real each time you pass; the others end in something you cannot see. The marks on the floor count the passes.
Act 1 has four ways, act 2 is a mini wave with three, act 3 is a dual wave with two.

1. Import `Same Room.gdlvl` with the game's own level import, or with Hairline: editor > round button > Set Goal > Import level.
2. Open it, pause > round target button > Macros > Import: `Same Room 100%.npm` or `.gdr2`. Same inputs.
3. Select it and press Analyse.

What *Precise* measures (in `Same Room windows.json`): 435 of the 437 clicks have less than one physics step (1/240 s), on average half of one.
The widest is 1.52 steps, 0.57 of a 90 FPS frame. None is impossible.

Made by `tools/dev/make_room.cpp` and `tools/dev/pack_level.py`. Checked in simulation, not in the game. With room this small, a difference of a
hundredth of a unit between the simulation and the game is enough for the macro to die; *Fix macro* or *Real game* show where.
