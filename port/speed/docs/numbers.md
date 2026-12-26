# How fast it is today

**In short:** the scene the first level settles in takes 182 ms of processor
time a frame, so 30 frames a second need about 5.5 free processors like this
host's (a 2020 server processor at about 3 GHz). Eight should hold it in most
places of the levels, and the slowest scenes below would need 8 to 12 (worked
out from the work a frame, not measured on such a PC). One with four needs
`HALO2_PORT_RASTER_HALF` (at the end of this section).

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
no time ([`--graphics quiet`](measuring.md#one-run)), its work is 12 to 13 ms a frame in the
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
a time by halves ([the forms](how_a_frame_is_drawn.md#a-triangle-in-a-band)). Single frames of the game drawn again
and again in each form, on this host, which has AVX2; all threads' work:

| Frames | AVX2 | without it | without SSE4.1 |
| --- | --- | --- | --- |
| twelve of three campaign levels, 110 to 1,610 draws | 207 ms (96 to 524) | 265 ms (108 to 743) | 503 ms (183 to 1,229) |
| eight of two multiplayer maps, four players, 100 to 620 draws | 82 ms (19 to 165) | 101 ms (26 to 209) | 177 ms (41 to 346) |

**On a small PC.** The game was held to a few processors of this host ([`small_pc.py`](measuring.md#on-a-small-pc)),
Linux's and Windows's program alike, with other programs taking part of them:

| Way | Processors | The menus | A level, standing | The first level's opening scenes |
| --- | --- | --- | --- | --- |
| a card that takes no time | 2 | 26 to 40 frames a second | 27 to 29 | 15 to 21 |
| the same | 4 | 28 to 38 | 20 to 29 | 24 |
| software drawing | 2 | 6 to 17 | 8 | 6 to 8 |
| the same | 4 | 11 to 34 | 8 to 15 | 12 to 15 |

So with a graphics card two processors nearly carry a level's standing scene. The opening scenes miss frames: putting
vertices through the vertex programs takes 10 to 12 ms of a frame there, all on the main thread. The software drawing
does not reach 30 in the levels on four. The rates are too low by what the other programs took: the draws of the first
level's steady scene take 107 ms when one thread draws the same frame undisturbed, and 142 to 153 under load.

**Split screen** makes the main thread's work. On the twelve multiplayer maps, each player walking and firing, a card
that takes no time leaves it 10 to 23 ms a frame with two players (170 to 860 draws) and 19 to 36 with four (410 to
1,430); what the players see counts more than the map. With the software drawing four players need 115 to 315 ms of all
threads. A frame has 33.3 ms, so the heavy views miss frames on a busy host. A slow run also makes its frames heavier:
the game steps 30 times a second whatever it draws, so at ten frames a second each frame has three steps in it.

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
