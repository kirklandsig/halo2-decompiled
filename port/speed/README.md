# The port's speed (`port/speed/`)

This folder has the tools to measure the whole game and the tests for changes to the drawing on the processor
(the *software path*). It also describes how that drawing works. The code is in `port/graphics/`.
[The words used here](../graphics/docs/words.md) explains draw, band, plan, texel and the plain way.

**On the software path a shorter way must give the same bytes as the longer one**, to the last bit of every
color, depth and stencil word. So most shorter ways can be turned off by a setting, and many have a check that runs
both and compares. The one exception is the setting that draws fewer pixels on purpose (`HALO2_PORT_RASTER_HALF`), which
is off unless asked for.

## In short

The runs used a server with 56 processors at about 3 GHz, with the game limited to fewer for some tests.

- **Drawing on the processor** kept the game's 30 frames a second in all four runs with eight processors to
  itself. With four it gave 26 to 30, with two 18 to 25. On four processors
  [drawing fewer pixels](docs/how_a_frame_is_drawn.md#fewer-pixels-when-asked) brought the slowest run close to 30.
- **With a stand-in graphics card** that accepts the commands and draws nothing, the main thread took
  12 to 21 ms per frame in the first level. At 30 frames a second it has 33.3 ms.
- [How fast it is today](docs/numbers.md) gives the figures by scene, number of processors and setting,
  and the results for split screen, loading and memory.

## The files

| File | What it is for |
| --- | --- |
| `run.py` | plays the game with the sampler loaded and writes a table: frames a second at each screen, processor time by thread, by stage of the work and by function |
| `compare_forms.py` | compares two or more forms of the drawing under the same load |
| `small_pc.py` | plays the game, the Linux or the Windows program, on a few processors, as a small PC has: late frames, the longest part of a frame's work, memory |
| `measure/` | the parts of these three, a subject each (below) |
| `test.py`, `tests/` | the tests, with no game data |
| `host/sampler.c` | the sampler |
| `host/quiet_card.c` | a graphics device that takes every call and draws nothing, to measure the main thread alone |
| `host/*_test.c` | small programs that hold the drawing's shorter ways against the plain ones; what they share is in `host/test_*.h`, and `host/stand_ins.c` stands in for the rest of the port |

In `measure/`:

| File | Its subject |
| --- | --- |
| `folders.py`, `builds.py`, `launch.py` | a run's folders, the sampler and the quiet card built, a kept program started and ended |
| `processors.py`, `processes.py` | which processors a run is held to; a running game read from outside |
| `run_files.py`, `drawing_log.py` | what a run leaves in its folder; what the drawing says of itself there |
| `symbols.py`, `stages.py` | names for code addresses; the part of the port, the game or the host that code belongs to |
| `run_tables.py`, `threads.py` | a run's main table; how busy its threads were |
| `scenes.py`, `source_lines.py`, `side_by_side.py` | the tables of a scene and of the slowest places, by source line, and of runs compared |
| `frame_times.py`, `turn_tables.py` | the tables of `small_pc.py` and of `compare_forms.py` |
| `text_table.py` | how every table is written |

These files cover triangle setup and drawing, mainly in software. See [the full path](../graphics/README.md#how-a-frame-is-drawn) for vertex processing and the choice of renderer.

| File in `port/graphics/` | What it does |
| --- | --- |
| `graphics_triangles_named.c`, `graphics_triangles_cut.c`, `graphics_triangles.c` | name a draw's triangles by their corners, without those nobody sees; cut those that need it; write them out, the longer way |
| `graphics_queue.c` with `graphics_queue_triangles.c`, `graphics_queue_state.c`, `graphics_queue_rows.c`, `graphics_queue_visibility.c` | the queue of draws, as the game's thread sees it: puts them in and waits where it must; keeps their triangles, each corner once, and the parts of their state that are read; clears and copies; the game's visibility tests counted later |
| `graphics_bands.c`, `graphics_meets.c` | the queued draws drawn band by band, and which draws must wait for which |
| `graphics_threads.c` | the threads that draw: how many, asleep or called |
| `graphics_planes.c` | a triangle's numbers before any of its pixels |
| `graphics_raster.c` with `graphics_raster_lanes*.h`, `graphics_raster_plain.c`, `graphics_raster_list.c`, `graphics_raster_hidden.c` | which pixels of a band a draw's triangles cover (the *raster stage*), several side by side; the same one after another; which bands each triangle has pixels in; the parts of a triangle that lie behind what is drawn |
| `graphics_pixel.c`, `graphics_samplers.c`, `graphics_texel_reads.c`, `graphics_pixel_colors.c` | a draw's state, a pixel's tests and blend; the draw's textures; a pixel's texture reads; its color program: one pixel at a time, the plain way (the *pixel stage*, with the rows down to `graphics_kept.c`) |
| `graphics_plan.c` | what is worked out once a draw for all its pixels, its *plan* |
| `graphics_plan_color.c`, `graphics_plan_levels.c`, `graphics_plan_unchanged.c` | from the plan: a pixel's color program, its levels of detail, and which pixels a draw leaves as they were |
| `graphics_wide.c`, `graphics_wide_*.h`, `graphics_pixel_lanes*.h` | from the plan: four or eight pixels side by side, the way nearly every draw goes. `graphics_wide*` prepares a draw for that: what a band keeps of it, its texels as words, what a pass over the screen can use again. `graphics_pixel_lanes*` has the steps for the pixels themselves |
| `graphics_combiners.c`, `graphics_combiners_eight.c` with `graphics_combiners_eight_*.h` | a draw's color program as machine code for four pixels; for eight, as code or as a list of steps |
| `graphics_kept.c` | caches texture levels as rows of 32-bit texels for other bands and draws to use again |
| `graphics_texels.c` | a whole level as bytes, for the graphics card |
| `graphics_census.c` | the draws counted by their shape, for measuring |

## The tests

Run these from the repository's root on Linux. Use the [Linux build tools](../docs/building.md#the-tools).
The speed tests need `clang`, `nm` and `addr2line`. The PC tests build and run 32-bit x86 programs.
For `--arm` you also need `ld.lld`, `qemu-aarch64`, `taskset` and the headers in `/usr/aarch64-linux-gnu/include`.

    python3 port/speed/test.py          # this folder's tests: no game data, no graphics device
    python3 port/speed/test.py -k reads --jobs 4  # tests with "reads" in the name, up to four compiles or runs at once
    python3 port/speed/test.py --arm    # the drawing's, as 64-bit ARM programs in the host's emulator
    python3 port/graphics/test.py       # the graphics tests: frames against known checksums

The speed tests end with a count. Look for `0 fail`. The graphics tests should exit with 0.
Check `build/port/graphics/summary.txt` for `NOT RUN`. The suite can pass without a Vulkan device.
[The graphics tests](../graphics/README.md#the-tests) lists the drivers they need and which tests
must run with `--require-vulkan`. Both suites exit with 1 when a check fails.

After a change to the drawing, repeat the graphics tests with [each setting listed here](docs/tests.md).
Use `python3 port/speed/test.py --graphics NAME=VALUE` for each run. At startup the graphics suite keeps only two port
settings from the environment, `HALO2_PORT_VULKAN_DEVICE` and `HALO2_PORT_SECOND_THREAD`. Frame checksums must match.

## Where the rest is

| Page | What it has |
| --- | --- |
| [How a frame is drawn on the processor](docs/how_a_frame_is_drawn.md) | [From the game's call to a draw](docs/how_a_frame_is_drawn.md#from-the-games-call-to-a-draw), [The queue](docs/how_a_frame_is_drawn.md#the-queue), [The bands](docs/how_a_frame_is_drawn.md#the-bands), [A triangle in a band](docs/how_a_frame_is_drawn.md#a-triangle-in-a-band), [A pixel's color](docs/how_a_frame_is_drawn.md#a-pixels-color), [Passes over the whole screen](docs/how_a_frame_is_drawn.md#passes-over-the-whole-screen), [Fewer pixels, when asked](docs/how_a_frame_is_drawn.md#fewer-pixels-when-asked) |
| [How fast it is today](docs/numbers.md) | work a frame, the slowest places, a graphics card, which setting for which PC, small PCs, split screen, memory |
| [How to measure](docs/measuring.md) | [One run](docs/measuring.md#one-run), [On a small PC](docs/measuring.md#on-a-small-pc), [A walk through the levels](docs/measuring.md#a-walk-through-the-levels), [Two forms of the drawing](docs/measuring.md#two-forms-of-the-drawing), [Rules worth keeping](docs/measuring.md#rules-worth-keeping), [What the tables show](docs/measuring.md#what-the-tables-show), [How the sampler works](docs/measuring.md#how-the-sampler-works) |
| [The tests of the drawing](docs/tests.md) | the settings to run a change with, each host test |

Every setting of the drawing is in [Settings](../docs/settings.md).

## What is left

**Work left on the software path.** The times below are from the [test server](docs/numbers.md).

- *Walls and floors.* The draw that gives a surface its color reads up to
  four textures: 110 to 190 ns a pixel, and it is the largest item of most
  frames. Finding the texels, loading them and weighting them each take about
  a third of a read. Of the textures read once per pixel, only 2 to 3 in a
  hundred use the same coordinates as an earlier texture in the draw.
  Adding a step to the previous pixel's coordinates would change the rounding.
- *Light through fog and glass.* Draws that read several slanted textures cost
  80 to 170 ns a pixel, and the slowest places of the levels lay many of them
  over each other. Groups that add exactly nothing are left out, whole stretches of
  a row at once. Where pixels need different starting levels of a slanted texture,
  the filter takes one sample at a time across the group (`graphics_pixel_lanes_levels.h`).
  Groups too faint to change a byte (an eighth of the pass that lights walls,
  and half of a see-through layer over the whole screen in the first level's
  opening scenes) are still worked out. Testing for an alpha near 0 costs more
  than it saves. Most of these groups are faint because of their color and
  alpha together.
- *Draws that still go a pixel at a time.* Start at `port_plan_begin_in` in
  `graphics_plan.c` and `port_plan_wide_of` in `graphics_wide.c`. One case is
  a final color calculation that reads `V1 + R0` without limiting the sum to 1.
  For a draw that reads other pixels of the picture it draws on, `port_raster_own_read`
  in `graphics_queue.c` first tries to copy the texture. If the read still overlaps
  the target, `port_raster_plan_own` in `graphics_raster.c` turns off drawing
  several pixels at once.
- *The game's main thread.* Its [6 to 12 ms a frame in play](docs/numbers.md)
  includes the game's own work, making the draws and writing their vertices
  into the queue. More drawing threads cannot share that work. On the Vulkan
  path a second thread can take over the graphics calls (`HALO2_PORT_SECOND_THREAD`,
  off by default). An eighth of the vertices belong to draws outside the view.
  Testing each draw's bounding box costs nearly what it saves.
- *Waits for a whole draw.* For about three draws in a hundred the queue
  cannot tell [which rows each band will read](docs/how_a_frame_is_drawn.md#the-bands).
  Their bands wait for the earlier draw that wrote those rows to finish.
  On four processors the threads together spend about 3 ms a frame looking
  for work, sleeping and waking, and another 1 to 2 ms finding which draws
  must wait for others.
- *[One picture that moves another](docs/how_a_frame_is_drawn.md#passes-over-the-whole-screen).*
  Using one texture to shift the coordinates of a read from another costs
  21 to 24 ns a pixel, about 7 ms for the whole screen; the two products and
  the moved read are what is left of it.

**What has not saved time.** Tried with no gain and left out: meshes that
follow the bands of the draw before them; the gather instruction for eight
reads at once, slower than eight plain loads on the test server; reading eight
font texels together, since most groups of pixels in a letter span several
rows; and the form by halves in AVX's steps. A pass to draw depth alone first
is not worth building either: pixels still hidden behind others are 4 to 6% of
the bands' walk, and a later draw covered fewer than 2% of the pixels changed
in most recorded frames (15% at most).

**Still to measure:** software drawing on a PC with just eight hardware threads,
on a processor without AVX2 (its tests ran on emulated models of six older
ones, and the [times without AVX2](docs/numbers.md#which-setting-for-which-pc)
are for the other forms on a processor that has AVX2), and on ARM hardware (an
emulator's time says nothing).

**An original Xbox** can help check [choices the game's code does not settle](../graphics/docs/picture_rules.md#choices-the-games-code-does-not-settle).
`host/water_test.c` checks the water calculation against the same rule in double precision.
[These photographs](../graphics/docs/console_photos.md) would show whether the reflections match.
