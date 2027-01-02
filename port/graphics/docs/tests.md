# The graphics tests, step by step

[How to run the tests](../README.md#the-tests). Use the table below to find
the program behind a line in `build/port/graphics/summary.txt`. `FAIL` marks
a failed check. `NOT RUN` says which part could not run and why. If the
device fails to build, look in `build/port/graphics/test.log`. The runner
stops before writing the summary.

`graphics_tools.py` normally stops a test after 900 seconds of processor
time or two minutes in which it uses at most half a second of processor
time. If the runner cannot read `/proc`, it uses 900 seconds by the clock
instead. `code_tests.py` allows four minutes by the clock for each run
that tests the driver's saved code.

`test.py` builds the device and the [host tests](../host/README.md) as C.
It builds the usual 32-bit C++ tests with the game's calling conventions. Most picture tests
compare the software path ("headless") with Vulkan. `HALO2_PORT_GRAPHICS_CHECK=1`
also compares available color and depth images with memory at present. Some runs change one setting
that should leave the result unchanged.

On 64-bit Linux, `python3 -B port/graphics/host/vulkan_test.py` runs the
[order search](../host/vulkan_order_test.h) without a driver. The game can
change a row of pixels while earlier draws still need its old color. The
stand-in records the expected color at each draw and checks it when the
card finishes that draw. It also checks the lifetime of the objects and
staging bytes and counts uploads of unchanged textures.
Separate cases hold a driver cache query open while another worker finishes
or the device closes. Others check that a failed readback leaves the window
and frame file with their last good picture.

The search tries short sequences first within each group of steps. It
skips states it has already expanded. Each replay ends with device cleanup,
including replays where a wait or allocation fails. The failure report
lists the steps, the ring arrangement and whether the second thread ran.

The same command runs the [cache search](../host/cache_order_test.h) in a
temporary folder. Two searches try up to nine steps. One follows the
driver file through starts, device changes, driver refusals, failed writes
and saves on a file system without sync. The other follows a saved pipeline
through requests, level changes, worker turns and draws, including a draw
whose wait expires. A third tries up to five steps of
appending shapes, breaking writes and repairing the list at the next start.
Each checks every step before skipping repeated states and keeps the
shortest path to each state. Child writers also stop twice at each boundary
from opening the file through closing it, then a save must succeed. Separate
checks cover 400 starts with an oversized cache, a late pipeline
and a slow writer at shutdown. The runner allows 20 seconds for this part.

`python3 -B port/small_tests.py second_order_test` runs the
[drawing queue search](../host/second_order_test.c). It compares up to
six steps with and without the second thread, then releases the device.
It checks call order, answers, rounding, the last picture and when the game
can reuse memory, including push words written without `EndPush`.

Run `python3 port/graphics/host/corners_test.py` on 64-bit Linux with llvmpipe
and the validation layer. In each mode it captures the lighter vertex shader's
outputs for all 128 subsets of the two colors, four sets of coordinates and
fog. It checks the bits at each location and the space used by three corners.
It tests a wrong value, writer position, shader offset and size separately.
It also checks cuts and a flipped w flag, compares the pictures byte for
byte in the three modes, tests depth equality across two different strides
in both formats and all nine orders of modes, and draws through a nearly
full buffer with the watch limiting storage to 8 KiB.
`test.py` runs it too. Without the validation layer it reports NOT RUN.

[The watch](../host/README.md#the-rules-it-holds) checks Vulkan calls and can simulate other cards, delays and failures.

| Step | What runs | What it shows |
| --- | --- | --- |
| names, settings | the checks in `test.py` | the test looks for the last part of each name in the game's source or headers and checks the full symbol against a compiled reference. The setting names in the graphics files agree with `port/docs/settings.md` |
| calls | `device_test.cpp` | The test checks all exported names in the game's order of startup, reset and shutdown. After each of 40 resets it checks that the back buffer's data word is nonzero and its width is 640 or 720 as requested. At 200 Hz and 50 Hz, counting starts 40 ms after reset. One 500 ms sample within tolerance in up to five tries suffices at each rate. At shutdown, video memory in use must reach zero. |
| push record | `record_test.cpp` | the recorder's table for each of the five writers |
| host programs | `HOST_TESTS` in [test.py](../test.py) and [the standalone tests](../host/README.md), including [bands_test.c](../tests/bands_test.c) | the device's own functions, including the faster paths against the plain ones, the files kept between runs and the wait for the display |
| model detail | [host/model_detail_test.py](../host/model_detail_test.py) builds `model_detail_test.cpp` with the original and port rules on 64-bit Linux | One to four views choose the expected models and passes. Asking for full material detail keeps the simpler models and restores the single-view material scale. |
| numbers C leaves open | the tests in `HOST_TESTS` in `test.py` with `-fsanitize=float-cast-overflow,pointer-overflow` on the device | the device stops if a float is converted to an integer that cannot hold it or pointer arithmetic overflows |
| the frame's pixels | `frame_test.cpp` | clears, viewports, locks, the flip, the window on its library's dummy driver, the frame file on its thread, no Vulkan device to be had |
| geometry | `draw_test.cpp` with the vertex settings | every kind of primitive the game draws, 48 random lines checked against the coverage rule, points, push words, streams and reused vertices |
| the pixel stage | `pixel_test.cpp` with the settings of both paths | formats, filters, levels, cube maps, volumes, also at places below 0, programs, tests and blends, targets read as textures, shared memory, swizzled targets, shadow maps, visibility tests, the offset of a mark on a surface to the step of the depth word, on both depth formats, a sky past the largest depth in two views, a picture averaged many times over |
| behind | `behind_test.cpp` | the drawing thread is behind at a present, a lock and a busy test: nothing is handed on or written over too early |
| equal depth | `depth_test.cpp` and `depth_test equal` with `HALO2_PORT_VULKAN_LIGHT=1` | A surface is drawn, cleared or written through a lock, then drawn again where the depth is equal. Partial clears after a draw on w test both ends of the reciprocal range on the lighter path. The light run stops after the equality checks. No pixel may be missed on either depth format, even with rounding errors simulated in all shaders or only those with an alpha test. A depth offset moves each word by the requested number of steps in the software path's loops too |
| stipple, outside | `stipple_test.cpp`, `outside_test.cpp` | random patterns, with depth, stencil and counts; triangles left out change no pixel |
| two sides, brightness | `twosided_test.cpp`, `gamma_test.cpp` | a color for each side in every vertex form. [The brightness curve](device.md#tinting-the-finished-frame) changes the file and window once and leaves the front buffer intact |
| water | `water_test.cpp` | texture mode 6 against its rule, fed by a pair, a compressed texture and one of whole colors under every color sign, and by one the frame has just drawn, also where that shares its memory with a target in rows, and by pictures drawn a level at a time, two in one draw: nothing comes back from the card for any of them |
| cards that are not here | `draw_test.cpp`, `pixel_test.cpp`, `twosided_test.cpp`, `water_test.cpp` on simulated cards. Where the Radeon driver is installed, the tests also run it without a card | `card_tests.py` checks the pictures against the software path, except the frame of blends, and checks that the backend stays within each card's limits. The Radeon runs check only that the driver can make the shaders and pipelines |
| the lighter way | `pixel_test.cpp`, `draw_test.cpp`, `twosided_test.cpp`, `frame_test.cpp`, on the software driver and simulated phones, plus the equality run above. Further runs of `pixel_test.cpp` round all marked results or just the marked texture reads to 16-bit floats. Other runs check the choice of shaders and corners on phone and PC builds | `pixel_test.h` allows a difference of 8 steps per color channel and up to 64 pixels per picture further off. The choice tests check [which way is taken](shaders.md#which-way-is-taken) and the reason the backend gives in the app's report. A PC with the setting unset must write no such line. Support for 64-bit integers must make no difference |
| what a player is told | `draw_test.cpp` under the watch | no loader, one without a call, layers of other programs', no driver, no device, a driver that does not start, two cards, a name neither has, a first card that cannot be opened: the log's line for each, and the processor draws wherever no card can |
| what hangs on a quotient | `division_test.cpp` | fourteen frames test texel boundaries, choices halfway between texture levels, a shadow at its own depth, blends and combiner programs. Vulkan must match the software path even when the test adds a rounding error to the card's reciprocal before the shader corrects it |
| reads along a slant | `spread_test.cpp` | up to 360 random draws per run with one or two texture stages. Each Vulkan run must match the software path with the same number of reads. Two runs also check individual pixels against the mean of their reads |
| color programs | `combine_test.cpp` | 192 random draws of one to four combiner stages, blends and alpha tests: the backend's bytes are the software path's |
| the Windows build | every C file of the folder | it compiles with the headers the Windows build has |
| shapes kept | `pixel_test.cpp` three times | the first run leaves a list. One run waits for all its pipelines and must make none at a draw, nor write a shader there. The other starts drawing at once. All three must draw the same pictures |
| the driver's code kept | `levels_test.cpp` and `watch_test.cpp`; `host/code_test.c`, among the host programs | damaged and truncated files, another card or driver, a full disk, interrupted writes and device loss. A simulated driver takes 40 ms to compile a pipeline. A second start should reuse the code. The player's own cache settings must survive |
| levels | `levels_test.cpp`, twenty-five runs | The report counts the checked runs. One extra launch (`knowing`) saves shapes for half the materials. The tests use made-up levels with every shape ready before the first frame, including the trails. With both shading paths, a layer that needs a depth correction must use its prepared pipeline on the first draw. With 96 pipelines kept, memory may grow by at most 100 MB from the third level through the seventh. Other runs check damaged tables, a second start, a short list and open shapes alone |
| the game's own passes | `own_test.cpp` | all 220 drawn, made ahead, given back and made again, also beside a file that is longer than the room; in the lighter way made ahead too |
| time and memory | `room_test.cpp` under the watch. See [`ROOM_RUNS`](../watch_tests.py) | a simulated clock, slow frames, hangs, low memory and a full ring. The tests cover pipeline reuse across levels, texture allocation, image release, stencil writes and shutdown while the window reads a frame |
| the watch | `watch_test.cpp`, `levels_test.cpp`, `own_test.cpp` and other programs in `watch_tests.py`. `host/rules_test.c` checks the watch itself | command order, layouts and the lifetime of objects. The tests simulate device loss, other cards, a PC that slept, counters wrapping, refused pipelines and exit during drawing. The watch must report deliberate faults and leave clean runs alone |
| merge, faults, passed | `merge_test.cpp`, `faults_test.cpp`, `passed_test.cpp` | like draws made one, more textures than there is room for, 96 kinds of texture read, one pass for clears, counted draws and new textures between draws; rules that were once wrong in one path: the alpha kill, final sums past 1, the depth range, casters, the numbers of the queued draws as they go past 2^31 and 2^32, the screen's tint, strips of quads, a depth buffer drawn into while a larger one lies over it; the list of what is passed over: each kind counted in a small scene, the same pixels counted or not, the list a stopped program leaves, and its rules held against the files that read the states |
| a second thread | `second_test.cpp` with and without the watch | The tests reuse inputs and read results across queued draws and swaps. The reference is four pictures drawn with the thread off. Two runs use the processor's rounding and compare only the first three. Over 60 pictures a tick must overlap the previous draw only with the thread on. A separate run must catch an overwritten vertex buffer. The watch adds device loss during a queued swap and 300 paced pictures at two blanks each. |
| accesses without order | `second_test.cpp`, `merge_test.cpp`, `host/mac_warm_test.c` and `host/fallback_test.c`, built for 64 bits with ThreadSanitizer | The software queue runs once as usual and once with both stage checks and frequent reports while drawing. Vulkan runs with the second drawing thread on. Two workers read the Mac warm-up setting together. ThreadSanitizer must report no data races. `second_tests.py` ignores reports from the vertical blank thread. It skips the tests if the compiler cannot build the probe or the probe cannot run |
| look key | `host/look_test.c`, built for 64 bits as C++ with `host/layer_start.c` | pressing F9 during a frame produces identical screen-copy reports with the second drawing thread off and on. Left out where there is no 64-bit Vulkan driver |
| the loader's checking layer | `pixel_test.cpp` three ways, `water_test.cpp`, `merge_test.cpp`, `second_test.cpp` and `levels_test.cpp`, built for 64 bits with `host/layer_start.c` | the layer that reads every call against the interface's rules, waits between commands included, reports nothing; one call wrong on purpose is reported first. Left out where the computer has no such layer |
| frames left out | `frames_test.cpp` | what a frame left out still does, and what the next drawn one finds |
| the game's code | `game_graphics_test.cpp` | texture and palette creation and release, and push buffer reservations, using the game's `src/rendering/texture_creation.cpp` and `src/rendering/push_buffer_reserve.cpp`. The runner says `skipped` if the compiler layer cannot build them |

