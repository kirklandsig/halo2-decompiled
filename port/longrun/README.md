# port/longrun: what a long session wears out

A player leaves the game on for an evening and a menu on for days. This
folder holds the list of the port's counters that come round (how long each
takes, and what happens then) and a test that starts the graphics device's
counters just below their edge, so that days pass in a second.

    python3 port/longrun/test.py            # one to three minutes
    python3 port/longrun/test.py --list     # the counters it starts late

The test copies `port/` to `build/port/longrun/`, gives each counter there a
start value from the environment, and compares the device's own test
programs with a run from zero. It needs no game data and no window. The
port's own files are only read.

An edge whose mend is not in the port's sources yet is printed as "waits for
its mend" and does not fail the test. Once the mend is in, the same result
fails it.

## The rule

A counter of 32 bits may come round when everything that compares two of its
values takes their difference: `(long)(a - b) >= 0`, never `a >= b`. A table
indexed by a counter needs a size that is a power of two. Picking the oldest
of a table by the smallest number is a comparison as well.

## Counters that break something

Rates: a level gives about 570 draws a frame, and a level is shown at 30
frames a second at most. "Days" are of play without a break.

| counter | where | comes round after | what the player then sees |
| --- | --- | --- | --- |
| pixel stage draws | the Vulkan backend | about 3 days in a level | the game gets slow and stays so: 10 frames a second instead of 25 in a campaign level, 19 instead of 28 on a split screen map (below) |
| queued draws | the software path | 3 days at 30 frames a second, 11 at 8 | the game can stop for good, every thread asleep: it did in 17 of 24 runs of the test, whose draws keep the queue full. Two crossings in the whole game, one in the menus and one in a level, played on |
| vertical blanks | the device's frame pace | 828 days | the game can stop for good when a frame is late just there (4 of 16 runs of the test) |
| submissions | the Vulkan backend | about 550 days | one visibility test may be read too early (a light's glow wrong for a frame) |
| image uses | the Vulkan backend | about 1.5 days in a level | with all 24 images in use, a draw may lose its own image to its depth buffer; the software path then draws it: slower for a moment, the picture right (read in the code; no difference in one run across the edge) |
| memory epochs | the memory's change marks | 35 days at least | nothing found in one run across the edge |

The first of them, measured: textures last used before the edge look newer
than all others and keep their places in a table that is always full, so the
textures in use push each other out and are made anew. Two runs of 18
minutes over the same levels, half the frames drawn, on the software Vulkan
driver, two other copies of the game running beside each:

| after the edge | campaign level | split screen map |
| --- | --- | --- |
| frames a second, visit by visit | 6.0 to 15.9, mean 10.3 | 5.8 to 30.1, mean 18.5 |
| the same with the mend | 22.7 to 26.9, mean 25.1 | 27.0 to 30.2, mean 28.3 |
| textures made anew a frame | 23.25 | 5.02 |
| the same with the mend | 0.08 | 0.02 |

It had not got better 17 minutes after the edge.

One fault needs no counter to come round. When the program is stopped, or a
Windows PC sleeps, the vertical blanks missed meanwhile come all at once
after it: 1,291 within 11 ms after a stop of 22 seconds. In the game a
sleep of 8 hours, simulated, gave 110 game ticks a second for the next six
seconds instead of 30.

## Counters that are safe

| counter | edge | why |
| --- | --- | --- |
| the game's milliseconds | 49.7 days | the console's own edge; the port only takes differences |
| the performance counter, file times, the sound device's frames, voice phases, gamepad times | centuries | 64 bits |
| the reverberation's frame count | 24.9 hours | used through power-of-two masks alone (the sound test gives the same bytes from just below the edge) |
| the online code's milliseconds | 49.7 days | differences alone (the online test passes from just below the edge) |
| frames handed over | 4.5 years | differences alone |
| the draw streams' stamps | 2^32 draws | the table is cleared when the stamp comes round |
| the window's status microseconds | 71 minutes | unsigned differences of a short time |
| the sound file's length | 6.2 hours at two speakers | the file is closed whole at 4 GB and the sound goes on as silence; only when a file is asked for |
| handles, address regions, video blocks | 4,096, 1,024 and 4,096 at a time | given back when closed |

## Tables that only grow

The Vulkan backend keeps every pixel shape (2,048) and every pipeline
(4,096) it has made until the game ends; a draw that needs one more is drawn
by the software path. Twenty loads over the menus, two campaign levels and a
split screen game made 226 shapes and 233 pipelines, nearly all of them the
first time each map was seen.

What a pipeline costs is the driver's business. The software Vulkan driver
keeps 5.4 MB of the program's own memory for each (the heap in use and the
pipelines rose together, correlation 0.9998, over 100 looks at one run), so
there the addresses of a 32-bit program run out long before the table is
full: after about 15 loads over three maps the Windows program had 929 MB of
them left (its pipelines were not counted). With the room cut to 40 MB, the
game closed at the next load with a fault inside that driver.

`HALO2_PORT_RASTER_FLIGHT` must be a power of two for the software queue to
come round safely (its default is).
