# The tests of the drawing

After a change to the drawing's files run `port/graphics/test.py` by default and with each of these in turn:

    HALO2_PORT_PIXEL_WIDE=check      HALO2_PORT_RASTER_BAND=check
    HALO2_PORT_PIXEL_WIDE=halves     HALO2_PORT_RASTER_CULL=check
    HALO2_PORT_PIXEL_PLAN=check      HALO2_PORT_RASTER_SETUP=check
    HALO2_PORT_RASTER_COARSE=check   HALO2_PORT_PIXEL_KEPT=check
    HALO2_PORT_RASTER_JOIN=0

**The host tests** are small C programs in `host/`. Each takes in whole the
drawing's files whose inner parts it needs and links the others. It draws random
things two ways on the same memory, compares every byte and counts how often the
way it tests was really taken; `tests/drawing_*.py` ask for those counts too, as
a test that never meets its case proves nothing.

| Test | What it proves |
| --- | --- |
| `host/dropped_triangles_test.c` | the triangles never put together are exactly those the cull or a cut would have dropped, for every kind of primitive |
| `host/level_bound_test.c` | where the bound says "level 0 over the whole triangle", every pixel's own level is 0; each case stands at the bound's very edge; flat textures and cube maps |
| `host/wide_reads_test.c` | eight reads at once give the bits of eight single ones, for every format, address mode and filter; volumes in every address mode, inside and past their borders, against the plain read; a kept level is worked out again when its bytes change and is never stale; a notice that some memory may change marks the kept levels over it and no others |
| `host/card_bytes_test.c` | a texture's level straight to bytes for the graphics card, each of the 14 kinds, against the decoded values over their divisors, and four neighbours together; with `time` it says how long a texel takes each way |
| `host/several_reads_test.c` | several reads a pixel, and a texel's alpha that leaves the pixel out, against the rule worked out again in double precision |
| `host/alpha_kill_test.c` | random draws that drop pixels by a texel's alpha, eight at once against a pixel at a time: colour, depth and every count |
| `host/unchanged_pixels_test.c` | random programs, blends and textures with black parts, with and without the groups that add 0 left out: the same colours, depths and counts; and each band against the walk that takes a pixel at a time |
| `host/colour_program_test.c` | the colour program's machine code in AVX2's steps and in SSE4.1's, and its list of steps, on random programs and registers, against the plan's own steps |
| `host/vector_steps_test.c` | every SSE step the drawing takes, on random and on awkward numbers: a sum for each, the same as a PC program and as an ARM one |
| `host/named_corners_test.c` | triangles put together from corners that carry their number against the plain way, over random lists, strips, fans and strips of quads; and the plain way with the triangles before the near plane left out against all of them put together |
| `host/water_test.c` | the water's pairs of signed bytes and its moved reads, against the rule in double; a queued draw keeps the numbers it was queued with |
| `host/shadow_maps_test.c` | the lights' depth maps: every compare, format, address mode and border, places far outside the map and places that are no numbers, and a draw that reads its own depth buffer, against the rule in double |
| `host/row_reads_test.c` | passes of a texel a pixel, of the other powers of two and of any other step, begun on the grid or off it, over textures whose bytes change between two draws; passes in which one picture moves another, with and without a depth test; textures of one colour; coordinates millions of texels away: against each pixel's own reads |
| `host/one_colour_test.c` | triangles of one colour under every blend, mask, test and rounding, against each pixel's own colour |
| `host/hidden_blocks_test.c` | scenes with every depth function and stencil, with and without the hidden blocks left out: the same colours, depths and stencils |
| `host/joined_draws_test.c` | small draws joined against the same draws apart, with one thing after another changed or put between them |
| `host/waiting_bands_test.c` | draws, clears and copies over pictures that overlap in one memory, draws whose pixels are asked for there and then, and a second thread that waits: the same memory and pixels counted at once and through the queue, under thirteen settings of the queue |
| `host/stipple_test.c` | the stipple pattern's holes keep what was there, on every path, and a queued draw keeps its pattern |
| `host/half_rows_test.c` | with every second row or column left out, the pixels worked out have their usual bytes and the others copy them; draws the setting must not reach stay whole |

They are kept honest by faults put in on purpose: a new shorter way is not
finished until its test has caught several wrong forms of it.

**The tools' own checks** are in `tests/` too: the sampler against a program
whose work is known, and every table against made-up run files.

Most of the host tests run in each of the three forms, whatever the processor
has. Their bands' registers hold no numbers when a draw begins, so a part
that is read and was never filled shows in the picture. The emulator does not
keep the order in which one processor's stores and loads are seen by another,
as a real one does, so `--arm` holds each test to one processor.

**In the whole game** the same checks are switched on for a run, which goes
through draws no made-up test thinks of:

    python3 port/speed/run.py --script campaign --seconds 620 --graphics software \
        --name wide --env HALO2_PORT_PIXEL_WIDE=check

The table then has the check's last counts; what differed has to be 0.
