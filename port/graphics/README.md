# The port's graphics

`port/graphics/` is the native code behind every graphics call the game makes, from creating the device to presenting a
frame. The device answers each call as the console's would, as far as the game can tell. The game's source is hardly
changed for it: `sprite_set_default_states` makes a call where the console's code writes into the device's own tables.

See [the glossary](docs/words.md) for the terms used in both drawing paths.

- **The software path** draws on the processor into the memory the game sees. It is the reference for the tests
  and takes over when Vulkan cannot draw.
- **The Vulkan backend** (`HALO2_PORT_GRAPHICS=vulkan`) uses a graphics card or a driver that draws on the
  processor, such as `llvmpipe`. The players' start files ask for Vulkan. With the setting unset the device
  uses the software path, except on Android, where it tries Vulkan first.

The device opens no window. A finished frame goes to `port/window`, to a picture file when one is asked for, or nowhere.

Everything here is written from what the game's own code passes, tests and reads back, and from public descriptions of
the graphics unit; nothing from the console's library. Where neither says, the port makes [a
choice](docs/picture_rules.md#choices-the-games-code-does-not-settle).

## How a frame is drawn

Follow a draw from [the game's views and passes](../../src/rendering/README.md#how-it-works) through the device.

1. `graphics_device.c`: the game creates the device, sets its targets, clears
   them, and presents what it has drawn;
2. `graphics_state.c` and `graphics_resources.c`: it sets states and makes textures;
3. `graphics_draw.c`, `graphics_streams.c`, `graphics_push.c`: the three ways a
   draw comes in;
4. `graphics_program.c`: the draw's vertices go through the game's vertex program;
5. `graphics_target_draw.c`: `port_target_draw_on` first tries `graphics_triangles_named.c`,
   which gives each triangle by its three vertex numbers. For lines, points and other draws
   it cannot handle, `graphics_triangles.c` writes out the triangles in full;
6. `graphics_target_draw.c` sends the triangles to `graphics_vulkan.c` and `vulkan/` if Vulkan
   takes the draw. Otherwise `graphics_queue.c` queues them for `graphics_raster.c` and `graphics_pixel.c`;
7. `graphics_present.c`: the finished frame goes to the window.

Both paths run the game's vertex program on the processor. The software path queues the triangles for its
drawing threads. Vulkan finds or makes a pipeline for the draw's *shape*, the set of states that determines
its shaders and pipeline. The game's call to present the frame also keeps the game at its chosen pace.

[A frame's way to the screen](docs/device.md#a-frames-way-to-the-screen) follows the calls in detail.
[Compare the two paths](docs/measuring.md#pictures-and-measurements-of-a-run) to locate a differing pixel, then trace draws through [`port_target_dispatch`](graphics_target_draw.c).

## What is surprising here

- **The exact shaders follow the software path's arithmetic.** A difference in the last bit can change whether a
  pixel passes the alpha test and writes its depth. [The lighter way](docs/shaders.md#the-lighter-way) uses more
  of the card's own arithmetic and can give slightly different pixels.
- **The longest stops a player sees are shaders being made.** So [they are made ahead](docs/shapes.md), from a file of
  what was drawn before, from the game's own passes, and from a level's materials while its loading screen is up.
- **Several targets lie over one block of memory**, as the console's 64 MB asked for. The backend keeps an image for
  each and [carries the pixels between them](docs/vulkan.md#targets-that-share-memory).

## The files

| File | What it holds |
| --- | --- |
| **The device** | |
| `graphics_device.c` | creating, resetting and releasing the device, the present, the vertical blank's thread, the frame buffers, the render target, viewport and clear calls |
| `graphics_state.c` | render and stage states, shaders and their constants, the textures set on the stages |
| `graphics_resources.c` | textures, volumes, cube maps, palettes, surfaces: made, locked, tested for busy, released; the list of them all |
| `graphics_memory.c`, `graphics_formats.c` | the device's part of the console's memory; the sizes of formats, and where a texture's levels and faces lie |
| `graphics_visibility.c` | the visibility tests (how many pixels of a draw were seen) |
| `graphics_calls.c`, `graphics_calls_after.c`, `graphics_second.c`, `graphics_calls_check.c` | the game's calls, by the names it has for them: to the device at once, or through the queue of [a second thread](docs/device.md#a-second-thread-for-the-drawing); the calls that wait for that queue; the queue and its thread; its check |
| `graphics_log.c`, `graphics_files.c` | the log's lines, each said once; the small files the device keeps, and how a new one takes an old one's place |
| **A draw, for both paths** | |
| `graphics_draw.c`, `graphics_streams.c` | the immediate primitives; the draws from vertex streams, with or without indices |
| `graphics_push.c` | the push buffer: its size, the space requests, fences, callbacks, and the reader of the words the game writes into it itself |
| `graphics_program.c`, `graphics_program_rows.c`, `graphics_program_code.c` | the vertex stage: the game's vertex programs, run on the host's processor for both paths: one vertex; a block of 16; a block by machine code written for the program |
| `vertex_code_x86.h`, `vertex_code_arm64.h` | the writers of that code: for 32-bit x86, and Scarlet-Noble's for ARM64, shared by Android, Linux and macOS |
| `graphics_triangles_named.c`, `graphics_triangles.c`, `graphics_triangles_cut.c`, `graphics_planes.c` | a draw's vertices become triangles: in one pass, as their corners' numbers; the longer way, written out and culled; the cuts; and a triangle's numbers before any of its pixels |
| `graphics_target.c`, `graphics_target_draw.c` | color targets, depth buffers and their clear, keeping the backend's images and the memory in step; a draw's way to the path that draws it |
| `graphics_present.c`, `graphics_frame_file.c`, `graphics_frame_notes.c` | the finished frame: to the window; to a file, for tests; the notes beside that |
| `graphics_lod.h` | the level of detail of reads whose place is worked out at the pixel, written once and compiled for both paths |
| **The software path** | |
| `graphics_queue.c`, `graphics_queue_*.c`, `graphics_bands.c`, `graphics_meets.c`, `graphics_threads.c`, `graphics_census.c`, `graphics_queue.h` | the queue of draws, the threads that draw it, and the draws counted by kind |
| `graphics_raster.c`, `graphics_raster_*.c`, `graphics_raster_lanes*.h` | the rasterizer: which pixels a triangle covers; what a draw's bands need to know of its triangles, and what lies hidden; its walk along a row, one pixel after another or several at once |
| `graphics_pixel.c`, `graphics_samplers.c`, `graphics_texel_reads.c`, `graphics_pixel_colors.c` | the pixel stage, a pixel at a time: a draw's state, tests and blend; its textures; their formats and filters; the pixel programs |
| `graphics_plan.c`, `graphics_plan_*.c`, `graphics_wide*`, `graphics_pixel_lanes*.h`, `graphics_combiners*`, `graphics_kept.c`, `graphics_plan.h` | the same for several pixels at once: a draw's state worked out once, its pixels side by side, its pixel program as code, textures kept unpacked |
| `graphics_stages.h`, `graphics_lanes.h`, `graphics_halves.h`, `graphics_neon.h` | what these files share, and the steps "several pixels at once" is written in: by the processor's own eight, by two fours, on 64-bit ARM |
| **The Vulkan backend** | |
| `graphics_vulkan.c`, `vulkan/` | [`port_vk_choose`](graphics_vulkan.c) ranks cards and matches the [requested name](docs/vulkan.md). See [the other parts of the backend](docs/vulkan.md#the-backends-parts) |
| `graphics_shader_*.c` | the backend's shaders, written as SPIR-V words from a draw's shape: the words and exact steps (`spirv`), the vertex shader (`vertex`), and the pixel shader: put together (`fragment`), colors and coordinates at the pixel (`weigh`), levels of detail (`lod`), texture reads (`texture`), the game's combiners, tests and blend (`combine`); those of [the lighter way](docs/shaders.md#the-lighter-way) (`light`); the shaders no draw changes (`fixed`) |
| `graphics_texels.c` | a texture's level as bytes, as the card takes it |
| `graphics_shapes.c`, `graphics_code.c` | the file of shapes kept from run to run; the driver's finished code, kept too |
| `graphics_level.c`, `graphics_level_tables.c`, `graphics_level_trails.c`, `graphics_own.c` | a level's shapes, worked out from its loaded materials; the game's tables and bitmaps, read for them; the trails of shots and sparks; the shapes of the passes the game draws with no material |
| `vulkan_api.h` | the part of the Vulkan interface the backend uses, declared from the public specification, so that a build needs no Vulkan package |
| **Frames left out, measurements, notes** | |
| `graphics_frames.c` | which presented frames are drawn |
| `graphics_time.c`, `graphics_slow.c` | where a frame's time goes; the log's line for a slow frame |
| `blank_wait.cpp` | the game's own wait for the display. The console's is a loop that keeps the processor busy for most of a picture; here the thread sleeps until the same blank |
| `graphics_record.c`, `graphics_passed.c` | counts of push buffer commands by writer and method, and a list of requests the device skips |
| **Headers** | |
| `graphics.h` | the headers by subject, all of them, for tests and other folders; a file here includes those it uses. `graphics_core.h` is what every file needs. Those with `_internal.h`, `graphics_present.h` and `graphics_stages.h` are for the few files their first lines name. The software renderer also uses the combiner words and level indices in `graphics_shader_internal.h`. `graphics_test_calls.h` and `pixel_counts.h` have what the tests ask the device besides the game's calls: its counts and switches |
| **Tests** | |
| `test.py`, `*_tests.py`, `graphics_tools.py` | what builds and runs the tests, a file for each subject, and what those share ([Building and testing](#the-tests)) |
| `*_test.cpp`, `pixel_test*.h` | the tests, written as the game calls the device; the parts of the longest one |
| `test.h`, `test_drawing.h`, `test_scenes.h`, `test_looks.h`, `levels_test.h` | what they share: the checks; a device, vertex programs, random numbers and a target's pixels read back; shared scenes; the tests' own questions to the device, each of which waits for the second thread; made-up levels |
| `host/` | the tests that call the port's own functions, and the stand-in for the Vulkan loader ([host/README.md](host/README.md)) |
| `port/speed` | the tests and notes on speed of the software path |

## The tests

    python3 port/graphics/test.py                    # build and run everything
    python3 port/graphics/test.py --require-vulkan   # fail where frame_test.cpp, draw_test.cpp or pixel_test.cpp finds no Vulkan device
    python3 port/graphics/test.py --compat DIR       # with another compiler layer
    python3 port/graphics/test_graphics_tools.py     # what the runner reports when a build or a test fails; at once

Run these commands from the checkout's root with the [Linux build tools](../docs/building.md#the-tools).
Most tests are 32-bit programs, so the Vulkan tests need a 32-bit Vulkan driver. Two steps need a 64-bit
driver, the Vulkan validation layer check and the check for data races between threads.
Tests on the host's Vulkan device normally look for `llvmpipe`. Set `HALO2_PORT_VULKAN_DEVICE` to
part of another device's name to try it. A run can exit 0
with Vulkan tests marked `NOT RUN`. With `--require-vulkan` it fails if `frame_test.cpp`, `draw_test.cpp` or
`pixel_test.cpp` is among them.

Read `build/port/graphics/summary.txt` for the results and `test.log` beside it for the commands and their output.
[The tests, step by step](docs/tests.md) says what each part runs and shows. After a change in the software path
run `python3 port/speed/test.py` too.

## Where the rest is

| Page | What it has |
| --- | --- |
| [The words used here](docs/words.md) | what draw, shape, band, plan, fours, rho, kept and the plain way mean |
| [The device: how its parts meet](docs/device.md) | the device object, the push buffer, video memory, formats; [A frame's way to the screen](docs/device.md#a-frames-way-to-the-screen), [A second thread for the drawing](docs/device.md#a-second-thread-for-the-drawing), [What the game writes into the push buffer itself](docs/device.md#what-the-game-writes-into-the-push-buffer-itself) |
| [The rules of the picture](docs/picture_rules.md) | vertex programs, coverage, cuts, weighing, depth, textures; [The stipple pattern: which bit goes with which pixel](docs/picture_rules.md#the-stipple-pattern-which-bit-goes-with-which-pixel), [The visibility tests](docs/picture_rules.md#the-visibility-tests), [Choices the game's code does not settle](docs/picture_rules.md#choices-the-games-code-does-not-settle) |
| [The Vulkan backend](docs/vulkan.md) | which card, what is asked of it, phones; [The backend's parts](docs/vulkan.md#the-backends-parts), [Passes, commands and waits](docs/vulkan.md#passes-commands-and-waits), [Textures](docs/vulkan.md#textures), [Targets that share memory](docs/vulkan.md#targets-that-share-memory), [Memory on the card](docs/vulkan.md#memory-on-the-card) |
| [Shaders and pipelines](docs/shaders.md) | how a draw's shape becomes SPIR-V, and why it does the sums itself; [The lighter way](docs/shaders.md#the-lighter-way) |
| [The shapes: shaders made before they are needed](docs/shapes.md) | which first, how many, when they go; [The driver's finished code, kept from start to start](docs/shapes.md#the-drivers-finished-code-kept-from-start-to-start) |
| [A slow frame in the log](docs/slow_frames.md) | the log's words for what held a frame up, and for a rate that stays low |
| [A card that is lost, hangs or is short of memory](docs/lost_card.md) | what follows each, and the program's end |
| [Measuring, and frames left out](docs/measuring.md) | [Pictures and measurements of a run](docs/measuring.md#pictures-and-measurements-of-a-run), [One frame in N drawn](docs/measuring.md#one-frame-in-n-drawn) |
| [The graphics tests, step by step](docs/tests.md) | each step's programs and what they show, the watch |
| [What an owner of a console could settle](docs/console_photos.md) | photographs of a console that would show which choices are right |

## What is not done

**Little measured on a real graphics card.** Players run the game on cards under
Windows and on three phones. The lighter way has been seen on one of them. The tests draw
on `llvmpipe`, and the stand-in for the loader plays other cards. Where the Radeon driver is
installed, it makes the shaders of six kinds of its cards without a card. A card's
arithmetic and the time its driver takes to make a pipeline or allocate memory still
need measuring. The defaults for [pipelines and shapes](docs/shapes.md),
[texture storage](docs/vulkan.md#memory-on-the-card) and [how long to wait](docs/lost_card.md)
are estimates.

**Known gaps:**

- a dot-product mode reading a texture under a color sign gets the signed
  numbers; the console gives it the bytes. The game was not seen to do it;
- 32-bit color targets alone are drawn into; a clear or a draw on another kind
  is counted in the notes and not done;
- a clear of the floating-point depth format (0x2b) is counted and not done, and
  draws neither test nor write such a depth; the game asks for it only by a
  setting of its own;
- a driver that never returns from a call on the game's own thread stops the game;
- a Vulkan driver that draws on the processor prepares the 120 likeliest
  shapes of a new level by default, plus shapes drawn before. Other shapes may hold up their first draw;
- a level's materials do not say everything the game may do with them, so a card
  may still make a shape at its first draw;
- for Vulkan a texture is decoded on the thread that draws with it;
- the palette header call gets its address with the top bit cleared. The device
  sets it again for the console's own 64 MB alone, so a palette elsewhere above
  2 GB in the host's memory would not be found.

**On Windows** the two paths were compared under Wine alone, in campaign levels, on
multiplayer maps with vehicles, in a network game and in the wide picture; no
comparison of them from a real PC is known here.
