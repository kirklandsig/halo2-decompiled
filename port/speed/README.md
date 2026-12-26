<!-- port/speed: how the port's software drawing works and why its shorter
     ways give the same picture, its settings, its tests, and the tools that
     measure where a run's time goes. -->

# The port's speed (`port/speed/`)

The native port can draw the game without a graphics card: its *software
path* works out every pixel on the processor. This folder is about how fast
that is. It holds the tools that measure a run of the whole game (how many
frames a second at each screen, and where the processor time goes), the tests
that hold every shorter way of drawing against the plain one, and this
document. The drawing itself is in `port/graphics/`:

| File in `port/graphics/` | What it does |
| --- | --- |
| `graphics_triangles.c` | puts a draw's triangles together, cuts them, drops those nobody sees |
| `graphics_planes.c` | a triangle's numbers before any of its pixels |
| `graphics_queue.c` | the queue of draws, as the game's thread sees it: puts them in, waits where it must |
| `graphics_bands.c`, `graphics_meets.c` | the queued draws drawn band by band, and which draws must wait for which |
| `graphics_threads.c` | the threads that draw: how many, asleep or called |
| `graphics_raster.c`, `graphics_raster_list.c`, `graphics_raster_hidden.c` | which pixels of a band a draw's triangles cover (the *raster stage*); which bands each triangle has pixels in; the parts of a triangle that lie behind what is drawn |
| `graphics_pixel.c`, `graphics_samplers.c`, `graphics_pixel_colour.c` | a draw's state, a pixel's tests and blend; its texture reads; its colour program: one pixel at a time, the plain way (the *pixel stage*, with the rows down to `graphics_kept.c`) |
| `graphics_plan.c` | what is worked out once a draw for all its pixels, its *plan* |
| `graphics_plan_reads.c`, `graphics_plan_colour.c`, `graphics_plan_levels.c`, `graphics_plan_unchanged.c` | from the plan: a pixel's texture reads, its colour program, its levels of detail, and which pixels a draw leaves as they were |
| `graphics_wide.c` | from the plan: four or eight pixels side by side, the way nearly every draw goes |
| `graphics_combiners.c`, `graphics_combiners_eight.c` | a draw's colour program as machine code for four pixels; for eight, as code or as a list of steps |
| `graphics_kept.c` | textures' levels kept worked out |
| `graphics_texels.c` | a whole level as bytes, for the graphics card |
| `graphics_census.c` | the draws counted by their shape, for measuring |

What the files share is in `graphics_stages.h`, `graphics_queue.h` and
`graphics_plan.h`. The parts built once for each form ("the forms", below) are
`graphics_raster_lanes.h` and `graphics_pixel_lanes.h` with the headers it takes in,
and the forms' steps are in `graphics_lanes.h`, `graphics_halves.h` and
`graphics_neon.h`.

In this folder:

| File | What it is for |
| --- | --- |
| `run.py` | plays the game with the sampler loaded and writes a table: frames a second at each screen, processor time by thread, file and function |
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

The other files in `port/graphics/` are the device the game talks to, the vertex stage
(`graphics_program.c`) and the *Vulkan path* (`graphics_vulkan.c`), which hands
the work to the host's graphics device and is checked against this one.

One rule holds everywhere below: **a shorter way must give the same bytes as
the longer one**, to the last bit of every colour, depth and stencil word. So
every shorter way can be turned off by a setting, and most have a check that
runs both and compares. The one exception is the setting that draws fewer
pixels on purpose (`HALO2_PORT_RASTER_HALF`), which is off unless asked for.

