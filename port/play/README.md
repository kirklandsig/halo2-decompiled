<!-- port/play: the run harness, the scripted gamepads and the driver that
     play the native port from start-up through the menus and the campaign,
     how to use them, and how far a player gets today. -->

# Playing the port (`port/play/`)

The native port is the decompiled game built by a modern compiler, with the
console's libraries replaced by the code under `port/`. This folder plays it
the way a player would: from start-up through the menus into the campaign,
level by level. It works from outside. It starts the port through
`port/link.py`, presses the buttons of a scripted gamepad, reads the running
game's memory, and writes down what happened. It adds no code to the port and
changes no game file.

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

| File | What it is for |
| --- | --- |
| `run.py` | the harness: one command, one run, one report |
| `harness/` | its parts: the options (`arguments.py`), a gamepad script and the run's copy of it (`pad_script.py`, `script_copy.py`), the folders and their locks (`folders.py`), the run itself (`launch.py`), what came of it (`outcome.py`, `frame_time.py`, `report.py`), the frames (`pictures.py`), the maps' letters (`map_letters.py`), the network's ports (`network.py`) |
| `drive.py` | the driver beside a run (`run.py --drive`): the class `Driver`, put together from its parts |
| `driver/` | those parts, by subject ("The driver's files") |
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
physics library takes start-up values from it (`port/library/README.md`), and without them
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

### Several runs at once

Two runs at the same time need a `--name` and a `--tag` each (the tag defaults
to `play-NAME`), and a `--cache` each if they keep one. A run holds a lock on
all three, and a second one on the same is refused before it writes anything,
with the holder's process number. A lock that a killed run left is taken over.

Two copies that open the network also need a port base each, more than 6
apart: the runtime adds the game's ports 1000 to 1006 to it. Without one the
second copy finds the ports taken, and the game says that there is no network.
`--online-loopback BASE,OTHER` sets the loopback address, this copy's base
(`PORT_ONLINE_PORT_BASE`) and the other copies' (`PORT_ONLINE_LINK_BASES`). A
base in use is refused before the run; if the ports cannot be bound after all,
the report says that the run failed, and `run.py` exits with 1.

**Network port bases** that are spoken for (`PLAY_BASES` and `OTHER_BASES` in
`harness/network.py`; the checks compare the two lists and this table):

| Base | Taken by |
| --- | --- |
| 47300, 47400 | port/play: the two copies in "System link with two copies" |
| 47500, 47600 and 48720, 48820 | port/play: a second and a third pair beside them |
| 51300 | port/menus: its scripts for one copy |
| 51500, 51600, 51700, 51800, 51900 | port/menus: its copies that play together. Where the ports of a call's bases are taken, it moves them up by 10 to 90 |
| 52100, 52200 | port/menus: the two copies that play a map pack |

### Settings

| Option | What it does |
| --- | --- |
| `--script NAME` | the gamepad script, by its name in `scripts/` or a path |
| `--seconds N` | the time limit (120); 0 for none |
| `--name`, `--tag` | the run's folder and the build's folder |
| `--data FOLDER` | the player's data, only read (default: `HALO2_PORT_DRIVE_D` from the environment); `--no-data` for none |
| `--xbe FILE` | the player's executable (default: `HALO2_PORT_XBE` from the environment) |
| `--drive`, `--drive-opt NAME=VALUE` | the driver beside the run, and its options ("The driver's options") |
| `--menus screens` or `timed` | with `--drive`: each menu press made once its screen is up (the default), or at the script's seconds |
| `--difficulty easy`, `normal`, `heroic`, `legendary` | the campaign's difficulty. The screen opens on the one chosen last, which a kept cache remembers; `run.py` counts its steps from there. The report gives the difficulty the game played, in capitals when it is another one |
| `--cache NAME` | keeps the game's cache drives (`z:` and `n:`) from run to run ("The lobby's wait for the map copies") |
| `--forget-preferences`, `--freeze-preferences` | with `--cache`: delete the game's preferences file first (its map copies go with it), or put back the one saved the first time (the copies stay) |
| `--keep-saves NAME`, `--saves-from NAME` | keep the run's saved games, or begin from kept ones ("Runs from a kept save") |
| `--frames N,N`, `--exact-frame`, `--at S,S`, `--every S`, `--png` | which frames to keep: by number, by second, every so often; with a PNG copy |
| `--sample S` | `link.py` samples the game every S seconds; the report then has the time per frame by function. With `--drive` it is 0.12 |
| `--profile-from S`, `--profile-to S` | the stretch that the time per frame is taken over |
| `--watch PLACE` | `link.py`'s watch of a place in the game's memory, one value a sample |
| `--online-loopback BASE,OTHER` | the native network on the loopback address, as above |
| `--graphics vulkan` or `software`, `--port-opt N` | the pixel stage (Vulkan) and the optimisation of the port's own C files (3) |
| `--define`, `--link-arg`, `--jobs` | passed to `link.py` as they are |
| `--env NAME=VALUE` | a setting of the port for this run |
| `--no-trace` | no list of the files the game opened. The trace slows the menus several times over, so nearly every run wants this |
| `--keep-display` | leave the display settings in |
| `--dry-run`, `--report-only`, `--clean` | only print; only write the report again; only delete |

Two settings of other folders matter for a long run (`--env`):

- `HALO2_PORT_DRAW_FRAMES=10s` draws one frame in ten seconds. The game's
  ticks do not wait for the drawing then: 25 to 35 a second on a busy computer
  with no graphics processor, three times as many as with every frame drawn
  (which is what pictures of water, sky or moving things want).
- `MESA_SHADER_CACHE_DIR=FOLDER` keeps the graphics driver's built shaders. Over 780 s of
  play the game stood still for 118 s with an empty folder, for 15 s with a kept one.

### The report

`build/play/NAME/report.txt` (and `report.json`) says:

- the settings, the frames presented and the last second reached;
- **how long the sampler held the game still**: the number of stops, their
  sum, their share of the run, the middle one and the longest. `link.py` stops
  the whole process to read it, and that time is not the game's own slowness;
