# Writing a path

A script is a list of steps: the second, what the gamepad does, and a comment that names the screen
the press is meant for.

    # port/menus/scripts/settings.txt: what the path is for
    # menus: --seconds 445
    60    press start-button 8    # title screen [0x9 1/1]: start
    210   tap dpad-up             # main menu [0x6 1/5]: focus to the last entry (the settings)
    235   press a-button 8        # main menu [0x6 5/5]: A on the settings
    190   pad 2 plug              # [any]: a second gamepad goes into port 2
    level mark                    # the next level's first tick
    +20   tap start-button        # [any]: 20 s after the step before it

In the brackets stand the screen's id in the game's source and, when the script says it, the row
that should have the focus, counted from 1, and the rows of its list: `[0x6 4/5]`. `?` is a number
the script cannot know (the colours of a new profile, which the game draws by lot), `0/?` a screen
with no row in focus where a row would be wrong, and `[any]` a press that may meet any screen.
test.py holds every script to these rules:

- **Start with the three presses to the main menu** of port/play's `campaign-slow.txt`: start, A and
  start at 60, 105 and 150 s (the title, a new profile, its offered name). A press before the title
  is up is lost.
- **A d-pad move is a `tap`**: down for one of the game's reads, so it moves once at any speed. The
  next press comes 4 s later at least; only a tap of A may follow at once, where a list changes
  under the focus.
- **A, B and start are held 8 s**, 4 s apart at least: a loaded machine takes 3 to 7 s for a frame,
  and the game acts on the first frame that reads a button down, so a long hold never repeats. With
  `--ready` every press is a tap and none of this matters. In a game every press is a tap, since a
  held A or B acts in the game once the screen has closed.
- **A screen change gets 25 s** before the next press.
- **Never A or start on the main menu's first entry**: it is the campaign. The menu's entries are
  the campaign, the online entry, split screen, system link, the settings. Lists wrap, so the
  settings are one move up and system link two. Only a script with `--campaign` takes the first.
- **Never start a game from a lobby** without `--game-start`. A lobby opens with its start entry
  focused; its two entries lie side by side, and one move right reaches the second (the squad
  settings). A may follow only that move, or a map or variant that was just picked, which leaves the
  second entry focused. In the squad settings A comes after fewer than three moves down: the fourth
  entry changes to a campaign lobby.
- **Never X on a lobby**: it stops the countdown, or asks the host to start it. X in the squad
  settings opens the squad's privacy, on system link only.
- **A second gamepad is out until its first step.** `pad N ACTION ...` gives a step to the gamepad in
  port N (1 to 4). Plug it in (`pad 2 plug`) well before its first press.
- **A game-start script** has one `level mark` after the lobby's A, and every step after it counts
  from the step before (`+SECONDS`), 4 s apart at least: a countdown, the map copies and the level's
  load take no fixed time. It names a cache, one for each link tag. A later A on a lobby is allowed
  only right after B on the post-game statistics, for a second game.
- **An OK dialog (8) closes only with A. A choice dialog (7)** opens with its second choice focused:
  up and A take the first, and B is the second.
- **Copies that play together** need a line in `GROUPS` in suite.py, a link tag and a port base each,
  and each names the others' bases, its own first. The bases in use are 51300 for one copy alone (tag
  `menus-online`), and 51500, 51600, 51700, 51800 and 51900 for the tags `menus-c` to `menus-g`. A
  game whose ports another program has takes its network for unplugged, so run.py moves all bases of
  a call up together, by 10 to 90, where their ports are not free: several people can play at once.
- **A step can ask for a measurement** in braces in its comment: `{probe NAME}` or `{variant ...}` (see [A player's
  settings](measuring.md#a-players-settings)), `{game ...}`, `{page N}`, `{session ...}` or `{campaign ...}` (see [How a
  game ends](measuring.md#how-a-game-ends)). `{program stops}` is no measurement: instead of making the step the runner
  ends that copy's program there, as a crash or a pulled plug does, and the copy's path ends well.
- Opening comments say what the path does and which scripts play with it. Name a map by a letter.
- A new script is in the set by being in `scripts/`.

## Presses that wait

A script's step comes at its second, whatever the game shows. On a loaded machine the game stands
still for seconds now and then, and a press that comes before its screen is lost, and the path with
it. With `--ready` the runner makes the steps itself:

- a press comes at its second, but no earlier than when its screen has been on top for 0.7 s and for
  20 of the game's ticks and its row has had the focus for 0.15 s. After SECONDS it is made anyway
  and named in the table; two such presses in a group end the run;
- every press is a tap, held until the game has read it once;
- the copies of one game share a clock that stands still while a step of any of them waits, so all
  steps keep the scripts' order. They must therefore play at once (`--parallel`);
- the first step in a level waits until 5 s after its 60th frame, and any step until 5 s after the
  last black picture. A start in a game waits until a level has begun and no screen is left: the
  joining screen (0xe7) stays for 1 to 23 s, and a dialog that is still closing takes the press;
- while a film plays in front of the screens (one opens as the program starts) no step is made and no
  wait counts. The runner ends it with a tap of its own where the game takes a button for that; it
  takes none for a film that began while a map was still being copied, so that one plays to its end;
- the main menu opens on the last run's choice when the run keeps its preferences; the runner brings
  the focus to the row the script begins on;
- a game whose answers come more than two seconds apart goes off the games list for a moment, and the
  game then puts the focus on "a new game"; the runner moves it down again;
- the runner ends the run 12 s after the last step, once the last screen is up.

`--pace` and `--draw-frames` go with it: when most frames are not drawn the game keeps 20 to 30 a
second, and the scripts' waits, written for a slow machine, can be a tenth as long. Such a run cannot
show a fault that is only in the frames left out, nor a press that comes too early for a player.

**The time limit** goes by the pace too, with 45 s for the game's own time; a path that measures in
its game (`{game ...}`) keeps the whole of it. `--slack` is the other way for a slow machine: the
script's own seconds, every frame drawn and longer waits at the start and the end of each game.

## One tap, one move

The game moves a list's focus on the first frame that reads the d-pad down and on every frame from
the third on, so no fixed hold moves once at every speed; a tap does. The runner refuses a script
that holds the d-pad down. With `--ready` the game follows a copy of the script under
`build/menus/run-scripts/`, to whose end the runner adds each step; a line number in a table is
always the script's own.
