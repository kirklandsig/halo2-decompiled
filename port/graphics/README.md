# The port's graphics

`port/graphics/` is the native code behind every graphics call the game makes, from creating the device to presenting a
frame. The device answers each call as the console's would, as far as the game can tell. The game's source is hardly
changed for it: `sprite_set_default_states` makes a call where the console's code writes into the device's own tables.

See [the glossary](docs/words.md) for the terms used in both drawing paths.
For a new system start [without Vulkan](#without-vulkan).

- **The software path** draws on the processor into the memory the game sees. It is the reference for the tests
  and takes over when Vulkan cannot draw.
- **[The Vulkan backend](docs/vulkan.md#the-vulkan-backend)** uses a graphics card or a driver that draws
  on the processor, such as `llvmpipe`.

The device opens no window. A finished frame goes to `port/window`, to a picture file when one is asked for, or nowhere.

Everything here is written from what the game's own code passes, tests and reads back, and from public descriptions of
the graphics unit; nothing from the console's library. Where neither says, the port makes [a
choice](docs/picture_rules.md#choices-the-games-code-does-not-settle).

## How a frame is drawn

Start with [the game's views and passes](../../src/rendering/README.md#how-it-works).
During play, [`render_draw_and_present_frame`](../../src/rendering/render_frame_views.cpp)
draws the players' views and a final view for the interface. Follow one part of an object's model
from the camera's [visibility search](../../src/rendering/visibility_query.cpp) to the screen.

1. [`visible_geometry_collect`](../../src/rendering/render_visibility_lists.cpp) gathers level geometry
   and calls [`visibility_submit_objects`](../../src/rendering/visible_object_submit.cpp).
   [`object_render_request_submit`](../../src/rendering/object_render_request_submit.cpp) adds model sections
   to the same list. [`visible_entries_mark_parts`](../../src/rendering/visible_geometry_parts.cpp)
   marks visible parts of those sections.
2. [`render_view_passes`](../../src/rendering/render_lights_shadows_sky.cpp) sets the order of the passes.
   [`render_queues_build`](../../src/rendering/render_device.cpp) queues the parts with their materials.
   In [render_queue.cpp](../../src/rendering/render_queue.cpp), `render_queue_add_visible_part` registers
   `visible_part_draw_record` as a callback. A part can be drawn several times, for example to add light.
   The callback sets up the streams and shader. `geometry_part_draw_triangles` sends the visible indices.
3. The game's indexed draw call enters the port in [graphics_calls.c](graphics_calls.c).
   [`port_stream_draw`](graphics_streams.c) reads vertices from the streams. The processor runs
   [the game's vertex program](graphics_program.c) for both drawing paths.
4. [`port_target_draw_on`](graphics_target_draw.c) assembles triangles by
   [vertex number](graphics_triangles_named.c) or [in full](graphics_triangles.c).
   With Vulkan enabled, `port_target_dispatch` offers the draw to [the backend](vulkan/pixel_draw.h),
   which chooses a [pipeline](docs/shaders.md) from the draw's state. If Vulkan is off or declines
   the draw, [`port_raster_list`](graphics_queue.c) sends the triangles to the
   [software rasterizer](graphics_raster.c). For one pixel's color, see the write to `pixels[column]` in
   [`port_raster_pixel_out`](graphics_raster_plain.c). For the exact Vulkan shader, see the final
   `OP_STORE` in [`port_shader_fragment`](graphics_shader_fragment.c).
5. After the views the game waits for the vertical blank. If the texture and geometry caches
   need no more frames, [`back_buffer_swap`](../../src/rendering/render_device.cpp) draws any overlay
   and asks for the swap. [The device](graphics_device.c) calls [`port_target_present`](graphics_present.c)
   before exchanging the buffers. `port_window_show` usually applies the brightness curve before
   [`port_window_present`](../window/window.c) hands the picture to [the window](../window/README.md) for [scaling and display](../window/docs/picture.md).
   [Android](docs/vulkan.md) can apply the curve during upload or directly on the card.

[A frame's way to the screen](docs/device.md#a-frames-way-to-the-screen) also covers immediate draws,
push commands and the wait for the display. [Compare the two paths](docs/measuring.md#pictures-and-measurements-of-a-run)
to trace a pixel.

### Trying a change in your own copy

- [Tint the whole picture](docs/device.md#tinting-the-finished-frame), including the interface and every player's view.
- [Remove fog](../../docs/notes/depth_ramp.md#where-fog-comes-from) at the camera and in the weather pass.
- [Draw a wireframe of the level](docs/picture_rules.md#a-wireframe-of-the-level) and keep object models solid.

Try each change separately. [Save the same frame](docs/measuring.md#pictures-and-measurements-of-a-run)
before and after the change. Keep the first capture outside the run folder.

## Without Vulkan

On ARM Linux keep [graphics_vulkan.c](graphics_vulkan.c) in the build. It loads the driver
at run time. With `HALO2_PORT_GRAPHICS=software`, [port_vulkan_on](graphics_test_calls.h) skips the driver but still
registers the callback that finishes queued work when the game reuses memory.

1. Run the [ARM64 tests](../compat/docs/arm.md#64-bit-arm-linux). After the link,
   `python3 port/compat/not_x86/family_test.py graphics` checks software drawing alone.
   The `link` family saves the error screen without opening a window.
2. Run `getconf PAGESIZE` on the handheld. For `4096` use `build/port/arm64/game-arm.elf`.
   For `16384` build the [loader](../compat/not_x86/docs/arm64.md#a-position-independent-start-on-64-bit-linux)
   and use `build/port/arm64-loader/game-pie.elf` instead. Other page sizes need port work.
3. Copy the program to a new writable folder on the handheld. Make sure it can run there
   and that SDL 2 for ARM64 supplies [libSDL2-2.0.so.0](../window/window_library_calls.c).
   Run this in that folder with the file name from step 2. Close the window when the error screen appears.

       mkdir empty
       HALO2_PORT_ROOT="$PWD" HALO2_PORT_DRIVE_D="$PWD/empty" \
           HALO2_PORT_GRAPHICS=software HALO2_PORT_WINDOW=1 ./game-arm.elf

**To show the picture**, [SDL scales the finished pixels](../window/docs/picture.md#two-ways-to-draw).
To use OpenGL ES for that step without SDL, implement [`port_window_backend`](../window/window_backend.h).
Its `show` gets four bytes per pixel. The first three are blue, green and red. Honor the row pitch.
Use `port_window_fit` and return events through the `port_window_on_*` calls.

**To draw triangles on OpenGL ES 3.2**, you would need a new backend. There is no ES setting.
Keep the CPU vertex stage. Start at [`port_target_dispatch`](graphics_target_draw.c).
The current [shaders](docs/shaders.md) generate SPIR-V for Vulkan. An ES backend needs its own shaders.
[graphics_vulkan.h](graphics_vulkan.h) describes both triangle lists, clears, visibility queries,
readback and presentation. The device calls these functions directly. Cover the other callers too,
including [clears](graphics_target.c), [visibility](graphics_visibility.c) and [present](graphics_present.c).
When a backend declines a draw, copy newer pixels back for every texture, color and depth range
the software draw will touch. See [shared targets](docs/vulkan.md#targets-that-share-memory).

Compare [clears and readback](frame_test.cpp), [triangle coverage](draw_test.cpp) and
[texturing and blending](pixel_test.cpp) with software. Adapt the tests to select the new path
and verify that it drew. The existing [comparison](docs/measuring.md#pictures-and-measurements-of-a-run)
checks Vulkan.

## What is surprising here

- **The exact shaders follow the software path's arithmetic.** A difference in the last bit can change whether a
  pixel passes the alpha test and writes its depth. [The lighter way](docs/shaders.md#the-lighter-way) uses more
  of the card's own arithmetic and can give slightly different pixels.
- **Making shaders can hold up a frame.** So [they are made ahead](docs/shapes.md), from a file of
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
| `graphics_cores.c`, `graphics_cores.h` | choosing fast cores and counting the pictures each thread finishes on them |
| `graphics_log.c`, `graphics_files.c` | device notes, each printed at most once per message address; the small files the device keeps, and how a new one takes an old one's place |
| **A draw, for both paths** | |
| [model_detail.c](model_detail.c) | which split-screen drawing rules to use when one player asks for simpler models |
| `graphics_draw.c`, `graphics_streams.c` | the immediate primitives; the draws from vertex streams, with or without indices |
| `graphics_push.c` | the push buffer: its size, the space requests, fences, callbacks, and the reader of the words the game writes into it itself |
| `graphics_program.c`, `graphics_program_rows.c`, `graphics_program_code.c` | the vertex stage: the game's vertex programs, run on the host's processor for both paths: one vertex; a block of up to 16; a block by machine code written for the program |
| `vertex_code_x86.h`, `vertex_code_arm64.h` | generate code for 32-bit x86, and Scarlet-Noble's for ARM64, which Android, Linux and macOS share |
| `graphics_triangles_named.c`, `graphics_triangles.c`, `graphics_triangles_cut.c`, `graphics_planes.c` | a draw's vertices become triangles: in one pass, as their corners' numbers; the longer way, written out and culled; the cuts; and a triangle's numbers before any of its pixels |
| `graphics_target.c`, `graphics_target_draw.c` | color targets, depth buffers and their clear, keeping the backend's images and the memory in step; a draw's way to the path that draws it |
| [graphics_look.c](graphics_look.c), `graphics_look.h`, [host/look_test.c](host/look_test.c) | [which draws cover the middle pixel](docs/measuring.md#what-drew-the-middle-of-the-screen), the textures they read and the earlier draws into those targets |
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
| [`graphics.h`](graphics.h) | lists the shared headers by subject for tests and other folders. Device files include what they use. `graphics_core.h` has the common types and `graphics_second.h` the queue interface. The `*_internal.h` headers, `graphics_present.h` and `graphics_stages.h` serve the files their first lines name. The software renderer also uses the combiner words and level indices in `graphics_shader_internal.h`. `graphics_test_calls.h` and `pixel_counts.h` have what the tests ask the device besides the game's calls: its counts and switches |
| `graphics_settings.h`, `graphics_thread_id.h` | shared setting readers and thread identifiers |
| **Tests** | |
| `test.py`, `*_tests.py`, `test_*.py`, `graphics_tools.py` | the runners by subject, their Python tests and shared tools ([The tests](#the-tests)) |
| `*_test.cpp`, `pixel_test*.h` | the tests, written as the game calls the device; the parts of the longest one |
| `test.h`, `test_drawing.h`, `test_scenes.h`, `test_looks.h`, `levels_test.h` | what they share: the checks; a device, vertex programs, random numbers and a target's pixels read back; shared scenes; the tests' own questions to the device, each of which waits for the second thread; made-up levels |
| [host/](host/README.md), [tests/bands_test.c](tests/bands_test.c) | tests of the port's own functions, the stand-in for the Vulkan loader and the check of queue slots |
| `port/speed` | the tests and notes on speed of the software path |

## The tests

    python3 port/graphics/test.py                    # build and run the device tests
    python3 port/graphics/test.py --require-vulkan   # fail where frame_test.cpp, draw_test.cpp or pixel_test.cpp finds no Vulkan device
    python3 -B port/graphics/test.py --look          # compare look-key reports with and without the second drawing thread
    python3 port/graphics/test.py --compat DIR       # with another compiler layer
    python3 -B -m unittest discover -s port/graphics -p 'test_*.py'   # Python checks without a device

Run these commands from the checkout's root with the [Linux build tools](../docs/building.md#the-tools).
On 64-bit Linux `test.py` includes [the model detail test](host/model_detail_test.py). To run it alone,
use `python3 -B port/graphics/host/model_detail_test.py`.

Most tests are 32-bit programs, so the Vulkan tests need a 32-bit Vulkan driver. The look-key comparison, the validation layer,
the check for data races between threads and the lighter shaders' corner test need a 64-bit Vulkan driver.
Tests on the host's Vulkan device normally look for `llvmpipe`. Set `HALO2_PORT_VULKAN_DEVICE` to
part of another device's name to try it. A run can exit 0
with Vulkan tests marked `NOT RUN`. With `--require-vulkan` it fails if `frame_test.cpp`, `draw_test.cpp` or
`pixel_test.cpp` is among them.

Read `build/port/graphics/summary.txt` for the results and `test.log` beside it for the commands and their output.
With `--look`, read `look.log` there and the result on the terminal.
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
| [A big fight on a slow phone](docs/big_fights.md) | where 60 ms for one picture go, counted for 700 draws and 68,500 triangles |
| [A card that is lost, hangs or is short of memory](docs/lost_card.md) | what follows each, and the program's end |
| [Measuring, and frames left out](docs/measuring.md) | [What drew the middle of the screen](docs/measuring.md#what-drew-the-middle-of-the-screen), [Pictures and measurements of a run](docs/measuring.md#pictures-and-measurements-of-a-run), [One frame in N drawn](docs/measuring.md#one-frame-in-n-drawn) |
| [The graphics tests, step by step](docs/tests.md) | each step's programs and what they show, the watch |
| [What an owner of a console could settle](docs/console_photos.md) | photographs of a console that would show which choices are right |

## What is not done

**Measurements on hardware.** See [Windows](../README.md#what-works-today) and
[phones](../android/docs/playing.md#what-to-try-on-a-slow-phone) for players' reports.
Tests draw on `llvmpipe` and simulate other cards. Where installed, the Radeon driver
compiles shaders for six generations without a card. A card's arithmetic and the time its driver takes to make
a pipeline or allocate memory still need measuring. The defaults for [pipelines and shapes](docs/shapes.md),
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
- [preparing shapes](docs/shapes.md#the-shapes-shaders-made-before-they-are-needed) cannot prevent every pause.
  A level's materials do not say everything the game may do with them.
- for Vulkan a texture is decoded on the thread that draws with it;
- the palette header call gets its address with the top bit cleared. The device
  sets it again for the console's own 64 MB alone, so a palette elsewhere above
  2 GB in the host's memory would not be found.

**On Windows** the two paths were compared under Wine alone, in campaign levels, on
multiplayer maps with vehicles, in a network game and in the wide picture; no
comparison of them from a real PC is known here.
