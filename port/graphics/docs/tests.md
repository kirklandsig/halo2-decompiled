# The graphics tests, step by step

`test.py` builds the device as host code (`RUNTIME_CC`) and each test program the
way a game object is built, so the calls go through the game's own declarations.
Many programs run in more than one *way*: on the software path ("headless"), on
Vulkan, on Vulkan with `HALO2_PORT_GRAPHICS_CHECK`, and with a setting turned. A
run that only turns a setting must leave the very same pictures and depth words.

| Step | What runs | What it shows |
| --- | --- | --- |
| names, settings | the screens in `test.py` | every name the device defines is one the game uses, with the symbol a game object refers to; the settings told here are those the files read |
| calls | `device_test.cpp` | each of the 89 names does what its callers rely on; start-up, reset and shutdown in the game's order; memory level over forty resets |
| push record | `record_test.cpp` | the recorder's table for each of the five writers |
| host programs | `host/program_test.c`, `wide_test.c`, `stream_test.c`, `limits_test.c`, `shapes_test.c`, `slow_test.c`, `blank_test.c`, `decode_test.c`, `fraction_test.c` | random vertex programs, triangles, streams, lists and textures: every faster form gives the plain one's bits, not-a-number included; an invisible figure's exponents without the C library, and its block run once; the device at its limits; a damaged file of shapes; the words of a slow frame's line; every depth word to a depth buffer's fraction and back; one over every fraction, and its square root, in the shaders' exact steps, and every whole number over a constant |
| numbers C leaves open | the same and `code_test.c`, on a build that stops at them | no number too large for its whole number, no address past the end |
| the frame's pixels | `frame_test.cpp`, about twenty ways | clears, viewports, locks, the flip, the window on its library's dummy driver, the frame file on its thread, no Vulkan device to be had |
| geometry | `draw_test.cpp`, the same ways and the vertex settings | primitives of every kind the game gives, lines (48 anywhere against the console's rule), points, push words, streams, reused vertices |
| the pixel stage | `pixel_test.cpp`, the same ways and the backend's settings | formats, filters, levels, cube maps, volumes, also at places below 0, programs, tests and blends, targets read as textures, shared memory, swizzled targets, shadow maps, visibility tests, the offset of a mark on a surface to the step of the depth word, on both depth formats |
| behind | `behind_test.cpp` | the drawing thread is behind at a present, a lock and a busy test: nothing is handed on or written over too early |
| equal depth | `depth_test.cpp`, ten runs | surfaces drawn, cleared or written through a lock, then drawn again where the depth is equal: no pixel is missed, on both depth formats, also when all shaders or some divide by the reciprocal; a depth offset of so many steps moves each word by that many, in each of the software path's loops too |
| stipple, outside | `stipple_test.cpp`, `outside_test.cpp` | random patterns, with depth, stencil and counts; triangles left out change no pixel |
| two sides, brightness | `twosided_test.cpp`, `gamma_test.cpp` | a colour for each side in every vertex form; the curve on the file and the window, once |
| water | `water_test.cpp` | texture mode 6 against its rule, fed by a pair, a compressed texture and one of whole colours under every colour sign, and by one the frame has just drawn, also where that shares its memory with a target in rows, and by pictures drawn a level at a time, two in one draw: nothing comes back from the card for any of them |
| cards that are not here | `draw_test.cpp`, `pixel_test.cpp`, `twosided_test.cpp`, `water_test.cpp` under the watch, thirty-six runs; three of the programs on a card maker's own driver open without its card, eighteen runs, where one is installed | made-up cards that answer as the three big makers' usual ones and three phones' do, one whose first memory the processor sees is not coherent, all dividing by a reciprocal, one with the specification's least limits, no feature and no extension, its queues in one family or two: the same pictures, and nothing asked past what each promises; the driver makes every shader and pipeline for each generation of its cards (no pixel is looked at) |
| the lighter way | `pixel_test.cpp`, `draw_test.cpp`, `twosided_test.cpp`, `frame_test.cpp`, sixteen runs, on the software driver and as three phones; six more cards choose | every scene within 8 steps of the exact picture, but for 64 pixels at edges; who takes it unasked |
| what a player is told | `draw_test.cpp` under the watch, eleven runs | no loader, one without a call, layers of other programs', no driver, no device, a driver that does not start, two cards, a name neither has, a first card that cannot be opened: the log's line for each, and the processor draws wherever no card can |
| what hangs on a quotient | `division_test.cpp`, seven runs | places on the lines between texels, levels half-way between two, a shadow at its own depth, blends, combiner programs of any kind, fourteen frames in all: the same pictures from a driver that divides exactly and from a card that multiplies by the reciprocal |
| reads along a slant | `spread_test.cpp`, ten runs | 360 random slanted draws of two stages: the backend's pixels are the software path's, whichever way its settings are turned; in two runs each pixel is also the mean worked out in the test |
| colour programs | `combine_test.cpp`, three runs | 192 random draws of one to four combiner stages, blends and alpha tests: the backend's bytes are the software path's |
| the Windows build | every C file of the folder | it compiles with the headers the Windows build has |
| shapes kept | `pixel_test.cpp` three times | no list, then the list it left; no draw makes a pipeline the second time |
| the driver's code kept | `host/code_test.c`; `levels_test.cpp` under the watch, about thirty runs | a file with any byte turned, cut off, of another card or driver, or a full disk; a driver that takes 40 ms a pipeline, first starts against second ones in turns; a run killed as it writes; the driver's own folder, and a player's word on it left alone |
| levels | `levels_test.cpp`, twenty-three runs | made-up levels: every shape there before the first frame, the trails' too, memory level from the third on, damaged tables, a second start, a list cut short, open shapes alone |
| the game's own passes | `own_test.cpp`, eleven runs | all 137 drawn, made ahead, given back and made again, also beside a file that is longer than the room |
| time and memory | `room_test.cpp` under the watch, about fifty runs | ten minutes pass by a clock the program moves; too little memory; a device that hangs; the window's question; pipelines handed from level to level; a ring that is used up, with parts and without; textures that come and go in blocks; a slow frame named in the log |
| the watch | `watch_test.cpp`, `levels_test.cpp`, `own_test.cpp` and seven other programs under the watch, about a hundred runs; `host/rules_test.c`, about eighty | order between commands, layouts, nothing let go in use; a card lost at every kind of moment, other cards, a PC that slept, counts that come round after days, pipelines refused, the program ending while it draws; each rule the watch holds broken once and reported, and nothing reported where all are kept |
| merge, faults, passed | `merge_test.cpp`, `faults_test.cpp`, `passed_test.cpp` | like draws made one, more textures than there is room for, 96 kinds of texture read, one pass for clears, counted draws and new textures between draws; rules that were once wrong in one path: the alpha kill, final sums past 1, the depth range, casters, odd wraps, the screen's tint, strips of quads; the list of what is passed over: each kind counted in a small scene, the same pixels counted or not, the list a stopped program leaves, and its rules held against the files that read the states |
| the loader's checking layer | `pixel_test.cpp` three ways, `water_test.cpp`, `merge_test.cpp` and `levels_test.cpp`, built for 64 bits with `host/layer_start.c` | the layer that reads every call against the interface's rules, waits between commands included, reports nothing; one call wrong on purpose is reported first. Left out where the computer has no such layer |
| frames left out | `frames_test.cpp`, ten runs | what a frame left out still does, and what the next drawn one finds |
| the game's code | `game_graphics_test.cpp` | two of the game's own source files on the device |

**The watch** is a stand-in for the Vulkan loader that every run of `test.py` on the
backend goes through. It passes each call on to the real loader and holds the
specification's rules on the way, and it can lose the device, refuse, slow a call
down, or play a card that is not here. [host/README.md](../host/README.md) has its
rules and its settings.
