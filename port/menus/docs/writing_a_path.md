# Writing a path

To add a path, put a gamepad script in `port/menus/scripts/NAME.txt`. Here is a short path
through the settings and back to the main menu, based on [settings.txt](../scripts/settings.txt).

    # Open the settings and come back.
    # menus: --seconds 445
    60    press start-button 8    # title screen [0x9 1/1]: start
    105   press a-button 8        # choose profile [0xa 1/2]: new profile
    150   press start-button 8    # name keyboard [0xa7 41/47]: take the offered name
    207   tap dpad-up             # main menu [0x6 1/5]: up to the settings
    219   press a-button 8        # main menu [0x6 5/5]: open the settings
    244   press b-button 8        # settings [0x13 1/2]: back to the main menu

The first number counts seconds from the start of gamepad input. `press a-button 8` holds A
for 8 s. `tap dpad-up` holds up for one read of the gamepad. Start the file with a comment
saying what the path does. Every step needs a comment with the screen id in brackets.
Give the screen and row **before** the press.
[A scripted gamepad](../../runtime/docs/gamepad_script.md) has every action, button and form of time.
`--ready` takes times in seconds and one `level mark`. It refuses times in reads or ticks.

Put the script's options on the `# menus:` line. `--seconds` gives the run's time limit
(default 300 s). `--ends` gives the last screen (default 0x6, the main menu) or `dashboard:REASON` for an exit.