**Contents:** [how fast it is today](#how-fast-it-is-today),
[how a frame is drawn](#how-a-frame-is-drawn), [choices](#choices), [the settings](#the-settings),
[the tests](#the-tests), [how to measure](#how-to-measure),
[what the tables show](#what-the-tables-show),
[how the sampler works](#how-the-sampler-works), [what is left](#what-is-left)

## How fast it is today

**In short:** the scene the first level settles in takes 182 ms of processor
time a frame, so 30 frames a second need about 5.5 free processors like this
host's (a 2020 server processor at about 3 GHz). Eight should hold it in most
places of the levels, and the slowest scenes below would need 8 to 12 (worked
out from the work a frame, not measured on such a PC). One with four needs
`HALO2_PORT_RASTER_HALF` (below).

**Work a frame at each screen**, 640 by 480, and what a run got beside other
programs (loads 64 to 133 on 32 processors, so the rates are far below what
an idle machine gives):

| Screen | Work a frame | Processors for 30 a second | Frames a second in the two runs |
| --- | --- | --- | --- |
| title | 158 ms | 4.7 | 19 and 12 |
| "choose profile" | 235 ms | 7.1 | 12 and 8 |
| the keyboard | 214 ms | 6.4 | 15 and 8 |
| main menu | 155 ms | 4.6 | 18 and 13 |
| the options | 178 ms | 5.3 | 15 and 12 |
| "select level" | 64 ms | 1.9 | 37 and 33 |
| the difficulty | 70 ms | 2.1 | 39 and 23 |
| first level, steady scene | 182 ms | 5.5 | 16 (one run) |

**The slowest places** of the first four levels, as the scripted player walks
them (one frame drawn a second, other programs on the machine):

| Level | Work a frame, mean | One frame in a hundred takes more than | The most of it |
| --- | --- | --- | --- |
| first, its opening scenes | 200 ms | 385 ms | glass, fog and light laid over each other 57 ms, walls and floors 39, light on surfaces 30 |
| second | 190 ms | 240 ms | walls and floors 69, glass, fog and light 61 |
| third | 135 ms | 250 ms | walls and floors 52, glass, fog and light 29 |
| fourth | about 160 ms | about 330 ms | walls and floors, then glass, fog and light |

The slowest frames of all are scenes of the first level with 700 to 750 draws
and many lights (330 to 390 ms) and its last scene (260 to 270 ms, half of it
glass and fog over the whole view). In the other levels they are the places
where many draws of glass, fog and light lie over each other (240 to 330 ms).
No single kind of draw stands out in them: walls, and what is laid over them,
are the work.

**One frame has a floor** that more processors do not lower: the game's main
thread, 16 to 20 ms a frame in the levels and 30 in the busiest tenth of
their frames. About two thirds of it is the drawing's: turning the game's
calls into draws, putting triangles together, copying them into the queue.

**With a graphics card** the pixels cost the processor nothing, and that
thread is all there is. In a build as a player gets it, with a card that takes
no time (`--graphics quiet`, below), its work is 12 to 13 ms a frame in the
first level's steady scene (570 draws) and 15 to 21 ms in the opening scenes;
60 frames a second leave 16.7. In the steady scene, of 12.8 ms:

| What | Time a frame |
| --- | --- |
| vertices read and put through the vertex programs | 3.5 ms |
| triangles put together and cut | 1.4 ms |
| copies by the C library | 1.3 ms |
| corners written for the card | 1.0 ms |
| the draw's way to the card, shapes and pipelines, commands | 1.6 ms |
| textures looked up, constants, pixel state, state calls | 0.5 ms |
| the game's own code | 2.0 ms |

The rest is the device's other files and the clock reads of the measuring
itself, about 1 ms.

**Which setting for which PC** (`HALO2_PORT_RASTER_HALF`):

| Processors free for the game | Setting | Work a frame, first level's steady scene |
| --- | --- | --- |
| eight or more | unset | all of it |
| four to six | `1`: every second row of the scene | about 7/10 of it |
| four, and slow | `2`: every second column too | about 6/10 of it |

On four processors that scene ran at 15.6, 21.8 and 25.2 frames a second with
the setting unset, at 1 and at 2.

**An older or a cheaper processor** has no AVX2: Intel's Core before 2013, its
Pentium and Celeron until about 2020, AMD's before 2015. Its pixels go eight at
a time by halves ("the forms", below). Single frames of the game drawn again
and again in each form, on this host, which has AVX2; all threads' work:

| Frames | AVX2 | without it | without SSE4.1 |
| --- | --- | --- | --- |
| twelve of three campaign levels, 110 to 1,610 draws | 207 ms (96 to 524) | 265 ms (108 to 743) | 503 ms (183 to 1,229) |
| eight of two multiplayer maps, four players, 100 to 620 draws | 82 ms (19 to 165) | 101 ms (26 to 209) | 177 ms (41 to 346) |

**On a small PC.** The game held to a few processors of this host
(`small_pc.py`, below), with other programs taking part of them, and a frame late
when it comes past 41.7 ms. Each number is one run (the menus: four), Linux
then Windows:

| Way | Processors | Where | Frames a second | Late | Other programs took, of the processors |
| --- | --- | --- | --- | --- | --- |
| Vulkan path, a card that takes no time | 2 | the menus | 31 to 40 / 26 to 35 | 5 to 18 / 17 to 20% | 1.0 to 1.4 |
| the same | 2 | second level, standing | 28.8 / 27.2 | 7 / 12% | 0.9 / not measured |
| the same | 2 | first level, opening scenes | 21.0 / 14.6 | 25 / 60% | 1.2 / 1.3 |
| the same | 4 | the menus | 29 to 38 / 28 to 37 | 6 to 22 / 13 to 20% | 2.6 to 2.9 |
| the same | 4 | second level, standing | 29.4 / 20.0 | 3 / 34% | 2.3 / 3.0 |
| the same | 4 | first level, opening scenes | 23.6 / 23.8 | 25 / 26% | 2.5 / 2.4 |
| software drawing | 2 | the menus | 6 to 10 / 9 to 17 | 66 to 81 / 43 to 62% | 0.8 to 1.1 / 0.2 to 0.7 |
| the same | 2 | second level, standing | 8.5 / 7.6 | all | 0.3 / not measured |
| the same | 2 | first level, opening scenes | 7.7 / 6.0 | 98 / 97% | 0.6 / 0.8 |
| the same | 4 | the menus | 11 to 29 / 18 to 34 | 26 to 62 / 19 to 37% | 0.5 to 2.4 / 0.6 to 2.0 |
| the same | 4 | second level, standing | 7.6 / 15.2 | 100 / 95% | 2.0 / 0.8 |
| the same | 4 | first level, opening scenes | 11.6 / 14.8 | 91 / 74% | 1.7 / 1.0 |

The menus' rows count their screens that run at 60. Read the last column first:
Linux and Windows lost different shares of their processors, so the table does
not compare them. With a graphics card two processors nearly carry a level's
standing scene. The opening scenes miss frames: putting vertices through the
vertex programs takes 10 to 12 ms of a frame there, and 15 to 18 in the menus,
all on the main thread. The software drawing does not reach 30 in the levels on
four. Part of its work there comes from other programs sharing the processors:
the draws of the first level's steady scene take 107 ms when one thread draws the
same frame again and again undisturbed, and 142 to 153 under load. The heaviest
place found is in the fifth level, 158 ms counted that way.

**Split screen.** One run went through the twelve multiplayer maps, each
player walking and firing for 40 s a map, on processors that other programs
had half of or more:

| Way | Processors | Players | Main thread's work a frame, map by map | Frames a second | Draws a frame |
| --- | --- | --- | --- | --- | --- |
| Vulkan path, a card that takes no time | 2 | 2 | 10 to 23 ms, 14 in the middle | 21 to 29 | 170 to 860 |
| the same | 2 | 4 (eight maps) | 19 to 36 ms, 31 in the middle | 7 to 29 | 410 to 1430 |
| software drawing | 4 | 4 | 26 to 70 ms; 115 to 315 of all threads | 3 to 23 | 420 to 1210 |

Twelve of the campaign's fifteen levels, walked by one player the same way on two
processors, need 5 to 30 ms of that thread a frame, 13 in the middle (9 to 30
frames a second, 67 to 590 draws, 229 MB at most).

Part of those milliseconds is other programs' time. The thread's own processor
time, with four players, was 12 to 24 ms in the middle frame of eight games with
360 to 790 draws a frame, and 26 to 44 in three with 1,100 to 1,900: it is what
the players see that counts, more than the map. A frame has 33.3 ms, so the
heavy views miss frames on this busy host. A PC with nothing else to do should
have room: the draws of single frames of two maps, made again and again, take 6
to 16 ms (their least time). A slow run also makes its frames heavier: the game
steps 30 times a second whatever it draws, so at ten frames a second each frame
has three steps in it.

Of that time in the heaviest game, in hundredths: 37 the device's (19 of them the
Vulkan path), 17 the game's own code, 13 vertices run, 11 the C library, 8
triangles, the rest mostly the measuring. Finding and reading the vertices that
an earlier view had read too is 9. The largest single item, 6, is the Vulkan path
holding each texture in use against its kept copy, about once a frame: 9 MB.

**Loading a level** goes by frames: the game reads its map a piece at a time
and waits for the blank between pieces. From the difficulty screen into the
first level it is 3.6 s, the first time 7 to 10 s, as the game then copies the
map to its cache folder. That is the game's own pace, as on the console. In the
software drawing such a frame takes about 50 ms of all threads, so a PC whose
processors cannot do that between two blanks loads more slowly.

**Memory** does not grow. A wandering player in the third level, for an hour
on the Vulkan path (88,000 frames, `--graphics quiet`, so a real driver's own
memory comes on top): 181 MB after five minutes, 180 MB at the end, never more
in between, in 463 MB of addresses. The software drawing holds up to 200 MB
more, 128 of them for textures worked out once: 290 to 344 MB over the twelve
multiplayer maps with four players, going up and down with the map.

## How a frame is drawn

### The words used here

| Word | What it means |
| --- | --- |
| device's thread | the game's main thread while it is inside the port's graphics device: it turns the game's drawing calls into draws |
| draw | a list of triangles with one state: a target, a depth buffer, up to four textures, a colour program, tests and a blend |
| target | the memory a draw writes its colours into; it may be read as a texture later |
| band | a set of rows: a target's rows are dealt out in blocks of 16, round and round, to at most 64 bands |
| drawing thread | a thread that draws whichever band has work waiting |
| plan | what is worked out once a draw, so that no pixel has to |
| span, group | pixels of one row worked side by side: eight, or four on a processor without SSE4.1 ("the forms", below) |
| level of detail | which of a texture's smaller copies (*levels*) a pixel reads |
| work a frame | the processor time of all threads together for one frame, in milliseconds |

### From the game's call to a draw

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

### The queue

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

### The bands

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

### A triangle in a band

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

### A pixel's colour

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

### Passes over the whole screen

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

### Fewer pixels, when asked

`HALO2_PORT_RASTER_HALF=1` works out every second row of the scene, and `2`
every second column as well. Each pixel's colour, depth and stencil go to its
neighbours too, so the target keeps its size and nothing else has to know. It
reaches draws with a depth test on a target of 400 rows or more; the menus'
panels, the text and the display over the scene stay sharp. The pixels it does
work out have the bytes they have without it. Which value for which PC is
under [how fast it is today](#how-fast-it-is-today).

## Choices

In a few places the console's own rule is written down nowhere public, and the
port has to choose. Both ways of drawing follow the same choice.

- *The depth bias.* The game sets it for what it lays on a surface already
  drawn (a mark on a wall): 1, and 8 in one place. A step of it moves a
  triangle towards the eye by one step of the depth word and by the change of
  its depth across one pixel. The two surfaces are cut into other triangles,
  and their planes differ by about that much: with less, parts of the mark are
  hidden by the wall it lies on.
- *The depth clip control.* 0x10 holds a depth outside the range at the
  range's end; 0 and 1 leave such a pixel out. The sky needs the first: its
  model lies far past the far plane.
- *A coordinate that is no number.* It is a place far before the texture's
  first texel, for the whole triangle, and its divisor is 1. So the address
  mode answers as for any place out there: with the border's colour, or the
  edge's texel. A light without a distance gives such coordinates, and the
  floor under an object would be black without the rule.
- *Several reads a pixel.* As many as a pixel's longer step over the texture
  is longer than its shorter one, rounded up, 4 at most, spread evenly along
  the longer step; the level of detail is the shorter step's (or that of a
  quarter of the longer one, if it is more).
- *The level of a moved read* (the water's, texture mode 6) is that of the
  stage's own coordinates.

## The settings

All are environment variables, read once at the start. Unset is the way a
player's run goes; `0` is the longer way, for comparisons and for finding
faults. No setting but the first two changes a picture. "Check" runs both ways
and compares; its counts go to the error output, the last ones at the end of
the run.

**What a player may want**

| Setting | Unset | Values |
| --- | --- | --- |
| `HALO2_PORT_RASTER_HALF` | every pixel | `1`: every second row of the scene; `2`: every second column too |
| `HALO2_PORT_PIXEL_SPREAD` | several reads where a material asks | `0`: one read, blurred at a slant |
| `HALO2_PORT_RASTER_THREADS` | as many as processors (a phone's large ones), the count at work follows the free ones | a number: so many, all at work (up to 32); `1`: one, beside the game's |

**The queue and the threads** (raster stage)

| Setting | Unset | Values |
| --- | --- | --- |
| `HALO2_PORT_RASTER_QUEUE` | draws are queued | `0`: each drawn at once, by the game's thread alone; `notes`: lines of counts on the error output now and then; `check`: also each draw's textures compared when it is handed over |
| `HALO2_PORT_RASTER_PIPE` | no check | `check`: each draw's textures hashed when it waits for nothing more and when it is done, and every two draws that are seen at once not to meet looked at the long way too |
| `HALO2_PORT_RASTER_AHEAD` | idle threads set draws up | `0`: each is set up as it is handed over |
| `HALO2_PORT_RASTER_FOLLOW` | threads at work follow the free processors | `0`: a fixed count, 16 at most; `shake` (a test): the count changed at every draw |
| `HALO2_PORT_RASTER_JOIN` | small draws joined | `0`: each by itself |
| `HALO2_PORT_RASTER_CLEAR` | clears and copies queued | `0`: the device waits and does them itself |
| `HALO2_PORT_RASTER_VISIBILITY` | tests' counts come later | `0`: such a draw drawn at once; `check`: both, the counts compared |
| `HALO2_PORT_RASTER_PASSES` | passes follow the bands before them | `0`: they wait for the whole draw |
| `HALO2_PORT_RASTER_KEEP` | only the part of a state a draw reads is copied | `0`: all of it; `check`: the rest filled with a pattern |
| `HALO2_PORT_RASTER_FLIGHT` | 64 draws in flight | 8 to 128, a power of two |
| `HALO2_PORT_RASTER_PIPE_SPIN` | 1000 | how often an idle thread looks again before it sleeps |
| `HALO2_PORT_RASTER_PIPE_TAKE` | all | the draws a thread takes from a band before it looks at the next |
| `HALO2_PORT_RASTER_DELAY` | none | microseconds each band is held back (a test: who reads without waiting reads too early) |

**The triangles** (raster stage)

| Setting | Unset | Values |
| --- | --- | --- |
| `HALO2_PORT_RASTER_CULL` | dropped triangles never put together | `0`: put together, then dropped; `check`: the same, and each that faces away looked for among those dropped |
| `HALO2_PORT_RASTER_SETUP` | a triangle's numbers four at a time | `0`: one at a time; `check`: both |
| `HALO2_PORT_RASTER_BAND` | the walk's shorter tests | `0`: the plain ones; `check`: both |
| `HALO2_PORT_RASTER_COARSE` | hidden blocks left out, where nobody reads the counts of hidden pixels | `0`: never; `1`: always; `check`: always, each pixel left out put through the test itself |
| `HALO2_PORT_RASTER_NAMED` | triangles copied from corners that carry their number, where the device hands such corners over | `0`: put together as ever |
| `HALO2_PORT_RASTER_LATE` | set up at the first pixel that passes | `0`: before its rows |
| `HALO2_PORT_RASTER_STILL` | a triangle of one colour worked out once | `0`: at every pixel |
| `HALO2_PORT_RASTER_COUNTS` | two counts of the notes made only with a frame file (`HALO2_PORT_FRAME_FILE`) | `1`: always; `0`: never |
| `HALO2_PORT_RASTER_CENSUS` | off | a file: every draw counted under its shape |

**The pixels** (pixel stage)

| Setting | Unset | Values |
| --- | --- | --- |
| `HALO2_PORT_PIXEL_WIDE` | eight pixels side by side, by halves without AVX2, four without SSE4.1 | `0`: one at a time; `4`: four; `halves`: eight by halves; `check`, `check4`, `checkhalves`: every band both ways |
| `HALO2_PORT_PIXEL_PLAN` | the plan | `0`: the interpreter; `check`: both, at every pixel |
| `HALO2_PORT_PIXEL_CODE` | the program as machine code; a list of steps where the processor is no x86 | `0`: the list, and in C for four pixels; `check`: both |
| `HALO2_PORT_PIXEL_KEPT` | levels kept worked out | `0`: read from the memory; `check`: compared before each draw's first use |
| `HALO2_PORT_PIXEL_EVEN` | passes that are not at a slant go by rows, whatever their step, with or without a moved read | `0`: each pixel's own reads |
| `HALO2_PORT_PIXEL_SPREAD_TOGETHER` | the several reads of eight pixels share their level | `0`: one read after another |
| `HALO2_PORT_PIXEL_KILL` | draws that drop pixels by a texel's alpha go eight pixels at once | `0`: through the interpreter |
| `HALO2_PORT_PIXEL_DARK` | a group whose pixels all add 0 is not worked out | `0`: it is |
| `HALO2_PORT_PIXEL_ALIKE` | a texture of one colour is a constant | `0`: it is read |
| `HALO2_PORT_PIXEL_LEVELS` | a texture's levels worked out once a shape | `0`: at every draw; `check`: both |
| `HALO2_PORT_PIXEL_SPAN` | pixels four together in the four-lane form | `0`: one |
| `HALO2_PORT_PIXEL_DECODE` | compressed textures a block at a time, and a whole level straight to bytes for the graphics card | `0`: a texel at a time, by its decoded values; `check`: each level for the card the long way too, compared |

**The measuring tools** set `HALO2_SPEED_SAMPLES` (the samples' file),
`HALO2_SPEED_EXE` (the program to sample) and `HALO2_SPEED_INTERVAL_US`
(microseconds of processor time a sample) themselves.

A check slows a run three to ten times. Two of them cannot go together: the
check of the pixels side by side compares the counts of hidden pixels, which
the hidden blocks change, so those are off under it.

## The tests

    python3 port/speed/test.py          # this folder's tests: no game data, no graphics device
    python3 port/speed/test.py -k reads # those whose name has "reads"
    python3 port/speed/test.py --arm    # the drawing's, as 64-bit ARM programs in the host's emulator
    python3 port/graphics/test.py       # the graphics tests: frames against known checksums

Both print a line a check and end with the count; both exit with 1 when one
fails. `port/graphics/test.py` needs the host's Vulkan device (its `--help`
says how to go without), and draws 11 kinds of frame whose checksums are
written in it. Any change to the drawing's files has to leave those checksums
as they are, by default and with each of these in turn:

    HALO2_PORT_PIXEL_WIDE=check      HALO2_PORT_RASTER_BAND=check
    HALO2_PORT_PIXEL_WIDE=halves     HALO2_PORT_RASTER_CULL=check
    HALO2_PORT_PIXEL_PLAN=check      HALO2_PORT_RASTER_SETUP=check
    HALO2_PORT_RASTER_COARSE=check   HALO2_PORT_PIXEL_KEPT=check
    HALO2_PORT_RASTER_JOIN=0

That suite takes the settings of whoever starts it away, so setting one before
it does nothing. This hands it on to the programs the suite runs:

    python3 port/speed/test.py --graphics HALO2_PORT_PIXEL_WIDE=check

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

## How to measure

The tools need Python 3, clang, nm and addr2line. The game's data folder is
`HALO2_PORT_DRIVE_D` (or `--data`) and is only read; the campaign also needs
`HALO2_PORT_XBE`, the player's own executable (`port/play/README.md`). No other
setting of the caller's reaches a kept program that a tool starts: give it by
`--env`.

### One run

    python3 port/speed/run.py --script title --seconds 150 --graphics software --name title-sw
    python3 port/speed/run.py --script campaign --seconds 420 --graphics software --name camp

This builds the port (under the tag `speed-NAME`, or `--tag`; a new tag
compiles every file, so keep a few and use them again), plays a gamepad
script through `port/play/run.py` with the sampler loaded, and writes
`build/speed/NAME/table.md`. `--env`, `--define` and `--link-arg` reach the
run and the build as they are. The run keeps its program beside its samples,
and that image can be run again without a build:

    python3 port/speed/run.py --name again --image build/speed/camp/image-run.elf --script campaign --graphics software

`--graphics quiet` draws the Vulkan path on a device that answers every call
at once and draws nothing (`host/quiet_card.c`), so what is left is the main
thread's own work: subtract the function that waits for the blank, which is no
work. `--game-opt` is how far the game's own files are optimised, 2 unless
told otherwise, as in a player's build; without it the main thread takes half
as long again.

Other tables from a run already made:

| Option with `--analyse NAME` | What it writes |
| --- | --- |
| (none) | the whole table again |
| `--span 420-540` | the tables of that part of the run, in seconds |
| `--every 10` | frames a second for every 10 s (30 by default) |
| `--slowest 10` | the ten slowest stretches of 10 s (`--every` sets the length), each with its frames and the functions its time went into |
| `--scene 721` | the frames with about 721 draws each, wherever they are in the run |
| `--lines [FUNCTION ...]` | the samples by source line, inlined helpers on their own lines |
| `--lines --thread main` | one thread alone, by owner, function and line |

`--compare A B` puts runs side by side, window by window, with `--span` or
`--scene` for a part of them. `--census` has the queue count every draw
under its shape (its target, program, textures, filters, tests and blend) with
its pixels and processor time. `--notes` keeps the device's counts for each
frame; the frame's picture is deleted, as nothing of a player's data is kept.

### On a small PC

`small_pc.py` asks one question: are there 30 frames a second on a PC with few
processors? It holds a kept program, Linux's or Windows's (a name in `.exe`,
which Wine runs), to the processors least at work, all beside one memory, and
has the graphics device write down every frame's time by parts:

    python3 port/speed/small_pc.py --image IMAGE --processors 4 --script campaign --seconds 300 --name four --by 20
    python3 port/speed/small_pc.py --image IMAGE.exe --processors 2 --graphics quiet --script campaign --name two --by 20
    python3 port/speed/small_pc.py --analyse four --window opening:100-150 --window steady:697

For each part of the run the table has the frames a second, the *late* frames
(those that came a blank or more late, past 41.7 ms), the frame's work without
its waits for the blank, the longest parts of it, and what other programs took
of the same processors. `--window NAME:697` takes the frames with about 697
draws. A run that lost a third of its processors to other programs says little
about a PC of its own: compare runs begun together, and read the times file's
`cpu` column where the build has one, the main thread's own processor time.
`--quiet 0.6` keeps only the seconds in which the others took at most 0.6 of
the held processors, the nearest a shared machine comes to such a PC. Two runs
begun together never get the same processors.

Writing those times costs time itself, on Windows most (a look at the clock is a
call of the system there). `--plain` asks the device for nothing and counts the
frames in the program's memory instead (a Windows program needs its link map,
`--map`): fewer columns, and the table to trust for Windows.

### A walk through the levels

The script's presses stop in the first level's steady scene. For the rest of
the campaign let the port's scripted player walk: `--play-option` hands a word
on to `port/play/run.py`, and `--slowest` then finds the places a player
feels, which the mean hides.

    python3 port/speed/run.py --script tutorial --seconds 1600 --graphics software \
        --name walk --play-option=--drive --play-option=--difficulty --play-option=easy
    python3 port/speed/run.py --analyse walk --slowest 10

The player's way and pace depend on the frames it gets, so two walks are never
the same frames: compare forms with `compare_forms.py`, and use a walk to find where
the time goes.

### Two forms of the drawing

**Compare only what ran at the same moment.** The same work can take half as
much processor time again when other programs share the processors' caches and
memory, so a number from this morning and one from tonight say nothing about
each other. `compare_forms.py` compares forms under the same load and gives each
difference its standard error:

    python3 port/speed/compare_forms.py --image IMAGE --script campaign --scene 721 --turns 14 \
        --form every: --form rows:port_raster_half_value=1 --form both:port_raster_half_value=2

runs one game and changes the settings in its memory every few seconds. Each
round has every form once, and a form is compared with the first one of its own
round. This is for a scene that stands still.

    python3 port/speed/compare_forms.py --beside --image NEW --script campaign --from 40 --turns 40 \
        --form start@OLD: --form end: --window "choose profile:35-54"

runs one game a form at the same time and compares the same seconds. This is
for scenes that move, such as the one behind the menus' panels. A pair of runs
has a bias of its own of a few percent (this host has three memories, and it
matters which one a run lands on), so **make every pair twice, with each form
first**, and believe what both say.

A setting's variable is its name in the code, such as `port_raster_half_value`
or `port_raster_join_value`; `--cpus 4` holds the runs to four processors, and
`--graphics quiet` compares the main thread's own work on the Vulkan path
(as `run.py`'s). The game waits for its blank without sleeping, so on that path
a frame that is ready early shows the wait as work: compare where the frames
come at less than 30 a second, or read the main thread's functions.

### Rules worth keeping

- The number to improve is the **work a frame**. Frames a second also depend
  on how many processors the host had free, so write the load beside them.
- A small loop over the stage shows what a change can give; only the game
  shows what it does give, and that is usually less, since a frame has
  everything else in it too.
- A run with a frame file, notes or a check is slower than a player's.
- Give the machine at least a minute in the scene. The menus begin about 8 s
  into a run and the first level's steady scene after about 200 s.

## What the tables show

- **Frames a second at each screen**, from one press of the script to the next,
  with the main thread's busy share and the host graphics device's; and **by
  time**, for parts the presses do not mark.
- **Processor time by thread, stage and function.** A stage is the source file
  a function comes from, or the library, or the kernel. The colour programs'
  machine code is a stage of its own.
- **Threads busy.** For each group of threads: how many were at work, how many
  processors they took, and how long a thread that was ready to run had none.
  Threads that are seldom busy and seldom wait are short of work: some step no
  one can share is holding them up. Threads that wait are short of processors.
- **The drawing's checks**: what each check that was on counted last, and what
  it found to differ.
- **The queue's notes** (`--env HALO2_PORT_RASTER_QUEUE=notes`): every count the
  queue keeps, by its name: draws queued, joined and set up ahead, what the
  bands and the threads did, what the game's thread waited for and how long,
  triangles never put together, levels kept worked out. With `--span`, what was
  added in that part of the run.
- **Draws by shape** (`--census`), the costliest first, and grouped by the
  length of the program and by whether the triangles are seen in depth.

## How the sampler works

`host/sampler.c` is a small library loaded into the run from outside; nothing
of it is linked into the port. Each thread gets a timer on its own processor
time. A tick writes down the thread, the time and the address it was at, and a
thread of the sampler's puts these into a file every 20 ms, with every thread's
processor time and its time without a processor every 2 s. `run.py` then turns
addresses into functions and lines.

- The timers are per thread because the host graphics device's threads block
  every signal, and a timer for the whole process would give their ticks to
  some thread asleep.
- The link keeps a program's source lines in a file beside it
  (`image-run.elf.debug`): copy the two together, as the tools do.
- A library names only the functions others may call. Its other code shows as
  `(no name in libc.so.6)`: for the C library that is nearly always a copy, a
  fill or a comparison of memory.

## What is left

**Not done.** Known costs with no shorter way yet, the largest first:

- *Walls and floors.* The draw that gives a surface its colour reads up to
  four textures: 110 to 190 ns a pixel, and it is the largest item of most
  frames. A read is texels loaded, weighed, and their places worked out, about
  a third each. The places cannot be shared between textures: of those read
  once a pixel, 2 to 3 in a hundred lie on their wall just as an earlier one of
  the draw does. Stepping a place along the row would round otherwise.
- *Light through fog and glass.* Draws that read several slanted textures cost
  80 to 170 ns a pixel, and the slowest places of the levels lay many of them
  over each other. Groups that add exactly nothing are left out; those that
  are only too faint to change a byte (an eighth of the pass that lights
  walls) are still worked out.
- *One kind of draw still goes through the interpreter*: one whose last sum
  may pass 1. The levels looked at have none.
- *The game's main thread.* It puts triangles together and copies draws into the
  queue, 16 to 20 ms a frame in the levels with the game's own work, and nothing
  else can share it. The queue keeps whole triangles; keeping vertices, each
  once, would copy less. A second thread could write the corners' record for the
  card. Draws past a side of the screen hold an eighth of the vertices a level
  runs; a look at a draw's box finds them, but costs nearly what it saves.
- *Waits for a whole draw.* About three draws in a hundred read what an
  earlier one wrote in a way that no table of rows covers, and their bands wait
  for its last band. The threads' looking, sleeping and waking takes about 3 ms
  a frame of all threads on four processors, and telling which draws meet
  another 1 to 2.
- *One picture that moves another.* 21 to 24 ns a pixel, 7 ms for the whole
  screen; the two products and the moved read are what is left of it.

**Tried, with no gain, and left out:** meshes that follow the bands of the draw
before them; the processor's own instruction for eight reads at once (gather),
slower than eight plain loads; the form by halves in AVX's steps. A pass that
draws the scene's depth alone first is not worth building either: the pixels
still hidden behind others are 4 to 6% of the bands' walk.

**Never tried:** a processor with exactly eight free threads and nothing else
to do; a real processor without AVX2 (its form was drawn and timed on this
one, and its tests ran on emulated models of six older ones); a real ARM
processor (an emulator's time says nothing).

**Not known:** the console's own rules under [Choices](#choices), and how the
water looks near a shore: its rule is tested against numbers worked out from
the game's own, and no frame with a shore has been seen yet.
