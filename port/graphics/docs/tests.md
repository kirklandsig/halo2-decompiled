# The graphics tests, step by step

[How to run the tests](../README.md#the-tests). Use the table below to find
the program behind a line in `build/port/graphics/summary.txt`. `FAIL` marks
a failed check. `NOT RUN` says which part could not run and why. A program is
stopped only once it has used far more processor time than it needs, or none
for two minutes, so a busy computer makes the run longer and fails nothing. The
runs on the driver's kept code are the exception: each is stopped after four
minutes by the clock.

`test.py` builds the device and the [host tests](../host/README.md) as C.
It builds the C++ tests with the game's calling conventions. Most picture tests
compare the software path ("headless") with Vulkan. `HALO2_PORT_GRAPHICS_CHECK=1`
also compares colour and depth at each present. Some runs change one setting
that should leave the result unchanged.

The **watch** is a stand-in for the Vulkan loader. It checks calls as they pass
to the real loader and can simulate other cards, delays and failures.
[Its rules and settings](../host/README.md#the-rules-it-holds).

| Step | What runs | What it shows |
| --- | --- | --- |
| names, settings | the checks in `test.py` | every exported game name occurs in the game's source and has the symbol a game object refers to. The settings read by the graphics files agree with `port/docs/settings.md` |
| calls | `device_test.cpp` | each of the 89 names does what its callers rely on; start-up, reset and shutdown in the game's order; memory level over forty resets |
| push record | `record_test.cpp` | the recorder's table for each of the five writers |
| host programs | each C test in [host/](../host/README.md#the-files); six of them are built alone by `alone_tests.py` | the device's own functions, including the faster paths against the plain ones, the files kept between runs and the wait for the display |
| numbers C leaves open | the same tests with `-fsanitize=float-cast-overflow,pointer-overflow` on the device | the device stops if a float is converted to an integer that cannot hold it or pointer arithmetic overflows |
| the frame's pixels | `frame_test.cpp`, some fifteen ways | clears, viewports, locks, the flip, the window on its library's dummy driver, the frame file on its thread, no Vulkan device to be had |
| geometry | `draw_test.cpp`, most of the same ways and the vertex settings | primitives of every kind the game gives, lines (48 anywhere against the console's rule), points, push words, streams, reused vertices |
| the pixel stage | `pixel_test.cpp`, most of the same ways and the settings of both paths | formats, filters, levels, cube maps, volumes, also at places below 0, programs, tests and blends, targets read as textures, shared memory, swizzled targets, shadow maps, visibility tests, the offset of a mark on a surface to the step of the depth word, on both depth formats, a sky past the largest depth in two views, a picture averaged many times over |
| behind | `behind_test.cpp` | the drawing thread is behind at a present, a lock and a busy test: nothing is handed on or written over too early |
| equal depth | `depth_test.cpp`, ten runs | surfaces drawn, cleared or written through a lock, then drawn again where the depth is equal: no pixel is missed, on both depth formats, also when all shaders or some divide by the reciprocal; a depth offset of so many steps moves each word by that many, in each of the software path's loops too |
| stipple, outside | `stipple_test.cpp`, `outside_test.cpp` | random patterns, with depth, stencil and counts; triangles left out change no pixel |
| two sides, brightness | `twosided_test.cpp`, `gamma_test.cpp` | a colour for each side in every vertex form; the curve on the file and the window, once |
| water | `water_test.cpp` | texture mode 6 against its rule, fed by a pair, a compressed texture and one of whole colours under every colour sign, and by one the frame has just drawn, also where that shares its memory with a target in rows, and by pictures drawn a level at a time, two in one draw: nothing comes back from the card for any of them |
| cards that are not here | `draw_test.cpp`, `pixel_test.cpp`, `twosided_test.cpp`, `water_test.cpp` on eleven simulated configurations. Three programs also run on six generations of cards where the Radeon driver is installed | `card_tests.py` checks the pictures against the software path, except the frame of blends, and checks that the backend stays within each card's limits. The driver runs without a card check only that it can make the shaders and pipelines |
| the lighter way | `pixel_test.cpp`, `draw_test.cpp`, `twosided_test.cpp`, `frame_test.cpp`, twenty runs on the software driver and four simulated phones. `pixel_test.cpp` again on two chips that keep in 16-bit floats what a shader marks for half precision: all of it, or the texture reads alone. Eighteen more runs check which way is taken, as a phone's build has it and as a PC's | `pixel_test.h` allows a difference of 8 steps per color channel and up to 64 pixels per picture further off. The choice tests read the backend's line for the app's report: with the setting unset a phone's chip of Qualcomm's takes the lighter way. One of another maker takes the exact way if it works on 64 pixels at once, and the lighter one if it works on fewer or its driver does not say. A PC takes the exact one then and writes no line, and the tests check that there is none. 64-bit integers change nothing |
| what a player is told | `draw_test.cpp` under the watch, eleven runs | no loader, one without a call, layers of other programs', no driver, no device, a driver that does not start, two cards, a name neither has, a first card that cannot be opened: the log's line for each, and the processor draws wherever no card can |
| what hangs on a quotient | `division_test.cpp`, seven runs | places on the lines between texels, levels half-way between two, a shadow at its own depth, blends, combiner programs of any kind, fourteen frames in all: the same pictures from a driver that divides exactly and from a card that multiplies by the reciprocal |
| reads along a slant | `spread_test.cpp`, ten runs | up to 360 random draws per run with one or two texture stages. Each Vulkan run must match the software path with the same number of reads. Two runs also check individual pixels against the mean of their reads |
| colour programs | `combine_test.cpp`, three runs | 192 random draws of one to four combiner stages, blends and alpha tests: the backend's bytes are the software path's |
| the Windows build | every C file of the folder | it compiles with the headers the Windows build has |
| shapes kept | `pixel_test.cpp` three times | the first run leaves a list. One run waits for all its pipelines and must make none at a draw, nor write a shader there. The other starts drawing at once. All three must draw the same pictures |
| the driver's code kept | `levels_test.cpp` and `watch_test.cpp`; `host/code_test.c`, among the host programs | damaged and truncated files, another card or driver, a full disk, interrupted writes and device loss. A simulated driver takes 40 ms to compile a pipeline. A second start should reuse the code. The player's own cache settings must survive |
| levels | `levels_test.cpp`, twenty-three runs | made-up levels: every shape there before the first frame, the trails' too, memory level from the third on, damaged tables, a second start, a list cut short, open shapes alone |
| the game's own passes | `own_test.cpp`, twelve runs | all 220 drawn, made ahead, given back and made again, also beside a file that is longer than the room; in the lighter way made ahead too |
| time and memory | `room_test.cpp` under the watch, about fifty runs | ten minutes pass by a clock the program moves; too little memory; a device that hangs; the window's question; pipelines handed from level to level; a ring that is used up, with parts and without; textures that come and go in blocks; a slow frame named in the log; an image let go while the card has no memory for the wait; stencil bytes drawn into while the card refuses what that needs; the program's end while the window reads a frame |
| the watch | `watch_test.cpp`, `levels_test.cpp`, `own_test.cpp` and eight other programs in `watch_tests.py`. `host/rules_test.c` checks the watch itself | command order, layouts and the lifetime of objects. The tests simulate device loss, other cards, a PC that slept, counters wrapping, refused pipelines and exit during drawing. The watch must report deliberate faults and leave clean runs alone |
| merge, faults, passed | `merge_test.cpp`, `faults_test.cpp`, `passed_test.cpp` | like draws made one, more textures than there is room for, 96 kinds of texture read, one pass for clears, counted draws and new textures between draws; rules that were once wrong in one path: the alpha kill, final sums past 1, the depth range, casters, the numbers of the queued draws as they go past 2^31 and 2^32, the screen's tint, strips of quads, a depth buffer drawn into while a larger one lies over it; the list of what is passed over: each kind counted in a small scene, the same pixels counted or not, the list a stopped program leaves, and its rules held against the files that read the states |
| a second thread | `second_test.cpp`, seven runs | what a call pointed to is spoiled right after the call, and each question is asked with a draw in the queue: the pictures are those without the second thread, however late it comes. A game that writes over what a queued draw needs is found by the check |
| accesses without order | `second_test.cpp` and `merge_test.cpp`, built for 64 bits with the compiler's finder for them | no word of the device is touched by both threads without one waiting for the other. Left out where the compiler has no such finder |
| the loader's checking layer | `pixel_test.cpp` three ways, `water_test.cpp`, `merge_test.cpp`, `second_test.cpp` and `levels_test.cpp`, built for 64 bits with `host/layer_start.c` | the layer that reads every call against the interface's rules, waits between commands included, reports nothing; one call wrong on purpose is reported first. Left out where the computer has no such layer |
| frames left out | `frames_test.cpp`, ten runs | what a frame left out still does, and what the next drawn one finds |
| the game's code | `game_graphics_test.cpp` | two of the game's own source files on the device |

