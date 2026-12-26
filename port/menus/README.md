<!-- port/menus: plays every path through the native port's menus with a
     scripted gamepad, reads the running game from outside to judge each
     press, and says which paths went as written. -->

# Every menu path (`port/menus/`)

The native port is this repository's game source built as a program for Linux and for Windows. This
folder plays its menus as a person with a gamepad would, and checks what the game did. There is one
script for each path from the main menu: the settings and every page of a profile, game variants,
split screen, system link, the lobbies, two or three copies of the game joining one another, one to
four players on one screen, a game with its pause menu, every way it can end and every page of its
results, the campaign's menus, and the way back out.

`run.py` starts the game through the run harness (port/play for Linux, port/winplay for Windows),
sends it the script's presses, and reads the running game's memory while it plays: which screen is
on top, which row has the focus, when the game read each press. At the end it writes a table that
says of every press whether it came to the screen and the row the script names, and whether the
whole path went as written. Nothing here changes the port, and only one measurement puts anything
into the running game (`{variant puts ...}`, below).

The campaign's levels are not here: port/play plays those, and a run that lands there is stopped.

| File | What it is for |
| --- | --- |
| `scripts/*.txt` | one path each: a scripted gamepad in the port runtime's format (port/runtime/README.md, "A scripted gamepad") |
| `run.py` | plays one path or several and writes a table for each |
| `suite.py` | plays the whole set, three copies of the game at a time, and writes one table for all |
| `opening.py` | starts the game on one folder a few times and says whether the menu and its music wait for the opening film ("The opening film") |
| `saves.py` | judges the player's saves a run left, and copies or damages saves for a test |
| `pictures.py` | compares the pictures two runs kept of the same screens |
| `packs.py`, `made_packs.py` | play the game's own map packs, on packs made from the player's own maps ("Map packs") |
| `films.py` | knows whether a film plays in front of the screens and ends it; for any runner of the game ("Films, for other runners") |
| `test.py` | runs the checks of all this, without the game's data; they are in `tests/`, a file for each subject |
| `disk_test_library.c` | goes into a run of the Linux program and notes, keeps or stops each step on the saves' drive |

The parts of `run.py` are in `runner/`, those of a path in this order:

| Files in `runner/` | What they do |
| --- | --- |
| `arguments.py`, `path_run.py`, `commands.py` | the options; one path's run; the harness's command for it |
| `scripts.py`, `script_copies.py` | read a script and hold it to its rules; make the copies with longer or shorter waits |
| `ready.py`, `step_driver.py` | the steps the runner makes itself, and the copies' common clock; when each one is made |
| `watch.py` | looks at the running game until it ends, and stops it where it must not go on |
| `linux_program.py`, `windows_program.py`, `processes.py`, `port_bases.py` | find the game's process and its variables' addresses, and end it; free network ports for its copies |
| `memory.py`, `screens.py`, `gamepads.py`, `session.py`, `facts.py` | what is read of the game: the screens and the row in focus, the buttons, the session and its players, the variant and the end of a game |
| `pictures_drawn.py`, `press_times.py`, `saves_folders.py` | the frames drawn; what the frames after a press went on; the folders of kept saves |
| `run_report.py`, `presses.py`, `path_faults.py` | the harness's report; each press with what came of it; whether the path went as written |
| `tables.py`, `table_text.py`, `screen_names.py` | the three files of a table; the one to read; the source's name for each screen |
| `source_numbers.py` | the game's source with its named numbers written out, so that a rule reads the same whether its numbers have names or not |

What a step measures in a running game is in `measures/`: `steps.py` finds what a step's comment asks
for, and the other files have a subject each (`gamepad.py` and `profile.py` a player's settings,
`variant.py` and `places.py` a variant's, `rules.py` a game's rules, `fights.py`, `carrying.py`,
`vehicles.py` and `markers.py` what the players do, `campaign.py`, `idle.py`, `results.py`).

## Running it

You need Python 3, clang, your own copy of the game's data (its folder in `HALO2_PORT_DRIVE_D`, or
`--data`), and for a path that starts a game your own copy of its executable (`HALO2_PORT_XBE`), where
the physics library's start-up values are; for the Windows program Wine too. Run everything from the
repository's root, with `DISPLAY` and `WAYLAND_DISPLAY` unset: the port draws without a screen.

**One path.** The first run builds the program, which takes some minutes; later runs link it again,
about two. It is the program that a player gets (port/link/README.md), with the game's code optimised.

    python3 port/menus/run.py settings --ready 90 --draw-frames 1s --pace 0.1

**Paths that play one game together** are named together, with `--parallel`:

    python3 port/menus/run.py game-link-host game-link-guest --parallel \
        --ready 90 --draw-frames 1s --pace 0.15 --preferences frozen

**The whole set**, after a change to the port or to the game's source:

    python3 port/menus/suite.py                       # every path, on the Linux program
    python3 port/menus/suite.py --windows             # every path, on the Windows program
    python3 port/menus/suite.py --part menus --part lobbies   # parts: menus, lobbies, games, campaign, link-games
    python3 port/menus/suite.py settings 'game-team-*'   # by name or pattern, each with its partners
    python3 port/menus/suite.py --resume              # go on where the last set was stopped

**Other things to do:**

    python3 port/menus/run.py settings --look       # keep the pictures of the run to look at
    python3 port/menus/run.py settings --ready 90 --times   # what lies between a press and its screen
    python3 port/menus/run.py --check               # read the scripts, no run
    python3 port/menus/run.py settings --dry-run    # the harness's command, no run
    python3 port/menus/run.py settings --table-only # the table again from the last run
    python3 port/menus/suite.py --list                # the groups in the order they are tried
    python3 port/menus/run.py --clean               # delete kept pictures, scratch folders and map copies

`run.py` ends with status 0 only when every path it was given went as written. Ctrl+C or a
termination request to `suite.py`, and a termination request to `run.py`, end the runs that are going,
write the tables they have, and leave no game running.

## The settings

"Script" in the second column means that a script can carry the option on its own line that begins
with `# menus:`; the script's value goes before the command line's.

| Setting | Where | What it does |
| --- | --- | --- |
| `HALO2_PORT_DRIVE_D` | environment | the folder with the game's data; `--data` on run.py and suite.py is the same |
| `HALO2_PORT_XBE` | environment | your copy of the game's executable, for the paths that start a game |
| `HALO2_PORT_WINPLAY_PREFIX` | environment | the Wine folder of the Windows runs, so that two people's runs do not wait for each other (port/winplay/README.md) |
| `LP_NUM_THREADS` | environment | the threads the software renderer draws with; suite.py sets 4 when it is unset. Set it for run.py too when more than one copy plays |
| `--ready SECONDS` | run.py, suite.py (90) | the runner makes each press itself, once its screen and row are up, waiting up to SECONDS (5 to 600); see "Presses that wait" |
| `--draw-frames WHAT` | run.py, suite.py (1s) | the port draws only one frame in N (`3`) or one in so many seconds (`1s`, 5 s at most); the game itself plays every frame |
| `--pace FACTOR` | run.py, suite.py | every wait and hold of the script times FACTOR (0.05 to 1). suite.py takes 0.1 for one copy with no game, 0.15 for the others |
| `--slack SECONDS` | run.py | so many seconds more after each game's start and for its end, for a slow machine that draws every frame |
| `--parallel` | run.py | plays the scripts of each link tag in a thread of its own |
| `--spread TAG,TAG` | run.py | with `--parallel`: shares the scripts that give no tag among these |
| `--windows` | run.py, suite.py | plays on the Windows program under Wine (run.py needs `--ready`) |
| `--relink`, `--no-relink` | run.py, suite.py | run.py: link the Windows image again and end; suite.py: play on the one that is there |
| `--times` | run.py | counts the frames from each press to its finished screen and what they went on (needs `--ready` and every frame drawn) |
| `--pictures FOLDER` | run.py, suite.py | keeps one picture of each screen a press came to (run.py needs `--ready`) |
| `--look`, `--every-frame` | run.py | keeps the run's pictures, as PNG; reads every drawn frame's numbers (pixels lit, a checksum) and keeps no picture |
| `--preferences MODE` | run.py, script | what a run with a kept map cache does with the preferences the game left there: `reset`, `frozen`, `kept`; see "Map copies and preferences" |
| `--cache NAME` | script | keeps the game's map copies under `build/play/cache/NAME` from run to run |
| `--caches`, `--tags` | run.py | the cache and the link tag of each script in the order given, in place of its own (suite.py gives them) |
| `--seconds N`, `--tag TAG` | run.py, script | the run's time limit (300); the build it uses (`menus`; two runs at once need two) |
| `--online-loopback BASE[,OTHER...]` | script | turns the port's own network on, on this machine's loopback address, with this copy's port base first and the other copies' after it |
| `--game-start` | script | the script starts a game from a lobby on purpose |
| `--campaign` | script | with `--game-start`: the path goes through the campaign's menus on purpose |
| `--saves NAME`, `--saves-new NAME` | script | starts on the saves another path left; keeps this path's saves for one, empty at first |
| `--saves-given NAME` | script | starts on a copy of saves that no path makes: lay the `u` and `t` folders of kept saves in `build/menus/saves/NAME`, or for the Windows program in `build/menus/windows/saves/NAME`; the set leaves the path out while they are not there |
| `--saves-harm KIND` | script | with `--saves`: starts on a copy with the newest save damaged (`cut`, `empty`, `zero`, `bit`, `gone`, `unnamed`) |
| `--ends SCREEN` | script | the screen the path ends on, when it is not the main menu; `any`, or `dashboard:REASON` for one that leaves the game |
| `--env NAME=VALUE`, `--link-arg`, `--graphics`, `--port-opt`, `--every` | script | handed on to port/play/run.py (`--every` on run.py too) |
| `--copies N`, `--part PART` | suite.py | copies of the game at once (3); a part of the set: `menus`, `lobbies`, `games`, `campaign`, `link-games` |
| `--resume`, `--table`, `--list`, `--keep-cache` | suite.py | go on with the last set; its table as far as it went; the groups; leave the map copies for the next set |
| `--no-guard`, `--play-arg OPTION` | run.py | does not stop a run at a campaign screen or a game start; any other option of port/play/run.py |

