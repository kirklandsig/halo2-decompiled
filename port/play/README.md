# Playing the port (`port/play/`)

This folder plays the port the way a player would: from start-up through the menus into the campaign, level by level. It
works from outside. It starts the port through `port/link.py`, presses the buttons of a scripted gamepad, reads the
running game's memory, and writes down what happened. It adds no code to the port and changes no game file.

There are three layers, and each can be used without the next:

1. **The harness** (`run.py`) builds the port, runs it on the player's own
   copy of the game's data for a set time, keeps the frames asked for and
   writes a report.
2. **The scripts** (`scripts/`) are gamepad scripts: which button at which
   moment. They are enough for the menus and for what happens at a set time.
3. **The driver** (`drive.py`) looks at the running game several times a
   second and decides what to press next. It walks, fights, rides and waits
   its way through the levels. A fixed script cannot do that, since no two
   runs go at the same pace.

## Running it

From the root of the repository, with Python 3 and clang:

    # the menus and the first level's opening, a picture every 10 s
    python3 port/play/run.py --script campaign --seconds 480 --every 10 --png \
        --data FOLDER --xbe FILE --no-trace --name first

    # the campaign played by the driver, on easy, from start-up
    python3 port/play/run.py --script tutorial --drive --difficulty easy \
        --seconds 7200 --no-trace --data FOLDER --xbe FILE --cache camp --name walk \
        --env HALO2_PORT_DRAW_FRAMES=10s --env MESA_SHADER_CACHE_DIR=/some/folder

    python3 port/play/run.py --script main-menu --seconds 0 --no-trace --name demo   # until Ctrl-C
    python3 port/play/run.py --no-data --seconds 20      # start-up and the frame loop, no data
    python3 port/play/run.py --script campaign --dry-run # the command and settings, no run
    python3 port/play/run.py --clean                     # delete what runs kept of the data
    python3 port/play/test.py                            # the checks

