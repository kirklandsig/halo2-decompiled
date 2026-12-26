# How a frame is drawn on the processor

The *software path*: how the processor draws what a graphics card would, and why each shorter way gives the same bytes
as the longer one.

## The words used here

| Word | What it means |
| --- | --- |
| device's thread | the game's main thread while it is inside the port's graphics device: it turns the game's drawing calls into draws |
| draw | a list of triangles with one state: a target, a depth buffer, up to four textures, a colour program, tests and a blend |
| target | the memory a draw writes its colours into; it may be read as a texture later |
| band | a set of rows: a target's rows are dealt out in blocks of 16, round and round, to at most 64 bands |
| drawing thread | a thread that draws whichever band has work waiting |
| plan | what is worked out once a draw, so that no pixel has to |
| span, group | pixels of one row worked side by side: eight, or four on a processor without SSE4.1 (the forms, under [A triangle in a band](#a-triangle-in-a-band)) |
| level of detail | which of a texture's smaller copies (*levels*) a pixel reads |
| work a frame | the processor time of all threads together for one frame, in milliseconds |

## From the game's call to a draw

The device's thread puts a draw's triangles together from its vertices
(`port_assemble`), cuts those that reach behind the eye or far outside the
window, and drops those that face away (`port_cull`). Three kinds are never put
together at all: those the cull would drop; those with two corners at one
place, which the game uses to stitch its strips together and which cover
nothing; and those wholly before the near plane, as a level's large meshes
have by the thousand behind the player. The tests are the later steps' own,
asked earlier, and the first two only where no cut could have changed the
triangle ("the cull at the assembly" in `graphics_triangles.c`).

A small draw (32 triangles at most) is held back for a moment. If the next one
is the same in everything but its triangles, they are put behind the first
one's ("small draws joined"). The menus draw a line of text a letter a draw,
and a letter costs fifty times what its pixels do, so this is where text
became cheap. The result is the same because a band takes a draw's triangles
in their order. Whatever could see the difference (another draw, a clear, a
copy, a wait for that memory) puts the held draw out first.

## The queue

The draw is copied into a queue of 256 places, and the device's thread goes on
with the game (`graphics_queue.c`). With the copy go the pixel state, the
processor's rounding, the fog's colour, the stipple pattern and the numbers of
the water's texture mode, so nothing the game sets afterwards can reach a draw
already queued.

Clears, copies out of a target, and the unpacking and packing of targets
whose pixels lie in the swizzled order go through the queue too, in their
place among the draws. So do the pixel counts of the game's visibility tests
(its lens flares), which it reads two frames later.

The device's thread waits only when it has to: before the game reads or
writes memory that a queued draw still uses. For a single resource it waits
for the draws on that memory alone. The triangles' memory in the queue is held
to a bound (128 MB kept, 256 MB at most), as the program has 32-bit addresses.

## The bands

Each draw is handed to the bands that have rows of it (`graphics_bands.c`). A
band keeps its draws in the order they came and is drawn by one thread at a
time. A pixel belongs to one band for good, so it sees the draws in the game's
order whichever thread draws it, and bands may be several draws apart from each
other. That is why the number of threads, and their timing, change no pixel.

Up to 64 draws are in flight at once. A draw that meets an earlier one in
memory (it reads what that one writes, or writes what that one reads, or
writes the same memory laid out another way) must wait until the earlier one
is done (`graphics_meets.c`). Three things keep such waits few and short:

- two draws that write the same rows laid out alike do not wait: a row is
  the same band's in both;
- a depth buffer that a draw only tests counts as read, not written;
- a pass over the whole screen that reads the target just drawn follows it
  band by band: for each band it is known which rows it can read, so it
  waits for the bands of those rows alone.

**Who waits, and who wakes it.** It is the band that waits, never a thread. A
draw that must wait goes to its bands like any other. A band that comes to it is
*left waiting*: it is taken out of the set of open bands, and no thread looks at
it again until the thread that ends what it waits for puts it back. Later draws
are handed over meanwhile, so the bands that need not wait have work. A draw
waits for earlier ones alone, so the earliest one can always go on and the bands
always come to an end.

The threads work the same way. One with nothing to do looks for a moment, one
at a time, and then sleeps. Whoever makes work calls as many threads as
there are pieces of it, less those that look already, and the last to fall
asleep first. There is no thread that only shares out: any free one hands
draws over, and sets draws up ahead (a draw's plan, its corners, its bands).
Setting up reads only what the queue kept, never a texture's or a target's
bytes, so it does not matter when it happens. The device's thread, when it
has to wait for the queue, is one of the drawing threads until what it waits
for is done.

There are at least 32 bands, so that on a few processors a wait for a whole
draw is a wait for small pieces: each block of 16 rows of the game's
screen is a band of its own.

A draw whose answer the game needs at once (a pixel count it takes there and
then) is queued like any other, and waited for. Only without the queue, and
before the game has first waited for a picture, does the game's thread draw
alone.

How many threads: as many are started as the process may use processors, at
most 32. The first 16 are always at work, and the others only while the host
has processors for them: every quarter of a second or so the time the threads
were awake is compared with the time they really ran, and more are put to work
or some parked (`graphics_threads.c`). On a phone the large processors alone
count, those with at least half the speed the host names for the fastest: a draw
that waits for a whole one before it waits for that one's slowest band, and a
small processor takes three to five times as long over a band.

## A triangle in a band

For each triangle with rows in the band ("the band walk's triangles and
pixels", "the band walk four or eight columns at a time"):

1. *Is anything of it here?* The draw's list says which bands hold a pixel
   the triangle's edges keep, a bit a band, so most triangles are passed over
   without being read.
2. *Is it hidden?* The depth is looked at in blocks of 8 by 8. A block whose
   farthest depth lies before the nearest point the triangle can have there
   holds no pixel that passes. Hidden blocks at the sides of the triangle's
   box are cut off, or the whole triangle goes ("the hidden blocks of a
   triangle").
3. *Which pixels?* A pixel is drawn when its centre is inside. The corners
   lie on a grid of 1/256 of a pixel, so the edges are whole numbers and two
   triangles that share an edge never both draw a pixel or both miss one.
4. *Depth and stencil,* eight pixels at once.
5. *The rest of the set-up* is made at the first pixel that passes: many
   triangles have none.
6. Pixels that passed go to the pixel stage in groups of eight. Those too few
   for a group wait for the triangle's next row, or the next triangle's.

*The forms.* The steps of a group are written once and built three times: with
registers of eight numbers (AVX2 and FMA: most processors since 2013), with
eight numbers in two registers of four (`graphics_halves.h`; SSE4.1, since
about 2008, and 64-bit ARM), and with four. The second decides as seldom as
the first what is the same for a group (the level, a texture's place in
memory, the passes below) and needs about half the work of the last.

*On 64-bit ARM* the form by halves is built from the same lines. The SSE steps
it takes are written for that processor in `graphics_neon.h` and
`port/compat/not_x86/emmintrin.h`, with the same bits for every number, also for
those out of range. A picture is therefore the PC's, byte for byte.

## A pixel's colour

*The plan.* What the draw's program does is decoded once a draw and not at every
pixel (`graphics_plan_colour.c`). The plain way, kept as the reference, interprets
the program at each pixel; the plan takes the same single-precision steps on the
same numbers in the same order.

*Machine code.* The colour program is written as an x86 processor's own
instructions, once a draw, or found again among those written before
(`graphics_combiners_eight.c`; for four pixels `graphics_combiners.c`). Any other
processor gets the same program as a list of steps, each a few instructions that
end with the jump to the next.

*Levels of detail.* The level comes from how far a texture's coordinates move
from one pixel to the next. It is not worked out where it cannot matter: where
the changes over a triangle's box are bounded below one texel (level 0
everywhere), where the texture has one level and one filter, and where an
earlier texture of the draw has the same coordinates and size.

*Reads.* A texel is one 32-bit word whatever its format. A level that draws
keep reading is worked out once as plain rows ("levels kept worked out"),
with the bytes it came from kept beside it. The game can change a texture
only after a wait that this code sees, and the level is compared with the
memory again after each such wait, so it is never stale. How often a level is
read is counted in draws and not in waits: a loading screen shows the same
pictures for hundreds of frames without one. The kept levels take at most
128 MB.

*Several reads.* A texture seen at a slant is read up to four times along the
direction it is squeezed in ("the anisotropic filter"), as many as the
game's materials ask for. The reads of eight pixels share what is the same for
all of them (the level, its size and its rows' start), and their sum is
divided once at the end (`port_wide8_flat_spread`).

*The pixels a draw leaves as they were.* Much of what is laid over a scene adds
nothing where it is laid: a light's draw covers a whole wall, and the light
ends long before it. The colour program is looked at once a draw for the
texels, alone or in twos, or the corners' colours, that make everything the
blend would add 0 when they are 0. Those are read first, and a group whose
pixels all have one leaves its other textures unread and its program not run.
Only exact rules count (0 times a number, 0 plus 0), and a pixel with a value
that is no number is always worked out. In the first level's steady scene this
saves 4% of all the work; in a menu, where nothing is black, looking costs
about 1%.

*Texels that leave a pixel out.* Some draws drop every pixel whose texel has
an alpha of 0 (small marks of the display, a few overlays). The answer is taken
from the texels before the colour program runs, which may write over them. The
dropped pixels then carry a mark in place of their alpha to the last step,
which writes nothing for them (`port_plan_kill_of` finds which textures ask).
The mark is one bit pattern of a value that is no number, which no program can
make. A draw that has no such rule does none of this.

*The water* reads a texture whose texels are pairs of signed bytes and moves
other textures' coordinates by them ("the water"). What the two do is not
written down publicly; the rule comes from what the game gives them, and the
heading names the reasons.

*The lights' depth maps.* A light that casts shadows has a picture of the
depths it sees, and a lit pixel asks four of its texels whether something
stands nearer to the light (`graphics_pixel_lanes_levels.h`). Eight pixels ask
together: the four texels' places, the compare and the weighing are the plain
way's steps on eight lanes. Past the map's edge stands a border, whose colour and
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
walls behind it) also goes eight pixels at once, as long as it writes neither
depth nor stencil. If it writes them, each pixel must see what the one before
left, so such a draw goes a pixel at a time.

*Finishing.* The alpha test, the blend and the written channels' bytes, eight
pixels at once.

## Passes over the whole screen

The two heaviest menus lay up to nine passes over the whole screen, and every
frame of a level has a few (its glow, its fades; in some levels eight that blur
the scene). Six kinds have a shorter way:

- *One colour.* A panel or a fade whose texture and corners are one colour:
  the colour is worked out once and only the blend is left ("a triangle of
  one colour"). A pass takes an eighth of the time.
- *A texel a pixel.* A picture or a blur whose texture moves on by exactly
  one texel a pixel: the place is the pixel's own plus a number that is the
  same for the whole triangle, and eight pixels' texels are one load
  (`graphics_pixel_lanes_passes.h`). It is taken only where every step of the
  longer way is exact, so no rounding is lost: q is 1 and the numbers lie on a
  grid of 1/256 no farther out than 4096.
- *Two, four or eight texels a pixel, or a half, a quarter, an eighth.* The
  glow is made by shrinking the scene to 160 by 120 and laid back over it
  four times as large. Which columns a pixel reads, and with what weights, is
  the same on every row, so it is worked out once a draw; a row of the texture
  weighed along itself is kept while the picture's rows read it, and only the
  weighing between two rows is left to the pixel. Such a pass takes a little
  under half the time ("the stages of a pass over the screen as one step", its
  second part).
- *Any other step, or a start off that grid* (half of the blurs, the loading
  picture). There a step may round, and differently at each pixel, so no one
  number says where a pixel reads. But a coordinate that does not change down
  the screen is the same on every row, rounding and all. The columns' places
  are therefore taken from the longer way's own steps, once a draw, and each
  row's place once a row; the rest goes as in the kind before. It takes about
  half to three quarters of the time.
- *One picture that moves another* (the menus' background, the haze over a
  scene): the pictures that step evenly go by rows as above, and only the read
  whose place comes from another picture's texel is each pixel's own. It takes
  a little over half the time.
- *A texture of one colour* among others is a constant of the program, for
  every kind of draw: nothing is read for it.

## Fewer pixels, when asked

`HALO2_PORT_RASTER_HALF=1` works out every second row of the scene, and `2`
every second column as well. Each pixel's colour, depth and stencil go to its
neighbours too, so the target keeps its size and nothing else has to know. It
reaches draws with a depth test on a target of 400 rows or more; the menus'
panels, the text and the display over the scene stay sharp. The pixels it does
work out have the bytes they have without it. Which value for which PC is
under [how fast it is today](numbers.md).