## The whole set

`suite.py` plays the copies of one system link game together and the groups one after another, never
more than three copies of the game at once. Only one set can go at a time, for either program. The
largest groups go first and smaller ones fill the free places. A path that needs the saves of
another is played after it, and brings it when only the one is asked for.

- **One map cache.** The first path that starts a game (`game-split-screen-statistics`) fills a
  cache with the game's map copies; the set copies it for the other two places (about 690 MB each)
  and deletes them at the end unless `--keep-cache` is given. Every run after it begins on the
  preferences that path left.
- **A path that goes wrong is played once more**, after all the others and at a pace of 0.25: on a
  machine full of other work a run can go wrong through no fault of the port's. The table says so
  (`good, run 2`), and the tables of the run that went wrong stay in `build/menus/set/wrong/`.
- **The table at the end** has the paths that went wrong first, with the first step that went wrong in
  the script's own words. The status is 0 when all went as written, 1 when one did not, 2 when
  nothing could be played (three runs one after another without a table).
- **How long:** two and a half hours to three on 32 processors that others use too. `menus` takes
  about 20 minutes, `lobbies` 15, `games` 15, `link-games` 65, and the paths that measure settings 4
  to 27 minutes each. Windows takes as long.
- The Linux and the Windows set each keep their state and a log for each group under
  `build/menus/set/`. A set that was stopped ends with status 130.

## When a path is called good

The table has the line "as the script is written: yes", or NO with every reason. A path is good when
all of this is true:

- the run left its report, and ended at its time limit or because the runner ended it after the last
  step, not by a fault, a missing function or the guard;
- every press of the script came, and the game read it on the screen its comment names, with the
  focus on the row it names when it names one;
- every d-pad press moved the focus once;
- the newest picture before the next press is not black (one pixel in 300 is lit); a level fades in
  from black, so a press that began one is held to the picture after the next press instead;
- the run ended on the screen the path ends on;
- every measurement in it says yes.

The tables are in `build/menus/` (`build/menus/windows/` for the Windows program): `NAME.txt` to
read, `NAME.tsv` and `NAME.json` for programs, and `summary.txt` with one line for each path. A
table has the run's settings, each press (the second it came, the second the game read it, the
screens before and after, the row, the frames the game counted it down), the screens in order, the
saves counted on the drives, the session's states, the teams, and where the run stopped. With
`--ready` a press's second is the moment the runner made it (the runtime's own time for it, set to
the runner's clock); the harness's note of it comes up to 0.4 s later. When the game asks for the
console's dashboard, which the port does not have, the program ends with status 0 and the table
names the reason.

## How the runner reads the game

A program may read the memory of the programs it started, so run.py reads the game at the addresses
its build gives each global. Offsets are those of the console's layout; the checks hold them to the
source with clang.

| What | How often | Where the game keeps it |
| --- | --- | --- |
| the screens on top | every 0.1 s and at each press | the window manager (`g_window_manager`): one screen for each of its windows, with the id its class gives it (`c_ui_screen::screen_id`), a dialog's own id, and the category or setting a variant's page shows |
| the row with the focus | the same, and at every look for 1 s after a d-pad press | the window's focus (`c_window_channel::focus`); a list's rows are the used entries of its data, so the row is right in a list longer than its screen; buttons count among their siblings |
| the read of a press | every 0.01 s | the input globals (`g_input_globals`): how many frames each button of each gamepad has been down; the first frame is the game's read |
| the session | every 0.1 s | the session manager (`g_session_lifecycle_state`): its state, the session's state, the countdown, the machines and players in it |
| the players' records | every 0.1 s | the session's sixteen records: machine, slot, the team and handicap the player's copy asked for and those the host set |
| the signed-in players | every 0.1 s | the four player slots (`g_player_slots`): the profile, the gamepad it belongs to, team and handicap |
| the end of a game | every 0.1 s | the finish countdown (`g_current_game`) and the game's tick count (`g_game_time_globals`) |
| the variants | at each change | the session's variant, the one being edited, and the built-in ones: engine, teams on, team changes allowed |
| the saves | every second | the folders with a save's name on the run's drives; only their number is kept |

In a table a player's record reads `RECORD MACHINE.SLOT TEAM/HANDICAP`, with `*` for this copy's own
player, `h` for the host's and `l` for the leader's, and `ASKED>SET` where the host set another
value than was asked for: `0 0.0 1/3 *hl | 1 1.0 0/0`.

**The guard** stops a run the moment a campaign screen opens (0xda, 0xd1, 0xb, 0xc), the moment a
lobby is asked to start a game (the session's countdown, which comes 10 s or more before any level),
and when the screens cannot be read for 20 s. With `--game-start` only the first and the last hold.

## Writing a path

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
- **A step can ask for a measurement** in braces in its comment: `{probe NAME}` or `{variant ...}`
  (see "A player's settings"), `{game ...}`, `{page N}`, `{session ...}` or `{campaign ...}` (see
  "How a game ends"). `{program stops}` is no measurement: instead of making the step the runner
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

### Films, for other runners

The game opens a film before its title screen and takes no other press while it plays, so a runner
that presses by the clock loses its first presses to it. `films.py` ends it for any runner: put
port/menus on Python's path, import `films`, and give it the running program's memory
(`/proc/PID/mem`, opened with `buffering=0`), the place of `films.FILM` by the program's own symbols,
and a function that makes one short press of `films.BUTTON` on the first gamepad. Its first lines say
how. A button ends a film only where the game allows it (`bink_playback_poll_frame_and_skip`).

### The opening film

On the console the opening film has nothing under it: it ends, by itself or by a button, the picture
stays black for three seconds, and then the menu fades in with its music. The game does this only when
its copy of the menu's map is not there as it starts ([port/runtime/README.md](../runtime/README.md),
"Console paths"). `opening.py` holds a program to that order, at a first start and at a later one on
the same folder:

    python3 port/menus/opening.py --image build/port/TAG/image-run.elf --root build/menus/opening-root
    python3 port/menus/opening.py --image .../image-msvcrt.exe --windows --root ... --press 8

