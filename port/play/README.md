# Playing the port (`port/play/`)

To play by hand or [try a mod](../docs/playing.md#try-a-mod), see [Playing](../docs/playing.md).

These programs test the Linux port by playing it from start-up through the menus into the campaign. They start the
game through `port/link.py`, press the buttons of a scripted gamepad and write down what happened. The driver reads
the running game's memory. The tests add no code to the port and change no game file.
For the Windows program under Wine see [port/winplay](../winplay/README.md).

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

On Linux install [the build tools and 32-bit libraries](../docs/building.md#the-tools).
Run these commands from the repository root. Replace `COPY` with
[your disc image or game folder](../docs/playing.md#your-copy-of-the-game). Keep the quotes.
The harness reads your copy and writes under `build/`. No window opens.

    # the menus and the first level's opening, a picture every 10 s
    python3 port/play/run.py --script campaign --seconds 480 --every 10 --png \
        --data "COPY" --no-trace --name first --jobs 8

    # the campaign played by the driver, on easy, from start-up
    python3 port/play/run.py --script tutorial --drive --difficulty easy \
        --seconds 7200 --no-trace --data "COPY" --cache camp --name walk --jobs 8 \
        --env HALO2_PORT_DRAW_FRAMES=10s

    # leave the game at the main menu until Ctrl-C (no report)
    python3 port/play/run.py --script main-menu --seconds 0 --no-trace --name demo --data "COPY" --jobs 8
    python3 port/play/run.py --no-data --seconds 20 --jobs 8  # start-up and the frame loop only
    python3 port/play/run.py --script campaign --dry-run      # print the plan without building or playing

**Before and after a change.** Run the first example twice, once with `--name before` and once with
`--name after`. Add `--tag mod --link-arg=--game-opt=2` to both to reuse unchanged objects from
[your fork's build](../../docs/MODDING.md). The harness already passes `--port-opt 3`.
Compare [the reports](docs/running.md#the-report) at the same gamepad step. The last press in
[`campaign.txt`](scripts/campaign.txt) picks the difficulty. To test a jump or a reload,
[write the presses](docs/scripts.md) for that part of the level or [play by hand](../docs/playing.md#try-a-mod).

**What a run leaves.** The first example prints its report and writes `build/play/first/report.txt` and
`report.json`. The logs are beside them and the pictures are in `frames/`. `--name` gives the run's folder
its name. Reusing a name replaces the report and deletes the previous pictures.
The build is in `build/port/TAG/`, where the tag defaults to `play-NAME`.
With `--xbe` or `HALO2_PORT_XBE`, the harness removes raw register and stack values from fault logs.

The second example writes the driver's choices to `build/play/walk/drive.log`.
`HALO2_PORT_DRAW_FRAMES=10s` asks the graphics device to draw once every 10 seconds.
It saves no pictures by itself. `--cache camp` keeps the game's map copies in
`build/play/cache/camp/` for the next run with the same option.
To keep saved games too, give `--keep-saves NAME`. See [Runs from a kept save](docs/driver.md#runs-from-a-kept-save).

**Cleaning up.** Frames, saves and caches come from the player's data. Describe them in words.
`python3 port/play/run.py --clean` removes kept saves and floor grids for all runs, unused caches, and the frames
and scratch folders of finished runs. It keeps reports, traces and logs.

**The display.** The graphics device draws off screen. `run.py` removes `DISPLAY` and `WAYLAND_DISPLAY`
from the run's environment unless you give `--keep-display`.

**Ending a run early.** Ctrl-C or SIGTERM on `run.py` stops the game and `link.py` with
it, deletes the run's temporary `root` folder and writes no report. For a report, send
`kill -INT PID` to the `link.py` process that `run.py` started. To keep saves, give
`--keep-saves NAME` when starting the run.

## The files

| File | What it is for |
| --- | --- |
| `run.py` | the harness: one command, one run, one report |
| `harness/` | its parts: the options (`arguments.py`), a gamepad script and the run's copy of it (`pad_script.py`, `script_copy.py`), the folders and their locks (`folders.py`), the run itself (`launch.py`), what came of it (`outcome.py`, `frame_time.py`, `report.py`), the frames (`pictures.py`), the maps' letters (`map_letters.py`), the network's ports (`network.py`) |
| `drive.py` | the driver beside a run (`run.py --drive`): the class `Driver`, put together from its parts |
| `driver/` | those parts, by subject ([The driver's files](docs/driver.md#the-drivers-files)) |
| `driver/levels/` | what one level alone needs: its goals, ways, weapons and waits |
| `planner/` | ways over a level's floors, planned while the game runs by a process of its own (`serve.py`, begun by `client.py`) from the player's map file: the file read in place (`map_file.py`), its floors on a grid (`floors.py`), a route toward the goal (`search.py`) |
| `ways.py` | [plan and print a route](docs/driver.md#planning-a-way-wayspy) from the player's map file without running the game |
| `game_copy.py` | the files of the player's copy, a folder or a disc image, and where each begins |
| `test.py`, `tests/` | the checks; they need no game data |
| `scripts/title.txt` | start-up to the title screen and the profile choice: a short check of data and first press |
| `scripts/main-menu.txt` | start-up to the main menu, which then stays up (but for the film it shows when left alone) |
| `scripts/campaign.txt` | the menus to the first campaign level, each press made once its screen is up |
| `scripts/campaign-timed.txt`, `campaign-slow.txt` | the same menus with presses at set times (8 s each, 25 s apart in the first, used by `port/winplay`; 45 s apart in the second, for the software pixel stage or a run under the file trace) |
| `scripts/tutorial.txt` | the same, then the second level's tests and lift and the third level's first steps; with `--drive` the way into the whole campaign |
| `scripts/resume.txt` | the menus into a kept saved game |
| `scripts/level-list.txt` | the menus to the start of the last level a kept profile has come to |
| `scripts/split-campaign.txt` | the campaign for two players on one copy, by the split screen lobby |
| `scripts/split-screen.txt`, `system-link.txt` | start a match from the lobby. Use `--link-arg=--no-online-native` for the split-screen script and `--online-loopback 47300` for System Link |
| `scripts/system-link-host.txt`, `system-link-join.txt` | two copies on one computer: one makes a system link game, the other joins it; the `-slow` forms do it by seconds |

## How far a player gets today

On easy the driver has finished each of the first seven levels without help.
It has played the seventh from start to finish in five separate runs.
The later levels needed test settings or extra rules from [port/winplay](../winplay/README.md).
[How far play has got](docs/reached.md) says what each run showed and where the driver still gets stuck.

## What is surprising here

- **A sample** is a look at the running game's memory. Each one stops the game and its sound for a moment.
  Judge sound and speed without `--sample` or `--drive`.
- **Time a walk in game ticks.** A tick is one step of the game, and 30 of them are a second of its own time.
  The number of ticks in a second of real time can change.
  [How the scripts keep time](docs/scripts.md).
- **You can edit the driver during a run.** [The driver](docs/driver.md) explains what it loads again and what
  happens if an edit fails to load.

## Tests

    python3 port/play/test.py            # all checks
    python3 port/play/test.py -k seventh # those whose name has the word

The checks use Python 3 and need no game data. One also uses Clang and `nm` to build a 32-bit program.
It is skipped if Clang is missing or the program cannot be built.
The tests clear the game's data settings first. Each check has a process of its own. `-j N` sets how many
run side by side, four by default. The last line counts passes, failures and skips. Look for `0 failed`.

| File of `tests/` | What its checks hold |
| --- | --- |
| `pad_scripts.py`, `tutorial_script.py` | each script's presses, order, holds, gaps and release of the sticks. The harness and the runtime's script reader must agree on what they accept and how many steps they read. See [The scripts](docs/scripts.md) |
| `runs.py` | the command and environment of a dry run; a whole run against a stand-in for `link.py` (`stand_in_links.py`); a stop from outside; two runs on one name or tag; a build that makes no run; that no file names the player's executable; the port bases, and the table of them in `docs/running.md` |
| `kept.py`, `difficulty.py` | the kept cache drives, the preferences and the saved games: what is kept, put back, refused and deleted; and how a run comes to its difficulty |
| `reports.py` | the report's numbers from made-up samples, the map letters under eight processes at once, and the guides' links, file names and length limits (200 lines for this README and 400 per page in `docs/`) |
| `maps.py`, `planner_ways.py` | `ways.py` on a made-up map file; the planner's process there; ways on made-up floors, round falls, shut doors and up a column; how much of a level is laid out |
| `driver_beside.py` | how `link.py` calls the driver, reloads changed files, keeps the game running if the driver fails and reports script lines the runtime skipped |
| `driver_menus.py` | the menu presses on made-up screens (`menu_worlds.py`), each of them lost once, for one to four players, and the films |
| `driver_begins.py`, `driver_walk.py`, `driver_view.py` | the driver through a made-up second and third level: every goal in order, a start from a save, a set back, the way and the search, where the view goes |
| `driver_state.py` | the list of what the driver keeps of its run, against the code |
| `driver_fight.py`, `driver_aim.py`, `driver_weapons.py`, `driver_both_hands.py`, `driver_swarms.py`, `driver_retreat.py` | whom it fights and when, its steps, its aim against the game's sums, its rounds, a weapon in each hand, small creatures, its cover |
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
| [The campaign, level by level](docs/levels.md) | [The first and the second level](docs/levels.md#the-first-and-the-second-level), [The third level](docs/levels.md#the-third-level), [The fourth level](docs/levels.md#the-fourth-level), [The fifth level](docs/levels.md#the-fifth-level), [The sixth level](docs/levels.md#the-sixth-level), [The seventh level](docs/levels.md#the-seventh-level), [The eighth to the fifteenth level](docs/levels.md#the-eighth-to-the-fifteenth-level) |
| [How far play has got](docs/reached.md) | [How far each level was played](docs/reached.md#how-far-each-level-was-played), [What a player's hands do](docs/reached.md#what-a-players-hands-do), [The hidden modifiers](docs/reached.md#the-hidden-modifiers), [Open places](docs/reached.md#open-places) |
