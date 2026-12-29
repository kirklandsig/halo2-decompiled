# Playing the Windows image (`port/winplay/`)

This folder runs the port's Windows program under Wine on a Linux machine, with no window and no sound, and plays it:
from start-up through the menus and on through the campaign, by a scripted gamepad that a harness steers from outside.
It shows that the Windows program goes as far as the Linux one does, with either C library, and where and why it stops
when it does not.

It drives the program through its settings and its gamepad only. It adds no code to the port, changes no game file and
writes nothing into the game's memory. What it needs to know (where the player stands, what a script waits for, which
door is shut) it reads from the running process.

**All runs here are under Wine. None has been made on a real Windows PC.** A person on Windows needs nothing of this
folder. [Play it](../../README.md#play-it) lists the Windows download, and [A folder for a
player](../link/docs/player_folder.md) says what is in it and how to build one.

## Running it

On Linux install the [Windows build tools](../docs/building.md#the-tools) and Wine with support for 32-bit
programs. The harness uses its own Wine prefix. The runs through the menus also need your copy of the game.
Run these commands from the checkout's root.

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

`DATA` is the folder containing `maps`. `FILE` is your copy of `default.xbe`, needed for the physics library's
start-up values. Both are only read. If the opening film takes the first press, use a copy without the films or
set `--script-delay` long enough for the film to finish.

Look for `run.py: report in` and read the `stopped` line in `build/winplay/NAME/report.txt`. The default name is
`play`. The two-library example writes `both-msvcrt` and `both-ucrtbase`, with `compare.txt` in the first folder.
Use a new name to keep an earlier run's frames and logs. After changing the source, add `--rebuild`. Otherwise
the harness can reuse an image made with the same build options.

The menu script stops at the first level. [Running it](docs/running.md) has the command for the whole campaign, runs
from a save, games of a few people, the campaign by `port/play`'s driver, and every option.

## How it plays

1. **The menus** go by a timed script of `port/play`. For `--script campaign` the harness uses
   `campaign-timed.txt` because `campaign.txt` waits for screens instead of giving times.
2. **The first two levels** have an answer for each thing they ask: the look tests, the control, the lift.
3. **From the third level on** one answer plays every level. It reads which trigger volume the level's scripts wait for
   and takes the unit there, by a way from a *way file*, by one planned over the level's floors, or by a search.
4. **On the way it fights,** backs off when its shield is low, fetches weapons, waits at doors and goes back to a
   checkpoint when it is stuck.

[The rules the harness plays by](docs/player_rules.md) has the numbers of each, and [Way files](docs/way_files.md) the
format.

## The files

The commands are `run.py`, `games.py`, `driven.py`, `test.py` and `plan.py`. The other files are parts of them.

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
| `ways/level-way.txt`, `-2`, `-3`, `-4`, `-5`, `-12` | the ways the player is led by on the campaign's third to seventh level and on its last. A level is known by its count of trigger volumes: 52, 132, 117, 123, 130 and 81 |

It reads other folders of the port and never changes them: `port/link.py` builds the image and reads its running
program; `port/play` has the gamepad scripts for the menus, the script reader, the frame keeper, the copying of saves,
the letters maps are called by, the game's rule for the look stick and the driver of `driven.py`;
`port/online/menu_fight.py` has the classes that read a level's mesh and the players of `games.py`,
`port/online/menu_run.py` its walk through the menus, and `port/menus/run.py` the readers of the lists.
Reports give each new map the next free letter when they first need it. The key is shared with `port/play`
in `build/play/map-letters.tsv`. The same letter can mean different things in two checkouts.

## What the player reaches

On easy `port/play`'s driver, with the extra rules here, has finished every level of the campaign, the twelfth in three
parts. `run.py` has finished the first six and most of the seventh. [Level by level](docs/reached.md) gives the results
for both players, what help was given and where they get stuck.

## What is surprising here

- **A save is the game's newest checkpoint,** not the place the unit stands at. A save too early can cost a won room.
- **Doors are machines and no part of a level's floors,** and so are lifts, ships and loose crates. A planned way does
  not know them; the harness reads their state.
- **An end by signal 11** needs a look at the report. If the runtime first printed `still running after`,
  the report says the game reached its time limit and gives the signal that ended the process. The time
  alone does not tell you why it ended.

## Tests

    python3 port/winplay/test.py                  # all, four at once; -j 8 for eight
    python3 port/winplay/test.py -k level_door    # one, or a few, by a part of the name

Each check has a line with `PASS`, `SKIP` or `FAIL`, and the last line counts them. The command fails when one did, or
when `-k` found no check of that name.

The checks need no game data, no Windows image, no Wine and no network. Every `HALO2_PORT_` setting of yours is
cleared first. They keep real time, since the harness does. `tests/` has a file for each part of the harness,
`support.py` what they share, `stage.py` the stand-in for the link and for Wine, and `worlds.py`, `level_worlds.py`
and `fight_worlds.py` the small levels that the player is let loose in, each with the thing its rule is about. For the
checks of `driver_rules/`, `arms_worlds.py` and `rule_worlds.py` have stand-ins for `port/play`'s driver, and
`own_driver.py` has that driver itself with the rules before it. Most
checks play a world once with the rule and once without it, and the second has to fail.

They cannot show that a way file's places are right in the real level, that a real enemy does what a stand-in does, or
anything about Wine itself. Those come from the runs.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Running it](docs/running.md) | the whole campaign, a run's files, saves, watches; [Games of a few people](docs/running.md#games-of-a-few-people), [The campaign by port/play's driver](docs/running.md#the-campaign-by-portplays-driver), [What a run is](docs/running.md#what-a-run-is), [Saves](docs/running.md#saves), [Reading the game's own values](docs/running.md#reading-the-games-own-values), [Every setting](docs/running.md#every-setting) |
| [The rules the harness plays by](docs/player_rules.md) | [Presses](docs/player_rules.md#presses), [The first two levels](docs/player_rules.md#the-first-two-levels), [What a level waits for (`--answer-level`)](docs/player_rules.md#what-a-level-waits-for---answer-level), [Going there](docs/player_rules.md#going-there), [Fights](docs/player_rules.md#fights) |
| [Way files](docs/way_files.md) | each line of a file, how to check one, ways asked for in a run |
| [What the player reaches](docs/reached.md) | the campaign, two to four players, films, sound; [Open places](docs/reached.md#open-places), [Never tried](docs/reached.md#never-tried) |