It reads the game's memory from outside: whether a film is shown, whether the menu's map runs, its
title screen, whether its music was asked for, and the menu's own time, by which the game keeps the
picture black and fades it in. It keeps the game off the network, and neither listens to the sound nor
looks at the picture. `--press` ends the film at that second; one before the menu's map is copied does
nothing, as on the console. With `HALO2_PORT_KEEP_COPIES=1` in the environment it shows what a start
with a kept copy does. Where the Windows program finds a place in memory taken and starts itself again
(port/runtime/places_windows.c), the reading goes on in the second process and says so.

The exit status is 0 when every start had that order, 1 when one had not, and 2 when one could not be
judged: the films' decoder (on Windows two files beside the program,
[port/library/README.md](../library/README.md)), the data's films (`bink`, beside `maps`) or the
program's map file is missing, and the words say which. A start with no film is timed all the same:
the game counts to 100 % on its loading screen while it copies the menu's map, and the three seconds
of black follow.

### The film over an idle menu

75 seconds after the last press, or after the last film, the game opens another over its title or its
main menu, and over no other screen (`attract_movie_due`); none while it still copies maps. The music
stops before it and comes back after it. Any of ten buttons ends it, and the screen behind it does not
take that press (`window_manager_dispatch_controller_event`). The seconds are the menus' own, which run
slower than the clock's on a machine too slow for them. `idle-film` holds the game to all of this.

### Map packs

    python3 port/menus/packs.py                 # every case, on the program that port/link.py made
    python3 port/menus/packs.py whole faults    # some of them
    python3 port/menus/packs.py --windows       # on the Windows program

`packs.py` plays the game's own map packs ([port/runtime/README.md](../runtime/README.md), "Map packs"). It makes them
with `made_packs.py` in a folder of its own in `build/menus/packs`: copies of your own maps under made-up names, and
files `patch.lvl` and `patch_v3.lvl` that are made up as a whole. The folder goes at the end, with every copy of a map in
it. The logs stay. The scripted gamepad waits for each screen, so a case takes one to four minutes.

| Case | What it plays |
| --- | --- |
| `whole` | a good pack beside the maps, in a folder with dots and spaces in its name: its place and its picture in the list, two matches for two players, the way back to the main menu |
| `several` | a pack with five maps and one with two, with the files that a player told us of: all in the list, a match on the second, back to the main menu, and one on the fifth |
| `several-faults` | such packs with bytes in front of the first record, with a bad record among good ones, and with a file cut in the middle of a record: the menu's dialog, and matches on the good ones |
| `replaced` | another map in the place of the pack's between two starts: the game plays the new one, not its copy of the old |
| `faults` | a pack for each fault, one that the list hides and one a folder deeper: the menu's dialog, a lobby that does not start the map, a match on a map of another build, and the good one |
| `sixty` | more packs than the menu has places for |
| `link` | system link with the same pack in folders of different names |
| `link-several` | system link with the same pack of five maps in folders of different names: a match on the second and one on the fifth |
| `link-lacking` | system link where the guest lacks the pack: no match on it, and then one on a map of the disc |

## One tap, one move

The game moves a list's focus on the first frame that reads the d-pad down and on every frame from
the third on, so no fixed hold moves once at every speed; a tap does. The runner refuses a script
that holds the d-pad down. With `--ready` the game follows a copy of the script under
`build/menus/run-scripts/`, to whose end the runner adds each step; a line number in a table is
always the script's own.

## On the Windows program

    python3 port/menus/run.py settings --windows --ready 90 --draw-frames 1s --pace 0.1
    python3 port/menus/run.py settings --windows --ready 90 --relink   # link the image again after a change, and end

The same scripts are judged by the same rules. port/winplay starts the program under Wine, in a Wine
folder of its own and with no display. A path that plays alone is kept off the network, as on Linux. A
run takes the image that is there; it cannot tell that a source file changed, so link again after a
change (`suite.py --windows` does at its start). A kept map cache is the Linux runs' own: the two
programs read each other's copies. A run ends as with Ctrl+C, by the program's own handler.

## A picture of each screen

    python3 port/menus/suite.py --pictures build/menus/pictures/linux settings
    python3 port/menus/suite.py --windows --pictures build/menus/pictures/windows settings
    python3 port/menus/pictures.py build/menus/pictures/linux build/menus/pictures/windows --sheets build/menus/pictures/sheets

`--pictures` keeps the newest picture before each press, drawn 1.2 s after its screen came or later,
as `PATH-LINE-SCREEN.bmp`. `pictures.py` compares the writing on each pair line by line, since the
backdrop moves: a line that is missing, cut or moved in one of the two shows as a high number and
the screen is called DIFFERENT. It compares up to three pairs of each screen; what is really missing
is missing in all, and only then is the command's status 1. A line that blinks (the title's, of
which most paths keep one picture only) and what the game draws by lot (a new player's name, colours
and emblem) differ in some. `--sheets` puts the pairs side by side. The pictures show your own game:
they stay under `build/`; delete them once you have looked.

## The paths

### One copy, no game (`--part menus`)

| Script | What it plays |
| --- | --- |
| `settings` | the settings and each of its two pages |
| `profiles`, `profile-pick` | a second profile made, its actions, the delete dialog; signing out and picking a profile the player already has |
| `profile-delete-signed-in` | the delete the game refuses: the signed-in profile's |
| `profile-edit`, `profile-pages` | a profile's edit menu: its first three pages, its last three |
| `controller-pages`, `player-pages` | each of the six pages of the controller settings, each of the seven of the multiplayer settings |
| `variants` | the game types, a type's variants, a new one made and deleted |
| `variant-options`, `variant-types-a`, `variant-types-b` | every page of a variant's options, for the first game type and for the other six |
| `variant-every-a`, `variant-every-b` | a new variant of each of the seven types with every one of its settings changed (92 in all) |
| `saves-profiles`, `saves-variants` | all that can be done with a saved profile or variant: made with the offered name, a long one and one that is taken, renamed, changed, deleted |
| `saves-damaged` | the program started on saves of which the newest is cut in half |
| `online`, `online-settings` | the online entry with no service there: the dialog, and its other choice, which asks for the dashboard |
| `online-native`, `system-link`, `system-link-native` | the online entry with the port's own network; system link with the network down and with it up |
| `split-screen`, `lobby-settings`, `lobby-type-options` | split screen to its lobby; the lobby's map, game type and game options; the options after a change of type |
| `system-link-lobby`, `system-link-options`, `system-link-type-options` | the same for a system link lobby, with the squad's privacy |
| `split-screen-two`, `split-screen-four`, `split-screen-pick` | two and four players signing in on the sign-in screen; a second player out and in again with its saved profile |
| `player-two-pages` | the second player's own edit pages |
| `lobby-join-in`, `lobby-pick-saved`, `lobby-hand-over` | a second player signing in from the lobby itself, with a saved profile, and staying when the first one leaves |
| `idle-film` | nobody presses: the film over the title and over the main menu, to its end and ended by a button; none over the settings |
| `gamepad-unplug`, `split-screen-unplug-two` | a gamepad out and in again in the menus, for one player and for a second |

### Two and three copies in a lobby (`--part lobbies`)

| Scripts | What they play |
| --- | --- |
| `join-host`, `join-guest` | a copy finds the other's game in its list, joins its lobby and leaves it |
| `join-host-leaves`, `join-guest-stays` | the host leaves with the guest still in |
| `join-host-waits` with `join-guest-join-in`, `join-guest-pick-saved` or `join-guest-four` | a guest with a second player who signs in from the lobby, with a saved profile, or with four players |
| `join-host-squad`, `join-guest-two`, `join-guest-third` | three copies, one with two players; the host hands the lead to a guest and leaves |

### One copy, a game (`--part games`)