**What the player has to bring.** `FOLDER` holds the player's own copy of the disc's
`maps` folder; it is only read. `FILE` is the player's own executable of the game: the
physics library takes start-up values from it ([more](../library/README.md#physics-start-up)), and without them
every level stops in its first tick. `run.py` never opens that file, and nothing it writes
names it or holds a value from it: the report says "(the player's executable)", and the
raw register and stack words that `link.py` writes at a fault are taken out of the logs.

**What a run leaves.** All of it is under `build/`, which git ignores: `build/play/NAME/`
has the report, the logs and the kept frames, and `build/port/TAG/` has the build. Frames,
saves and cache drives come from the player's data. Look at them, describe them in words,
and delete them with `--clean`.

**No window opens.** The graphics device draws off screen, and `run.py` takes the display
settings out of the run's environment. `--keep-display` leaves them in for a run someone
wants to watch.

**Ending a run early.** Ctrl-C or SIGTERM on `run.py` stops the game and `link.py` with
it, deletes the scratch root and writes no report. To end a run early and still get its
report and saves, interrupt `link.py` instead (`kill -INT` on `run.py`'s child).

## The files

| File | What it is for |
| --- | --- |
| `run.py` | the harness: one command, one run, one report |
| `harness/` | its parts: the options (`arguments.py`), a gamepad script and the run's copy of it (`pad_script.py`, `script_copy.py`), the folders and their locks (`folders.py`), the run itself (`launch.py`), what came of it (`outcome.py`, `frame_time.py`, `report.py`), the frames (`pictures.py`), the maps' letters (`map_letters.py`), the network's ports (`network.py`) |
| `drive.py` | the driver beside a run (`run.py --drive`): the class `Driver`, put together from its parts |
| `driver/` | those parts, by subject ([The driver's files](docs/driver.md#the-drivers-files)) |
| `driver/levels/` | what one level alone needs: its goals, ways, weapons and waits |
| `planner/` | ways over a level's floors, planned while the game runs by a process of its own (`serve.py`, begun by `client.py`) from the player's map file: the file read in place (`map_file.py`), its floors on a grid (`floors.py`), the cheapest way over them (`search.py`) |
| `ways.py` | the same by hand, before a run has been there |
| `test.py`, `tests/` | the checks; they need no game data |
| `scripts/title.txt` | start-up to the title screen and the profile choice: a short check of data and first press |
| `scripts/main-menu.txt` | start-up to the main menu, which then stays up (but for the film it shows when left alone) |
| `scripts/campaign.txt` | the menus to the first campaign level, each press made once its screen is up |
| `scripts/campaign-timed.txt`, `campaign-slow.txt` | the same way with a second for each press, for a harness that moves a script's seconds (`port/winplay`); the slow one for the software pixel stage or a run under the file trace |
| `scripts/tutorial.txt` | the same, then the second level's tests and lift and the third level's first steps; with `--drive` the way into the whole campaign |
| `scripts/resume.txt` | the menus into a kept saved game |
| `scripts/level-list.txt` | the menus to the start of the last level a kept profile has come to |
| `scripts/split-campaign.txt` | the campaign for two players on one copy, by the split screen lobby |
| `scripts/split-screen.txt`, `system-link.txt` | the main menu's third and fourth entries to their lobbies |
| `scripts/system-link-host.txt`, `system-link-join.txt` | two copies on one computer: one makes a system link game, the other joins it; the `-slow` forms do it by seconds |

## How far a player gets today

`--drive` plays the game from its start-up to the end of the seventh level, on easy, with no help. The eighth to the
fifteenth level it has gone through with test settings: nothing harmed the unit, and the enemies near it were weak. With
the rules that [`port/winplay`](../winplay/README.md) puts into the same driver, an ordinary unit has won seven of those
eight on the Windows program, all but the twelfth. No run stops at a fault of the game: what ends a try is a life lost,
a fall, or a wait that the driver does not understand. [Level by level](docs/levels.md) has what each level's scripts
wait for and where lives go.

## What is surprising here

- **Each sample stops the whole game** for some 0.03 s, and the sound with it. Judge the sound, and the pace, in a run
  without samples.
- **In a level the unit moves by the game's ticks**, so a walk timed in ticks goes the same way at any pace. One timed
  in seconds does not.
- **A copy of the driver can be changed while a run goes.** It is loaded again when one of its files changes and keeps
  what it knows.

## Tests

    python3 port/play/test.py            # all checks, a quarter of a minute
    python3 port/play/test.py -k seventh # those whose name has the word

Python 3 only, and clang for one check, skipped without it. They need no game data, and
clear every data setting first. Each check has a process of its own; `-j N` says how many
run side by side (4).

| File of `tests/` | What its checks hold |
| --- | --- |
| `pad_scripts.py`, `tutorial_script.py` | every kept script reads with no problem and in time order, presses only what its screens need, with the holds and gaps given above, and ends with both sticks let go; `run.py` reads the forms of `port/runtime` and refuses what it refuses, and the runtime's own reader, built for the check, makes the same number of steps |
| `runs.py` | the command and environment of a dry run; a whole run against a stand-in for `link.py` (`stand_in_links.py`); a stop from outside; two runs on one name or tag; a build that makes no run; that no file names the player's executable; the port bases, and this file's table of them |
| `kept.py`, `difficulty.py` | the kept cache drives, the preferences and the saved games: what is kept, put back, refused and deleted; and how a run comes to its difficulty |
| `reports.py` | the report's numbers from made-up samples, the map letters under eight processes at once, and this file: 900 lines at most, with no diary in it |
| `maps.py`, `planner_ways.py` | `ways.py` on a made-up map file; the planner's process there; ways on made-up floors, round falls, shut doors and up a column; how much of a level is laid out |
| `driver_beside.py` | the driver as `link.py` calls it: its words, its files loaded again when they change, its failures kept out of the run, and lines of its script that the runtime left out told |
| `driver_menus.py` | the menu presses on made-up screens (`menu_worlds.py`), each of them lost once, for one to four players, and the films |
| `driver_begins.py`, `driver_walk.py`, `driver_view.py` | the driver through a made-up second and third level: every goal in order, a start from a save, a set back, the way and the search, where the view goes |
| `driver_fight.py`, `driver_aim.py`, `driver_weapons.py`, `driver_retreat.py` | whom it fights and when, its steps, its aim against the game's sums, its rounds, its cover |
| `driver_levels.py`, `driver_level4.py`, `driver_level5.py`, `driver_level6.py`, `driver_level7.py`, `driver_level7_top.py`, `driver_vehicles.py` | the third to the seventh level: each one's start, its known ways one after the other, and its waits on made-up readings; riding and tipping over |
| `driver_later.py`, `driver_later_walk.py`, `driver_flights.py` | the eighth to the fifteenth: every goal once, every step and condition a known one; the walk over the planner's answers, its jumps and its wide turns; the flight, for one and for two |
| `driver_second.py` | the other players: the second one round a wall, over a curb, in a scene, after a fall and a set back, and in a vehicle |
| `common.py`, `worlds.py` | no checks: what the others share, and the made-up worlds |

A made-up world is no proof of a level: a rule counts as shown when a run has
used it.

## Where the rest is

| Page | What it has |
| --- | --- |
| [A run, its options and its report](docs/running.md) | several runs at once, port bases, what a run leaves; [Several runs at once](docs/running.md#several-runs-at-once), [Settings](docs/running.md#settings), [The report](docs/running.md#the-report), [Watching the game from outside](docs/running.md#watching-the-game-from-outside) |
| [The scripts](docs/scripts.md) | screens, seconds, reads or ticks; the menus by their screens; [The other menu paths](docs/scripts.md#the-other-menu-paths), [The campaign for two and more players on one copy](docs/scripts.md#the-campaign-for-two-and-more-players-on-one-copy), [System link with two copies](docs/scripts.md#system-link-with-two-copies), [The lobby's wait for the map copies](docs/scripts.md#the-lobbys-wait-for-the-map-copies) |
| [The driver](docs/driver.md) | [The driver's files](docs/driver.md#the-drivers-files), [The driver's rules](docs/driver.md#the-drivers-rules), [The driver's options](docs/driver.md#the-drivers-options), [Runs from a kept save](docs/driver.md#runs-from-a-kept-save) and [From a level's start by the level list](docs/driver.md#runs-from-a-kept-save), [Planning a way (`ways.py`)](docs/driver.md#planning-a-way-wayspy) |
| [The campaign, level by level](docs/levels.md) | [The first and the second level](docs/levels.md#the-first-and-the-second-level), [The third level](docs/levels.md#the-third-level), [The fourth level](docs/levels.md#the-fourth-level), [The fifth level](docs/levels.md#the-fifth-level), [The sixth level](docs/levels.md#the-sixth-level), [The seventh level](docs/levels.md#the-seventh-level), [The eighth to the fifteenth level](docs/levels.md#the-eighth-to-the-fifteenth-level), [How far each level was played](docs/levels.md#how-far-each-level-was-played) |
