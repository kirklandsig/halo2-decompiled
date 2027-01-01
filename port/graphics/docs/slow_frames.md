# A slow frame in the log

If the game stutters, look for `graphics: a slow frame` in
[the log](../../docs/trouble.md). The line lists causes that took at least
1.5 ms each, longest first. The first frame sets the running average.
A later frame must take more than 60 ms and more than 1.5 times the
running average to count as slow. `HALO2_PORT_SLOW_FRAMES` sets the first
limit in milliseconds. Zero turns off both kinds of report on this page.

    graphics: a slow frame, 1:05 into the run: 200 ms, those before it 33. 120 ms the card's driver made 2 shaders that nothing had drawn with before; 40 ms 30 textures were made ready for the card (12.4 MB); ...

| Some phrases in the log | What took time |
| --- | --- |
| the game worked and drew | the processor time of the game's thread for its own code, vertices and triangles, or the remaining time if there is no processor clock. A loop that waits is not in it |
| the game waited for (its checkpoint, a level's data, a map's copy on its way to the disk, a save, a file) | the game kept checking whether the work was done. The log names the job the file thread was doing. If it had none, the log says "memory or another thread" |
| the game held 2 pictures back | after a return to a checkpoint, a cut or a new part of a level, the game can give textures and geometry three frames to load and show only the last. At 30 pictures a second that takes at least 100 ms |
| waited for the display | the wait for the display took more than half the frame's time |
| the game's thread stood still | time left after subtracting processor work and known waits, for example while reading a file |
| waited for the threads that draw the picture | time spent presenting on the software path, including any wait for drawing threads |
| the finished picture was handed on | time spent presenting the Vulkan picture |
| the game waited for the second thread, which drew | the part of the wait for [that thread](device.md#a-second-thread-for-the-drawing) left after its separately timed jobs |

With the second thread on, the game can start the next tick before the
picture is finished. The wait counts toward that picture, even
when the next clear does the waiting. The next tick keeps its own work,
file waits and wait for a blank. For example, if 12 ms of a 27 ms draw
pass during the tick, at most 15 ms of the draw can explain a wait.
The log estimates how much of that wait went to particular jobs, such as
making shaders, from the time the second thread spent on each.

The report for a rate that stays low includes the work on both threads.
The time it gives as beside the game is already in the parts. Their sum
can exceed the elapsed time of a picture.

The log allows a burst of 24 lines. It earns back one line every four seconds,
up to 24. The next line says how many were skipped. A last line sums up all
the slow frames, including those skipped.

**A rate that stays low.** A steady 45 ms per frame will never stand out against the average.
The port also checks the rate over at least two seconds. Below 28 pictures per second at 60 Hz
or 23⅓ at 50 Hz, it times the next 30 frames in detail. If the rate stays low, the log gives
their averages. After a report the port waits at least 900 frames before measuring again.
It writes at most 60 such lines per run.

    graphics: 22.2 pictures a second, 1:03 into the run. One took 45.0 ms: 21.8 the game, 3.0 triangles and clears, 7.0 vertices, 2.3 textures compared, 11.0 waiting for the card (a picture the game reads: 10.5, 21.0 times; ...). In it: draws 412, triangles 31200, passes 2, copies 21, pictures brought back from the card 21, textures compared 168 (10752 KB)

In this example the game waits for a picture from the card 21 times a frame,
for 10.5 ms in all. Repeated waits and copies back are places to look for
lost time in the [Vulkan backend](vulkan.md#passes-commands-and-waits).

## Finishing corners

In the [lighter way](shaders.md#the-lighter-way) the processor runs the
vertex programs, puts the triangles together and writes their corners for
the card. This is what the game's thread did for one picture, the average of
300 seconds of the campaign on a 32-bit PC, with a card that answers at once.
A level's picture has about 35,000 triangles in a few hundred draws.

| Work | `own`, ms | `chip`, ms |
| --- | ---: | ---: |
| The vertex programs' machine code | 1.7 | 1.7 |
| Triangles put together (`port_assemble_named`) | 1.6 | 1.6 |
| Corners written (`port_vk_light_batch`; the `port_vk_chip_` functions) | 1.2 | 1.2 |
| Vertices read from the game's buffers (`port_stream_rows_fill`) | 1.0 | 1.1 |
| The C library's copies and comparisons | 0.8 | 0.8 |
| Everything, with the game itself | 13.2 | 13.4 |

The same code takes 5% more or less from one run to the next, so compare two
versions side by side, at the same moment, and look at a part that did not
change: it shows how much is chance.

**Count bytes, not only instructions.** Most of the time for a corner goes
into memory. A third fewer instructions with the same bytes changed almost
nothing in the game. On a phone it matters twice, because the card reads the
corners again from the same memory. That is why a corner holds only
[what its draw reads](shaders.md#the-lighter-way): 32 bytes for most draws,
of 128 for all inputs.

Few draws need more. These are the 724 draws of the 11 test pictures with
float depth:

| Vectors in a corner | Bytes | Inputs after the place | Draws |
| ---: | ---: | --- | ---: |
| 1 | 16 | None | 1% |
| 2 | 32 | The color, or one texture | 86% |
| 3 | 48 | Color and texture or fog, or two textures | 11% |
| 4 | 64 | Three | 1% |
| 5 | 80 | Four | 1% |

The time to write a picture's corners, measured alone: 35,000 triangles with
33,000 vertices in 430 draws, into memory that is not in the cache, on a
64-bit PC.

| Way | One texture | Two | Four |
| --- | ---: | ---: | ---: |
| `own` | 3.4 MB, 0.7 ms | 5.0 MB, 1.0 ms | 8.4 MB, 1.3 ms |
| `shared` | 1.5 MB, 0.6 ms | 2.0 MB, 0.6 ms | 3.1 MB, 0.7 ms |
| `chip` | 1.5 MB, 0.5 ms | 2.0 MB, 0.5 ms | 3.1 MB, 0.7 ms |

For draws of only two or three triangles the choice of the inputs, once a
draw, costs more than the corners do.