| Script | What it plays |
| --- | --- |
| `game-split-screen` | the pause screen and each of its pages, end game, the statistics, back to the lobby and out |
| `game-split-screen-statistics` | the last game's statistics opened again from the lobby |
| `game-split-screen-again`, `game-split-screen-type` | a second game from the same lobby; one of another type |
| `game-split-screen-two` | two players; the second quits and the game ends by itself |
| `game-split-screen-unplug` | the gamepad out and in again during the game |
| `game-team-split`, `game-team-two`, `game-team-same-side`, `game-team-four` | team games: change teams, the handicap, a team that leaves, two players on one side, four on two teams |
| `game-variant-edited` | a variant made with team changes off, and a game of it |
| `game-four-settings`, `game-four-kept` | four players, each with settings of its own, measured one by one; the same again after a new start |
| `game-three-guest` | a guest as third player who leaves and joins again; the first player quits |
| `settings-default`, `settings-changed`, `settings-kept` | a new profile measured in a level; every setting changed; the program started again on it |
| `variant-kept-a`, `variant-kept-b` | a game on each kept variant |
| `variant-vehicles`, `variant-vehicles-half` | the seven settings that need a map with vehicles; vehicles that come back in half the time |
| `end-one`, `end-two`, `end-three`, `end-four` | every way a game ends, with one to four players on one screen; each time every page of the results, the lobby and the next game |
| `rules-two` | three variants that between them turn every shared setting another way, held to the running game |
| `rules-weapons` | six choices of the weapons on the map and of those a life begins with |
| `rules-teams` | two players on one team: friendly fire on, with the wait for a betrayal, and off |
| `rules-hits` | two players and three variants: what one shot takes of the other's shields, plain, with more damage, with damage resistance |
| `rules-hill` | two players and four variants: who has points with one or two in the hill, alone or on a team; what one shot takes of who stands in it, and one from it; whether it hides |
| `rules-ball`, `rules-flag`, `rules-bomb` | two players and two variants each: the second player picks the ball, the flag or the bomb up and runs with it, and the first fires at it |
| `end-rounds` | a game that goes on until one has won two rounds, the first of them a tie; one of four rounds |
| `end-ties` | a game that ends with nobody ahead, without the setting that settles ties and with it |
| `end-pads` | three players: two gamepads out at once, one out at the results, one that stays out until the game is over |
| `rules-respawn` | four players: a team that comes back together and one that comes back in waves; no more than two at once; teams of three and one |
| `rules-juggernaut` | two players and two variants: what one shot takes from the juggernaut and at it |
| `rules-return` | a flag that lies about: a touch of its own side sends it home, or only its time does |
| `rules-vehicle` | a vehicle driven away from its place and left: when the next one comes, with the map's own time, twice of it and never |
| `rules-seats-on`, `rules-seats-off` | the setting that lets a carrier of the ball, the flag or the bomb drive |
| `rules-strikes` | three players: the points of a strike with the first type's bonus points and without, for any life and the leader's; and what a life costs that one hunter of a juggernaut takes from another |
| `rules-own-flag` | two players who have each other's flags: no point while a player's own flag is away, or one all the same |
| `rules-arming` | a bomb that is armed for a moment and let fall, touched by the other side, brought again, armed to the end and planted; two variants |
| `rules-extra-time` | a flag and a bomb held past the round's time, with extra time and without |
| `rules-markers` | one player: whether a ball, a flag and a bomb have a marker over them, with the setting at two values each |
| `rules-markers-two`, `rules-markers-ball` | two players on two sides: over which flags each of them has a marker, with all at home, one carried and one lying about; the same for a ball that nobody has or one of the two |
| `rules-types-a`, `rules-types-b` | a game of each of the other six types, held to its variant and ended by its time |

### The campaign's menus (`--part campaign`)

| Script | What it plays |
| --- | --- |
| `campaign-one` | a new campaign, its difficulty, the pause screen's five entries, save and quit, the saved game, the list of levels |
| `campaign-two` | two players: the cooperative game's sign-in, its lobby with level and difficulty, each player's pause screen, quit |
| `campaign-four` | the same with four players, which `HALO2_PORT_CAMPAIGN_PLAYERS=4` allows, up to the fourth player's way back to the last save |
| `campaign-two-saves` | what is kept of one player's campaign and of one with two players |
| `campaign-later` | a profile that has come to a later level (`--saves-given later`): its saved game, the list of levels, the level before it from its start and the save its own script makes |

### Two and three copies, a game (`--part link-games`)

| Scripts (`game-link-` before each) | What they play |
| --- | --- |
| `host`, `guest` | the guest quits; the host's game ends by itself |
| `host-ends`, `guest-stays` | the host ends the game with the guest in |
| `late-host`, `late-guest` | a guest joins a game that is already going |
| `team-host`, `team-guest` | the same in a team game, with a change of team |
| `three-host`, `three-guest`, `three-third` | three copies, two teams; the two guests' team leaves |
| `host-quits`, `guest-takes-over` | the host quits; the guest takes the session over |
| `three-quit-host`, `-guest`, `-third` | the same with two guests |
| `two-player-host`, `two-player-guest` | a guest with two players takes the session over |
| `lead-host`, `-guest`, `-third` | the lead handed to a guest, who starts the game; the host quits |
| `leader-quits-host`, `-guest`, `-third` | the same, but the leader quits |
| `lead-two-host`, `-guest`, `-third` | the leader has two players |
| `lead-on-host`, `-guest`, `-third` | a guest that leads hands the lead back, then to the third copy |
| `leader-two-quits-host`, `-guest`, `-third` | a leader with two players quits, one after the other |
| `host-two-quits`, `host-two-guest` | the same for a host |
| `again-host`, `again-guest` | two games from one lobby |
| `type-host`, `type-guest` | the second of another type |
| `back-host`, `back-guest` | a guest joins between the two games |
| `rehost-host`, `-guest`, `-third` | the host quits, the new host starts a second game, the first host joins it |

| Scripts (`end-link-` before each) | What they play |
| --- | --- |
| `rules-host`, `rules-guest` | a game to its score, one to its time, and a third in which the guest's program stops |
| `two-host`, `two-guest` | a guest with two players; the host's program stops in the second game, and the guest goes on alone |
| `lead-host`, `lead-guest` | the host leaves its lobby to a guest with two players, joins it as a guest, and leaves again at the results |
| `lobby-host`, `lobby-guest`; `results-host`, `results-guest` | the host's program stops in the lobby after a game; at the results |
| `guest-lobby-host`, `-guest`; `guest-results-host`, `-guest` | the same with the guest's |
| `three-host`, `-guest`, `-third` | three copies: the host's program stops in the game, and the two others play on and again |
| `three-lobby-host`, `-guest`, `-third`; `three-results-host`, `-guest`, `-third` | the same in the lobby after a game; at the results |

## What the game does

What the scripts rest on, as the source says it and the runs showed it on both programs.

### The screens and their ids

