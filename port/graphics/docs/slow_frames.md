# A slow frame in the log

If the game stutters, look for `graphics: a slow frame` in
[the log](../../docs/trouble.md). The line lists causes that took at least
1.5 ms each, longest first. The first frame sets the running average.
A later frame must take more than 60 ms and more than 1.5 times the
running average to count as slow. `HALO2_PORT_SLOW_FRAMES` sets the first
limit in milliseconds. Zero turns off both kinds of report on this page.

    graphics: a slow frame, 1:05 into the run: 200 ms, those before it 33. 120 ms the card's driver made 2 shaders that nothing had drawn with before; 40 ms 30 textures were made ready for the card (12.4 MB); ...

The words tell work from waiting:

| Words | What it was |
| --- | --- |
| the game worked and drew | the processor time of the game's thread: its own code, vertices, triangles. A loop that waits is not in it |
| the game waited for (its checkpoint, a level's data, a map's copy on its way to the disk, a save, a file) | the game kept checking whether the work was done. The log names the job the file thread was doing. If it had none, the log says "memory or another thread" |
| the game held 2 pictures back | after a return to a checkpoint, a cut or a new part of a level, the game can give textures and geometry three frames to load and show only the last. At 30 pictures a second that takes at least 100 ms |
| waited for the display | the wait for the display took more than half the frame's time: the frame did little else because the previous frame or the PC was late |
| the game's thread stood still | it had no processor, or it read a file itself |
| the game waited for the second thread, which drew | with [that thread](device.md#a-second-thread-for-the-drawing) alone: its vertices and draws took longer than the game's own work beside them |

With the second thread on, the game can start the next tick before the
picture is finished. The wait for that picture goes on its own line, even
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
their averages. The port waits at least 900 frames before starting another measurement.
It writes at most 60 such lines per run.

    graphics: 22.2 pictures a second, 1:03 into the run. One took 45.0 ms: 21.8 the game, 3.0 triangles and clears, 7.0 vertices, 2.3 textures compared, 11.0 waiting for the card (a picture the game reads: 10.5, 21.0 times; ...). In it: draws 412, triangles 31200, passes 2, copies 21, pictures brought back from the card 21, textures compared 168 (10752 KB)

In this example the game waits for a picture from the card 21 times a frame,
for 10.5 ms in all. Repeated waits and copies back are places to look for
lost time in the [Vulkan backend](vulkan.md#passes-commands-and-waits).

## Finishing corners

The [lighter shaders](shaders.md#the-lighter-way) can finish the corners on
the card. In a frame with 430 draws and 33,000 triangles, here is the cost
of preparing the corner and number buffers on the processor.

| Choice | Vertices | Instructions per draw | Per triangle | Per vertex | Instructions per frame | Bytes written per frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `own` before the try-out | either count | 73 | 302 | 0 | 9,997,390 | 13,068,000 |
| `chip` | 33,000 | 156 | 70 | 19 | 3,004,080 | 4,620,000 |
| `chip` | 15,000 | 156 | 70 | 19 | 2,662,080 | 2,316,000 |

These are counts from Clang 18.1.3 for ARM64, with the port's vector
headers and `--target=aarch64-linux-gnu -O3 -S -ffp-contract=off`. Follow
the common path of `port_vk_draw_record` through `port_vk_light_alone`
and `port_vk_record_light` for the old count, or `port_vk_chip_triangles`
for the trial. Count the loop back edges too. Four vertices take 76
instructions. Each draw here has whole groups of four, a list that fits in
the current part and triangles with unequal positive w in range, no offset
and depth clamping available. There are no cuts or merged draws.

Both write three four-byte numbers per triangle, even though `own` leaves
them unread. Each 128-byte slot goes to one corner in `own` and one vertex
in `chip`. A cut adds finished corners. A split draw can repeat some vertices.
These figures exclude the game's vertex program, triangle assembly, the
driver and the card's work. Only timing on the phone can tell how much
of the frame time this saves.
