# A scripted gamepad

To play back input on Linux or Windows, set `HALO2_PORT_GAMEPAD_SCRIPT` to the path of a text file before starting
the game. For [a run from `port/link.py`](../../link/docs/running.md), add `--pad-script FILE` to the run command.
If the file can be read, the first pad starts plugged in. The runtime does not look for real pads. Look for
`port runtime: gamepad script:` in the log. If `link.py` cut the start from `run.log`, see `run-stderr.txt` or
`windows/run/stderr.txt`.
The startup message counts commands and steps. A `press` counts as two steps, down and up.

Each line gives a time, an optional `pad N`, then an action. `#` starts a comment. The examples below are
individual commands. An absolute time can come due before an earlier line in the file. A `+` counts from the previous
command's scheduled time on the same clock, or its recorded time on another clock, even across pads.

    # seconds after the game's input start-up
    8     press start-button 6     # down at 8 s, up 6 s later (0.5 where no time is given)
    +40   press a-button           # at 48 s, 40 s after the start of the press above
    100   down left-trigger 0.5    # held from 100 s, half down (1 where none is given)
    105   up left-trigger
    120   stick left 0 1           # x and y from -1 to 1, right and up positive
    130   release                  # every button up, the sticks centered
    140   unplug
    145   plug                     # use seconds here, since an unplugged pad gets no reads
    150   tap dpad-down            # down for exactly one of the game's reads
    +3r   tap dpad-down            # 3 of the game's reads after the line before
    600r  press a-button 4r        # down for reads 601 to 604 of the first pad
    700   pad 2 tap a-button       # the second port's gamepad, plugged in here
    screen:0x6 focus 4             # the main menu in front: its focus brought to row 4
    screen:0x6:4 tap a-button      # and there: a press
    level mark                     # the next level's start, its tick 0
    +525t tap a-button             # that level's tick 525
    # now drop                     # uncomment to cancel this pad's pending steps above

Buttons: `a-button`, `b-button`, `x-button`, `y-button`, `black-button`, `white-button`, `left-trigger`,
`right-trigger`, `dpad-up`, `dpad-down`, `dpad-left`, `dpad-right`, `start-button`, `back-button`, `left-thumb`,
`right-thumb`.

| A time | Counts |
| --- | --- |
| `N`, `+N` | seconds, from the start or from the line before |
| `Nr`, `+Nr` | the game's reads of the first pad, about one a frame. The step is made just before the read, so it lands there however slow the frames are |
| `Nt`, `+Nt` | the game's ticks, 30 a second at its own pace, added up over the levels |
| `level`, `levelN` | the next level's start after the line before; the Nth level's since the script began |
| `screen:ID`, `screen:ID:ROW` | once the line before has begun, the first read with that [screen ID](../../menus/docs/screens.md#the-screens-and-their-ids) in front and ready for input. If given, `ROW` must have the focus. Rows start at 1 |
| `maybe:ID`, `maybe:ID:ROW` | as above, but skip this line if the next required screen is ready first, regardless of its row |
| `players:N` | once the line before has begun, the first read outside a film with at least N players in the session |
| `now`, `now+N` | from the moment the line was read, on any of the three clocks |

- **Steps** due at the same time on the same clock reach the game as one state per pad. The log shows each
  step as it runs and gives the reason for each line it skips.
- **Times and holds.** Seconds may have a fraction. Reads and ticks take whole numbers. `0r` means the first
  read. A `press` takes a hold longer than zero in seconds, reads or ticks. A `down` takes an amount from 0 to 1.
- **`tap`** holds a button down for one read of its pad unless `up` or `release` ends it sooner. Taps due
  together can press several buttons at once. A later tap on that pad waits until the game has read the release.
  So does a `press` or `down` of the same button. A `press` that had to wait still gets its full hold.
- **`focus ROW`** taps the direction pad up or down to reach that row. It waits for a row that is missing and
  moves the focus back if the game moves it. It stops when a different screen ID is ready, the pad takes a step
  other than `mark`, or another pad gives a `focus` command.
- **A screen** counts by the game's own rule: not while it opens or closes, nor behind a dialog or a film. Only the
  windows that all players share and the first player's own are looked at. On reads outside films the log says
  every half minute what is in front while a line waits.
- **`drop`** cancels earlier steps on this pad that have yet to run. A press already down still gets its release.
- **`mark`** gives the next line a time to count from without changing buttons or sticks.
- **`pad N`** (1 to 4) chooses the port for this line. The first step other than `drop` plugs the pad in unless it is `unplug`.
  Reads, screen waits, `focus` and player counts depend on the first pad. Use seconds to plug that pad back in.
- **A level** counts as begun when the game's tick count starts again or goes back into the first 30 ticks,
  allowing for ticks that may have passed between checks. The menus count as one level. If the game restores
  a state saved at the start after an opening scene, the script counts another level when play begins.
  A restore further on adds no level. The log says which way the script counted it.
- **A film or a slow frame** can put timed presses on the wrong screen. Wait for a screen, read, tick or level.
- **To add steps during a run**, set `HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1` before starting. Append each line
  with its newline. If the first step read in a batch begins with `+TIME`, it counts from when the batch was read.
  Begin a batch with `now mark` to give the next step that starting time.
- **Ports.** The script reserves port 1 and the ports named in the initial file before the
  [keyboard and mouse choose a port](../../window/docs/scripts_and_counts.md#a-gamepad-script-beside-the-window).
  An appended line reserves its pad's port too, but if the keyboard already has it, the two share it.
