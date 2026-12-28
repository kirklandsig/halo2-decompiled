# How fast it is today

These measurements are for the port's software drawing unless a table
says otherwise. The host was a server with 32 processors at about 3 GHz.

**Work a frame** is the processor time of all threads added together.
In the first level's steady scene it was 182 ms. At 30 frames a second
there are 33.3 ms for each frame. Dividing 182 by 33.3 gives about 5.5
processors' worth of work. The slowest scenes below take 8 to 12 by the
same calculation. These are estimates. The runs on four processors are
under **Which setting for which PC**.

**Work a frame at each screen**, at 640 by 480. The last column gives the
rates actually measured while other programs were busy on the same machine.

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
are the work. Water is not among them: in a late level by the sea, four frames
of 73 to 806 draws took 97 to 152 ms, drawn on one thread.

**The main thread** took 16 to 20 ms a frame in the levels and 30 ms in
the busiest tenth of their frames. More drawing threads cannot share that
work. About two thirds went on turning the game's calls into draws,
naming their triangles and writing them into the queue. Naming them by their
corners took 7.6% off this thread in the first level's steady scene (22.3 to
20.6 ms, error 1.8%, both ways by turns in one run).

**The main thread on the Vulkan path.** [`--graphics quiet`](measuring.md#one-run) puts a
[stand-in](../host/quiet_card.c) in place of the Vulkan driver. It
accepts the commands and draws nothing. These times leave out the work
of a real driver and card. They were measured with ordered attachment
reads (`QUIET_ORDER=1` today).

In a player's build the main thread took 12 to 13 ms a frame in the
first level's steady scene (570 draws) and 15 to 21 ms in the opening
scenes. Here is where the 12.8 ms of one steady scene went.

| What | Time a frame |
| --- | --- |
| vertices read and put through the vertex programs | 3.5 ms |
| triangles put together and cut | 1.4 ms |
| copies by the C library | 1.3 ms |
| corners written for the card | 1.0 ms |
| the draw's way to the card, shapes and pipelines, commands | 1.6 ms |
| textures looked up, constants, pixel state, state calls | 0.5 ms |
| the game's own code | 2.0 ms |

The rows add up to 11.3 ms. The remaining 1.5 ms includes the device's
other files and the clock reads used to measure the run.

**Which setting for which PC**. These are suggestions for the software
path. `HALO2_PORT_RASTER_HALF` trades detail for speed by
[drawing fewer pixels](how_a_frame_is_drawn.md#fewer-pixels-when-asked).

| Processors free for the game | Setting | Work a frame, first level's steady scene |
| --- | --- | --- |
| eight or more | unset | all of it |
| four to six | `1`: every second row of the scene | about 7/10 of it |
| four, and slow | `2`: every second column too | about 6/10 of it |

On four processors that scene ran at 15.6, 21.8 and 25.2 frames a second with
the setting unset, at 1 and at 2.

**Without AVX2** the port can draw eight pixels by halves with SSE4.1,
or four at a time without it ([the forms](how_a_frame_is_drawn.md#a-triangle-in-a-band)).
The same frames were drawn repeatedly in each form on the one host,
which has AVX2. The figures give all threads' work per frame, with the
range in brackets.

| Frames | AVX2 | without it | without SSE4.1 |
| --- | --- | --- | --- |
| twelve of three campaign levels, 110 to 1,610 draws | 207 ms (96 to 524) | 265 ms (108 to 743) | 503 ms (183 to 1,229) |
| eight of two multiplayer maps, four players, 100 to 620 draws | 82 ms (19 to 165) | 101 ms (26 to 209) | 177 ms (41 to 346) |

**With two or four processors.** [`small_pc.py`](measuring.md#on-a-small-pc) limited the Linux and
Windows programs to a few processors of the same host. Other programs
shared those processors. The card in the first two rows is the stand-in
used above.

| Way | Processors | The menus | A level, standing | The first level's opening scenes |
| --- | --- | --- | --- | --- |
| a card that takes no time | 2 | 26 to 40 frames a second | 27 to 29 | 15 to 21 |
| the same | 4 | 28 to 38 | 20 to 29 | 24 |
| software drawing | 2 | 6 to 17 | 8 | 6 to 8 |
| the same | 4 | 11 to 34 | 8 to 15 | 12 to 15 |

**In play**, a scripted player walking and firing for 45 s, two processors with
the stand-in nearly kept the game's 30 frames a second: 29 in the first level,
29.5 by the sea in a late level and 28 with four players. The main thread
worked 19, 9 and 16 ms a frame there. In the opening scenes the vertex programs alone
took 10 to 12 ms a frame on that thread.

With software drawing, four processors fell short of 30 in both scenes of the
table. Walking by the sea, they gave 25 frames a second at 130 ms of work a
frame, and two processors 16. The load matters too. While few other programs
ran, the first level in play ran at 26 frames a second on four processors and
at 15 on two. Drawing the same steady frame on one thread took 107 ms
undisturbed and 142 to 153 ms under load.

**Split screen** gives the main thread more work. With the stand-in and
each player walking and firing, the main thread took 10 to 23 ms a frame
with two players (170 to 860 draws) and 19 to 36 ms with four (410 to
1,430 draws). What the players could see mattered more than which of
the twelve multiplayer maps they were on.

At 36 ms the main thread alone exceeds the 33.3 ms available. With
software drawing, four players took 115 to 315 ms a frame across all
threads. A slow run also gives each frame more game updates. At ten
frames a second there are about three updates per frame at normal speed.

**Loading a level** goes by frames: the game reads its map a piece at a time
and waits for the next vertical blank between pieces. The port supplies
those [clock ticks](../../graphics/docs/device.md#a-frames-way-to-the-screen)
at 60 Hz or 50 Hz. From the difficulty screen to the first level took
7 to 10 s while the game copied the map to its cache, and 3.6 s on a
later load. With software drawing such a frame takes about 50 ms of all
threads, so a PC whose processors cannot do that between two blanks loads
more slowly.

**Memory** stayed steady in an hour's play on the Vulkan path with
`--graphics quiet` (88,000 frames). The program used 181 MB after five
minutes and 180 MB at the end, in 463 MB of address space. A real
driver would need memory of its own.

With software drawing and four players, memory use ranged from 290 to
344 MB over twelve multiplayer maps. The texture cache alone can hold
up to 128 MB.
