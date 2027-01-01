# How a frame is drawn on the processor

The *software path* draws the game's pictures on the processor. Follow a draw through `port/graphics/` to see
how each shorter way gives the same bytes as the longer one. The last section describes a setting that
deliberately draws fewer pixels. [The words used here](../../graphics/docs/words.md), such as band, plan and
swizzled, have a page of their own.

## From the game's call to a draw

The device's thread looks at each of a draw's vertices once and names its
triangles by their corners' numbers (`port_assemble_named` in
`graphics_triangles_named.c`): 12 bytes each, where a triangle written out has
348. It leaves out triangles rejected by the draw's cull mode and those with two corners at one place
(the game joins its strips with them, and they cover no pixels). With depth on w it also drops those wholly before the near plane.
Only a triangle that may need cutting is written out, by itself. Depending on the depth test, the cut
can be at the near plane, at the eye's plane or at either end of the depth range. There are also cuts
far outside the window.

An indexed draw of 24 or more different vertices can come to this step with only
the place of each vertex worked out (x, y, z and w). The part of the vertex
program that works out colors, texture coordinates and fog then runs only for
the vertices needed to cut triangles and those of the triangles left
(`port_vertices_finish` in `graphics_streams.c`). In a level these are
three vertices in eight.

The longer way writes the whole draw out first (`port_assemble`), then cuts it
and drops triangles by the same cull rules (`port_cull`). The device takes this longer way if
the short way fails, for example on a corner that is NaN. It goes straight
to the longer way for lines and points, draws with separate colors for the
back, and draws with depth bias, such as marks laid on a wall.

With `HALO2_PORT_PLACES=check` the device makes eligible draws both ways.
It compares the triangles byte for byte and the counts of triangles cut and
dropped. Look for `0 different` in the `graphics: triangle places check`
report on the error output.

The queue can hold back a small draw (32 triangles at most). If the next
draw is small too and differs only in its triangles, the queue can append
them, up to 512 triangles in all ("small draws joined" in `graphics_queue.c`).
Visibility tests and draws that read their own target or depth buffer as a
texture stay separate. The menus draw each letter separately, so joining
draws saves most of the work of setting up a line of text.

The result is the same because a band takes a draw's triangles
in their order. Whatever could see the difference (another draw, a clear, a
copy, a wait for that memory) puts the held draw out first.

## The queue

The draw is copied into a queue of 256 places, and the device's thread goes on
with the game (`graphics_queue.c`). The queue keeps triangles by their
corners' numbers. It copies each vertex the remaining triangles share just
once, 128 bytes on two cache lines (`graphics_queue_triangles.c`). So a frame of
60,000 triangles with about 60,000 shared vertices copies 8 MB. Written out,
the same triangles would be 21 MB. Triangles that the game already gives
written out get a vertex for each corner.

A drawing thread first writes out the positions of a triangle's corners.
Usually it waits until a pixel passes the depth test to copy the colors and
texture coordinates. It needs them earlier when it draws one pixel at a time,
counts triangles for the statistics or uses a texture of one color.

That color can stand for every read only if the calculation of the texture
coordinates cannot give a NaN. `port_raster_alike_holds` checks the bounds
on the coordinates and their divisor `q` at all three corners. With
perspective it also checks `w`. Otherwise `q` must be the same at all three.

