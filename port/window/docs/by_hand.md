# Ten minutes at a real PC

Use this list to check the window, picture and controls on a Windows PC with a graphics card.
For Linux see the instructions below the table before you start.

Unpack the whole Windows ZIP, or [build the Windows folder](../../README.md#build-for-windows-on-linux)
on Linux and copy it to the PC. Run `check-pc.exe` once and read `pc-check.txt`.
Have [your copy of the game](../../docs/playing.md#your-copy-of-the-game) ready.
Use the default keys and window settings. Alt+Tab frees the pointer when you need the title bar.

If a check fails, write down its number and what happened. On Windows run `make-report.cmd` to make `report.txt`.

| | Press | What should happen |
| --- | --- | --- |
| 1 | Double-click `halo2-port.exe`. If asked, choose the disc image or `default.xbe` | `log.txt` beside the program names the graphics card. The picture is sharp, with the right colors and no stripes. The window fits the display and the title bar is in reach |
| 2 | Escape at the title. [Choose or make a profile](../../docs/playing.md#the-first-start). Use the arrow keys and Enter to start a solo campaign. Press Space to skip the opening scene. If the game is still loading, try Space again in a moment | Each tap moves one step and its sound comes with it. No Windows text entry window opens |
| 3 | In the level: turn steadily with the mouse; tap W shortly; hold W and left Shift | The view turns evenly, with no line across the picture. The tap is a step, Shift makes it a walk. The pointer never leaves the window |
| 4 | F11, then Alt+Enter, then F11 twice | Full screen at the display's own resolution, and back to the same size and place each time. Enter does nothing in the game |
| 5 | Hold the title bar with the mouse for ten seconds. Have W down as you begin and release it during the hold | Picture and sound go on. Afterwards the player has stopped moving |
| 6 | With the game in front, press Shift five times, then Ctrl+Escape. Return to the game and resume play. Try Alt alone, then F10 | With Sticky Keys off, Windows does not ask to turn it on. Ctrl+Escape opens the Start menu and the game pauses behind it. Alt and F10 leave the picture moving |
| 7 | Alt+Tab to another program, then click back into the game | The pointer is free there and the sound goes on. The click fires nothing, and the mouse turns the view again |
| 8 | Minimize the window for half a minute and bring it back. Then press F11, press the Windows key with M and click the game in the task bar. Press F11 again to return to a window | The sound goes on and the whole picture comes back at once. The full screen game also minimizes and comes back over the whole display |
| 9 | Put the PC to sleep in the level, wake it | The level goes on where it was, at its own pace, with picture, sound and mouse |
| 10 | With two displays: drag the window to the other one, F11 there, pull that display's cable, F11 | The window looks as big on the second display as on the first, and the picture is sharp. The window comes back on the display that is left, in reach |
| 11 | After a checkpoint, click the game window's cross once. Wait for the game to end. Start again with the same profile and choose the saved campaign | The title says that it saves. After some seconds the window and the game in Task Manager are gone. The campaign resumes at the last checkpoint |
| 12 | Sign out of Windows with the game open, sign in again and press Shift five times | Windows reports no unresponsive program. The Sticky Keys shortcut works as it did before the game |

On Linux [start with `demo.py`](demo.md) in place of the Windows setup and the double click in 1.
For 1 use the log summary in the terminal after the run in place of `log.txt`. Skip 6, 12 and the second half of 8.
In 11 wait for `demo.py` to finish in the terminal and run the same command again.
On X11 a line across the picture in 3 can depend on
[the wait for the display's refresh](picture.md#waiting-for-the-displays-refresh).

For a slow or uneven picture keep the [window's counts](scripts_and_counts.md#the-windows-own-cost).
The Windows player's program asks for them every 100 frames by default. If they are missing, set
`HALO2_PORT_WINDOW_COUNTS=100` in the environment and run again. Keep the frame rate, and on Linux
the longest gap between readings of the window's events.

Gamepads, headsets, networks and longer sessions are in [What
a person looks at](../../docs/windows_by_hand.md#what-a-person-looks-at).