| Where | Screens |
| --- | --- |
| The start | 0x9 the title; 0xa choose a profile (also for a second player); 0xa7 the name keyboard, for a profile or a variant (start takes the name); 0x6 the main menu |
| The settings | 0x13 the settings; 0xc1 their profiles; 0xc2 what to do with a profile or a variant; 0x26 a profile's edit menu, with its pages below; 0x3c the game types; 0xf a type's variants; 0xb2 variant editing; 0xdd one of its six pages; 0xdf a setting's values |
| Before a lobby | 0x14 the online account; 0x1e the sign-in for one to four players; 0xd the system link games |
| A lobby | 0xe the lobby; 0x17 the squad settings; 0xce the maps; 0xcf the game types; 0xd0 a type's variants; 0xde the game options; 0x19 the squad's privacy; 0xb1 the squad leader; 0xb9 the last game's statistics |
| A game | 0xe7 the joining screen; 0xc3 the pause screen; 0xc4 the player's settings; 0xc8 the controller settings, with the buttons 0xea, the sticks 0xeb and the look speed 0x2a; 0x2d the handicap; 0xc6 change teams; 0x10 the statistics |
| Dialogs | 0x7 a choice of two; 0x8 a message with OK. A dialog has an id of its own besides, which the tables give too: 0x30 sign out (B on the main menu, or a second player's B on the sign-in), 0x23 no online service, 0x8b leave a lobby others are in, 0xaf end the game, 0x37, 0xa1 and 0xb0 quit a game, 0x98 leave after a game, 0x1c to 0x1f a gamepad is out, 0x46 and 0x47 the name is taken, 0x58 and 0x59 the name has no letters |

### Profiles and variants

- The settings' profile list has the new-profile entry first and opens on the signed-in profile. Its
  third action deletes: a built-in profile gives dialog 0x53, a signed-in one 0x57, any other asks
  (0x70). A profile made or edited in the settings becomes that gamepad's own.
- A profile's edit menu (0x26): the controller settings (0x27), the multiplayer settings (0x2f), the
  voice output (0x37), the voice mask (0x36), appearing offline (0x3a), the subtitles (0xf2). The
  controller settings: thumbsticks 0x29, buttons 0x28, look sensitivity 0x2a, look inversion 0x2b,
  auto level 0x2c, vibration 0xb7. The multiplayer settings: the model 0x34, four colours 0x32, two
  emblem pages 0x31 and 0xe9. A sets a value and closes the page; B puts the profile back as it was.
- The settings' game variants open the seven game types (0x3c), a type its variants (0xf): "new
  variant", then the saved ones, then the built-in ones. A new variant is saved at once with the
  offered name. Its editing screen (0xb2) opens six categories (0xdd), each a list of settings, each
  setting a list of values (0xdf). A lobby's game options (0xde) are a shorter list for the
  session's own variant.
- The types list's order is the engines 2, 4, 3, 7, 1, 9, 8. The numbers are the settings' own
  places in the game's table:

| Engine | Its own page | Third page | Fourth page | The lobby's options |
| --- | --- | --- | --- | --- |
| 2 | 0x1: 0x0 0x2 0xa 0xb 0xc | 0x20: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0xe: 0x1c 0x1d 0x1e | 0x17: 0x2 0xa 0x59 0x53 0x14 0x1c 0x58 0x5e 0x5a 0x4c 0x4e |
| 4 | 0x3: 0x0 0x4 0xa 0xb 0xc | 0x22: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0x10: 0x26 0x28 0x27 0x29 0x2a 0x65 | 0x19: 0x4 0x5b 0x26 0x28 0x53 0x27 0x2a 0x59 0x5e 0x6f 0x58 |
| 3 | 0x2: 0x0 0x3 0xa 0xb 0xc | 0x21: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0xf: 0x2b 0x2c 0x2d 0x66 0x64 0x2e 0x2f | 0x18: 0x3 0x5b 0x2b 0x59 0x5e 0x53 0x14 0x2f 0x2d 0x66 0x69 |
| 7 | 0x6: 0x0 0x7 0xa 0xb 0xc | 0x25: 0x18 0x19 0x1a | 0x13: 0x44 0x45 0x46 0x47 0x48 0x49 0x60 0x6c | 0x1c: 0x7 0x47 0x48 0x60 0x46 0x6c 0x45 0x49 0x59 0x5e 0x53 |
| 1 | 0x0: 0x0 0x1 0xa 0xb 0xc | 0x1f: 0x16 0x18 0x19 0x1a 0x6f | 0xd: 0x32 0x33 0x35 0x34 0x36 0x37 0x38 0x6a 0x6b 0x39 0x3a | 0x16: 0x0 0xa 0x34 0x36 0x35 0x3a 0x39 0x54 0x55 0x6f 0x4e |
| 9 | 0x8: 0x0 0x9 0xa 0xb 0xc | 0x27: 0x16 0x18 0x19 0x1a 0x6f | 0x15: 0x3b 0x43 0x3c 0x5c 0x3d 0x3f 0x61 0x40 0x41 0x6d 0x6e 0x42 | 0x1e: 0x0 0xa 0x3f 0x43 0x5c 0x61 0x42 0x54 0x55 0x6f 0x4e |
| 8 | 0x7: 0x0 0x8 0xa 0xb 0xc | 0x26: 0x16 0x18 0x19 0x1a 0x6f | 0x14: 0x4a 0x62 0x63 | 0x1d: 0x0 0x8 0x4a 0x62 0x63 0x6f 0x59 0x5e 0x53 0x15 0x58 |

- Every type shares three pages: 0x9 (0x5a 0x10 to 0x15 0x68 0x69), 0xb (vehicles: 0x4b to 0x4f 0x51
  0x52) and 0xc (weapons and equipment: 0x59 0x5e 0x58 0x53 0x57 0x56 0x54 0x55). That is 92
  settings; ten more in the table are on no page. One of them is 0xd, a team game's "no team"
  choice, so no menu can turn that on.
- A variant saved without a name of its own gets the default one, the same for every type. The game
  remembers the last variant by its name and takes the first that has it, so with several of them
  the types list opens on the first one's type. The one that is picked is the one that plays.

### More than one player

- A on the split screen sign-in (0x1e) opens that gamepad's own profile choice. In a lobby the A of
  a gamepad not signed in opens it too, without a new-profile entry. The list leaves out the
  profiles others play with and opens on the one the gamepad used last. The built-in profile is
  never left out: any number of guests can play.
- B in a lobby signs that player out while more than one is signed in; the last one's B leaves the
  lobby. A player who quits a game leaves the others in it, the first player too, and can sign in
  again in the lobby.
- A gamepad that comes out opens a dialog for its port (0x1c to 0x1f), in the menus, in a lobby and in
  the game, over that player's own pause screen too. A cannot close it while the gamepad of a
  signed-in player is out (`controller_reconnect_dialog_accepted`); with two out it names the last of
  them, and the other once that one is back. It covers the whole screen for everybody, but a
  multiplayer game goes on under it, to its end and its results.

### A game

- **The start** is a countdown of 10 s, the map copies, and the level's load. A system link level
  opens behind the joining screen (0xe7).
- **The pause screen** (0xc3) opens in the window of the player who pressed start. Its list: quit,
  the player's settings (0xc4, or 0xc8 on split screen), the handicap (0x2d, 0 to 3), change teams
  (0xc6; only when the variant has teams that players may change), squad privacy (a host on system
  link), end game (the leader only). It wraps, so end game is one up from quit. Both dialogs open on
  their second choice.
- **Quit** asks with dialog 0xb0 in a session of one player, 0xa1 on the copy that leads, 0x37 on
  every other. On a copy with two players it takes out only the one who asked.
- **A game ends by itself** when too few are left: with teams, when fewer than two teams have a
  player, once two have had one; without teams, when fewer than two players are left. The finish
  countdown is 7 s of the game's own ticks, which is 15 to 20 s at 6 to 12 frames a second. A game
  whose players were all on one team throughout is not ended by a leave.
- **The statistics** (0x10): the leader's B takes every copy still in the session back to the lobby;
  another copy's B asks (0x98) whether to leave. In the lobby, white opens the last game's
  statistics again (0xb9).
- **A second game** starts from that lobby at once, with the players, map and type as they were. The
  leader can pick another type first; a guest can join in between.

### Teams

Engines 1 and 9 always have teams, engine 7 never, the others as the variant says
(`game_variant_validate_or_reset`). Change teams is in the pause list only when the variant has teams
and lets players change them (setting 0x16). The handicap page opens on the player's own value.

Every player starts on team 0, from however many copies, until it picks another: the game balances
teams in matchmaking only, which needs the online service. The host keeps the team a player asks for
when the variant has teams, and gives each player its own when it has none.

### The host, the leader, and who takes over

A session has a host, whose machine keeps it, and a leader, whose copy may start and end the game,
take everybody back to the lobby and hand the lead on. At first they are the same copy.

- **The lead is handed on** in the lobby: the leader's B, with one player of its own and three or more
  machines in the session, opens the squad leader screen (0xb1), which lists the other copies'
  players, the last to join first. A makes that player's copy the leader, whether or not the leader
  hosts. The lead belongs to a machine, not a player. With two machines the host's B asks whether to
  leave instead (dialog 0x8b, `session_lobby_back_pressed`), and the other machine takes the lobby
  over.
- **A leader that does not host** starts and ends the game, and has dialog 0xa1; the host then has
  0x37 and no end game.
- **The leader quits a game:** the lead goes to the session's first machine. **The host quits:**
  another machine takes the session over within 3 s, and the lead stays where it was. The host picks
  the machine that reaches the most others, then the one with fewer players, then the better
  connection. The game goes on: at its own tick on the new host, and again from tick 0 on the other
  guest. The joining screen shows for 1 to 3 s and closes a guest's open pause screen.
- **One guest alone:** when the host quits, its player is the last one, and the game ends by itself.
- **A machine that vanishes** (its program ended) is missed after about 22 s, in the lobby, in a game
  and at the results alike. If it hosted, another takes the session over, which is settled some 20 s
  later, and the lobby, the results or the game goes on there. The round's clock stands still while
  nobody hosts, so that round lasts longer than its limit (10 and 23 s in two runs).
- **With two or more others left**, each of them asks to be the host, and the others follow the one
  that reaches the most machines; of those that reach as many, the one with the better line, and then
  the one that joined first (`network_session_handle_election`).
- **The first host can come back** as a guest: it finds the new host's lobby in its games list.

### Map copies and preferences

At its start the game copies six maps to its cache drives, and the first level waits for them:
minutes on a loaded machine. `--cache` keeps the copies from run to run (it sets
`HALO2_PORT_KEEP_COPIES`, or each start would copy the menu's map again). The game's preferences lie
beside them: the last game type, the last profile of each gamepad, the main menu's last choice.
`--preferences` says what a run does with them:

- `reset` (the default) deletes them, so the lobby opens on the game's own defaults; the game then
  copies its maps again;
- `frozen` gives every run the preferences the first such run found, and the copies stay. Fill the
  cache with a path that leaves the default game type and map (suite.py takes
  `game-split-screen-statistics`): a list opens on what was played last, and a path that counts on
  another row goes wrong;
- `kept` leaves them as the last run left them.

## A player's settings

Two pages of the settings hold everything a player can set: the profiles and the game variants.
(There is no page for the display or the volume.) The `settings-*` and `variant-*` paths change
them, start a level, and start the program again on the saves they left.

**A measurement** is asked for in a step's comment. Before the step with `{probe NAME}` the runner
plays that step's gamepad by itself for some twenty seconds and reads what came of it. The table
says of each setting what the profile asks, what the level showed, and yes or WRONG. What a setting
should do comes from the game's own code:

| Setting | Read by | What is measured |
| --- | --- | --- |
| look speed | `player_slot_apply_gamepad_settings`, `player_control_read_gamepad` | the view's fastest turn across and up, against the game's table of ten speeds |
| look inversion | `input_apply_layouts` | the way the view goes as the stick goes up |
| stick layout | `input_apply_layouts` | what each stick axis alone moves: ahead, aside, turn, look |
| button layout | `player_slot_apply_gamepad_settings` | which of the sixteen actions each button alone starts |
| auto level | `player_control_build_action` | whether the view goes back to level during a walk |
| vibration | `input_set_gamepad_rumble` | the two motors' speeds while the weapon fires |
| model, colours, emblem | the player's record | the player's own in the level |
| voice output | `voice_set_port_state` | what the voice keeps for the gamepad |
| subtitles | `cutscene_subtitles_are_wanted` | the answer the game's own rule gives; the game asks it in the campaign's scenes only |
| voice mask, appearing offline | `voice_apply_player_voice_mask`, `player_slot_update_friends_status` | that they are kept; what they change needs a microphone, or friends online |

With several players on one screen the measured player is the one whose gamepad makes the step, and
nobody else's view, walk or buttons may stir meanwhile. The view turns by real seconds, not by ticks.

**A variant** is read three times: `{variant begins NAME}` as its editing screen opens, `{variant
kept NAME}` as it is saved (every setting of the pages played must have another value), and
`{variant plays NAME}` in the game, where the running variant must be the saved one, value for
value.

**The places for vehicles** are watched with `{variant places NAME}`. A map says what stands at each
place and how many seconds an empty one waits. Settings 0x4c to 0x52 choose instead of the map for the
places of kinds 1 to 7 (`c_engine_equipment::choose`), and 0x4b changes the wait
(`game_engine_update_map_items`): never, half as long, twice as long. The menu lists three values, the
map's own, twice as long and never; half as long is in no menu and in none of the 39 built-in
variants, so no player can choose it. The table says for each kind whether what stands there is what
was asked for, and in the line `respawn` whether every empty place's wait is, and after how many
seconds of the game each wait ran out. A place is empty from the start where neither the map nor the
variant names a vehicle for it: when its wait runs out the game places nothing and begins the wait
again (`game_engine_create_map_item`), so there the setting shows in the seconds only. The watch lasts
until every wait has run out, 220 s at most; a wait longer than 150 s is judged by what is left of it.

**A value that no menu offers** is put in with `{variant puts SETTING-VALUE}`, both in hexadecimal:
`{variant puts 4b-2}` in the comment of the B that saves a variant writes 2 into setting 0x4b of the
variant under edit, right before that press. The game then saves, signs and plays it as any other.
One value outside its setting's range (`game_variant_validate_or_reset`), and the whole variant is
saved with the game's defaults; the tests hold every script to those ranges.

**Kept saves.** `--saves-new NAME` keeps the two drives the game saves on in `build/menus/saves/NAME`,
empty at first; `--saves NAME` starts a run on them. suite.py deletes them at the end.

## How a game ends

    python3 port/menus/suite.py 'end-*' 'rules-*' 'campaign-*'

The runner looks at the running game ten times a second and keeps, for each game that is played, its
rounds, its scores, each death with its wait and the next life, and its end. A step's comment asks
for a verdict, given before the press is made:

| In the comment | What is said |
| --- | --- |
| `{game ends WHY}` | on the results: why the game ended (`time`, `score`, `left`: too few players or teams, `menu`: the pause screen's end game), and whether its rounds, its clock, the waits and the lives went by its variant. A guest's copy shows the host's clock and counts ticks of its own, more or fewer of them as the host or it is the slower one, so there the clock is only held to have run down to 0 |
| `{game holds NAME}` | in the game: whether it shows what its variant sets; with the name of a variant the path made, whether it is that one, value for value |
| `{game dies N}` | the runner has the step's player end N of its own lives, with grenades at its feet; where one rolls away down a slope the player walks on and throws the next, and it is given up once they are gone |
| `{game kills N}` | the runner walks the step's player and the nearest other to each other, straight on and round what is in the way, and the first ends N lives of others (an open map serves best: row 9 of the maps) |
| `{game strikes N}`, `{game spites N}` | the same with strikes only, at the leader if one player leads: what the player has for those lives; one of the two players who are no juggernaut takes the other's |
| `{game spares N}` | the same with friendly fire off: N seconds of fire do a player of its own team no harm |
| `{game fires N}` | the step's player fires for N seconds or until its weapon is loaded again: what is left over goes down by that; a juggernaut's with setting 0x46 until it is loaded with nothing left over |
| `{game runs N}` | the step's player runs for N seconds; the first one asked is the measure for a juggernaut's speed after it |
| `{game hits N}` | the same until N shots have taken something of the other's shields: how much one takes, against the first time it was asked; a carrier of a flag, a bomb or a ball strikes instead of firing, and stands still while another fires at it |
| `{game stands N}` | the step's player walks into the hill and stands there for N seconds: what every player's score gains meanwhile, by who is in it, and whether this one is hidden |
| `{game drives N}` | the step's player goes to the nearest vehicle on its floor that stands at its place, walks up to it from one side after another until the game offers it the driver's seat, drives it N units away and leaves it: when the next one comes, and that the old one goes then |
| `{game boards N}` | the step's player, a carrier, does the same N times at the most: whether it comes to drive, or is kept out of the driver's and the gunner's seats, as its type's setting says |
| `{game drops N}`, `{game returns N}` | the step's player takes the flag it carries into the open, lets it fall and walks N units away; goes to its own side's flag, or the other side's bomb, where that lies, and stands at it for N seconds: when it goes home |
| `{game scores N}` | the step's player brings the other side's flag to its own goal: a point, or none in N seconds there |
| `{game primes N}`, `{game arms N}` | the step's player arms the bomb it carries at the other side's goal: for N seconds, then it lets it fall and walks off, which shows what is left of the charge; or until it is armed, planted and gone off, for N points |
| `{game extends N}` | the step's player keeps its flag or bomb N seconds past the round's time, lets it fall and walks off: when the round is over |
| `{game marks N}` | for N seconds, which flags, bombs and balls have a marker for the step's player: the game builds each marker's record on its stack as it draws it, and the runner looks for one with the thing's number. The first game of a path must have one, else "none" proves nothing |
| `{game takes N}` | the step's player goes to the nearest flag, bomb or ball it may take, by a way that led a player of this run there or back if one is known, picks it up and keeps it for N seconds: whether it is hidden as its type's setting says; `{game runs N}` and another player's `{game hits N}` after it are held to the carrier's own settings |
| `{game near N}`, `{game near over}`, `{game round N}` | nothing: the step waits until the round has N seconds left, until the game is over, or until its round N goes on |
| `{game places NAME}` | on the results: whether the players' places are those of the game's own order |
| `{session N}`, `{session N host}`, `{session N guest}` | the step waits until the session has N machines, and this copy is its host, or a guest; the table has the seconds |
| `{page N}` | the results show their page N |
| `{film comes}`, `{film ends BUTTON}`, `{film stays away}` | the runner leaves the film alone that the game opens when nobody presses: whether it opens after the game's own wait, with the music over; that it runs to its last picture, or ends at one press of the step's gamepad; that the music comes back and the screen behind it is as it was. `stays away`: that none comes over this screen in that time |
| `{campaign WHAT}` | `plays N`: a level runs at difficulty N; `subtitles`: a scene's spoken lines are drawn, or not, as the profiles say; `skips`: A leaves the opening scene out, and the level goes back to where it was as the scene began, or another level runs; `saved`: the step waits until five seconds after the last save the level made by itself; `checkpoint`: the runner walks through the level, by another way after a fall, until the level makes one; `reverted`, `restarted`, `resumed`: the level stands where the pause screen's entry or the main menu's saved game must put it |

What `{game holds NAME}` reads, and what the game's code asks for:

| Setting | Asked by | What is read |
| --- | --- | --- |
| teams 0x5b, lives 0x10, time 0xa | the type, `game_engine_update_round_clock` | the players' teams, the lives left, the round's clock against the level's ticks |
| respawn time 0x11 0x12, with the team 0x19 | `game_engine_player_death`, `player_join_team_respawn` | each death's wait: with teams the one of the first of the side that is to come back, or the round's next whole number of waits, or its own |
| most active players 0x5a, even sides 0x6f | `player_respawn_is_queued`, `player_respawn_is_balance_limited`, `game_engine_update_player_respawn` | how many of a side play at once: so many, of each side with teams; no more than the smallest side has, and two at least. Whoever died first comes in first, and its wait runs only while there is a place for it |
| shields 0x13 and the handicap | `game_engine_get_maximum_shield` | each player's shields as its life begins: 1, none or 3 of them, times 1, 0.75, 0.5 or 0.25 |
| motion sensor 0x14 | `game_engine_player_has_motion_sensor` | what each player's display is told to show |
| camouflage 0x15 | the types' `player_has_bonus` | how far each player is hidden |
| starting weapons 0x59 0x5e, grenades 0x58 | `multiplayer_weapon_from_setting`, `unit_give_starting_weapons` | what each player carries |
| weapons on the map 0x53, their wait 0x57 | `game_engine_apply_weapon_set`, `game_engine_update_map_items` | what stands at each of the map's places, against the source's own table of 18 choices |
| grenades, overshields, camouflage on the map 0x56 0x54 0x55 | `game_engine_filter_item_by_options` | whether the places that name one of them are full or empty (what else a place names always stands) |
| team scoring 0x17 | `game_engine_add_team_score` | each team's score against its players': the sum, the least or the most of them |
| the first type's points for a death 0x1d 0x1e, bonus points 0x1c; a juggernaut's 0x44 | the types' `on_player_kill` | the score of a player that ended its own lives; the points of a strike (one, one more for the strike, one more for the leader's life); a point less for a life among those who are no juggernaut |
| reset the map 0xb | `game_engine_clear_map_for_round` | whether the things at the map's places are the same ones after a round as before it |
| damage 0x68, damage resistance 0x69 | `game_engine_damage_scale_between_players` | what one shot takes of the other's shields: 1.5 times as much, half as much |
| ties 0xc | `scoreboard_get_player_rank`, by the criteria of `score_criteria` | the players' places on the results: equal points share one, and with the setting the lives taken and lost settle it |
| a carrier's speed 0x2d 0x37 0x40 | the types' `get_player_speed_multiplier` | how far it runs in a third of a second: 0.75, 1 or 1.25 times what the run's first player does |
| a carrier's camouflage 0x64 0x6b 0x6e, resistance 0x66 0x6a 0x6d | the types' `player_has_bonus`, asked by `game_engine_update_player_camouflage` and `game_engine_damage_scale_between_players` | how far it is hidden; what one shot takes of its shields: half as much |
| the harm a carrier does 0x2c 0x38 0x41 | the types' `player_has_bonus`, asked by `game_engine_damage_scale_between_players` | what one of its strikes takes of the other's shields: 1.5 times as much at 0 |
| points in the hill 0x26 0x27 | `hill_update_scores` | a point a second for who stands in it: none with 0x26 while two sides do; on a team one player at a time has it, or each with 0x27 |
| who stands in the hill: harm 0x29, resistance 0x2a, camouflage 0x65; a juggernaut's harm 0x45, resistance 0x6c | the types' `player_has_bonus` | what one of its shots takes (1.5 times as much), and one at it (half); how far it is hidden |
| a flag's way home 0x34 0x36, a bomb's 0x5c 0x3d | the types' `on_player_at_objective`, `ctf_objective_update` | whether a touch of the flag's own side, or of the side the bomb is not of, sends it home; the seconds it lies until it goes by itself |
| a point with one's own flag away 0x35 | the types' `update_player` | whether a carrier at its own goal has one |
| a bomb's arming 0x3f, its charge 0x61 | the types' `update_player`, `on_objective_dropped` | how long a carrier stands at the goal until it is armed; what is left of the charge once it falls |
| extra time 0x33 0x3c | the types' `get_round_ticks_remaining`, `ctf_update_overtime_eligibility` | whether the round goes on past its time while somebody has a flag or a bomb, or stands near one to take, and ends five seconds after that |
| markers 0x2f 0x3a 0x43 | the types' `draw_player_hud` | whether a marker is drawn over a ball, a flag or a bomb |
| a carrier that drives 0x2e 0x39 0x42 | `weapon_prevents_driver_seat`, `weapon_prevents_gunner_seat` | which seats it gets into, and that it still has what it carries |
| balls 0x2b; flags 0x32; bombs 0x3b | `game_engine_find_objective_entry`, `ctf_slot_is_active` | how many are in the level, and whose: each side's, one side's or nobody's |
| a juggernaut's speed 0x60 and ammunition 0x46 | the type's `get_player_speed_multiplier`, `game_engine_player_has_infinite_ammunition` | how far it runs in a third of a second; what its weapon has left over once it is loaded again, and that one with 0x46 is loaded with nothing left over |
| hills 0x28; territories 0x4a 0x62 0x63; a juggernaut's own 0x47 0x48 0x49 | each type's own code | the hill's time and how long each hill stood; the territories' counts; the juggernaut's shields, camouflage and motion sensor |

- **The results** (0x10) have six pages in a ring; the first, the teams', only in a game with teams.
- **Rounds** (setting 0x0): one, two, four or six, or as many as it takes until a side has won two,
  three or four of them, 31 at most (`game_engine_win_round`). A round that ends with nobody ahead is
  nobody's (`game_engine_get_sole_leader`).
- **Ties.** Players with the same points share a place, unless setting 0xc is on (above).
- **The campaign.** The main menu's first entry opens 0xda. Without a saved game it lists a new
  campaign and the cooperative game, with one the saved game first. A new campaign goes through the
  list of levels (0xb, only those reached so far) and the difficulty (0xc, which opens on the one
  chosen there last, whatever the saved game's is) to the level. The cooperative game goes through the
  sign-in (0x1e) to a lobby whose squad settings are the level, the difficulty and the way back to a
  multiplayer lobby. The pause screen (0x12) has five entries: resume, back to the last save, restart,
  the settings, save and quit; the third and the last ask first. The game's ticks stand still under
  it. A level keeps its first save at a place its script names; until then "back to the last save"
  begins the level again (`game_state_restore_last_save`), and "save and quit" keeps the moment the
  pause was asked for (`game_state_save_to_profile`), from which the saved game goes on. Its way out
  leads to the main menu, and to the title after a cooperative game (`main_perform_quit` gives the
  menus another reason then).
- **A cooperative game is never saved** (`main_perform_quit`, `game_state_save_to_profile`): the pause
  screen's last entry is quit, its dialog says that the level's progress is lost, and the saved game
  of the player who started it stays the one it was.

## The player's saves

The port keeps each profile and each variant in a folder of its own on the saves' drive: a file with
the save's name, which makes the folder a save, and the game's file, which ends in a signature over
the rest. The game lists every save that has a name and takes only one whose signature is right.

    python3 port/menus/suite.py 'saves-*'

A program can end in the middle of a save. `disk_test_library.c` goes into a run of the Linux
program, notes every step on the saves' drive, and can keep the state before each, end the program
at one, or make the disk full from one on; `saves.py` then says which saves are whole and which
steps lose one. It prints a letter for each save, never its name. Of the files a runtime may keep
beside a save it takes `NAME.port-whole` as the save, passes over `NAME.port-new-NUMBER` and
`port~saves.room`, and counts a save whose name was put away for another (`savename.old-FOLDER`)
until that other one is whole.

    python3 port/menus/saves.py library          # builds the library and says how to use it
    python3 port/menus/saves.py steps KEEP LOG   # every step, and what a program ended before it leaves
    python3 port/menus/saves.py judge FOLDER     # the saves of a folder
    python3 port/menus/saves.py watch FOLDER PID # the same while the Windows program PID runs
    python3 port/menus/saves.py many FROM TO 4096    # a folder with so many copies of FROM's first save
    python3 port/menus/saves.py harm FROM TO cut    # a copy whose newest save is damaged (the kinds of --saves-harm)

The game renames a save by making a new one, deleting the old one and only then writing the new
one's file, and it edits one by writing over its file, the signature last. On the console a program
that ends in those few milliseconds loses that save. The port's runtime keeps the old one until the
new one is whole (`port/runtime/README.md`, "Saved games"): none of the 565 steps these paths make on
the saves' drive loses a save to a program that ends there.

| Case | What the player sees | The saves |
| --- | --- | --- |
| 4,096 saves, the most the game allows | the list has them all; one more opens dialog 0x4a (a profile) or 0x4b (a variant) | whole |
| a name of 17 letters | 16 are taken | whole |
| a name with no letters, or one that is taken | refused | whole |
| names in letters outside English | listed, sign in, edited, renamed; the English game shows Japanese and Cyrillic letters as boxes | whole |
| the folder is read-only | a new profile ends in dialog 0xc; a rename and an edit change nothing and say nothing | whole |
| the disk is full at the start | start opens dialog 0x20: its first choice asks for the dashboard and ends the program, its second plays without room | whole |
| the disk fills up during a rename | nothing: the save keeps its old name; asked again, dialog 0x4e (no room) opens instead of the keyboard; an edit is still kept | whole |
| a file cut in half, emptied, all zeros or with one wrong bit | listed; picking it opens dialog 0x77 (a profile) or 0x79 (a variant), whose first choice deletes it | the others whole |
| the file gone, the name left | not in the sign-in list | the others whole |

## From a press to its screen

    python3 port/menus/run.py lobby-settings --ready 90 --pace 0.15 --times

The seconds from a press to its picture depend on what else the machine does. `--times` counts what
goes by in between: the frames the game draws until the new screen stands still, how many of them
come before the game reads the press, in how many a screen moves, the processor time of a frame, and
where the frames' time goes (the device's own times of each frame). The table sums all presses up
and has a line for each of the ten slowest; `NAME.frames.tsv` and `NAME.parts.tsv` beside it have
every frame. A press counts from the moment the runner makes it, on both programs.

What it shows:

- **The game's own part is a fixed time.** One screen goes and the next one comes, 250 or 320 ms
  each (some only come, or only go), by the menus' clock and not by frames. A press is read at the
  next frame, and the screen it asks for opens in the update after it. So a change of screen takes
  0.3 to 0.7 s however fast the machine is.
- **No press waits for the disk.** The game's code, its waits for files included, is 4 to 6 % of the
  time. The files a run reads meanwhile are the maps the game copies in the background.
- **The rest is the software renderer.** A frame of the menus takes 260 to 290 ms of processor time,
  nearly all of it on the renderer's threads: the game's own thread has 6 to 15 ms of it. The game
  waits for the renderer for two thirds to four fifths of the time, and decodes the new screen's
  textures itself for 12 to 17 % of it, also those of a screen it had drawn before
  (`port_vk_texture_filled` in port/graphics). A graphics card would take the wait away and not the
  decoding; no path has been played on one.
- **Linux and Windows are alike**, and the seconds follow the machine's load. On a quiet one the 60
  presses that open another screen take 0.8 s at the median, 0.5 s of it the animation itself; the
  others, a move in a list for one, 0.1 s:

| Program | Presses | Frames, median | Processor time of a frame, median | Seconds, median | The machine's load |
| --- | --- | --- | --- | --- | --- |
| Linux, a quiet machine | 84 | 10 | 260 ms | 0.68 | 11 to 24 |
| Windows, a quiet machine | 84 | 9 | 278 ms | 0.68 | 12 to 35 |
| Linux, a busy one | 84 | 6 | 287 ms | 1.22 | 88 to 142 |
| Windows, a busy one | 84 | 6 | 290 ms | 1.76 | 78 to 140 |

(`controller-pages`, `profile-pages` and `lobby-settings` on 32 processors that others use too, four
threads for the renderer, one run at a time.)

## The screens no path opens

The source gives 77 screen ids a name; the scripts name 55 of them (test.py holds the list below to
that). Of the rest:

- 0x5 is the empty screen behind every menu; 0xb6, 0xcc, 0xd1, 0xe7 and 0xee come and go by themselves
  (a task; the games list's search; a saved game that loads; the joining screen; an edited save's
  progress) and are in the tables;
- those that need a user signed in to the online service, which the port answers as unreachable:
  0x15, 0x1b, 0x1f, 0x22, 0x24, 0xba, 0xc0, 0xd2, 0xd3, 0xd7, 0xd8, 0xd9, 0xe6, 0xec;
- two that nothing in this build opens: 0xcb, the legal notice (its flag is only ever cleared), and
  0x11, the maps from the second kind of variant list
  (`variant_game_engine_type_screen_load_with_maps` has no caller).

## What is not done

- No path has been played on a real gamepad, on a screen, or with more than three copies in one set.
- No path notices a wrong text or picture: `--look` keeps them, and `pictures.py` says where two runs differ.
- The voice mask and appearing offline are checked as kept, not by what they change.
- A full disk has been tried on the Linux program only.
- The marker over a bomb has been looked for with one player only: not what a player sees of one that
  somebody of another side carries.
- The menus do not offer the variants of the engines 5 and 6, which the game's tables have.

## The checks

    python3 port/menus/test.py -k ready     # the checks with "ready" in their name; all without -k (-j N: N at a time)

They need Python 3 and clang (a check that needs a 32-bit build is skipped where clang makes none)
and no game data: every data setting is cleared first, and small programs that lay their memory out
like the game stand in for it. They hold, among other things:

- **the scripts** to the rules under "Writing a path", every row they name to the list the source
  makes, every group to the order its steps need, and every screen the source names to a path or to
  the list above;
- **the readings** to the source: each offset under the console's layout, the rules of teams, leader
  and countdown, and each value out of a stand-in's memory. A new check looks for its rule by numbers,
  not by names, so that it stands when a number or a field gets a name and fails when the rule changes:
  `source_in_numbers` writes out enumerators and macros, and `place_read` and `bit_place`
  (`tests/common.py`) tell where a field or a bit is, whatever it is called;
- **the runner**: ten runs side by side of which only the good one is called good; presses that
  wait; the guard's stops; no game left running after an error or by a harness that will not stop;
  the commands for both programs;
- **the measurements**: a stand-in level where one setting at a time does something else, which must
  be caught; every step of a save;
- **the films**: made-up starts in the console's order and in wrong ones, each of which is named;
- **the set**: every script in a group with the partners its settings name, never more than three
  copies, no two runs on one tag or cache, a stopped set that goes on; free network ports for each call;
- **the pictures**: a missing, a cut and a moved line are different, a moving backdrop is not.
