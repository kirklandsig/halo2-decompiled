# A scripted gamepad

For a run with no input device `HALO2_PORT_GAMEPAD_SCRIPT` names a text file of timed steps for a gamepad in the first
port, on both systems; no other pads are looked for. One step a line, `#` starts a comment:

    # seconds after the game's input start-up
    8     press start-button 6     # down at 8 s, up 6 s later (0.5 where no time is given)
    +40   press a-button           # 40 s after the line before
    100   down left-trigger 0.5    # held from 100 s, half down (1 where none is given)
    105   up left-trigger
    120   stick left 0 1           # x and y from -1 to 1, right and up positive
    130   release                  # every button up, the sticks centred
    140   unplug                   # plug puts it back
    150   tap dpad-down            # down for exactly one of the game's reads
    +3r   tap dpad-down            # 3 of the game's reads after the line before
    600r  press a-button 4r        # after its 600th read, down for exactly 4
    700   pad 2 tap a-button       # the second port's gamepad, plugged in here
    screen:0x6 focus 4             # the main menu in front: its focus brought to row 4
    screen:0x6:4 tap a-button      # and there: a press
    level mark                     # the next level's start, its tick 0
    +525t tap a-button             # that level's tick 525
    now   drop                     # at once, when this line is read

Buttons: `a-button`, `b-button`, `x-button`, `y-button`, `black-button`, `white-button`, `left-trigger`,
`right-trigger`, `dpad-up`, `dpad-down`, `dpad-left`, `dpad-right`, `start-button`, `back-button`, `left-thumb`,
`right-thumb`.

| A time | Counts |
| --- | --- |
| `N`, `+N` | seconds, from the start or from the line before |
| `Nr`, `+Nr` | the game's reads of the first pad, about one a frame. The step is made just before the read, so it lands there however slow the frames are |
| `Nt`, `+Nt` | the game's ticks, 30 a second at its own pace, added up over the levels |
| `level`, `levelN` | the next level's start after the line before; the Nth level's since the script began |
| `screen:ID`, `screen:ID:ROW` | after the line before, the first read at which the game's screen of that number is in front and takes a button; with a row, that row of its list must have the focus. The numbers are in [port/menus/README.md](../../menus/README.md) |
| `maybe:ID`, `maybe:ID:ROW` | the same for a screen that may not come: the line is passed over when the next `screen:` line's is there |
| `players:N` | after the line before, the first read with N players in the game's session |
| `now`, `now+N` | from the moment the line was read, on any of the three clocks |

- **Steps** at one time reach the game as one state. The log has each as it is made, and each line that cannot be read.
- **`tap`** is down for exactly one of the game's reads. Taps on one pad wait for each other.
- **`focus ROW`** taps the direction pad up or down until the focus is on that row, waits for a row that
  is not there yet, and goes back when the game moves the focus, until the pad's next step.
- **A screen** counts by the game's own rule: not while it opens or closes, nor behind a dialog or a
  film. A line that has waited for half a minute says what is in front instead.
- **`drop`** takes away the pad's earlier steps that are not made yet, but not the end of a press.
- **`mark`** changes nothing: a time for the next line to count from.
- **`pad N`** (1 to 4) gives a step to another port. Its first step plugs that pad in.
- **A level** counts as begun when the game's tick count is set up again or goes back into a
  level's first 30 ticks. So a level with an opening scene counts twice: at the opening, and where
  the play begins. A save restored further on is no new level, and the log says so.
- **A film or a slow frame** can put timed presses on the wrong screen. Wait for a screen, read, tick or level.
- **A followed script** (`HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1`): lines added while the game runs become steps, so a
  program that watches the game can press the next button. Of lines read together the first `+TIME` counts from the
  read; begin each lot with a `now` line.
- **Its ports** are the script's from the program's start, so the window's keyboard takes the next one.
