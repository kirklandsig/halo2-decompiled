# The port's speed (`port/speed/`)

Without a graphics card the port draws every pixel on the processor. This folder is about how fast that is: the tools
that measure a run of the whole game, the tests that hold every shorter way of drawing against the plain one, and the
account of how the drawing works. The drawing itself is in `port/graphics/`.

**One rule holds everywhere: a shorter way must give the same bytes as the longer one**, to the last bit of every
colour, depth and stencil word. So most shorter ways can be turned off by a setting, and many have a check that runs
both and compares. The one exception is the setting that draws fewer pixels on purpose (`HALO2_PORT_RASTER_HALF`), which
is off unless asked for.

## In short

- **Drawing on the processor** keeps the game's 30 frames a second with eight processors free for it, in every
  scene measured. With four it gives 26 to 30, with two 18 to 25. A PC with four or fewer gains by
  [drawing fewer pixels](docs/how_a_frame_is_drawn.md#fewer-pixels-when-asked).
- **With a stand-in graphics card** that takes no time to draw, the main thread took 12 to 21 ms per frame
  in the first level. At 30 frames a second it has 33.3 ms.
- [How fast it is today](docs/numbers.md) has the tables: frames a second by level and number of processors, work a
  frame by setting, and the main thread's time with the stand-in card. Split screen, loading and memory follow.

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

The drawing's own files, in the order a draw goes through them:

| File in `port/graphics/` | What it does |
| --- | --- |
| `graphics_triangles_named.c`, `graphics_triangles_cut.c`, `graphics_triangles.c` | name a draw's triangles by their corners, without those nobody sees; cut those that need it; write them out, the longer way |
| `graphics_queue.c` with `graphics_queue_triangles.c`, `graphics_queue_state.c`, `graphics_queue_rows.c`, `graphics_queue_visibility.c` | the queue of draws, as the game's thread sees it: puts them in and waits where it must; keeps their triangles, each corner once, and the parts of their state that are read; clears and copies; the game's visibility tests counted later |
| `graphics_bands.c`, `graphics_meets.c` | the queued draws drawn band by band, and which draws must wait for which |
| `graphics_threads.c` | the threads that draw: how many, asleep or called |
| `graphics_planes.c` | a triangle's numbers before any of its pixels |
| `graphics_raster.c` with `graphics_raster_lanes*.h`, `graphics_raster_plain.c`, `graphics_raster_list.c`, `graphics_raster_hidden.c` | which pixels of a band a draw's triangles cover (the *raster stage*), several side by side; the same one after another; which bands each triangle has pixels in; the parts of a triangle that lie behind what is drawn |
| `graphics_pixel.c`, `graphics_samplers.c`, `graphics_texel_reads.c`, `graphics_pixel_colour.c` | a draw's state, a pixel's tests and blend; the draw's textures; a pixel's texture reads; its colour program: one pixel at a time, the plain way (the *pixel stage*, with the rows down to `graphics_kept.c`) |
| `graphics_plan.c` | what is worked out once a draw for all its pixels, its *plan* |
| `graphics_plan_colour.c`, `graphics_plan_levels.c`, `graphics_plan_unchanged.c` | from the plan: a pixel's color program, its levels of detail, and which pixels a draw leaves as they were |
| `graphics_wide.c`, `graphics_wide_*.h`, `graphics_pixel_lanes*.h` | from the plan: four or eight pixels side by side, the way nearly every draw goes. `graphics_wide*` prepares a draw for that: what a band keeps of it, its texels as words, what a pass over the screen can use again. `graphics_pixel_lanes*` has the steps for the pixels themselves |
| `graphics_combiners.c`, `graphics_combiners_eight.c` with `graphics_combiners_eight_*.h` | a draw's color program as machine code for four pixels; for eight, as code or as a list of steps |
| `graphics_kept.c` | textures' levels kept worked out |
| `graphics_texels.c` | a whole level as bytes, for the graphics card |
| `graphics_census.c` | the draws counted by their shape, for measuring |

## The tests

Run these from the repository's root on Linux. The speed tests need `clang`, `nm` and `addr2line`.
For `--arm` you also need `ld.lld`, `qemu-aarch64`, `taskset` and the headers in `/usr/aarch64-linux-gnu/include`.

    python3 port/speed/test.py          # this folder's tests: no game data, no graphics device
    python3 port/speed/test.py -k reads # those whose name has "reads"
    python3 port/speed/test.py --arm    # the drawing's, as 64-bit ARM programs in the host's emulator
    python3 port/graphics/test.py       # the graphics tests: frames against known checksums

The speed tests end with a count. Look for `0 fail`. The graphics tests write
`build/port/graphics/summary.txt`. Without a Vulkan device the report marks
the checks it could not run `NOT RUN`. Use `python3 port/graphics/test.py --require-vulkan`
to make a missing Vulkan device fail the frame test. Both suites exit with 1
when a check fails.

After a change to the drawing, the frame checksums must stay the same by default and with each setting
that turns a shorter way off or checks it. [The tests of the drawing](docs/tests.md) lists the main ones,
says how to run the frames with one of them, and what each host test proves.

## Where the rest is

| Page | What it has |
| --- | --- |
| [How a frame is drawn on the processor](docs/how_a_frame_is_drawn.md) | [From the game's call to a draw](docs/how_a_frame_is_drawn.md#from-the-games-call-to-a-draw), [The queue](docs/how_a_frame_is_drawn.md#the-queue), [The bands](docs/how_a_frame_is_drawn.md#the-bands), [A triangle in a band](docs/how_a_frame_is_drawn.md#a-triangle-in-a-band), [A pixel's colour](docs/how_a_frame_is_drawn.md#a-pixels-colour), [Passes over the whole screen](docs/how_a_frame_is_drawn.md#passes-over-the-whole-screen), [Fewer pixels, when asked](docs/how_a_frame_is_drawn.md#fewer-pixels-when-asked) |
| [How fast it is today](docs/numbers.md) | work a frame, the slowest places, a graphics card, which setting for which PC, small PCs, split screen, memory |
| [How to measure](docs/measuring.md) | [One run](docs/measuring.md#one-run), [On a small PC](docs/measuring.md#on-a-small-pc), [A walk through the levels](docs/measuring.md#a-walk-through-the-levels), [Two forms of the drawing](docs/measuring.md#two-forms-of-the-drawing), [Rules worth keeping](docs/measuring.md#rules-worth-keeping), [What the tables show](docs/measuring.md#what-the-tables-show), [How the sampler works](docs/measuring.md#how-the-sampler-works) |
| [The tests of the drawing](docs/tests.md) | the settings to run a change with, each host test |

Every setting of the drawing is in [Settings](../docs/settings.md).

## What is left

**Not done.** Known costs with no shorter way yet, the largest first:

- *Walls and floors.* The draw that gives a surface its colour reads up to
  four textures: 110 to 190 ns a pixel, and it is the largest item of most
  frames. Finding the texels, loading them and weighting them each take about
  a third of a read. Only 2 to 3 in a hundred textures read once per pixel
  use the same coordinates as an earlier texture in the draw. Adding a step
  to the previous pixel's coordinates would change the rounding.
- *Light through fog and glass.* Draws that read several slanted textures cost
  80 to 170 ns a pixel, and the slowest places of the levels lay many of them
  over each other. Groups that add exactly nothing are left out, whole stretches of
  a row at once. Where a slanted texture's level changes from pixel to pixel they
  are still asked one by one. Groups that are only too faint to change a byte
  (an eighth of the pass that lights walls, and half of a see-through layer over
  the whole screen in the first level's opening scenes) are still worked out.
  Asking first whether a group's alpha is near 0 costs more than it saves: few
  have so small an alpha, and most are faint by color and alpha together.
- *Draws that still go a pixel at a time.* `port_plan_begin_in` in
  `graphics_plan.c` and `port_plan_wide_of` in `graphics_wide.c` list the cases.
  One is a final color calculation that reads `V1 + R0` without limiting the
  sum to 1. Another is a draw that reads other pixels of the picture it draws on.
- *The game's main thread.* It makes the draws and writes their vertices into the
  queue, 6 to 12 ms a frame in play with the game's own work, and nothing else can
  share it. With a graphics card a second thread can take over the drawing
  (`HALO2_PORT_SECOND_THREAD`, off by default). Draws past a side of the screen
  hold an eighth of the vertices a level runs; a look at a draw's box finds them,
  but costs nearly what it saves.
- *Waits for a whole draw.* About three draws in a hundred read what an
  earlier one wrote in a way that no table of rows covers, and their bands wait
  for its last band. The threads' looking, sleeping and waking takes about 3 ms
  a frame of all threads on four processors, and telling which draws meet
  another 1 to 2.
- *One picture that moves another.* 21 to 24 ns a pixel, 7 ms for the whole
  screen; the two products and the moved read are what is left of it.

**Tried, with no gain, and left out:** meshes that follow the bands of the draw
before them; the processor's own instruction for eight reads at once (gather),
slower than eight plain loads; the font's 16-bit texels read eight side by side,
as most letters' groups of pixels lie on several rows; the form by halves in AVX's
steps. A pass that draws the scene's depth alone first is not worth building either:
the pixels still hidden behind others are 4 to 6% of the bands' walk, and of the
pixels that recorded frames change, under 2% in most frames and 15% at the most are
covered by a later draw.

**Never tried:** a PC whose processor has eight threads in all (the runs with
eight held the program to eight of a larger server's); a real processor
without AVX2 (its form was drawn and timed on this one, and its tests ran on
emulated models of six older ones); a real ARM processor (an emulator's time
says nothing).

**Not known:** the console's own rules under
[Choices](../graphics/docs/picture_rules.md#choices-the-games-code-does-not-settle), and whether the water
looks as it does there. Its rule is tested against numbers worked out from the game's own. In a late level's frames it
lies at the rocks with foam along them and no seam, but no picture of the console has been held beside them.
