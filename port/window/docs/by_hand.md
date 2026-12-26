# Ten minutes at a real PC

What no test here can show: a real Windows PC, a real display, a graphics card. Make the folder
with `demo.py --windows-folder DIR`, copy it to the PC, start `check-pc.exe` once and then
`halo2-port.exe`. Where something else happens than the table says, write down the number and what came
instead, and make `report.txt` with `make-report.cmd`.

| | Press | What should happen |
| --- | --- | --- |
| 1 | A double click on `halo2-port.exe` | The text window names the graphics card that draws. Then the game's picture is there: right colours, no stripes, sharp, as large as the display allows, the title bar in reach |
| 2 | Escape at the title, then the arrow keys and Enter to the main menu and into the campaign (space skips the opening scene) | One press is one step, and its sound comes with it. No window for entering text opens |
| 3 | In the level: turn steadily with the mouse; tap W shortly; hold W and left Shift | The view turns evenly, with no line across the picture. The tap is a step, Shift makes it a walk. The pointer never leaves the window |
| 4 | F11, then Alt+Enter, then F11 twice | Full screen at the display's own resolution, and back to the same size and place each time. Enter does nothing in the game |
| 5 | Hold the title bar with the mouse for ten seconds, W held as you begin | Picture and sound go on meanwhile. Afterwards no key is held |
| 6 | Shift five times; control with Escape; Alt alone; F10 | No question of Windows's; control with Escape opens the start menu and the game pauses behind it; the picture does not freeze |
| 7 | Alt+Tab to another program, then click back into the game | The pointer is free there and the sound goes on. The click fires nothing, and the mouse turns the view again |
| 8 | Minimise the window for half a minute, bring it back | The sound went on, and the picture is whole at once |
| 9 | Put the PC to sleep in the level, wake it | The level goes on where it was, at its own pace, with picture, sound and mouse |
| 10 | With two displays: drag the window to the other one, F11 there, pull that display's cable, F11 | The size to the eye stays and the picture is sharp. The window comes back on the display that is left, in reach |
| 11 | Close the window by its cross in the level; start again and take the campaign's first row | The title says that it saves; the window is gone after some seconds, and so is the game in the task manager. The campaign goes on at the last checkpoint |
| 12 | Sign out of Windows with the game open, sign in again and press Shift five times | Windows does not say that a program does not answer. The question about sticky keys comes, as before the game |

On a Linux desktop the same table holds for `demo.py` with the log on the terminal; 6 and 12 are Windows's alone. For a
slow or uneven picture, run it once more with `HALO2_PORT_WINDOW_COUNTS=100` set and keep the lines: they give the
frames a second and the longest stretch without an answer. Gamepads, headsets, networks and longer sessions are in [What
a person looks at](../../docs/windows_by_hand.md#what-a-person-looks-at).
