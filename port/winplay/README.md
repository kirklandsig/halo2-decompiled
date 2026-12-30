# Playing the Windows image (`port/winplay/`)

Use this folder to test the port's Windows program under Wine on Linux, with no window or audible sound.
A program called the harness plays through the menus and campaign with a scripted gamepad.
It reports how far the game got and why it stopped. You can compare runs with the two Windows C libraries,
`msvcrt` and `ucrtbase`, or compare a Windows run with a Linux run from `port/play`.

It drives the program through its settings and its gamepad only. It adds no code to the port, changes no game file and
writes nothing into the game's memory. What it needs to know (where the player stands, what a script waits for, which
door is shut) it reads from the running process.

**All runs here are under Wine. None has been made on a real Windows PC.** A person on Windows needs nothing of this
folder. [Play it](../../README.md#play-it) lists the Windows download, and [A folder for a
player](../link/docs/player_folder.md) says what is in it and how to build one.

## Running it

On Linux install the [Windows build tools](../docs/building.md#the-tools) and Wine with support for 32-bit
programs. On Debian or Ubuntu with i386 enabled, `sudo apt install wine wine32:i386` installs Wine.
The harness makes its own Wine prefix.

Run the examples from the checkout's root. For the menu runs replace `DATA` with the path of the folder
containing `maps` and `FILE` with the path of your `default.xbe`. The port reads the physics library's
start-up values from that file. It only reads your copy of the game.

    # start-up and the frame loop only, with no data
    python3 port/winplay/run.py --no-data --seconds 20

    # through the menus to the first level, a frame kept every 10 s
    python3 port/winplay/run.py --script campaign --script-hold 8 --seconds 450 --every 10 \
        --data DATA --xbe FILE --name first

    # the same with each C library in turn, then their frames compared
    python3 port/winplay/run.py --library both --script campaign --script-hold 8 --seconds 450 --every 10 \
        --data DATA --xbe FILE --name both

    # the commands and settings, with no run
    python3 port/winplay/run.py --script campaign --dry-run

The dry run prints the build and run commands and settings. For a run through the menus, check
`the title screen` in the report. If the opening film takes the first press, use a copy without
the films or add `--script-delay SECONDS` to move every press that many seconds later.
[Presses](docs/player_rules.md#presses) explains the automatic delay and retries.

After a run look for `run.py: report in` and read the `reached` and `stopped` lines in
`build/winplay/NAME/report.txt`. `still going at the time limit` means the game was still
running when the time set by `--seconds` was up. The default name is
`play`. The two-library example writes `both-msvcrt` and `both-ucrtbase`, with `compare.txt` in the first folder.
Use a new name to keep an earlier run's frames and logs. After changing the source, add `--rebuild`. Otherwise
the harness can reuse an image made with the same build options.

The menu script starts the campaign. It supplies no controls for playing a level.
[Running it](docs/running.md) has the command for the whole campaign, runs from a save,
games of a few people, the campaign by `port/play`'s driver, and every option.

## How it plays

1. **The menus** go by a timed script of `port/play`. For `--script campaign` the harness uses
   `campaign-timed.txt` because `campaign.txt` waits for screens instead of giving times.
2. **The first level** is a scene that ends by itself. In the second the harness answers the look tests,
   uses a control and takes a lift. Each part of the harness that plays through a test or a wait is an
   *answer*. The answers need `--pad follow` so they can add presses to the script as the game runs.
3. **From the third level on** one answer plays every level. It reads which *trigger volume* the level's
   scripts are waiting for the player to enter. It leads the player's character, the *unit*, into that box.
   It can follow a route written in a *way file*, plan one over the level's floors or search for one.
4. **On the way it fights,** backs off when its shield is low, fetches weapons, waits at doors and goes back to a
   checkpoint when it is stuck.

[The rules the harness plays by](docs/player_rules.md) gives the options for each answer and
the rules for choosing a move. [Way files](docs/way_files.md) explains how to write and check a route.

## The files

The commands are `run.py`, `games.py`, `driven.py`, `test.py` and `plan.py`. `__init__.py` marks the Python package.

| Files | What they are for |
| --- | --- |
| `run.py`; `options.py`, `dry_run.py`, `session.py` | the harness: builds the Windows image or takes one that is there, runs it under Wine, plays it, and writes a report. Its options and which of them go together, a run's commands without the run, and one run from its files to its report |
| `image.py`, `wine.py`, `drives.py`, `paths.py` | the link and what an image says of itself; Wine's prefix and the program's environment; the folders it sees as drives, and the saves; where everything lies |
| `memory.py`, `watched.py`, `elf.py`, `room.py`, `script_threads.py`, `carriers.py` | what is read of the running program: values by their names in the source, the room left for its addresses, the level's scripts, the objects that carry a box or a floor |
| `faults.py`, `fault_places.py`, `fault_record.py`, `files_opened.py` | why a run stopped: the program's own account of a crash, the host's record of a signal, the files the program asked for |
| `pad_scripts.py`, `pad_notes.py`, `title_times.py`, `follow_pad.py` | the gamepad: the script a run reads and when it begins, what the program says of each step, and the lines added to it while the run goes |
| `player/` | the player: the look tests and the first two levels (`view.py`, `look_tests.py`, `spiral.py`, `device.py`, `volume.py`), and every level after them (`level.py`, put together from a file for each thing it does: what is waited for, ways and walking, fights, doors, switches, flights) |
| `plan.py`, `planning/` | ways through a level over its collision mesh, in a process beside the harness; `--check` [tries a way file](docs/way_files.md) with no game running |
| `report.py`, `report_words.py`, `player_report.py`, `level_report.py`, `run_summary.py`, `frame_compare.py` | the report, and two runs compared |
| `geometry.py` | the few sums on places and angles that all of these share |
| `games.py` | games of a few people, one screen split for two or a program for each player over a network, each played to its own end: from the pause screen, by the score, by the time |
| `driven.py`, `driver_rules/` | the same image played by port/play's driver, and what the program holds of memory and handles written down as it goes; the rules that the driver gets here on top of its own |
| `test.py`, `tests/` | the checks: no game data, no Windows image and no Wine needed |
| `scripts/walk.txt`, `scripts/look-walk.txt` | a second gamepad script for `--then`: sticks only, a round of 60 s and one of 20 s |
| `ways/level-way.txt`, `level-04.txt`, `level-05.txt`, `level-06.txt`, `level-07.txt`, `level-15.txt` | Routes for campaign levels 3 to 7 and 15. The player identifies them by their trigger volume counts of 52, 132, 117, 123, 130 and 81 respectively. |

It reads other folders of the port and never changes them: `port/link.py` builds the image and reads its running
program; `port/play` has the gamepad scripts for the menus, the script reader, the frame keeper, the copying of saves,
the letters maps are called by, the game's rule for the look stick and the driver of `driven.py`;
`port/online/menu_fight.py` has the classes that read a level's mesh and the players of `games.py`,
`port/online/menu_run.py` its walk through the menus, and `port/menus/run.py` the readers of the lists.
Reports give each new map the next free letter when they first need it. The key is shared with `port/play`
in `build/play/map-letters.tsv`. The same letter can mean different things in two checkouts.

## What the player reaches

On easy `port/play`'s driver, with the extra rules here, has finished every level of the campaign, the twelfth in three
parts. `run.py` has finished the first six and reached part of the seventh and part of the last.
[Level by level](docs/reached.md) gives the results for both players, what help was given and where they get stuck.

## What is surprising here

- **A save is the game's newest checkpoint,** not the place the unit stands at. A save too early can cost a won room.
- **A route planned over the level's floors misses moving objects.** The harness reads the state of doors,
  lifts, ships and loose crates separately.
- **An end by signal 11** needs a look at the report. If the runtime first printed `still running after`,
  the report says the game reached its time limit and gives the signal that ended the process. The time
  alone does not tell you why it ended.

## Tests

    python3 port/winplay/test.py                  # all, four at once; -j 8 for eight
    python3 port/winplay/test.py -k level_door    # one, or a few, by a part of the name

Each check has a line with `PASS`, `SKIP` or `FAIL`, and the last line counts them. The command fails when one did, or
when `-k` found no check of that name.

The checks need no game data, Windows image or Wine. One binds a local UDP socket without a peer. Every `HALO2_PORT_` setting is
cleared first. They keep real time, since the harness does. `tests/` has a file for each part of the harness,
`support.py` what they share, `stage.py` the stand-in for the link and for Wine, and `worlds.py`, `level_worlds.py`
and `fight_worlds.py` the small levels that the player is let loose in, each with the thing its rule is about. For the
checks of `driver_rules/`, `arms_worlds.py` and `rule_worlds.py` have stand-ins for `port/play`'s driver, and
`own_driver.py` has that driver itself with the rules before it. Some checks play a world twice.
The player must succeed with the rule and fail without it.

They cannot show that a way file's places are right in the real level, that a real enemy does what a stand-in does, or
anything about Wine itself. Those come from the runs.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Running it](docs/running.md) | the whole campaign, a run's files, saves, watches; [Games of a few people](docs/running.md#games-of-a-few-people), [The campaign by port/play's driver](docs/running.md#the-campaign-by-portplays-driver), [What a run is](docs/running.md#what-a-run-is), [Saves](docs/running.md#saves), [Reading the game's own values](docs/running.md#reading-the-games-own-values), [Every setting](docs/running.md#every-setting) |
| [The rules the harness plays by](docs/player_rules.md) | [Presses](docs/player_rules.md#presses), [The first two levels](docs/player_rules.md#the-first-two-levels), [What a level waits for (`--answer-level`)](docs/player_rules.md#what-a-level-waits-for---answer-level), [Going there](docs/player_rules.md#going-there), [Fights](docs/player_rules.md#fights) |
| [Way files](docs/way_files.md) | each line of a file, how to check one, ways asked for in a run |
| [What the player reaches](docs/reached.md) | the campaign, two to four players, films, sound; [Open places](docs/reached.md#open-places), [Never tried](docs/reached.md#never-tried) |
