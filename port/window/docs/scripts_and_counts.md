# Scripts for keys, and counts

For runs with nobody at the keyboard, and for measuring what the window costs.

## A gamepad script beside the window

The runtime's scripted gamepad (`HALO2_PORT_GAMEPAD_SCRIPT`; `port/link.py --press` writes one)
plugs into the first port. When one is set and its file can be read, the window leaves that
port to it and takes the lowest free one after it; the opening line says so.

## A scripted keyboard and mouse

For a run with nobody at the keyboard, `HALO2_PORT_WINDOW_KEY_SCRIPT` names a text file of
timed steps. They go through the calls a real key, button, motion or notch makes, so the map,
the taps, the mouse's speed and the port are all in the path, with every backend. One step a
line; `#` starts a comment:

    30    press escape 8        # down at 30 s after the window opened, up 8 s later (default 0.5)
    +25   press enter           # 25 s after the step before
    100   down w                # held from 100 s
    105   up w
    110   tap down              # down and up at once: one read of the game's
    +2r   tap down              # 2 of the game's reads after the step before
    600r  press space 4r        # after the 600th read, down for exactly 4 reads
    120   mouse 400 0           # moving right at 400 pixels a second (x right, y down), until told again
    130   mouse 0 0
    135   wheel up              # a notch
    140   release               # every key and button up, the mouse still
    150   close                 # the window closed, as by its title bar

- Names are the map's keys and mouse buttons. Times are seconds, or with an `r` the game's
  reads of the window's port.
- The steps are made in the file's order, each when its time has come and the one before it is
  made. A tap waits until the tap before it was read and let go.
- A line is written for the file, for each line that cannot be read, with the reason, and for
  each step as it is made.
- With `HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW=1` the file stays open and new lines are looked for
  twenty times a second, so a program that watches the game can press the next key when the
  screen it waits for is there. A line counts once its end is written. A file holds at most
  2,048 steps still to come.

## The window's own cost

`HALO2_PORT_WINDOW_COUNTS=N` prints lines every N frames, so that a measurement of the game can
leave the window out:

| Line | What it gives |
| --- | --- |
| the frames | how many, the frames a second since the line before, the showing in ms a frame (the frame's copy, the drawing, the hand-over to the display), the events in ms a frame, the reads in microseconds each, the longest frame, the sum; with the wait for the refresh, its time |
| the picture | its place and size, full screen, its switches and refits, the frames shown again and those not drawn |
| `frame N` | seconds since the opening, the size, the pixels not black, a checksum of the colours: which screen the game is at, without a picture |
| the events by part | below |
| unanswered | [Answered within a long frame](desktops.md#answered-within-a-long-frame) |
| the window's own thread | the messages it took and their time, and how often and how long the window was held |

At 640 x 480 the showing is about 0.3 ms a frame alone and 0.5 to 2 ms inside the game, and the
events are a hundredth of a millisecond on Linux. What the graphics device does to have the
frame ready for the window counts as the device's. On the Vulkan path it copies each picture
into memory the host can read, and the window gets it one frame later.

## Where the events' time goes

The events' line gives, for the frames, the reads and the answers apart, the time in *the queue
asked* (each ask that gave a message) and *found empty*; *messages handled*; *the window kept*
(full screen kept over its display, a cut size asked again); *the gamepad state* (the mouse's
speed and the map); and *the title*.

Under Wine each ask of the queue is a round trip to its server, some milliseconds a frame on a
busy machine. With the game's thread taking the messages, a frame that finds nothing waiting
therefore leaves its events to the game's next read, which comes about a millisecond later;
the line counts such frames.
