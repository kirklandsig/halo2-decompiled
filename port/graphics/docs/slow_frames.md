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

The log allows a burst of 24 lines. It earns back one line every four seconds,
up to 24. The next line says how many were skipped. A last line sums up all
the slow frames, including those skipped.

**A rate that stays low** is another matter: a picture that takes 45 ms again and again is
no slow one beside those before it. When fewer than 28 pictures a second came for two
seconds (at 50 Hz fewer than 23), the parts of the next 30 are timed. If those were slow
too, a line has their mean. While the rate stays low, another line follows after 900
pictures or more. A run has 60 of these lines at most:

    graphics: 22.2 pictures a second, 1:03 into the run. One took 45.0 ms: 21.8 the game, 3.0 triangles and clears, 7.0 vertices, 2.3 textures compared, 11.0 waiting for the card (a picture the game reads: 10.5, 21.0 times; ...). In it: draws 412, triangles 31200, passes 2, copies 21, pictures brought back from the card 21, textures compared 168 (10752 KB)

In this example the game waits for a picture from the card 21 times a frame,
for 10.5 ms in all. Repeated waits and copies back are places to look for
lost time in the [Vulkan backend](vulkan.md#passes-commands-and-waits).