`[0x6 4/5]` means [screen 0x6](screens.md#the-screens-and-their-ids), row 4 of 5 in focus.
Rows start at 1. Give just `[0x6]` to check the screen alone. Use `?` for an unknown number,
as in `[0x32 ?/18]` for a color picked at random. `0/?` requires no row in focus.
`[any]` accepts any screen. If the last press names `[any]`, put `--ends any` on the
`# menus:` line too. Use `--ends any` only in that case. A script that stops the program
itself leaves out `--ends`.

From the project root, replace `NAME` with the file name without `.txt` and `copy` with
[your disc image or data folder](../../README.md#run-it).

    python3 port/menus/run.py NAME --check
    python3 port/menus/run.py NAME --data copy --ready 90

The first checks the format and should say `1 scripts read with no problem`. The second plays
the path. Look for `as the script is written: yes` in `build/menus/NAME.txt`.
`python3 port/menus/test.py` checks the scripts together without the game's data.
Look for `0 failed` in the last line. The checks include the following rules.

- **Start with the presses to the main menu** from `port/play/scripts/campaign-slow.txt`
  as above, or from `campaign-timed.txt`. Keep the buttons and times. The first press may
  come later if it still leaves 25 s before the second.
  With [kept saves](measuring.md#a-players-settings) (`--saves NAME`), choose the saved
  profile and skip the name keyboard. With `--preferences reset` on kept saves (without
  `--saves-harm`), the list opens on the new-profile entry, so tap down in place of the
  second press and press A 12 s later. `--preferences` needs `--cache` on the same script.
  For [`--saves-harm`](saves.md) only the first press is fixed.
- **A d-pad move is a `tap`**: down for one of the game's reads, so it moves once at any speed.
  The next press comes at least 4 s later unless it is a tap of A. Before the level mark, the
  only other tap allowed is A just after a d-pad move, less than 4 s later. Use it to pick an
  entry in a list that changes under the focus.
- **Hold A, B, X, Y and start for at least 6 s** in the menus except for taps. The example uses 8 s.
  Leave at least 4 s between release and the next press. Write the holds even for `--ready`, which turns them into
  taps at run time. After `level mark`, use taps for every button, even in the menus after
  the game. Leave at least 4 s between taps except for A after a d-pad move. A held A or B
  can act in the game after the screen closes.
- **Allow time for a screen change.** The example leaves 25 s between presses that open
  the next screen.
- **Only a campaign script may press A or start on the main menu's first entry.**
  The menu's entries are the campaign, the online entry, split screen, system link, the settings. Lists wrap, so the
  settings are one move up and system link two. To take the first entry, put
  `--game-start --campaign` on the `# menus:` line. This switches off
  [the guard](measuring.md#how-the-runner-reads-the-game). Follow the rules for starting
  a game below too. The script must name at least one campaign screen.
- **Never start a game from a lobby** without `--game-start`. A lobby opens with its start entry
  focused; its two entries lie side by side, and one move right reaches the second (the squad
  settings). Without `--game-start`, the first gamepad may press A or start there only
  after that move or after picking a map or variant, which leaves the second entry focused.
  A second gamepad that is signed out can press A to join. In the squad settings, move
  only down and at most twice before A or start. The fourth entry changes to a campaign lobby.
- **Keep X out of lobby steps.** The tests reject it. In the lobby it can open team choice.
  During the countdown the leader can cancel with X and another player can delay the start.
  X in the squad settings opens squad privacy on system link.
- **A second gamepad is out until its first step.** `pad N ACTION ...` gives a step to the
  gamepad in port N (1 to 4). Plug it in (`pad 2 plug`) after the first gamepad's first press
  and well before its own.
- **To start a game**, add `--game-start --cache menus-game` to `# menus:`. Give each link
  tag its own cache. Put one `level mark` after the step that starts or joins the first game.
  The countdown, copying and loading take no fixed time. Count the first `+SECONDS` from
  the level's start and the rest from the preceding step.

      level mark                    # [any]: the level begins
      +20   tap start-button        # [any]: open the pause screen

  For a second game keep counting from the preceding step. Do not add another `level mark`. See
  [game-split-screen-type.txt](../scripts/game-split-screen-type.txt) for a change of type
  between games.
- **An OK dialog (8)** closes with A. In a choice dialog (7 or 0xf0), check which row opens in focus.
  From `[0x7 2/2]`, up and A take the first choice. B or back takes the second.
- **Copies that play together** need a line in `GROUPS` in `suite.py`. Give each script a
  build tag and a list of network port bases, its own first. For two copies put
  `--tag menus-c --online-loopback 51500,51600` on one's `# menus:` line and
  `--tag menus-d --online-loopback 51600,51500` on the other's. Run both names together
  with `--parallel --ready 90`. With the network on, the first profile opens the online
  account choice before the main menu. Take its first entry to go on without signing in.
  See [the host's script](../scripts/game-link-host.txt) and
  [the guest's](../scripts/game-link-guest.txt).

  Keep the words `on the start entry` in the comment on the lobby's A that starts the game
  and `joins` on the press that joins from the games list. `runner/groups.py` uses
  these words to put the scripts on one clock.

  The bases in use are 51300 for one copy alone (tag
  `menus-online`), and 51500, 51600, 51700, 51800 and 51900 for the tags `menus-c` to `menus-g`. A
  game treats the network as unplugged if another program has its ports. If any port is
  busy, `run.py` tries raising all the bases together by 10, then 20, up to 90.
- **To take a measurement**, use `--ready SECONDS` and put one request in the step's
  comment. See [A player's settings](measuring.md#a-players-settings) for `{probe NAME}`
  and `{variant ...}`, and [How a game ends](measuring.md#how-a-game-ends) for `{game ...}`,
  `{page N}`, `{session ...}`, `{film ...}` and `{campaign ...}`.
- **To simulate a program ending**, make the last step an `unplug` with `{program stops}` in its
  comment, leave out `--ends` and play with `--ready`. The runner ends that copy's program in place
  of making the step and accepts that end of the path.
- Name any scripts that play together in their opening comments. Name a map by a letter.
- The runner finds every `.txt` file in `port/menus/scripts/`.

## Presses that wait

By default the script makes each press at its second, even if the screen is late.
`--ready SECONDS` lets the runner wait for the game. Choose 5 to 600 seconds, for example
`--ready 90`.

- At the step's second the runner looks for the named screen on top for 0.7 s and its row
  in focus for 0.15 s. It normally waits to see the tick count change 20 times since the
  screen opened and 10 times since the last step. A slow frame can cover several ticks.
- After `SECONDS` the runner makes the press anyway and names it in the table. Two such
  waits in a group end the run. A measurement gets 900 s extra. A `level mark` has its
  own limit of 300 s and fails the run if no level begins.
- Every press is a tap, held until the game has read it once.
- The copies of one game share a clock. It stops while any copy waits for a step, so the
  steps keep their order. The copies must play at once (`--parallel`).
- If the runner has a picture when a level begins, it counts 60 more frames, then waits 5 s. Without one it
  goes on at once. It also waits 5 s after each black picture. Start in a game waits for the level to begin
  and the joining screen or a closing dialog to go away. See also [kept pictures](paths.md#a-picture-of-each-screen).
- While a [film](films.md) plays, the runner pauses the steps and their waits. It tries
  to skip the film as soon as the game allows it, which can be when a map copy finishes.
  It leaves a film alone while a `{film ...}` measurement watches it.
- With kept preferences the main menu can open on the last run's choice. The runner can move
  the focus to the first main menu row the script asks for if the row counts agree.
- A game whose answers come more than two seconds apart drops off the games list for a
  moment. The focus returns to "a new game". The runner taps down to reach the row again, up
  to 20 times per script.
- For a normal finish the runner waits at least 12 s after all copies finish their steps. The
  expected last screen must have been up for 3 s unless the script says `--ends any`. After
  60 s the runner ends the run anyway. The last screen still counts in the verdict.

`--pace 0.1 --draw-frames 1s` cuts the script's waits to a tenth and draws one frame a second.
The game still plays every frame. `--pace` takes a factor from 0.05 to 1. A run that skips
drawing can miss a fault in a frame left out.

With `--pace`, **the time limit** set by `--seconds` on the script's `# menus:` line is scaled,
then given 45 s extra and rounded to whole seconds. The default and the command-line limit stay unscaled.
With `--ready`, a script with a `{game ...}` reading keeps its unscaled limit. `--ready`
also gives the run 900 s extra for waits.

## One tap, one move

A held d-pad button can repeat. The game times the repeat (`src/players/player_slot_state.cpp`).
The runner estimates moves from consecutive reads of the button, counting the first and
each from the third on. A tap lasts one read. The runner refuses a `press` on the d-pad.

With `--ready` the runner adds each step to a copy in `run-scripts/` under the
[tables folder](paths.md#when-a-path-is-called-good). The game follows that copy.
Line numbers in the table refer to your original script.
