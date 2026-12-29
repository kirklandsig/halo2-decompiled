# Every menu path (`port/menus/`)

This folder plays the port's menus as a person with a gamepad would, and checks what the game did. There is one script
for each path from the main menu: the settings and every page of a profile, game variants, split screen, system link,
the lobbies, two or three copies of the game joining one another, a game with its pause menu, every way it can end, the
campaign's menus, and the way back out. The campaign's levels are not here: `port/play` plays those. A run that
opens the campaign's screens is stopped, unless its script has `--campaign`. The scripts of the campaign's menus
have it, since they start a level to reach its pause screen.

## How it works

`run.py` starts the game through the run harness (`port/play` for Linux, `port/winplay` for Windows), sends it the
script's presses, and reads the running game's memory: which screen is on top, which row has the focus, when the game
read each press. At the end it writes a table that says of every press whether it came to the screen and the row the
script names. With `--ready` each press waits until its screen is up, so a loaded machine changes nothing.

Nothing here changes the port. Two steps put something into the running game, for what no menu offers:
`{variant puts ...}` ([A player's settings](docs/measuring.md#a-players-settings)) and `{campaign opens N}`
([How a game ends](docs/measuring.md#how-a-game-ends)).

## Running it

You need Python 3, clang and your own copy of the game: in `HALO2_PORT_DRIVE_D`, or `--data`, the image of its disc or
the folder that has `maps` in it (for the Windows program only the folder), and for a path that starts a game in
`HALO2_PORT_XBE` its executable, where the physics library's start-up values are. For the Windows program you need Wine
too, and [the films' decoder](docs/paths.md#on-the-windows-program) to see the game's films. Run everything from the
repository's root, with `DISPLAY` and `WAYLAND_DISPLAY` unset: the port draws without a screen.

**One path.** The first run builds the program, which takes some minutes; later runs link it again, about two. It is the
program that a player gets, with the game's code optimised.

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
    python3 port/menus/run.py --clean               # delete port/play's pictures, scratch folders, kept saves and floor grids, and the map copies

`run.py` ends with status 0 only when every path it was given went as written. What came of each press is in
`build/menus/`, a table for each path. To end `suite.py` early press Ctrl+C or send it SIGTERM, `run.py` SIGTERM: the
runs that are going end, the tables they have are written, and no game is left running.

[The options](docs/options.md) has all of them, [The whole set](docs/paths.md#the-whole-set) what `suite.py` does and
how long it takes, and [When a path is called good](docs/paths.md#when-a-path-is-called-good) what is asked of it.

## The files

| File | What it is for |
| --- | --- |
| `scripts/*.txt` | one path each: a scripted gamepad in the port runtime's format ([a scripted gamepad](../runtime/docs/gamepad_script.md)) |
| `run.py` | plays one path or several and writes a table for each |
| `suite.py` | plays the whole set, three copies of the game at a time, and writes one table for all |
| `opening.py` | starts the game on one folder a few times and says whether the menu and its music wait for the opening film ([The opening film](docs/films.md#the-opening-film)) |
| `saves.py` | judges the player's saves a run left, and copies or damages saves for a test |
| `pictures.py` | compares the pictures two runs kept of the same screens |
| `packs.py`, `made_packs.py` | play the game's own map packs, on packs made from the player's own maps ([Map packs](docs/paths.md#map-packs)) |
| `films.py` | knows whether a film plays in front of the screens and ends it; for any runner of the game ([Films, for other runners](docs/films.md#films-for-other-runners)) |
| `test.py` | runs the checks of all this, without the game's data; they are in `tests/`, a file for each subject |
| `disk_test_library.c` | goes into a run of the Linux program and notes, keeps or stops each step on the saves' drive |

The parts of `run.py` are in `runner/`, those of a path in this order:

| Files in `runner/` | What they do |
| --- | --- |
| `arguments.py`, `path_run.py`, `commands.py` | the options; one path's run; the harness's command for it |
| `scripts.py`, `script_copies.py` | read a script and hold it to its rules; make the copies with shorter waits |
| `ready.py`, `groups.py`, `step_driver.py` | the steps the runner makes itself, and the copies' common clock; when each one is made |
| `watch.py` | looks at the running game until it ends, and stops it where it must not go on |
| `linux_program.py`, `windows_program.py`, `processes.py`, `port_bases.py` | find the game's process and its variables' addresses, and end it; free network ports for its copies |
| `memory.py`, `screens.py`, `gamepads.py`, `session.py`, `facts.py` | what is read of the game: the screens and the row in focus, the buttons, the session and its players, the variant and the end of a game |
| `pictures_drawn.py`, `press_times.py`, `saves_folders.py` | the frames drawn; what the frames after a press went on; the folders of kept saves |
| `run_report.py`, `presses.py`, `path_faults.py` | the harness's report; each press with what came of it; whether the path went as written |
| `tables.py`, `table_text.py`, `screen_names.py` | the three files of a table; the one to read; the source's name for each screen |
| `source_numbers.py` | the game's source with its named numbers written out, so that a rule reads the same whether its numbers have names or not |
| `loading.py` | loads `port/play/run.py` as a module, for its reader of scripts, its caches and its locks |

What a step measures in a running game is in `measures/`. Start with `probe.py`: it finds what a step's
comment asks for and plays that measurement. `steps.py` has those of a game, the session, the results, a film
and the campaign, `variant_steps.py` those of a variant, and the other files have a subject each. `gamepad.py` and `profile.py` have a player's settings,
`variant.py` and `places.py` a variant's, `rules.py` what a running game shows of them. `games_seen.py`
keeps how each game of a run went, by which `endings.py` and `lives.py` judge its end and its players'
lives. `fights.py`, `hill.py`, `carrying.py`, `flags.py`, `bombs.py`, `vehicles.py` and `markers.py` have
what the players do.

## What is surprising here

- **A d-pad press is a `tap`,** down for exactly one of the game's reads. A hold moves the focus once or several times,
  by how fast the machine draws.
- **A game goes on by itself where nobody is left:** many scripts of two and three copies wait for that, some 22 seconds
  after a program was ended.
- **A list opens on what was played last,** so a run that counts on a row has to begin on known preferences
  ([Map copies and preferences](docs/options.md#map-copies-and-preferences)).

## The checks

    python3 port/menus/test.py -k ready     # the checks with "ready" in their name; all without -k (-j N: N at a time)

They need Python 3 and clang (a check that needs a 32-bit build is skipped where clang makes none)
and no game data: every data setting is cleared first, and small programs that lay their memory out
like the game stand in for it. They hold, among other things:

- **the scripts** to the rules under [Writing a path](docs/writing_a_path.md), every row they name to the list the
  source makes, every group to the order its steps need, and every screen the source names to a path or to the list of
  [the screens no path opens](docs/paths.md#the-screens-no-path-opens);
- **the readings** to the source: each offset under the console's layout, the rules of teams, leader
  and countdown, and each value out of a stand-in's memory. A new check looks for its rule by numbers,
  not by names, so that it stands when a number or a field gets a name and fails when the rule changes:
  `source_in_numbers` writes out enumerators and macros, and `place_read` and `bit_place`
  (`tests/common.py`) tell where a field or a bit is, whatever it is called;
- **the runner**, on a clock that its looks at the stand-in game move (`tests/watch_clock.py`): ten runs side by side of
  which only the good one is called good; presses that wait; the guard's stops; no game left running after an error or
  by a harness that will not stop; the commands for both programs;
- **the measurements**: a stand-in level where one setting at a time does something else, which must
  be caught; every step of a save;
- **the films**: made-up starts in the console's order and in wrong ones, each of which is named;
- **the set**: every script in a group with the partners its settings name, never more than three
  copies, no two runs on one tag or cache, a stopped set that goes on; free network ports for each call;
- **the pictures**: a missing, a cut and a moved line are different, a moving backdrop is not.

## Where the rest is

| Page | What it has |
| --- | --- |
| [The options](docs/options.md) | every option of `run.py`, `suite.py` and a script; [Map copies and preferences](docs/options.md#map-copies-and-preferences) |
| [Writing a path](docs/writing_a_path.md) | the rules for a script and why each is there, with those for a game's start and for a second gamepad; [Presses that wait](docs/writing_a_path.md#presses-that-wait), [One tap, one move](docs/writing_a_path.md#one-tap-one-move) |
| [The paths](docs/paths.md) | [The whole set](docs/paths.md#the-whole-set), [When a path is called good](docs/paths.md#when-a-path-is-called-good), [The scripts](docs/paths.md#the-scripts), [The screens no path opens](docs/paths.md#the-screens-no-path-opens), [Map packs](docs/paths.md#map-packs), [On the Windows program](docs/paths.md#on-the-windows-program), [A picture of each screen](docs/paths.md#a-picture-of-each-screen) |
| [What the game's menus do](docs/screens.md) | the number of each screen and the rules that the menus follow; [The screens and their ids](docs/screens.md#the-screens-and-their-ids), [Profiles and variants](docs/screens.md#profiles-and-variants), [More than one player](docs/screens.md#more-than-one-player), [A game](docs/screens.md#a-game), [Teams](docs/screens.md#teams), [The host, the leader, and who takes over](docs/screens.md#the-host-the-leader-and-who-takes-over) |
| [What a step can measure](docs/measuring.md) | what a step can ask for in braces, and where the game keeps it; [How the runner reads the game](docs/measuring.md#how-the-runner-reads-the-game), [A player's settings](docs/measuring.md#a-players-settings), [How a game ends](docs/measuring.md#how-a-game-ends), [From a press to its screen](docs/measuring.md#from-a-press-to-its-screen) |
| [The films in front of the menus](docs/films.md) | [Films, for other runners](docs/films.md#films-for-other-runners), [The opening film](docs/films.md#the-opening-film), [The film over an idle menu](docs/films.md#the-film-over-an-idle-menu) |
| [The player's saves](docs/saves.md) | each step of a save, and what a player sees in each bad case |

## What is not done

- No path has been played on a real gamepad, on a screen, or with more than three copies in one set.
- No path notices a wrong text or picture: `--look` keeps them, and `pictures.py` says where two runs differ.
- The voice mask and appearing offline are checked as kept, not by what they change.
- The menus do not offer the variants of the engines 5 and 6, which the game's tables have.
