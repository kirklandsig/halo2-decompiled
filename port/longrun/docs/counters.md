# Counters of a long session

Use `test.py` to check what happens when the graphics counters pass 2^32 without waiting days for a game
to get there. It builds 32-bit programs with [the Linux build tools](../../docs/building.md#the-tools).
It needs no game data. Run from the repository's root.

## Counters that come round

    python3 port/longrun/test.py            # every edge
    python3 port/longrun/test.py --list     # the counters it starts late

A 32-bit unsigned counter comes round to zero after 2^32 steps. To tell whether `a` has reached `b`,
the queue and the display use `(long)(a - b) >= 0`. That works while the two counts are less than
2^31 steps apart. A circular table indexed by the count modulo its size needs a power-of-two size
to keep its place across zero.

The Vulkan counters `draws`, `images` and `given` have 64 bits. For those rows the table gives
the time to pass 2^32, well before the counter itself comes round. The 32-bit `epoch` skips zero
and starts again at 1.

The test works on a copy of `port/` in `build/port/longrun/`. It starts each counter just below 2^32. Each run
that starts near the edge must report that it crossed it. For `merge_test` the exit status, checks
and picture sums must match a run from zero. For `pace_test` no call to `D3DDevice_Swap` may take
more than four vertical blanks, the intervals between display refreshes. For longer calls it subtracts whole blanks the calling and display
threads spent waiting for a processor. A timeout fails a run unless Vulkan is skipped below.

Look for `holds` beside each counter's description and `0 edges failed, 0 not run` at the end.
The test asks for `llvmpipe` unless you set `HALO2_PORT_VULKAN_DEVICE`. If the run from zero
does not report `backend vulkan`, the four Vulkan checks (`draws`, `images`, `given` and `epoch`)
say `NOT RUN`. The exit status is 0 if all passed, 3 if some were skipped and none failed, 1 on failure.
For build errors see `build/port/longrun/build.log`.

The estimates assume continuous play at about 570 draws a frame and 30 frames a second.
The figure for `blanks` assumes a 60 Hz display.

| Name in the test | What it counts | Its 32 bits are full after | What a fault there would do |
| --- | --- | --- | --- |
| `draws` | the pixel stage's draws on the graphics card | about 3 days in a level | the textures in use push each other out of their table and are made anew every frame: less than half the frames a second, from then on |
| `queued` | the draws queued for the processor's own drawing | 3 to 11 days in a level | the game stops for good, every thread asleep |
| `blanks` | the display's blanks that pace the game | 828 days | the game stops for good when a frame is late just there |
| `given` | the pieces of work handed to the card | about 550 days | one visibility test read too early: a light's glow wrong for a frame |
| `images` | the uses of the card's images | about 1.5 days in a level | a draw loses its image to its own depth buffer, and the processor draws it |
| `epoch` | calls to `port_memory_changes` | 35 days at least | a texture that has changed is drawn as it was |

One more run stops the program for about 12 seconds, as a PC's sleep does. The display should skip
the missed blanks. The test fails if more than 60 arrive in the first 0.2 seconds after the program resumes.

## Counters that need no care

| Counter | When it wraps | Why nothing happens |
| --- | --- | --- |
| the game's milliseconds | 49.7 days | the console's own edge; the port only takes differences |
| the performance counter, file times, the sound device's frames, gamepad times | centuries | 64 bits |
| voice phases | at a loop or packet boundary | the player wraps the phase or subtracts the packet length |
| the reverberation's frame count | 24.9 hours | used through power-of-two masks alone |
| the online code's milliseconds | 49.7 days | differences alone |
| frames handed over | 4.5 years | no session lasts that long |
| the draw streams' `port_stream_named_draw` and `port_stream_stamp` | at 2^16 and 2^32 respectively | each table is cleared when its stamp comes round |
| the window's status microseconds | 71 minutes | unsigned differences of a short time |
| the sound file's length | 6.2 hours at two speakers | the file is closed whole at 4 GB and the sound goes on as silence; only when a file is asked for |
| handles, address regions, video blocks | 4,096, 1,024 and 4,096 at a time | given back when closed |
