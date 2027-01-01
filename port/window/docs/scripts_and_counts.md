# Scripts for keys, and counts

For runs with nobody at the keyboard, and for measuring what the window costs.
Set the variables below in the environment before starting the game. The keyboard
and mouse scripts are for Linux, Windows and the Mac.

## A gamepad script beside the window

The runtime's [gamepad script](../../runtime/docs/gamepad_script.md)
(`HALO2_PORT_GAMEPAD_SCRIPT`, or one written by `port/link.py --press`) reserves port 1
and the other ports named in the file when it opens. A pad first named in a line added
later may have to share its port.

If the file opens, the keyboard and mouse take the lowest free gamepad port even with
`HALO2_PORT_WINDOW_PLAYER=first`. The window's opening line gives the port or says
that all four are taken. In that case the keyboard and mouse have no gamepad to drive.

## A scripted keyboard and mouse

With the window on (`HALO2_PORT_WINDOW=1`), set `HALO2_PORT_WINDOW_KEY_SCRIPT` to the
path of a text file of timed steps. They go through the same calls as real keys, mouse
buttons, motion and wheel notches, including the [key map](controls.md#your-own-keys).
Write one step per line. `#` starts a comment.

    30    press escape 8        # down at 30 s after the window opened, up 8 s later (default 0.5)
    +25   press enter           # 25 s after the step before
    100   down w                # held from 100 s
    105   up w
    110   tap down              # press and release the down arrow at once
    +2r   tap down              # 2 reads after the step before
    600r  press space 4r        # due after read 600, release 4 reads after the press
    120   mouse 400 0           # moving right at 400 units a second (x right, y down), until told again
    130   mouse 0 0
    135   wheel up              # a notch
    140   release               # every key and button up, the mouse still
    150   close                 # ask to close the window, as by its title bar

- Count seconds or whole reads (`r`) from opening, or with `+` from the previous step.
  Each call to update the port before a read counts, including checks for the first player's seat.
- Steps run in file order. If read 600 has already passed when the second tap is made,
  the space press starts then. If read 600 comes after 120 s, the mouse waits for the
  space press to begin.
- A tap waits at least two reads after the previous tap. In a level the window can
  [keep a press for a game update](controls.md#the-map) even after the script releases it.
- Look for `port window: key script:` on standard error. It gives the number of steps
  read, a reason for each line left out and the time and read number of each step.
  A timed press can still be down after `the last step is made`. Look for `up` with the same script line number.
- With `HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW=1` the file stays open and new lines are looked for
  at most twenty times a second. End each new line with a newline. The reader has room
  for 2,048 steps. It reuses those places only once it has made all the steps read so far.
  The log names any lines left out.

## The window's own cost

Set `HALO2_PORT_WINDOW_COUNTS` to a positive whole number such as `100` to get a report
on standard error every 100 frames shown. A value of `0` turns the reports off.
Frames the window could not draw appear in the counts but do not bring the next report
any nearer.

| Line | What it gives |
| --- | --- |
| the frames | how many, the frames a second since the line before, the showing in ms a frame (the frame's copy, the drawing, the hand-over to the display), the events in ms a frame, the reads in microseconds each, the longest frame, the sum and, with `HALO2_PORT_WINDOW_VSYNC=1`, the hand-over time described below |
| the picture | its place and size, full screen, its switches and refits, the frames shown again and those not drawn |
| `frame N` | seconds since the opening, the size, the pixels not black, a checksum of the colors: which screen the game is at, without a picture |
| the events by part | below |
| unanswered | [Answered within a long frame](desktops.md#answered-within-a-long-frame) |
| the window's own thread | on Windows: the messages it took and their time, and how often and how long the window was held |

When the renderer accepts the refresh wait, the last number on the frames line counts the whole hand-over.
It includes any drawing the renderer does then. On [Wayland](picture.md#waiting-for-the-displays-refresh)
it still counts hand-overs while loss of focus suspends the wait. This number is zero if no hand-over in the interval
used a renderer that accepted the wait.

The graphics device's time includes getting the frame ready for the window, such as copying
a Vulkan picture into memory the host can read, and showing it there. The window's counts
start with the frame it receives, so the two overlap.

## Where the events' time goes

The events' line gives milliseconds per frame and microseconds per gamepad read separately.
It times checks of the queue that found a message or found none, handling the messages,
keeping the window in place and updating the gamepad state. The frame figures also include
the title. The `unanswered` line gives the number and total time of calls that took events
within a frame.

Under Wine, asking for a message takes a round trip to the server. Checking whether
messages are waiting can save that trip. If a gamepad read has already taken events
since the last frame, the next frame can skip asking for messages.

The count `left to the next read` includes those skips when the queue is empty
and when the window's own thread handles the messages. When the game's thread
handles them, it checks even an empty queue at the next poll after a second or while a
pointer hold or a press on the window frame is pending.