- where the run stopped: at a fault its function, offset, source file and call
  chain; at the time limit what the main thread was doing;
- each gamepad step: the second it reached the game, its screen, its frames;
- with `--sample`, the time per frame by game function and by the call into
  the port, and with kept frames the graphics device's work per frame;
- with `--drive`, the driver's milestones: levels, goals passed, set backs,
  saves, and the difficulty the game played;
- the kept frames, and unless `--no-trace` every file the game opened.

Map files are never named. They are map A, map B and so on, in the order that
runs first open them; the key stays in `build/play/map-letters.tsv`. Beside
the report lie `link.py`'s own files (`run.txt`, `progress.tsv`,
`samples.tsv`, `scripts.tsv`, `watch.tsv`) and the driver's `drive.log`. In
that log a line every half minute gives the tick, the place and the goal, and
how long the sampler held the game in that half minute, so that a slow stretch
can be told from a sampled one.

## The scripts

A script has one step a line: a time, an action, and after `#` the screen or
place it is meant for. `port/runtime/README.md`, "A scripted gamepad", has the
format. In short:

| Form | Meaning |
| --- | --- |
| `screen:0x9 tap start-button` | as soon as the game's screen 0x9 is in front and takes a button |
| `screen:0x6 focus 4`, `screen:0x6:4 tap a-button` | the focus moved to a list's fourth row; and a press once it is there |
| `maybe:0x14 ...`, `players:2 mark` | a screen that not every build has; a second player in the session |
| `30 press start-button 8` | at second 30 of the game's input, hold for 8 s |
| `+5`, `600r`, `525t` | 5 s after the step before; the 600th read of the gamepad; tick 525 of the level |
| `now`, `now+0.2` | the moment the line is read (a script that grows while the run goes) |
| `level5 mark` | the start of the fifth level the runtime counts; later `+` times count from it |
| `tap dpad-down` | down for exactly one read |
| `stick left 0 1` | the left stick to a place, from -1 to 1, until the next line for it |
| `down`, `up`, `release`, `drop` | hold, let go, let go of everything, forget the steps still to come |
| `pad 2 ...` | the same on the second gamepad |

**Screens, seconds, reads or ticks.** The game reads the gamepad once a pass of
its main loop, which in the menus is once a frame.

- `campaign.txt`, `system-link-host.txt` and `system-link-join.txt` wait for each
  menu screen. A film or a slow frame can put a timed press on the wrong screen.
- Start and A act on the first read that sees them down. A timed press can fall
  between reads, so `campaign-timed.txt` holds them for 8 s. A `tap` lasts one read.
- The direction pad moves on the first read and repeats from the third.
  Use `tap` for one step or `focus` to move to a particular row.
- In a level the unit moves by the game's ticks, so a walk timed in ticks goes
  the same way at any pace; one timed in seconds or reads does not.

**The screens on the way to the first level** are the title, the profile
choice, the profile's name keyboard, the main menu, the campaign's options,
the level list, the difficulty, and the loading screen. Start or A moves on
each of them, and neither goes back. That is why the timed scripts end with
spare A presses: a press that came too early is made up for by a spare. The
title comes in slowly and takes no start until it has.

**The films.** With the player's film files beside `maps` the game begins with a film of
18.6 s. A button ends it, but only once the game has read the menus' map; until then,
some seconds with a fresh cache, every press is lost. A start pressed in the film never
reaches the title. So where those files are there, the run's own copy of a kept script
with seconds taps X 20, 14 and 8 s before its title's start, and moves its times on so
that this start comes at 30 s or later. One that waits for its screens lets the film
play. A script from elsewhere is played as written. With `--drive` the driver watches
for a film and taps X as soon as the game takes it (`driver/menus.py`). The title and
the main menu show another film after 75 s without a press, and come back after it, so a
longer look at the menu measures that film as well. The campaign's end has a third one,
some six minutes long, which no button ends. Without the files the game passes over all
three.

