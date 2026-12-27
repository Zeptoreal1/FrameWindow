# Third-party code

`src/cml.cpp`, the counter pulse animation and the idea of storing a tick with each checkpoint come from
[Frame Window Counter](https://github.com/hyper-5/frame-window-counter):

```
MIT License

Copyright (c) 2026 hyper-5

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

```

The rules in `core/sim.cpp` for movement, buttons, orbs, pads, portals, collisions, slopes and the spider follow its port of GD 2.2091, which `tests/compare_gdsolver.cpp` also compares against (not included):
[gdsolver](https://github.com/gdsolver/gdsolver)

```
MIT License

Copyright (c) 2026 The gdsolver Authors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

The speed, jump and gravity constants and parts of the player update in `core/sim.cpp` follow its reconstructed `PlayerObject`:
[open-source-gd-project](https://github.com/StarryDawn72/open-source-gd-project)

```
MIT License

Copyright (c) 2026 StarryDawn72

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

The way of measuring in `core/measure.hpp` and the fast stepping in `src/real.cpp` (moving one input until the player dies, not playing
the real death, keeping attempts out of the statistics) follow
[Auto Frame Window](https://github.com/declanjhaveri-cloud/auto-frame-window):

```
MIT License

Copyright (c) 2026 Declan

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED.


---------------------------------------------------------------------------
Third-party notices

The L* precision model (Base / Nerve / Fatigue / CPS, default K constants and
24-hour target) is NaN GD's NaNDL model (https://nandl.pages.dev/).

Parts of src/LStar.hpp are ported from Frame Window Counter
(https://github.com/hyper-5/frame-window-counter):
  MIT License, Copyright (c) 2026 hyper-5

The sub-tick input technique in src/main.cpp (AFWPlayerObject::update) is based on
Click Between Frames (https://github.com/theyareonit/Click-Between-Frames):
  MIT License, Copyright (c) 2025 theyareonit

Permission is hereby granted, free of charge, to any person obtaining a copy of this
software and associated documentation files, to deal in the Software without restriction,
subject to the above copyright notices and this permission notice being included in all
copies or substantial portions of the Software.
```

*Auto beat* is [gdsolver](https://github.com/gdsolver/gdsolver) v0.10.0 (licence above and in `gdsolver/LICENSE`), compiled in from `gdsolver/`. Changed for this mod: its play menu, main menu hook, updater, keys and overlay are gone; `src/mod/hairline.hpp` and `src/mod/host.cpp` were added; the few other changes, most of them marked "Hairline", connect the two and rename fields the game bindings renamed. Its level data and solutions are not included.