Besides its triangles, the queue copies a draw's pixel state, the
processor's rounding, the fog's color, the [pattern of pixels to leave
out](../../graphics/docs/picture_rules.md#the-stipple-pattern-which-bit-goes-with-which-pixel)
and the numbers that move the water's texture reads. Later changes to these
settings cannot reach a draw already queued.

Clears, copies out of a target, and the unpacking and packing of targets
whose pixels lie in the swizzled order normally go through the queue too, in their
place among the draws. So do the pixel counts of the game's visibility tests
(for lens flares and water). Two frames later the game checks for results
it still needs. A result can be older if a test was pending.

The device's thread waits before the game reads or writes memory that a
queued draw still uses. For one resource it waits through the last draw
that uses that memory. Later draws can stay in the queue. A full queue
also makes it wait, until 32 places are free.

On a 32-bit PC build addresses are scarce. Above 128 MB the queue starts
shrinking triangle buffers that are too large for their next draw. If making room
for a new draw would take the total past 256 MB, the device waits for the queue
to empty and frees the other buffers.

If the queue cannot get memory for a draw, the device's thread draws it
at once in a buffer of its own. If that fails too, it draws a few triangles
at a time (`port_triangles_piece`).

## The bands

Each draw is handed to the bands that have rows of it (`graphics_bands.c`). A
band keeps its draws in the order they came and is drawn by one thread at a
time. A pixel belongs to one band for good, so it sees the draws in the game's
order whichever thread draws it, and bands may be several draws apart from each
other. That is why the number of threads, and their timing, change no pixel.

By default the threads can work on up to 64 of the queue's 256 draws at
once. A draw may have to wait for an earlier one if it reads what that one
writes, writes what that one reads, or writes the same memory in a different
layout (`graphics_meets.c`). Three things keep such waits few and short:

- two draws that write the same rows laid out alike do not wait: a row is
  the same band's in both;
- a depth buffer that a draw only tests, with no stencil, counts as read, not
  written;
- for some passes over the whole screen the device can tell in advance
  which rows each band will read. It then waits only for the bands that
  write those rows.

**Who waits.** A draw that must wait for an earlier draw goes to its bands
like any other. When a band reaches it, the drawing thread sets that band
aside and can take other work. The thread that finishes the earlier draw
or the rows needed from it makes the band available again. Later draws
can still go to other bands. Since a draw waits only for earlier ones,
the earliest unfinished draw can always go on.

When work runs out, one thread keeps looking for a moment. The others
sleep. New work wakes one thread per piece of work, less the threads
already looking. The last to sleep wakes first.

Any free thread can hand draws to their bands or prepare a draw's plan,
corners and bands ahead of time. A plan can also check a cached texture
against its source bytes. The cache leaves out memory that queued draws
may be writing (`port_kept_ask` in `graphics_kept.c`).

While the device's thread waits for the queue, it can help draw. Only one waiting
thread at a time does so.

There are four bands per drawing thread requested, with a minimum of 32 and a
maximum of 64. Even on a PC with few processors, each of the game's
30 blocks of 16 screen rows gets a band of its own. That keeps the last
piece of a draw small when another draw has to wait for it.

When the game needs a pixel count at once, the device queues the draw
and waits for its answer. The game's thread draws alone before the first
wait, when the queue is off, or when it cannot queue a draw for lack of
threads or memory.

**How many threads.** By default `graphics_threads.c` starts one drawing
thread per processor the program may use, up to 32. Where the system reports
each processor's capacity, only those with at least half the capacity of
the fastest count. A slow processor can hold up a whole draw on its last band.

*With 2 to 16 drawing threads,* the port leaves one processor free for the
game to make draws; otherwise the game's thread would wait for its turn and
the drawing threads would soon run out of draws. From the game's first sleep
to wait for a vertical blank, the last drawing thread takes new work only during such
sleeps (`port_raster_device_sleeps`). When the game's thread waits for the
queue, it can help draw. In the first level, on four processors that nobody else
used, the frames that kept all of them busy took 43 ms in place of 47. A lone
drawing thread stays available throughout.

*Above 16,* the first 16 threads always take work. About every quarter of a
second the port compares the time the threads were awake with the time
they actually ran. It puts more threads to work or parks some of the others.

`HALO2_PORT_RASTER_THREADS` asks for a fixed count of 1 to 32 drawing
threads instead. All are available for work.

## A triangle in a band

Here is how `graphics_raster.c` walks through a band's triangles
(`graphics_raster_plain.c` for the draws that go one pixel at a time). The
examples use the form that works on eight pixels at once.

1. *Is anything of it here?* `graphics_raster_list.c` keeps one bit per
   band for each triangle. A clear bit lets the band skip the triangle
   without reading it. The bits usually come from the triangle's box.
   For small boxes the code can test which rows actually contain pixels.
2. *Is it hidden?* Where the depth and stencil rules allow it,
   `graphics_raster_hidden.c` tests blocks of 8 by 8 pixels. If the
   farthest depth already drawn is nearer than the nearest point the
   triangle can have there, the whole block is hidden. The code trims
   hidden blocks from the four sides of the box or drops the triangle.
3. *Which pixels?* A triangle covers a pixel if its center is inside or on a top or left edge. The corners
   lie on a grid of 1/256 of a pixel, so the edges are whole numbers and two
   triangles that share an edge never both draw a pixel or both miss one.
   Two in three triangles are no wider than eight pixels, so each of their rows
   is one group of eight. Where the draw tests its depth on w and tests no
   stencil, they can take a shorter walk (`PORT_W(rows_one_group_of)` in
   `graphics_raster_lanes.h`).
4. *Depth and stencil,* eight pixels at once. Most of the game's draws that use
   the stencil only mark the pixels they write: the test always passes, and a
   hidden pixel keeps its mark. Their walk leaves the stencil test out
   (`stencil_tests` in `graphics_raster_internal.h`). The mark is written with
   the depth, as one word.
5. *The rest of the set-up* normally waits for the first pixel that passes. Many
   triangles have none.
6. Pixels that passed go to the pixel stage in groups of eight. Those too few
   for a group can wait for the triangle's next row, or the next triangle's.

*The forms.* The same code can work on eight pixels in one register, eight
in two registers of four (*by halves*), or four at a time. Both eight-pixel
forms decide once for all eight which texture levels and addresses they can share.

The code writes the name of such a function as `PORT_W(still_dark)`. That is
`port_wide8_still_dark` in the first form, `port_wideh_still_dark` by halves and
`port_wide4_still_dark` for four. To find one, search for the part in the brackets.

On x86, `port_form_best` in `graphics_wide.c` checks for AVX2, FMA,
POPCNT and system support for the wide registers. Failing that, it takes
eight by halves with SSE4.1 (`graphics_halves.h`), or four without it.

*On 64-bit ARM* the form by halves is built from the same lines. The SSE steps
it takes are written for that processor in `graphics_neon.h` and
`port/compat/not_x86/emmintrin.h`. For the inputs the drawing uses, the
results match the PC's bit for bit except for the sign of a NaN produced
by an operation. The drawing ignores that sign.

## A pixel's color

*The plan.* What the draw's program does is decoded once a draw and not at every
pixel (`graphics_plan_color.c`). The plain way, kept as the reference, interprets
the program at each pixel; the plan takes the same single-precision steps on the
same numbers in the same order.

*Machine code.* On 32-bit x86, `graphics_combiners_eight.c` can write
the color program as machine instructions and keep it for later draws.
Where machine code is unavailable it can write a list of steps instead.
`graphics_combiners.c` writes machine code for four pixels. A program
neither file takes runs in C (`port_span_combine` in `graphics_plan_color.c`).

*Levels of detail.* The level comes from how far a texture's coordinates move
from one pixel to the next, with a bias set by the game. The code can skip
the calculation if the texture has one level and one filter, or if the
changes over the triangle's box are small enough to guarantee level 0
even with the bias (`port_plan_near_most`).

Two flat textures can share the calculation if their coordinates and the
settings that determine the level and number of reads agree
(`port_wide_like_of`). A level that is the same all over a triangle is set
at its first group (`port_wide_triangle_begin`).

*Reads.* How each of a draw's textures is read is settled once for a band
(`port_wide_band_begin`), so a group of pixels need not ask again.
`graphics_kept.c` caches frequently read texture levels as rows
of 32-bit color texels. It keeps the original bytes and any palette beside
them. When the game may have changed those bytes, the cache compares them
with memory before using the level again. A wait for a known range of
memory marks just the levels whose bytes or palettes overlap that range
for another check. Locking a texture also advances the memory counter, so
every cached level needs a check before reuse.

Draws, queued clears and queued frame copies advance the cache's count of use,
even on a loading screen with no waits. The cache has a limit of 128 MB.

*Several reads.* By default a flat color texture seen at a slant can be read up to four times
along the direction it is squeezed in ("the anisotropic filter"). The material sets the limit. On flat textures the reads
of eight pixels can share what is the same for
all of them (the level, its size and its rows' start), and their sum is
divided once at the end (`port_wide8_flat_spread`).

*Pixels whose color will stay the same.* A light's draw can cover a
whole wall even where the light never reaches. Once per draw,
`graphics_plan_unchanged.c` finds which inputs, if zero, guarantee that
the blend leaves the old color alone. It tests single texels, pairs of
texels and the corners' colors.

Those inputs are read first. If every pixel in a group passes a zero
test and the numbers are valid, the group skips the remaining optional texture reads,
the color program and usually the blend. Groups that reuse a single color still blend. (Where only the
[even rows are drawn](#fewer-pixels-when-asked) it skips the reads and the
program, but not the blend: the row below gets a copy of the color too.) What
the draw writes to the depth and the stencil is still written. Such groups lie
side by side. So where the texels alone gave the answer, the next group is asked
first whether its texels are 0 as they lie in memory, before any is weighed
(`port_wide8_still_dark`, for flat textures that it can look at so).

*A stretch of a row at once.* A texture can have wide empty parts around
a light, a cloud or a star. A row of pixels crosses the texture in a straight
line, even in perspective. If the texels leave a group's colors unchanged,
the code can look along that line for the first texel that might change a
color (`port_wide8_dark_way` in `graphics_pixel_lanes_dark.h`).

It looks across up to 32 groups, including the first. For the groups it
can skip, it still tests, marks and counts pixels as usual, but need not
work out each pixel's texture coordinates, levels and texels. This needs
cached texels and either a fixed level over the triangle or level 0 along
the whole stretch. In the first level's outdoor scenes this saves 3 to 7%
of the drawing's instructions, in most other scenes 0 to 2%.

A [pass over the whole screen](#passes-over-the-whole-screen) can test raw
texels or use the row cache to skip whole runs of such groups (`port_wide8_even_unchanged`). If a corner color that
must be 0 is 0 over the whole triangle, as in a panel that has faded out,
the pass looks at no texel at all (`port_raster_even_dark`).

*Texels that leave a pixel out.* Some draws drop a pixel if a texture's
alpha counts as zero. For an unsigned alpha this means below half a byte
step (`0.5 / 255`). The test comes before the color program can overwrite
the texel. In a group, a dropped pixel carries a special NaN bit pattern
in its alpha (`PORT_PIXEL_LEFT_OUT`). The last step sees the mark and
writes nothing for that pixel. `port_plan_kill_of` checks whether the
draw can use this shortcut.

*The water* reads a texture whose texels are pairs of signed bytes and moves
other textures' coordinates by them. Four numbers supplied by the game
turn each pair into a shift across and down the texture. See "the water:
texture mode 6" in `graphics_pixel.c` for the calculation and its limits.
The pairs and the moved textures are both read for eight pixels at once
(`port_wide8_dots`). The two bytes are repeated to fill a 32-bit word.
`signs` in `graphics_plan.h` says which bytes to treat as signed when
weighing the texels.

*Texels read one pixel at a time.* The eight-pixel reads take a color as
four bytes, each worth a multiple of 1/255. A component stored in 5 or 6 bits
is a multiple of 1/31 or 1/63, which a byte cannot always give exactly.
The same reader also cannot mix signed texels with an unsigned border
color. Such a texture is read a pixel at a time (`apart` in
`graphics_plan.h`). The draw's other textures and its color program
still take eight pixels at once.

*The lights' depth maps.* A light that casts shadows has a picture of the
depths it sees. A lit pixel asks whether anything stands nearer to the light.
Point filtering tests one texel. Linear filtering weighs the answers from four.
`graphics_pixel_lanes_levels.h` takes the plain way's steps for eight pixels
at once. Past the map's edge stands a border, whose color and
alpha may differ (the game's one-light draws have a black border with an alpha of
1), so each different part is weighed by itself. Maps the game does not make (in the
swizzled order, mirrored, or repeating on a size that is no power of two) go
pixel by pixel.

*Lights and fog kept as volumes.* A texture of three dimensions holds how
bright a lamp is around it, eight texels a read. The draw that lays such a
light over a wall covers the whole wall, but the light ends at the volume's
sides, where a border stands for every texel. Which texels are border is
worked out for eight pixels at once along all three sides, and a group that
lies outside reads nothing.

*A draw that reads its own depth buffer* (a haze that fades out near the
walls behind it) can also go eight pixels at once. If the draw writes
depth or has stencil enabled, `port_raster_own_read` in `graphics_queue.c`
first tries to copy the texture as it stood before the draw. If the read
still overlaps the buffer, `port_raster_plan_own` falls back to one pixel
at a time.

*Finishing.* The alpha test, the blend and the written channels' bytes, eight
pixels at once.

## Passes over the whole screen

The two heaviest menus lay up to nine passes over the whole screen, and every
frame of a level has a few (its glow, its fades; in some levels eight that blur
the scene). Six kinds have a shorter way:

- *One color.* A panel or a fade whose texture and corners are one color:
  in each band the first full group gives its color to the later groups
  of the same triangle. A pass takes an eighth of the time.
- *A texel a pixel.* A picture or a blur whose texture moves on by exactly
  one texel a pixel: the place is the pixel's own plus a number that is the
  same for the whole triangle. One load fetches eight adjacent texels
  (`graphics_pixel_lanes_passes.h`). The shortcut requires an exact
  calculation. The divisor `q` of the texture coordinates is 1. The scale
  that converts them to texels is a power of two from 1 to 4096. The
  screen and texel positions lie on a grid of 1/256, from -4096 to 4096.
- *Two, four or eight texels a pixel, or a half, a quarter, an eighth.* The
  glow is made by shrinking the scene to 160 by 120 and laid back over it
  four times as large. Which columns a pixel reads, and with what weights, is
  the same on every row. Each thread keeps two rows with the horizontal
  filtering already done. Each pixel then needs only the filter between
  those rows (`graphics_pixel_lanes_passes.h`).
- *Any other step, or a start off that grid* (half of the blurs, the loading
  picture). There a step may round, and differently at each pixel, so no one
  number says where a pixel reads. But a coordinate that does not change down
  the screen is the same on every row, rounding and all. The columns' places
  are therefore worked out by the longer way's own steps. Each thread
  keeps the columns and their weights for later rows and can use them
  again for the next triangle if they match. The filtering goes as above.
  It takes about half to three quarters of the time.
- *One picture that moves another* (the menus' background, the haze over a
  scene): the pictures that step evenly go by rows as above, and only the read
  whose place comes from another picture's texel is each pixel's own. It takes
  a little over half the time.
- *A texture of one color* among others is a constant of the program in most
  draws: nothing is read for it.

## Fewer pixels, when asked

With `HALO2_PORT_RASTER_HALF` unset, the port draws every row and column.
`HALO2_PORT_RASTER_HALF=1` draws the even rows. For each pixel that passes,
it copies the whole color word to the row below if the draw writes any color.
It copies depth and stencil together if the draw writes depth or enables the stencil.
`2` also skips odd columns, so each such pixel fills a block of two by two.
The target keeps its size. The pixels actually drawn go through the usual tests and shading.

`port_raster_half_of` in `graphics_raster.c` requires a depth test, an
even height of at least 400 rows and a depth buffer at least that high.
For `2` the width must also be even and fit the depth buffer. Otherwise
only rows are copied. Draws made one pixel at a time and the checks that
compare both ways keep every pixel. The menus, text and display over
the scene stay sharp.

See [How fast it is today](numbers.md) for the measurements on four processors.
