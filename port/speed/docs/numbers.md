# How fast it is today

These measurements show how many processors the game kept busy and
where the time of a frame went. The host was a server with 56 processors
at about 3 GHz. The runs used software drawing unless they say otherwise.
See [Which setting for which PC](#which-setting-for-which-pc) to choose
how much of the picture to draw.

**Work a frame** is the processor time of all threads added together.
At 30 frames a second there are 33.3 ms of elapsed time for each frame.
So 120 ms of work a frame keeps nearly four processors busy. The title
screen took 99 ms of work a frame. In play the averages ranged from
107 to 131 ms.

**The slowest places** are, in the first level, its opening scenes, the
scenes of 700 to 750 draws with many lights, and the last one, where glass and
fog lie over the whole view. In the other levels they are the places where
many draws of glass, fog and light lie over each other. No single kind of draw
stands out in them: walls, and what is laid over them, are the work. Water is
not among them.

In the first level's outdoor scenes, which are not as slow, two kinds of draw over
the whole view take a third to a half of a frame: a see-through layer, and lights
added to the picture.

**The main thread** took 6 to 12 ms a frame in play for its own work, and 9 to
18 ms in the busiest tenth of the frames. More drawing threads cannot share that
work. About two thirds of it went on turning the game's calls into draws,
[naming their triangles by their corners](how_a_frame_is_drawn.md#from-the-games-call-to-a-draw)
and writing them into the queue.

**The main thread on the Vulkan path.** [`--graphics quiet`](measuring.md#one-run) puts a
[stand-in](../host/quiet_card.c) in place of the Vulkan driver. It
accepts the commands and draws nothing. These times leave out the work
of a real driver and card. For these runs the stand-in reported that a
pass could read its own colors and depths in the order the pixels are
drawn. To ask for this, add `--env QUIET_ORDER=1` to the `run.py`
command. By default the stand-in reports neither kind of ordered read.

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

## Which setting for which PC

These are suggestions for the software path. `HALO2_PORT_RASTER_HALF` trades detail for speed by
[drawing fewer pixels](how_a_frame_is_drawn.md#fewer-pixels-when-asked).
The first column suggests a setting for your PC. The last column compares
all three settings on the same four processors.

| Processors free for the game | Setting | Work a frame, first level in play | On four processors |
| --- | --- | --- | --- |
| six or more | unset | 119 ms | 26.9 frames a second |
| four or five | `1`: every second row of the scene | 91 ms | 29.4 |
| four, and slow, or fewer | `2`: every second column too | 72 ms | 29.8 |

**Without AVX2** the port can draw eight pixels by halves with SSE4.1,
or four at a time without it ([the forms](how_a_frame_is_drawn.md#a-triangle-in-a-band)).
The same recorded frames were drawn repeatedly in each form on the one host,
which has AVX2, by one thread that nothing disturbed. The figures give the
drawing alone, without the game's own work. Each entry gives the mean
time a frame, with the slowest frame in brackets.

| Frames | AVX2 | without it | without SSE4.1 |
| --- | --- | --- | --- |
| 38 of two campaign levels, menus and loading screens among them | 82 ms (154) | 102 ms (195) | 216 ms (488) |
| 23 of the menus and a game of four players | 71 ms (144) | 87 ms (182) | 233 ms (444) |

**With two or four processors.** [`small_pc.py`](measuring.md#on-a-small-pc) limited the Linux and
Windows programs to a few processors of the same host. Other programs
shared those processors. The card is the stand-in used above.

| Processors | The menus | A level, standing | The first level's opening scenes |
| --- | --- | --- | --- |
| 2 | 26 to 40 frames a second | 27 to 29 | 15 to 21 |
| 4 | 28 to 38 | 20 to 29 | 24 |

**In play with software drawing**, a scripted player walking and firing for 45
to 80 s, all pixels drawn, on processors that other programs left alone. The
game aims at 30 frames a second:

| Processors | The first level | The third | The sea in a late level | Four players |
| --- | --- | --- | --- | --- |
| eight | 30 | 30 | 30 | 30 |
| four | 26 to 27 | 30 | 29.6 | 30 |
| two | 18 | 18 | 20 | 25 |

With eight processors, all threads together averaged 131 ms of work a
frame in the first level (119 in the separate runs by setting), 126 in
the third, 115 by the sea and 107 with four players. Depending on the run,
the slowest frame in twenty took more than 160 to 220 ms of work.

Programs that share the processors slow the game more than their own work
explains. A drawing thread that loses its processor can hold up the others.
With twice as many programs at work as processors, the game ran at 17 to 27
frames a second on four processors.

**In play with the stand-in**, two processors nearly kept 30 frames a second:
29 in the first level, 29.5 by the sea in a late level and 28 with four players.
The main thread worked 19, 9 and 16 ms a frame there. In the opening scenes the
vertex programs alone took 10 to 12 ms a frame on that thread.

## Split screen, loading and memory

**Split screen** gives the main thread more work. With the stand-in and
each player walking and firing, the main thread took 10 to 23 ms a frame
with two players (170 to 860 draws) and 19 to 36 ms with four (410 to
1,430 draws). What the players could see mattered more than which of
the twelve multiplayer maps they were on.

At 36 ms the main thread alone exceeds the 33.3 ms available. With
software drawing, four players took 107 ms a frame across all
threads. In ordinary local play at normal speed the game can run at most
two updates a frame (`game_time_compute_frame_ticks` in `src/main/game_time.cpp`).
Keeping up with 30 updates a second takes at least 15 frames a second.

**Loading a level.** While the game copies the map piece by piece, the port
lets the copy advance between pictures of the progress screen. The next
picture is due 12 ms after the last one finishes. If a pass begins at the step that asks for a piece and ends
without a buffer, the game draws again at once (`include/maps/map_copy_pace.h`).
Presenting a picture can also mean waiting for a
[vertical blank](../../graphics/docs/device.md#a-frames-way-to-the-screen).
The port aims for 60 blanks a second, or 50 where the settings say so.

From the difficulty screen to the first level took 7 to 10 s while the
game copied the map to its cache, and 3.6 s on a later load. With software
drawing such a frame takes about 50 ms of all threads, so a PC whose processors
cannot do that between two blanks loads more slowly.

**Memory** stayed steady in an hour's play on the Vulkan path with
`--graphics quiet` (88,000 frames). The program used 181 MB after five
minutes and 180 MB at the end, in 463 MB of address space. A real
driver would need memory of its own.

With software drawing and four players, memory use ranged from 290 to
344 MB over twelve multiplayer maps. The texture cache alone can hold
up to 128 MB.