**The menus by their screens.** With `--drive`, the driver makes the menu presses
itself. `run.py` turns the script's own menu lines into comments (their numbers stay)
and tells the driver the way: `new`, `saved`, `levels` or `shared` (the campaign for
two, with the second gamepad's presses). At each sample the driver reads which screen is
in front and which row of its list has the focus. A screen that has been up for 1.5 s
gets its press, after taps that move the focus to the wanted row. No press is sent
before the game has read the last one and has had a frame to answer it (`menu_taken`),
so at 3 s a frame none lands on the next screen. A screen still up after 15 s gets its
press again. On the way of a kept profile the name keyboard (the press made a new one)
gets B, which leads back to the title, and the profile list then 8 s. All this takes
about 50 s, the timed script 180 to 260. `--menus timed` turns it off. The way `shared`
becomes `shared-kept` with `--saves-from`: both players take a profile that is there
already.

### The other menu paths

The main menu has five entries: the campaign, the online service, split
screen, system link and the settings. `split-screen.txt` goes from the third
through the profile choice (four quarters, one a player) to the lobby and
starts the game there. `system-link.txt` does the same from the fourth; it
needs the native network (`--online-loopback`), and with it the game first
offers an online sign-in, whose first choice is not to. Without the native
network the online service and system link end at a message that there is no
connection, as on a console with no cable. `port/menus/README.md` goes much
further into the lobbies.

### The campaign for two and more players on one copy

    python3 port/play/run.py --script split-campaign --drive --difficulty easy \
        --seconds 3600 --every 15 --png --no-trace --data FOLDER --xbe FILE --name two

The split screen lobby opens on a custom game; the fourth row of its settings switches
it to the campaign for two, whose first level is the third of the list. With
`--drive-opt resume=GOAL` the driver chooses that goal's level from the lobby's own
list, which offers what the first player's profile has come to. It plays the first
player as in the campaign for one. The second (`driver/other_player.py`) walks after
it, takes a seat beside it where the game offers one, flies a vehicle of its own, and
never shoots, so a run shows what the game does with somebody who is only there. So do a
third and a fourth (`--drive-opt players=4`). Where the first one flies there is one more
vehicle. It is the second player's, for the scripts ask after the first two alone; the
others stay behind. The log tells each time one falls or a script puts it somewhere.

A player who falls comes back beside another after some seconds, once no enemy is near
that one. When all have fallen, on legendary one, the level goes back to its last
checkpoint. A player left far behind is put beside another where the level goes over to
its next structure. Some scripts go on only once all stand in one volume (`FOR_BOTH`, and
`both` in `levels/later.py`: on the third, fourth, sixth, seventh, ninth, tenth and
fourteenth level); the first player stands there until the others are in, and at the edge
of a hole until they are near. Each one's pause screen holds the game for all; its last
entry leaves for the title screen without a save. A gamepad pulled out is asked for by its port.

### System link with two copies

    python3 port/play/run.py --script system-link-host --online-loopback 47300,47400 \
        --seconds 900 --every 15 --png --no-trace --cache host --name host
    python3 port/play/run.py --script system-link-join --online-loopback 47400,47300 \
        --seconds 900 --every 15 --png --no-trace --cache join --name join

One a terminal, in any order. The first copy makes a game and waits in its lobby
for a second player. The second waits until that game is in its list and joins
it, and the first starts the game. Playing on from there is `port/menus`' part.

After more than 2 s without news of a host, the list drops it and the
focus returns to the first row, a new game. The joining script waits for
the second row to return, moves back to it and presses A only on a read
that finds the focus there.

### The lobby's wait for the map copies

Before a lobby starts its game, the game copies the maps it needs from `d:`
into its cache drives, 1 MB in two passes of its main loop: at one frame a
second, most of an hour. With `--cache NAME` the copies stay from run to run.
Such a run sets `HALO2_PORT_KEEP_COPIES`, without which each start of the game
copies the menu's map again; the opening film then has the menu and its music
behind it.

The game keeps the copies only while its preferences file on `z:` has the
language and version it stored there, and writes that file as each game starts.
So a deleted file (`--forget-preferences`) costs the copies too.
`--freeze-preferences` saves the file once and puts it back before every later
run; save it after a run that has started a game.

## The driver

`run.py --drive` names `drive.py` to `link.py` as its sample module. After every sample
`link.py` calls it with what the sample read: the unit's place, facing, body and shield,
the weapons and their rounds, the enemies near it, the level's trigger volumes, doors,
lifts and globals, and the scripts that run (`driver/watches.py`). The driver writes
what it decides as new lines at the end of the run's own copy of the gamepad script
(`build/play/NAME/followed.txt`), and the port's runtime reads them as they come. The
kept script is never written.

- **A batch of lines begins with `now mark`.** Of the lines the runtime reads together,
  only the first one's `+TIME` counts from the moment of reading; the others count from
  the line before. With the mark a batch does not wait for the last hold of the batch
  before it, and its pushes keep their length when the game stood still between two
  samples.
- **The driver can be changed while a run goes.** It is loaded again when one of its
  files changes and keeps what it knows; new watches are added to the run. Files that do
  not load are told in the log, and the old driver goes on.
- **A kept script can hand over.** The lines between `# drive: hand over volume N` and
  `# drive: given back` are left out of the copy, and the lines after them are held
  until the driver has done that part (`tutorial.txt`, three times in the second level).
  Without `--drive` every line is played.
- **Samples are not free**: each stops the whole game, for some 0.03 s, and at times for
  seconds, and the sound with it: what standard error says of sound skipped or run dry
  comes, in a driven or sampled run, from those stops and not from the port. Judge the
  sound in a run without samples. To keep the stops few the driver asks for one every 4
  ticks in a fight (0.12 s at the least) and every 10 on a calm walk (a second at the
  most), and `run.py` has only the game's own thread's call chain worked out.
- **Its log** (`drive.log`) has places, distances, ticks and counts only, nothing of the
  game's data. A place is given in the level's start frame: x forward from where the
  unit starts, y to its left, z up. From the fourth level on the frame has the world's
  own axes.

A file named `save-now` put into `build/play/NAME/` asks a going run to save once the
game has a checkpoint at most 600 ticks old; with `at once` in the file, to save the
last one, however old it is.

### The driver's files

`Driver` is one class, and each file of `driver/` has a part of it with the numbers
that part goes by. No two parts may have a method of the same name (a check sees to
it). What the driver knows of the run is in the dictionary `s`, its options in `o`.

| Files | What the part does |
| --- | --- |
| `beside.py` | what `link.py` calls: loads the driver, hands it each sample, keeps its failures out of the run |
| `watches.py`, `level_state.py`, `objects.py` | the places in the game's memory that are read, and what they say: volumes, devices, globals, the unit, vehicles and machines |
| `geometry.py` | boxes, angles and distances |
| `options.py`, `menus.py`, `saves.py`, `level_changes.py` | the options; the way through the menus; saving and going back; from one level to the next |
| `goals.py`, `walk.py`, `search.py`, `runs.py` | what comes next, the known way there, the search where that fails, and the stretches that are run |
| `look.py`, `view.py`, `pace.py` | the game's own rules for the two sticks, where the view goes, and how often a sample is taken |
| `enemies.py`, `fight.py`, `steps.py`, `aim.py`, `shooting.py`, `weapons.py` | who is there, when a fight begins and ends, the feet, the aim, the trigger, and the rounds |
| `retreat.py`, `set_backs.py` | the shield, and the stand after a set back |
| `boarding.py`, `driving.py`, `flying.py` | into a vehicle, along a road, through the air |
| `later_play.py`, `later_steps.py`, `later_rides.py`, `planned_walk.py`, `conditions.py` | the eighth to the fifteenth level: their steps, their vehicles, the walk along the planner's ways, and what a step waits for |
| `other_player.py`, `shared_campaign.py` | the second player of a campaign on one copy, and a third and a fourth, who walk after the first; what the driver does for them |
| `levels/level2.py` to `level7.py`, `level5_platform.py`, `level7_top.py`, `later.py` | one level each: goals, ways, weapons, cover, and the waits that only it has |

### The driver's rules

What the driver does, by what it is for. The numbers are its options, or constants
of the same meaning in the part's file.

**Walking.**

- A level is a list of goals: trigger volumes that its scripts wait for, and
  waits of other kinds (a wave beaten, a door free, a lift down). A goal is
  passed when the unit is inside its box, or when the scripts show that they
  have gone past it (`script_is_past`).
- To each goal there is a known way (`WAYS`), a list of places. A place with a
  height must be reached within 0.6 of it. `LEADS` has more lines that lead onto
  a way from where fights end or the game saves.
- A push that moves nothing is made again with a jump, then with a step to the
  side. Four pushes that bring the unit no nearer send it to another place of
  the way. When several have failed, a search over a grid of the floor takes
  over for a while, in which a step that does not arrive shuts that edge.
- The search keeps out of boxes that kill. A trigger volume can carry a kill
  number, and a unit inside it dies whatever its shield; the driver reads which
  are on (`kills`).
- Over a drop the unit goes at half a stick. A place marked `"jump"` is taken
  with one push, the jump button, and the crouch button in the air, which
  reaches 1.3 up where a plain jump reaches 1.08.
- Where there is nothing beside the floor (`EDGES`, `NARROW`), a fight's steps
  go only to where there is floor.
- A unit that has been shut in one small place for 4,500 ticks, with no fight
  and no wait on, goes back to its last checkpoint by the pause screen, twice a
  goal at most (`shut_in`; not where a fight lasts longer than that,
  `NO_PEN`).

**The shield.** Under 0.45 of it the unit goes back along the places it came
by, to the latest where its shield was full, or to a place of `COVER` known to
be out of sight, and stands until it is full. Some stretches are run instead,
with no fight and no way back (`RUSH`): open ground where standing costs more
than going on.

**After a set back** (the game restored its last checkpoint) the unit stands
until its shield is full, turned to where it was hit from. When two lives from
one checkpoint were each lost within 400 ticks it stands in someone's view:
then the unit does not wait there, and fights from as far as 14 off before the
first hit, but for every fourth such life (`early`).

**When and whom it fights.** An enemy is an actor of neither the player's team nor a
friendly one. A fight begins for one within 9.0 after a hit, for one within 4.0 without,
or for three that see the unit. The target is the nearest that sees it. Which enemies
see the unit is read from what each one knows (`include/props.h`), so one behind a wall
is passed over. One that loses nothing to four full bursts is left alone, unless a
script waits for its group to fall. Within 2.2 the unit steps back, within 1.5 it
strikes a blow. Grenades go at two or more standing together. Under fire it steps from
side to side.

**Aim.** How the look stick turns the view is the game's own rule
(`src/input_gamepads.cpp`, `input_gamepad_mapping.cpp`, `player_control_read_gamepad`),
and the driver does the same sums with numbers read from the running game (`look.py`): a
dead zone, a stretch of the two axes together, a curve to a share of the look speed, and
a speeding up while an axis is held. Each sample of a fight works out the push anew, to
where the target will be when the push ends. Three things have to be counted in: the
time from a written line to the first turn, the slowing of the view near a target (the
game's aim help), and stands of the game, during which nothing is sent. The unit also
fires while it walks (`moving`). The move stick has the same dead zone on each axis:
`move_stick` allows for it, or a walk would go up to 16 degrees beside its way.

**Rounds and weapons.** The driver reads the rounds of both weapons, or the charge of an
energy weapon. A dry one is changed for the other. With one dry and nobody near it
looks, on the first seven levels, through the game's objects for a weapon that lies
within 7 with something left in it, or goes to one that the level keeps (`ARMS`, with
the way to each). A weapon that bursts is not fired within 2 of the target, nor before
the view is on it: its blast kills the one who fires it. A blade counts as no rounds; it
is told by four pulls that spend nothing. With nothing left the unit runs on or goes in
for blows.

**Vehicles.** From the fourth level on the driver looks through the game's objects for
an empty, upright, still vehicle of a known kind near the way. It stands beside the
driver's door, looks at it and holds the action button. The game asks for three things
there: the unit within 1.25 of the seat's marker, looking at it, and on the side it is
entered from (`vehicle_seat_accepts_approach`). Then it drives along a planned road
(`ROAD`) by turning the view to a place ahead. It lets go of the stick as the vehicle
tips over, backs out when it is held, goes round what held it and round other vehicles,
slows before lips in the floor, and gets out when nothing helps. One that lies on its
side beside the unit is turned up again with the action button. A seat it did not ask
for (a gun on a stand) is left at once.

**Slow stretches.** In a long stand and on a calm walk the view goes down to
the floor, which draws in half the time. Under 2.5 ticks a second for 20 s the
driver logs what the threads do.

### The driver's options

`--drive-opt NAME=VALUE`, as often as needed; a wrong name is refused before
the run. The ones a person may want:

| Option | Default | What it does |
| --- | --- | --- |
| `resume` | none | the goal before which a kept save stands, by its number or its name (`cut7`), or a level's first goal to begin it by the level list: 1079 the fourth, 2003 the fifth, 3003 the sixth, 4013 the seventh, and for the later ones the first goal in `levels/later.py`'s lists (5008 the eighth) |
| `menus` | set by `run.py` | the way through the menus and the difficulty: `new:easy`, `saved`, `levels:easy` |
| `players` | 2 | how many play the campaign on one copy (`split-campaign`); 3 and 4 set `HALO2_PORT_CAMPAIGN_PLAYERS` |
| `skip`, `level2` | 1, 1 | the closing scenes skipped with the A button; the second level's tests, lift and volume 3 done by the driver |
| `save_at`, `save_by` | none | goals before which the driver saves the game and goes on (`--keep-saves` sets it to 2); a second of the run at which it saves |
| `ways` | none | a file of ways in `port/winplay`'s form in place of the known ones |
| `hints` | 1 | walk the known ways; with 0 the search finds each by itself |
| `cell`, `avoid` | 1, one place | the search's grid, and places it keeps out of (x,y,radius, split by `/`) |
| `jump`, `face` | 43, 46 | the goals from which a blocked step is made again with a jump, and the view goes the way the walk does |
| `ride`, `take`, `fight` | 1, 1, 1 | drive vehicles; go for other weapons; fight |
| `fight_range`, `fight_near` | 9, 4 | who begins a fight ("When and whom it fights") |
| `step_away`, `melee` | 2.2, 1.5 | the distances of a step back and of a blow |
| `charge`, `dry` | 4, 4 | full bursts before the unit goes up to a target, and before it leaves one alone that loses nothing |

### Runs from a kept save

A change to the driver is tried from the place it is for, not from start-up.
The pause screen's last entry saves and quits, and that is what the driver
does (`save`): it writes the game's **last checkpoint** to the profile,
not the present moment. So a save waits until that checkpoint is at most 600
ticks old. Saving, quitting and loading again take about 100 s, and the run
goes on from there.

    python3 port/play/run.py --script tutorial --drive --difficulty easy \
        --seconds 7200 --keep-saves door ...            # saves before volume 2 of the third level
    python3 port/play/run.py --script resume --drive --drive-opt resume=2 \
        --seconds 1800 --saves-from door ...            # begins there

Any number of runs can begin from one kept save. It keeps its own difficulty.

**From a level's start by the level list.** A profile that has come to a level
can begin it with no save there. The copy that `--keep-saves` makes of a run
that got into the level is enough:

    python3 port/play/run.py --script level-list --drive --difficulty easy \
        --drive-opt resume=4013 --seconds 2700 --saves-from seven ...

The list opens on the last level the profile played.

### Planning a way (`ways.py`)

`ways.py` plans a way over floors where no run has been yet:

    python3 port/play/ways.py --data FOLDER --volumes 52 --structure 3 \
        --region=-46,25,-88,-45,-16,2 --machines 23,0,7 -- \
        -7.7,-67.1,-13.0 -41.0,-53.8,-12.0 -42.6,-56.2,-12.0

It reads the player's map file in place (the level is the one with that many
trigger volumes), lays one structure's collision mesh out on a grid with
`port/online`'s `menu_fight.py`, and prints the cheapest way in the start's
frame, as `WAYS` has them. It prints numbers only.
`--machines` adds the shapes of doors, lifts and other machines, which the mesh
leaves out; `--list`, `--boxes` and `--weapons` print the machines, trigger
volumes and kept weapons of a region.

It does not know loose things (crates, containers, parked vehicles, scenery),
shut doors or enemies, and one of those stood wherever a run was held on a
planned way. A way over an open edge needs a place every 3.

## The campaign, level by level

Levels go by their order, and by the number of their trigger volumes, which is
how the driver tells them apart. Scripts, devices, globals and volumes go by
their numbers in the level. Places are in the frame the driver's log uses.
What the level's scripts wait for was read from the scripts themselves
(`link.py`'s `--script-body all`).

| Level | Volumes | Goals in `driver/levels/` | Begin it with |
| --- | --- | --- | --- |
| first | | none: a scene that ends by itself | `campaign.txt` |
| second | 7 | none: `level2.py` answers its tests | `tutorial.txt` |
| third | 52 | `level3.py`, the volumes' own numbers | `tutorial.txt` |
| fourth | 132 | `level4.py`, the numbers + 1000 | `resume=1079` |
| fifth | 117 | `level5.py`, + 2000 | `resume=2003` |
| sixth | 123 | `level6.py`, + 3000 | `resume=3003` |
| seventh | 130 | `level7.py`, + 4000 | `resume=4013` |
| eighth to fifteenth | 121, 112, 107, 79, 143, 75, 74, 81 | `later.py`, + 5000 to + 12000 | the level before, or `resume=` its first goal once a profile has come to it |

### The first and the second level

The first level is one scene, 5,732 ticks long, which the driver skips with the
A button. The second begins by itself and teaches the player. Its start-up
thread, script 76, goes through these tests:

1. **Four look tests** (scripts 61 and 62): up, down, up, down. A push has to
   begin after its test began and end before the next one does, 12 to 29 ticks
   later. One held on into the next test, or made before the first, turns the
   look round or takes another branch of the script. The driver answers each
   test as the thread comes to it.
2. **A walk test** and **a test of the place**: within 2.5 of a mark behind a
   console 5 away, round a table and a row of crates.
3. **The control's test** (script 70). The control has no power until the unit
   has stood in volume 5, a box 0.72 wide in front of it. It is then used by
   looking at it from its front, near enough, with the action button.
4. **The lift** (volume 0) and, on the level above, **volume 3**. A car then
   takes the unit to the level's end.

Box, lift and volume 3 are the driver's parts, since a script timed in ticks
ends its legs a few tenths off, and volume 5 leaves no room for that.

### The third level

| Goal | What it waits for, and what is known of the way |
| --- | --- |
| 27, 28, 12 | the first rooms. The unit stands in 28 while a device comes down, then on a ramp in 12 until the first waves are over (global 19), 3,000 ticks at most |
| 13, 7, 8, 9, 10 | rooms and a stair with an open west side. 9 and 10 belong to script 338 |
| 0, 15 | the structure switch 0 to 2. Script 341 begins in 15, inside 0's box and a little smaller, not at the switch |
| 45, 16 | script 341's waves, behind device 418, a door above the floor; then the game saves |
| 46 | script 344's waves; devices 415 and 416 are free 900 to 1,300 ticks later |
| 2 | the switch 2 to 0, down a ramp through device 416, which shuts behind the unit |
| 43, 42 | two squads that cannot die until device 445 or 446 is 0.3 open: walked past, not fought |
| 17 | a floor up a stair; its doorway is held against the eleven or twelve that come. Two rows of weapon racks stand there (`ARMS_17`) |
| 41, 40, 39 | 39 is on a platform 1.5 up: a jump to a stair's landing, from x 31.9 and with the view within 5 degrees. Three quarters of the misses began the run-up too far back |
| 18, 24, 19, 20, 32, 34 | the lower floor to a lock (devices 440 and 439) |
| 35 | outside, over an edge at half a stick onto a ledge 1.5 wide with nothing beside it, by the door's middle |
| 4 | the switch 0 to 3, reached at a run |
| 29, 21 | a flying group has to be down to 0.35 of its strength before device 424 opens; then a platform that goes up again after 400 ticks |
| 31, 26 | the hall past 21: two platforms with a gap between them. What joins them is the moving arm of a big gun (device 412). Volume 48 under the way kills |
| 22, "last" | the lift goes down 27; the last group of eight stands at its foot, with weapons beside it |
| "end" | the closing scene, 5,223 ticks unless skipped |

### The fourth level

- **The yard.** The level begins with waves in a yard before a gate, without a place to
  go to. The driver stands in the yard's middle and goes to those that do not come
  (`HUNTS` has the ways up to them). Four weapons are kept there (`ARMS_YARD`).
- **The gate** opens once the waves are over and the player has it in view, within 30
  degrees of cutscene flag 3. Two strong enemies come out of it whom bullets do next to
  nothing to; no script waits for them, and the unit runs past.
- **On foot** to volume 43, section by section; each has a script that waits in one of
  its volumes and sets a global (`TOLD`).
- **By vehicle** from there to the end, some 1,660 of road (`ROAD`). The level's own
  script ends it in volume 65 and asks for nothing on the way. The road's bad places are
  known: containers before volume 50, a machine at 52, crates at 57, 58 and past 98,
  lips in the floor (`SLOW`), and a big vehicle at the last tunnel's end, where the unit
  gets out and walks round it (`LAST_GAP`).

### The fifth level

- **The long road** (660, `ROAD`) is driven in the empty vehicle at the start. On foot
  it is three times as slow, passes two squads, and has a hole at x 404 to 408.
- **The streets** past volume 114 have two steps: a ramp taken from the west, and a
  jump. In **the yard before volume 24** lies a weapon of six rounds that burst, which
  gets the unit through.
- **The hall before volume 29** is run, and the unit then waits in a niche out of sight
  for global 26 (`SHELTER`), 9,000 ticks at most. There is no way back through it. The
  doors on the deck open on global 33.
- **The bridge** to the end is open on one side; its way has a place every 3.5.
- **The end is on board of something that walks**: script object 102, 25 across. Volumes
  84, 85, 86 and 116 hang on it. The unit waits out of its sight until it has come to
  its last place (global 18), jumps from the rim of the ledge onto its deck (y 637.0;
  from farther back it falls short), beats the six on board from the slope's middle and
  the front stand (`level5_platform.py`), and goes down into 85. Global 3 then ends the
  level. A bursting weapon or a grenade used on board kills the one who uses it. Once
  85's wait has passed, script 263 places a second crew of five on the lower floor, and
  the game makes no checkpoint between the two: a life lost there is the whole platform
  again.
- **Two empty vehicles** (type 6771) stand on the shore before volume 90, at (226.6,
  174.0) and (214.2, 175.3). The driver does not use them.

### The sixth level

A tower, gone down from its top floor (z 75) to its lowest (z 26.5). The unit plays for
the other side here, so other teams are its friends (`FRIENDS`).

- Two opening scenes, each skipped with the A button. The unit begins with a blade in
  hand.
- **A lock** (volume 5) whose first door stays open for whoever is near it: the unit
  stands at its far end.
- **Narrow floors with nothing beside them**, down to a lift (222) that goes by the
  action button. Its position reads 0 up and 1 down. The control answers only a unit
  that looks at it, so the view is turned to it before each press.
- **The room at its foot** has a control to be used before the later waves come (script
  313). It works only for a unit that looks at it.
- **The lower halls** (volumes 51 to 71), then a room whose gallery has two doors, one
  of which opens at random: each is stood before in turn.
- **A flight** (`FLIGHT`) from there to a landing. Script 383 asks once whether the unit
  is in volume 80 and then waits 9,400 ticks at most before it sets global 27. So the
  vehicle dips into 80, goes back to the room where nobody shoots, and lands when the
  global is set. Some twenty hold the landing, so the unit runs through to volume 121,
  which ends the level.

### The seventh level

The same tower, from the landing's door in.

- **A corridor** to volume 13 with two walls across it, each open at one end.
- **The first room** (volume 14): its far door (370) stays shut until a group of thirty
  is beaten, or for 8,000 ticks (script 171). Weapons with a whole charge lie there; the
  unit has a blade and one gun.
- **The passage** to the shaft: of its three aisles the middle one is half shut. A
  gangway 1.9 wide goes on from it over the shaft to the lift: a fight's steps stay in
  its middle, and no weapon is fetched there or beyond it.
- **The lift** (385), 11 by 9.5 with no rail, goes down by itself in six steps once the
  unit has been on it, with or without it. So the unit first beats from the passage
  those it can see on the plate, then steps on, and a step of a fight there has to end
  on the plate. A control stands in its middle.
- **A bridge** 2.0 wide leads to the west side hall, whose weapons a unit with nothing
  left runs for.
- **The hall under the ledge** (volume 21): a jump 2.0 down, with no way back up. The
  unit's stand is an alcove at the north end (`YARD`). Script 224 sends the waves and
  then frees the south door (367).
- **The room between two doors** (volume 22). Script 208 waits until every player is in
  it and door 367 has shut again, goes over to another structure, and frees door 356 on
  the south side. So the unit stands clear of the first door, in a corner beside the
  second (`DOOR`): the doorway is seen from 17 away. The squads beyond are of two sides
  and fight one another, so it waits 300 ticks more before it goes.
- **Round the core**: a passage (24), then two ways to its south side, by the west (26,
  29, 30) and by the east (25, 27, 28), each with squads that are placed as the player
  comes into its volumes. The driver takes the west one, up a ramp from z 20 to 25, and
  so never meets the east's. Volume 31, where both meet, ends the reinforcements. The
  level keeps no weapon on the way: what the unit fires there it brings or takes from
  the fallen.
- **The core** (from volume 32): script 252 places two squads in it and waits until both
  have fallen (`core7`). A scene follows, which leaves the unit inside on the lower
  floor, and the game makes a checkpoint.
- **The core's upper floor** (volume 35, z 30) is reached through the middle and up two
  ramps, round a post between them. Until a player is there script 251 sends squads 60
  to 63, up to 25 of them, from a room to its north, whose door (387) opens from inside
  only. Three that fly (squad 66) come down the shaft: the driver passes them by, and
  does not fire on its way to the lift (`NO_SHOTS`), for a step of a fight there ends on
  the floor below.
- **The core's lift** (372): its plate comes down to a ramp from the upper floor once a
  player has been on that floor, and goes up by the control on it (360, `ride7`),
  through volume 46, to about z 93, where the game makes a checkpoint. The control
  answers from 0.95 away, not from 1.05.
- **The top floor** (script 274, `cut7`): a plate in the middle, a ring round it 1.5
  higher, three necks between the two, and nothing below. It is one object (392), hung
  from a point 22 over it by three parts (378 to 380). Only a blade harms them; each has
  a mark on it (objects 93, 92 and 91), and three blades lie there. The driver fetches
  one, walks to the nearest mark by a graph of the still floor (`WEB`, whose narrowest
  places leave 0.2 beside the unit) and strikes; three blows cut a part.
- **The floor swings with each cut**, and nothing harms the other parts until global 30
  is set again. With two cut it hangs 3.7 to the side and 10 degrees over, so every way
  is turned by the matrix the game keeps for the object (`swung`), and is walked in
  steps of 14 ticks at most.
- **The fight there** is won with the blade: five at once, up to ten more a round, and
  up to eight that fly. Who comes within 2.2 on the unit's own level is struck first
  (`strike`); a blow at one that flies would carry the unit off the floor. The game
  makes a checkpoint with two parts cut.
- **Down again** (`down7`): after the third cut global 3 is set, and another object
  (393) carries the floor, 2.5 lower. The lift's plate waits at that height, and its
  control (361) has power once the floor has stopped.
- **The core once more** (`core8`): script 278 places five squads there, but volume 49
  behind the open north door begins the next script, which takes them away: so straight
  to that door. Then 10 down a shaft (`fall7`), and round under the core to its south
  side (volumes 50, 51), between the pillars and the outer wall. Nobody is fought on
  that way and nothing is fired.
- **Before volume 53** squad 87 waits with blades, and one blow of theirs ends a unit
  with a full shield. They are fought from afar. No step of that fight may leave the
  landing (`under_core`), and what blocks a step is not jumped at there (`brink`).
- **The flight**: a scene behind volume 53 puts the unit in a flying vehicle, which it
  flies low along a line (`FLIGHT`) to the hall of the building the sixth level ends in
  (`fly7`, to volume 54), at full speed: flown slowly the vehicle climbs, and comes to
  rest on a beam. A scene takes the unit out there.
- **Up through that building** (volumes 57 to 83, `UP`), the sixth level's way turned
  round, to the room of the last fight (`boss7`), which ends the level. The more come
  the longer a fight lasts, so the unit runs through. Only at the foot of the ramp
  before volume 67 does it wait, behind a corner that no shot reaches, until three have
  gone up it (`RAMP_LEE`).
- **The last room**: three as strong as the unit's own kind, and only squad 135 counts
  (`ONLY`). The others have their shields back a moment after the fire has gone over to
  another.

### The eighth to the fifteenth level

These have no ways written down. `levels/later.py` has only what each level's scripts
wait for, in their order, and plans the way from one to the next while the
game runs:

- **A goal that is a number** is a trigger volume. It counts as passed once
  the unit has stood in it for 45 ticks, more than the 30 between two looks of
  a script.
- **A goal with a name** has steps: `wait` for something, `use` a control,
  `stand` in a place, `hold` still on a ship or a lift, `board` the car an
  enemy sits in, `leap` crouched from one place to another, or `fall` into a
  shaft or walk straight on where the floors know no way. A step ends by what a
  script or a device says, by presses, ticks or the unit's height; some send it
  back to the goal's first step.
- **A flight** has three: `take` a parked vehicle once the game offers its seat,
  `fly` along a line, to and fro at its end until what is waited for has come,
  and `land`. The fifteenth level's (`fly15`) goes from the platform round to
  the gate, which the great car shoots open.
- **A shaft of the tenth level** is gone down again when its piston has carried
  the unit back up.
- **Boarding**: the action button beside the car, then blows; a tank wants a
  grenade put into it, every second press. With nobody left in it, off again.
- **The last goal of each** (`over8` to `over15`) presses nothing: the level's
  own last script runs its scene and begins the next level. A button would skip
  the scene, so the walk presses none while any scene plays.

The way is planned by a process of its own, over the floors of the map file,
from where the unit stands. A place that held the unit costs more in the next
plan, and so do comrades in the way (but not in every third plan for a goal that
held it) and the edge of a deep drop. A door that nothing in the level ever
opens (with red lights) is a wall in the structures it stands in. Where a level
goes over to another structure in several places, the nearest that leads on is
taken, and not the one the unit has just come back through.

Laying a large structure's floors out takes a minute or two, so they are kept in
`build/play/grids` (from the player's data: `--clean` deletes them), and those of
the next structures are laid out ahead. By hand, from a place to a trigger volume:

    python3 port/play/ways.py --data FOLDER --volumes 107 -- -441.8,31.1,15.7 5

What is not among the floors has to be told: a bridge, a car or a ship that
comes to rest (`machines`: where it was placed, or so far from there; before one
that still moves a goal of its own waits), a column that carries whoever stands
in it upwards (`carried`), and carriers, ramps, gangways that move and tubes that
carry along them (a `fall` step straight over or through them).

**Beside a shaft** the walk is careful: it stands still while the view makes a
wide turn, and a unit pushed off its line goes back onto it before it goes on.
No fight step, side step or jump goes where the floor round the unit ends in a
fall. Where the planner knows no floor any step will do, but in the goals a
level names under `edges`: there only one back to where the unit has walked.
Where the floors end short of a goal the unit hops once toward it, crouched,
from the second time on.

**A control answers** when the line of sight goes through it, from 0.95 away or less, and
most only from their front (`src/player_interaction.cpp`, `src/devices.cpp`). So the
driver steps up to it, aims on both axes before it holds the button, and goes round it
when three presses did nothing. One that rides on a lift is looked for from the lift's
foot: from farther off the game's own record can still have it where it began.

## How far a player gets today

`--drive` plays the game from its start-up to the end of the seventh level.
These are the furthest points it has won its way to, on easy, headless; a person
at a pad goes the same way.

| Level | Played to | How surely |
| --- | --- | --- |
| first, second | their ends | every run |
| third | its end | most lives go at volumes 31 and 26, and at the group round the last lift's foot |
| fourth | its end | some four lives, most in the vehicle or on the way to it |
| fifth | its end | at its best in 27 minutes; several tries at the walking platform |
| sixth | its end | without a life lost, at its best in 27 minutes |
| seventh | its end | in parts, each from the save the one before it made. In one piece from its start to volume 74, in 44 minutes and with fourteen lives lost: 25 minutes to the top floor of its core, 12 from there to the end of the flight. Most lives go on that floor and on the ramp before volume 67 |

**Every level of the campaign has been played.** The eighth to the fifteenth were gone
through goal by goal from their starts, with test settings that are not part of the
driver: nothing harmed the unit, the enemies near it were weak, and in a few places the
unit was put on past a long way or back after a fall. All else came by the levels' own
scripts, the end of each and the start of the next too. That shows what the port runs
there, not that anybody can win it. By this driver alone a unit without those settings
dies too often in all eight; with the rules for weapons, checkpoints and boarding that
`port/winplay` puts into it, one has won six of them on the Windows program (all but the
twelfth and the thirteenth).

**One level after another in one program**: all fifteen begin and run by the level list,
in the Linux and the Windows program. Of the 4 GB of addresses the port's own drawing
takes 0.8 GB on Linux and 1.2 GB on Windows, on every level. A graphics driver that
draws on the processor needs more with each: 2.7 GB on the fifteenth when each is only
looked at for a minute, 3.4 GB on the ninth when they are played through. A new start
gives the room back.

**The campaign for two on one copy** begins on all thirteen levels that two can choose.
Without any aid a pair has played the third level to its end. With the test settings
above pairs have played all the others: the sixth and twelfth in good part, the tenth to
its last fight, the other nine from start to end, in the Linux or the Windows program;
the end of a level led into the next one with both there. Three, with the same settings,
have gone through the sixth and the seventh level from start to end. Two copies on one
computer play the first ticks of a match over the system link; split screen starts a
match on one copy.

**No run stops at a fault of the game.** What ends a try is a life lost, a fall or a
wait the driver does not understand.

### Open places

- **The third level before volumes 31 and 26.** The game may make its checkpoint in view
  of two that shoot from 11 away; set back there again and again, the driver fights
  before the first hit (`early`, `restored`).
- **The fifth level's platform** is won about one time in four: six on its upper floor
  against one unit, and after volume 85 a second crew of five.
- **Bad saves on the seventh level.** The game makes checkpoints in the middle of two
  fights there, with few rounds or a low shield left: at *the lift* and in *the hall
  under the ledge*. A run loses no life there, or up to fourteen.
- **Somebody on the plate of the core's lift.** The driver fights nobody on its way
  there, and two of squads 60 to 63 on the plate ended a unit in 150 ticks.
- **The top floor of the seventh level's core** (`cut7`) has no cover to wait for the
  shield in: it costs four to fourteen lives.
- **From volume 63 to 76** of the seventh level the unit passes between two sides that
  fight along a corridor and a narrow ramp: some seven lives.
- **The eighth to the fifteenth level by an ordinary unit**, without `port/winplay`'s
  rules: the driver knows no cover and no weapons there.
- **Harder settings.** The driver's rules were made on easy. On normal it came to the
  third level's volume 39 in 90 minutes, 29 lives lost. On heroic it has played with the
  test settings above alone: the first two levels, the eighth, thirteenth and fourteenth
  whole, most of the ninth, part of the third, the twelfth to its last fight and the
  fifteenth to its flight.
- **Two copies past the first seconds of a match**: no driver plays it.
- **A busy machine.** Under some 10 frames a second a push of the look stick is rough
  and fights go worse ("held still by the sampler" in the report).

## Watching the game from outside

`--watch` takes a place in the game's memory as a chain of its globals
(`port/link/README.md` has the form). The ones a new watch most often needs:

| What | Place |
| --- | --- |
| the player's unit | `unit=g_player_records->0x44->0x2c` |
| an object's record, by the unit's number | `g_object_headers->0x44->8+[unit&0xffff]*12->` and an offset: place `0x64:float3`, facing `0x18c:float3`, body and shield `0xe4:float4` |
| a script global N | `g_hs_global_values->0x44->(0x20ec + 8 * N)`, its low half |
| the trigger volumes | from `g_scenario->0x10c`, 0x44 bytes each: forward at 0xc, up at 0x18, position at 0x24, size at 0x30 |
| a device group N | `g_device_groups->0x44->(4 + 12 * N)` |
| the actors | the first 32 records of `g_actors`, 0x888 bytes each (`include/squads.h`) |

`driver/watches.py` has many more, most with the source file that gives their layout.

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
