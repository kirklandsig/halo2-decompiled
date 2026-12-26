# Counters of a long session

What counts up while the game plays, when each counter's 32 bits are full, and what happens then.

## Counters that come round

    python3 port/longrun/test.py            # every edge
    python3 port/longrun/test.py --list     # the counters it starts late

A counter of 32 bits may come round when everything that compares two of its values takes their
difference: `(long)(a - b) >= 0`, never `a >= b`. A table indexed by a counter needs a size that is a
power of two. Picking the oldest entry of a table by the smallest number is a comparison as well; the
counters used for that have 64 bits.

The test copies `port/` to `build/port/longrun/`, gives each counter there a start value from the
environment, and compares the device's own test programs with a run from zero: the same pictures and
counts, no longer wait, no run that never ends. The port's own files are only read. An edge that does
not hold fails the test.

The times are for play without a break: a level gives about 570 draws a frame and shows 30 frames a
second at most.

| Name in the test | What it counts | Its 32 bits are full after | What a fault there would do |
| --- | --- | --- | --- |
| `draws` | the pixel stage's draws on the graphics card | about 3 days in a level | the textures in use push each other out of their table and are made anew every frame: less than half the frames a second, from then on |
| `queued` | the draws queued for the processor's own drawing | 3 to 11 days in a level | the game stops for good, every thread asleep |
| `blanks` | the display's blanks that pace the game | 828 days | the game stops for good when a frame is late just there |
| `given` | the pieces of work handed to the card | about 550 days | one visibility test read too early: a light's glow wrong for a frame |
| `images` | the uses of the card's images | about 1.5 days in a level | a draw loses its image to its own depth buffer, and the processor draws it |
| `epoch` | the changes seen in the game's memory | 35 days at least | a texture that has changed is drawn as it was |

One more run stops the program for some seconds, as a PC's sleep does: the blanks missed meanwhile are
left out, neither given to the game at once nor counted.

## Counters that need no care

| Counter | Comes round after | Why nothing happens |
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
