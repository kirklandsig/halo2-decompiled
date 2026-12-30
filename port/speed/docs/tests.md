# The tests of the drawing

After a change to the drawing on the processor, run these from the repository's
root on Linux. See [The tests](../README.md#the-tests) for the tools you need.
Neither suite needs the game's files.

    python3 port/speed/test.py
    python3 port/graphics/test.py

The first should end with `0 fail`. The second should exit with status 0.
Its report is `build/port/graphics/summary.txt`. Look for `NOT RUN` to see
which tests were left out and why. Keep a copy of the report before the
next run replaces it.

The graphics suite clears the caller's pixel and raster settings. To pass one through, use
`--graphics` on the speed suite. For example,

    python3 port/speed/test.py --graphics HALO2_PORT_PIXEL_WIDE=check

Repeat that command with each of the other settings below, one setting
per run. The frame checksums must stay the same in every run.

    HALO2_PORT_PIXEL_WIDE=check      HALO2_PORT_RASTER_SETUP=check
    HALO2_PORT_PIXEL_WIDE=halves     HALO2_PORT_PIXEL_KEPT=check
    HALO2_PORT_RASTER_COARSE=check   HALO2_PORT_RASTER_JOIN=0
    HALO2_PORT_PIXEL_PLAN=check      HALO2_PORT_RASTER_BAND=check

`HALO2_PORT_PIXEL_PLAN=check` and `HALO2_PORT_RASTER_BAND=check` walk one
column at a time. Two runs of `depth_test.cpp` compare that with the
[form the processor chooses](how_a_frame_is_drawn.md#a-triangle-in-a-band)
and with four pixels at once. They set
`HALO2_PORT_PIXEL_PLAN`, `HALO2_PORT_RASTER_BAND` and `HALO2_PORT_PIXEL_WIDE`
themselves, so a value you pass for one of these does not reach them.
`--graphics` accepts only names beginning with `HALO2_PORT_PIXEL_` or
`HALO2_PORT_RASTER_`. The graphics suite runs `HALO2_PORT_PLACES=check`
itself.

**The host tests** are small C programs in `port/speed/host/`. A test
includes the drawing's `.c` files whose private functions it needs and
links the others. Many draw the same random scene twice from the same
starting bytes and compare the results. `port/speed/tests/drawing_*.py`
also check how often the shortcut ran. A test that never takes the
shortcut proves nothing. Most run in several forms at once. In a form that
draws each band both ways, a test also fails if the drawing's own comparison
finds a difference or had nothing to compare.

| Test | What it proves |
| --- | --- |
| `host/level_bound_test.c` | where the bound predicts texture level 0 throughout a box of pixels, each pixel tested gives level 0. The test checks every pixel in a box of fewer than 600 pixels. Otherwise it samples 600 along the edges and across the box. It estimates the largest scale the bound accepts, for flat textures and cube maps |
| `host/wide_reads_test.c` | eight reads at once give the bits of the plain reads, for the formats and address modes the wide reads support; volumes in every address mode, inside and past their borders, against the plain read; a cube map's reads are counted by their levels; a kept level is worked out again when its bytes change and is never stale; a notice that some memory may change marks the kept levels over it and no others |
| `host/card_bytes_test.c` | a texture's level straight to bytes for the graphics card, each of the 14 kinds, against the decoded values over their divisors, and four neighbors together; with `time` it says how long a texel takes each way |
| `host/several_reads_test.c` | several reads a pixel, and a texel's alpha that leaves the pixel out, against the rule worked out again in double precision |
| `host/alpha_kill_test.c` | in random draws that drop pixels by a texel's alpha, four or eight pixels at once give the same color, depth and counts as one at a time |
| `host/unchanged_pixels_test.c` | random programs, blends and textures with black parts, with and without the groups that add 0 left out: the same colors, depths and counts, also for passes that leave out whole runs of them, for corners that are infinite or not a number and for lights that add two mostly black textures of several levels; and each band against the walk that takes a pixel at a time |
| `host/dark_rows_test.c` | stretches of a row left as they are, over textures that are empty but for dots, each level with its own: slanted and turned rows, repeated and held edges, strong perspective, coordinates far out, odd corners, depth tests and stencil marks: color, depth, stencil and the counts of pixels as with every group worked out |
| `host/color_program_test.c` | the color program's machine code in AVX2's steps and in SSE4.1's, and its list of steps, on random programs and registers, against the plan's own steps; the same program again over a pair with other signed parts |
| `host/vector_steps_test.c` | the SSE steps that the port writes for ARM itself, on random and on awkward numbers: a sum for each, the same as a PC program and as an ARM one |
| `host/named_corners_test.c` | triangles named by their corners against the longer way, over random lists and strips of triangles or quads and fans of triangles; in half of the draws the vertices get their colors and texture coordinates only when a triangle needs them |
| `host/water_test.c` | the water's pairs of signed bytes, repeated or with a border, as a color of their own and as what moves a read, against the rule in double, also where a moved texel's alpha leaves the pixel out; a queued draw keeps the numbers it was queued with |
| `host/shadow_maps_test.c` | the lights' depth maps: every compare, address mode and border against the rule in double; places far outside the map, places that are NaN and a draw that reads its own depth buffer, each form of the drawing against the others |
| `host/row_reads_test.c` | passes of a texel a pixel, of the other powers of two and of any other step, begun on the grid or off it, over textures whose bytes change between two draws; passes in which one picture moves another, with and without a depth test; textures of one color; coordinates millions of texels away: against each pixel's own reads |
| `host/one_color_test.c` | triangles of one color with varied blends, masks, tests and rounding modes, against each pixel's own color |
| `host/hidden_blocks_test.c` | scenes with six comparison functions for depth and stencil, with and without the hidden blocks left out: the same colors, depths and stencils |
| `host/queued_corners_test.c` | compares queued triangles with the same triangles written out in full. Each indexed draw keeps one copy of each vertex it uses. Small draws can follow it in the same slot. Vertex numbering restarts before it overflows, memory is reclaimed at the limit and a draw is refused if it cannot fit |
| `host/joined_draws_test.c` | small draws joined, and half of all given by their corners, against the same draws apart and written out, with one thing after another changed or put between them |
| `host/waiting_bands_test.c` | draws, clears and copies over pictures that share memory, with some pixel counts needed at once and a second thread waiting for the queue. The memory and pixel counts must be the same with and without the queue, under sixteen settings. It checks which processors count and how the first sleep changes the active thread limit on two and four processors. No draw is lost when most requests for memory for the lists fail |
| `host/stipple_test.c` | the stipple pattern's holes keep what was there, in every form of the drawing on the processor, and a queued draw keeps its pattern |
| `host/half_rows_test.c` | with every second row, or every second row and column, left out, the pixels worked out have their usual bytes and the others copy them, also where a light leaves a color as it was but writes a depth; draws the setting must not reach stay whole |

They are kept honest by faults put in on purpose: a new shorter way is not
finished until its test has caught several wrong forms of it.

**The tools' own checks** are in `tests/` too: the sampler against a program
whose work is known, and every table against made-up run files.

Many tests ask for the default form, four pixels at once and eight by
halves. [Which form runs](how_a_frame_is_drawn.md#a-triangle-in-a-band)
depends on the processor. Tests that use `host/test_twice.h` fill the
bands' registers with NaNs before each draw, so an unwritten value can
show up in the picture.

    python3 port/speed/test.py --arm

This builds the drawing tests for 64-bit ARM and runs them under
`qemu-aarch64`. See [The tests](../README.md#the-tests) for the tools
and headers. Look for `0 fail`. Each emulated program runs on
one host processor because the emulator can give threads on different
processors a different order of memory accesses. The PC-only tests
and the tools' checks are left out. The comparison of `vector_steps_test.c`
on the PC and on ARM runs in the ordinary PC suite. Without the ARM tools
that suite prints `the vector steps: not compared` and can still end with
`0 fail`.

**In the whole game** a scripted player reaches draws the host tests
may miss. This run needs [your own game files](../../docs/playing.md#your-copy-of-the-game).
Here `copy` is the folder containing `maps` and `default.xbe`.

    python3 port/speed/run.py --script campaign --seconds 620 --graphics software \
        --data copy --name wide --env HALO2_PORT_PIXEL_WIDE=check

In `build/speed/wide/table.md`, find **The drawing's checks**. The
`raster wide check` should show bands drawn both ways, `0 different`
and `0` under **Differences described**. A missing row gives no result.
