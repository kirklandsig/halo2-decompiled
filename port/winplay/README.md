<!-- port/winplay: the run harness that plays the whole game's Windows image under Wine: what it does, how it is run, the
     rules it plays by, how far the player gets, what is open, and its tests. -->

# Playing the Windows image (`port/winplay/`)

Most players will run the port's Windows build. This folder runs that build, the whole game as one Windows program,
under Wine on a Linux machine with no window and no sound, and plays it: from start-up through the menus, the first
two levels and on through the campaign, by a scripted gamepad that a harness steers from outside. It is there to show
that the Windows program goes as far as the Linux one does, with either C library, and to say where and why it stops
when it does not.

It drives the program through its settings and its gamepad only. It adds no code to the port, changes no game file,
and writes nothing into the game's memory. What it needs to know (where the player stands, what a script waits for,
which door is shut) it reads from the running process.

## The files

Four of them are commands: `run.py`, `games.py`, `driven.py` and `test.py`; `plan.py` is one too, for its `--check`. The
others are parts of these, each with a first line that says what it is for.

| Files | What they are for |
| --- | --- |
| `run.py`; `options.py`, `dry_run.py`, `session.py` | the harness: builds the Windows image or takes one that is there, runs it under Wine, plays it, and writes a report. Its options and which of them go together, a run's commands without the run, and one run from its files to its report |
| `image.py`, `wine.py`, `drives.py`, `paths.py` | the link and what an image says of itself; Wine's prefix and the program's environment; the folders it sees as drives, and the saves; where everything lies |
| `memory.py`, `watched.py`, `elf.py`, `room.py`, `script_threads.py`, `carriers.py` | what is read of the running program: values by their names in the source, the room left for its addresses, the level's scripts, the objects that carry a box or a floor |
| `faults.py`, `fault_places.py`, `fault_record.py`, `files_opened.py` | why a run stopped: the program's own account of a crash, the host's record of a signal, the files the program asked for |
| `pad_scripts.py`, `pad_notes.py`, `title_times.py`, `follow_pad.py`, `live_pad.py`, `pad_library.py` | the gamepad: the script a run reads and when it begins, what the program says of each step, and the two ways of playing it while the run goes |
| `player/` | the player: the look tests and the first two levels (`view.py`, `device.py`, `guide.py`, `volume.py`), and every level after them (`level.py`, put together from a file for each thing it does: what is waited for, ways and walking, fights, doors, switches, flights) |
| `plan.py`, `planning/` | ways through a level over its collision mesh, in a process beside the harness; `--check` tries a way file with no game running |
| `report.py`, `report_words.py`, `player_report.py`, `level_report.py`, `run_summary.py`, `frame_compare.py` | the report, and two runs compared |
| `geometry.py` | the few sums on places and angles that all of these share |
| `games.py` | games of two people, one screen split for two or two programs over a network, each played to its own end: from the pause screen, by the score, by the time |
| `driven.py`, `driver_rules/` | the same image played by port/play's driver, and what the program holds of memory and handles written down as it goes; the rules that the driver gets here on top of its own |
| `test.py`, `tests/` | the checks: no game data, no Windows image and no Wine needed |
| `scripts/walk.txt`, `scripts/look-walk.txt` | a second gamepad script for `--then`: sticks only, a round of 60 s and one of 20 s |
| `ways/level-way.txt`, `-2`, `-3`, `-4`, `-5`, `-12` | the ways the player is led by on the campaign's third to seventh level and on its last. A level is known by its count of trigger volumes: 52, 132, 117, 123, 130 and 81 |

It reads other folders of the port and never changes them: `port/link.py` builds the image and reads its running
program; `port/play` has the gamepad scripts for the menus, the script reader, the frame keeper, the copying of saves,
the letters maps are called by, the game's rule for the look stick and the driver of `driven.py`;
`port/online/menu_fight.py` has the classes that read a level's mesh and the players of `games.py`,
`port/online/menu_run.py` its walk through the menus, and `port/menus/run.py` the readers of the lists. Maps are named
by letters everywhere, in the reports too: map A is the menus' map, map B the common resources, map C the first
campaign level, map D the campaign's common resources. The key to the letters stays under `build/`.

## How a person runs it

### Under Wine, from a checkout

You need Linux, Python 3 with its standard library, the port's compilers (clang and lld-link), Wine with 32-bit
programs, and your own copy of the game's data: a folder that holds the disc's `maps` folder. From the checkout's
root:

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

`DATA` is the folder with `maps` in it, `FILE` the player's own copy of the game's executable, without which no level
loads. Both are only read.

The campaign is played from start-up by all the answers together. This is the longest form:

    python3 port/winplay/run.py --script campaign --difficulty easy --script-hold 8 \
        --pad follow --answer-view --answer-device --answer-volume --volume-next --answer-level --answer-revert \
        --scripts 2 --plan-ways \
        --level-way port/winplay/ways/level-way.txt --level-way port/winplay/ways/level-way-2.txt \
        --level-way port/winplay/ways/level-way-3.txt --level-way port/winplay/ways/level-way-4.txt \
        --level-way port/winplay/ways/level-way-5.txt --level-way port/winplay/ways/level-way-12.txt \
        --watch-every 0.1 --graphics software --env HALO2_PORT_DRAW_FRAMES=11 --every 10 \
        --keep-saves mine --seconds 9000 --data DATA --xbe FILE --name campaign

`--watch-every 0.1` matters in a fight: the view is steered at each read. `HALO2_PORT_DRAW_FRAMES=11` draws one frame
in eleven, so that the software renderer does not hold the game back. A later run can begin from a save of that one
(see "Saves"):

    python3 port/winplay/run.py ... --save-at 90,85 --keep-saves mine     # saves before volumes 90 and 85
    python3 port/winplay/run.py ... --saves-from mine-90 --seconds 1800   # the same options, no --script, no --difficulty

Afterwards:

    python3 port/winplay/run.py --report-only --name campaign     # a finished run's report once more
    python3 port/winplay/run.py --compare first build/play/first/report.json    # against a Linux run
    python3 port/winplay/run.py --clean            # deletes every kept frame, save and scratch folder
    python3 port/winplay/run.py --delete-prefix    # deletes the harness's Wine prefix, 1.4 GB
    python3 port/winplay/plan.py --check port/winplay/ways/level-way-3.txt --data DATA

### Games of two people

    python3 port/link.py --compiler clang --tag T --game-opt 2 --port-opt 3 --no-loops --windows
    python3 port/winplay/games.py --tag T --players split --library both --data DATA --xbe FILE --name split
    python3 port/winplay/games.py --tag T --players network --library msvcrt --data DATA --xbe FILE --name network

`games.py` goes through the menus to a lobby with two players, sets the score to win and the time limit in the lobby's own
game options, starts the game, plays both players until it is over, waits for the results, goes back to the lobby and starts
the next one, once for each of `--ends`. The account, `build/winplay/NAME/games.txt`, has the second each game began, its
results came and the lobby was back, how it ended, and WHOLE only when every program did all of that and none crashed. The
first run copies the maps, about a minute; `--keep` keeps the drives with those copies and `--drives-from RUN/COPY` starts
the next run with them.

### The campaign by port/play's driver

    python3 port/winplay/driven.py --tag T --library ucrtbase --difficulty easy --seconds 7200 \
        --keep-saves mine --data DATA --xbe FILE --name sitting
    python3 port/winplay/driven.py --tag T --opt menus=saved --opt resume=GOAL --saves-from mine \
        --data DATA --xbe FILE --name onward
    python3 port/winplay/driven.py --tag T --script split-campaign --difficulty easy --seconds 7200 \
        --data DATA --xbe FILE --name two

`port/play/drive.py` knows its own ways and waits through the campaign and plays them on the Linux program from inside
`port/link.py`. `driven.py` hands it the same readings of the Windows program, so what it finds on one holds on the other. Its
options (`--opt`, port/play's README) and its log are the same. The last of the three is the campaign for two on one split
screen: the driver makes the presses of both gamepads through the split screen lobby, plays the first player as in the
campaign for one, and walks the second one after it. `--opt players=3` or `4` adds the others, which the program allows as an
experiment; `--opt resume=GOAL` begins with the level that has the goal.

**What it adds to the driver.** The files of `driver_rules/` have rules for the later levels, each a class whose methods stand
before the driver's own. One is left out where the driver lacks what it goes by; the driver's log names those that play.

- `arms.py`, **the weapon in hand**: the game's own definition of a weapon says whether it fires as long as the trigger is
  held or once for each pull, how soon it can fire again, and whether it has rounds, a charge or neither. The trigger is
  pulled by that, and a blade counts as empty.
- `arms.py`, **weapons that lie about**: with 24 rounds or fewer the unit looks through the game's own list of objects for the
  nearest weapon within 12 that has more in it than it has left. It walks straight only where the floor is known to go on,
  else by a planned way, and never to one more than 0.9 below, for there may be no way back up. One within 4 is fetched
  before the fight goes on. With 12 rounds or fewer it fetches one while nobody is near, and fires only from within 4.5.
  After four in a minute that left it with nothing in hand it goes on without.
- `arms.py`, **armoured enemies**: a squad of two at most, from whose units five blows took nothing. The unit steps back from them,
  farther than from others, fires, and throws a grenade every 60 ticks from 3 to 8 away; with nothing in hand it runs on past.
- `arms.py`, **on what moves**: where a level holds the unit still, on a ship or a lift, it fires as far as 14 and never goes
  back along its own trail. An enemy there is where its body is, and not where the game last noted it.
- `last_fight.py`: the last opponent can be hurt only while one of the level's numbers counts down, two to three seconds in
  every seven or so. Between these times the unit walks round the floor's outer ring, away from blows it does not survive,
  to an opening from which its next shots will reach. On the ledge before that floor it does not fight: a step to the side
  there is a fall. And the way out of the spaces under the walkway of the hall before, which the planner does not know.
- `boarding.py`: the ninth level's last fight, which is won on the opponent's car. The level's script looks for 150 ticks
  after a player has boarded it; if the opponent has any strength left by then, the player is thrown off and the next one comes
  whole. So the car goes before its guards while it is in reach, and on it the unit does nothing but strike.
- `stretches.py`: **hard stretches**, by what the level's own script does there. Where it sends in new enemies until the
  player has reached the next volume, the unit runs, armed first where a weapon lies near. At other places it beats
  everybody near it first, or waits a step back for those who come. The twelfth level's last fight it waits out.
- `checkpoint.py`: a script asks for a checkpoint once, and the game then has eight seconds to find the player safe three times
  in a row. While it waits the unit stands still, or goes back once by the places it came by, out of the sight of whoever is
  in the way; for a request without an end it stops no longer than for another. A unit that walks on begins each of its lives
  before that room. On a lift or a car it stops for nothing, and what it was carried away from is no way back.

`held.tsv` gets a row every ten minutes (`--record`): the program's memory, resident and its own; the addresses taken below
4 GB and the largest free piece; the host's open files, threads and mapped pieces; and the open files of Wine's server, which
keeps the program's own handles for it. All programs in one prefix share that server, so a long sitting is best given a
prefix of its own (`HALO2_PORT_WINPLAY_PREFIX`).

Two copies of the port on one computer need a network port base each. The harness gives every run a base of its own that
nobody else holds when it starts; `--env PORT_ONLINE_PORT_BASE=N` (with `--env PORT_ONLINE_LINK_BASES=...`, as
port/online's README gives them) sets it by hand, for two copies that are to find each other.

### On Windows

The harness itself is for Linux. It finds the game's process and reads it through `/proc`, so `--watch`, `--scripts`
and every answer that steers the gamepad work on a Linux host only.

The image it runs is the player's, and needs nothing of this folder. A person on Windows gets the program in a folder
with its `play.cmd`: `port/link/player_folder.py --windows DIR` makes it, `port/link/README.md` says how, and
`port/README.md` has the list of things to try on a real Windows PC. **This folder's runs are all under Wine. None has
been made on a real Windows PC.**

## What a run is

**The image.** `run.py` calls `port/link.py --windows` with the options a player's program is built with and the tag that
`--tag` names. One build makes an image for each C library: `msvcrt`, the older system library, and `ucrtbase`, today's.
`--library` says which one runs. The harness builds again only when other settings are asked for, or with `--rebuild`.
`--image FILE` runs an image from elsewhere, with its map beside it. When the link refuses, the harness stops before Wine
starts and says which option of the link lets it go on, or gives the link's own words where none does.

**Wine.** No window can open: `DISPLAY` and `WAYLAND_DISPLAY` are taken out of the environment of every Wine command,
so Wine has no display driver. Wine runs in a prefix of the harness's own, made at the first run, in
`halo2-port-winplay/prefix` in the user's cache folder. A prefix has a link to the whole disk in it, so it is kept
outside the checkout, where nothing that searches the checkout can follow it. A folder inside the checkout is refused,
and so are Wine's default prefix, the home folder, and any folder with things in it that the harness did not make: it
knows its own by a file it writes there. It never runs `wineboot` and never stops a Wine server by name.
`--delete-prefix` waits up to a minute for the server of the last run to end by itself.

**The settings the program gets.** The data folder as `d:`, a fresh scratch folder for the drives the game writes, the
gamepad script, the renderer, the time limit, and the executable's path when one is given. Host paths are spelled for
Wine's `Z:` drive. No other `HALO2_PORT_` setting of the caller's reaches the run, so no window and no sound; `--env`
adds one on purpose. The harness counts the data folder's files and bytes and notes its newest change time before and
after a run, and says whether they are the same. It never names the executable, or anything read from it, in a report.

**The time limit** is the program's own: it ends itself with status 5. The harness stops only what it started, by its
process group, and only when the program is still there `--grace` seconds after its limit or when the harness itself is
stopped. The scratch folders are deleted either way.

**What a run leaves** is `build/winplay/NAME/`:

| File | What is in it |
| --- | --- |
| `report.txt`, `report.json` | the settings; how far the run came; where and why it stopped; each part's account |
| `frames/` | the frames kept. They show the user's data: look at them, describe them in words, delete them |
| `progress.tsv` | every frame number seen, with its run second |
| `level-live.tsv` | what the level answer does, a row a step, as it happens: run second, body and shield, rounds |
| `scripts-live.tsv` | the level's script threads as they change; `scripts.tsv` and `samples.tsv` at the end |
| `watch.tsv`, `answer.tsv`, `device.tsv`, `volume.tsv`, `level.tsv` | the values read and the pushes made, one table for each answer |
| `room.tsv` | once a minute: memory held below 4 GB, and the largest free piece of it |
| `stdout.txt`, `stderr.txt` | the program's lines |

Two files a person can put there while the run goes: `save-now` asks for a save at once, and `plan-now` asks the
planner for ways ("Ways asked for", below).

**Where it stopped.** At a crash the report gives the start-up's own account read by the image's map: the exception,
the function, offset and source file, the address read or written, and the callers on the stack (only words that follow
a call instruction in the image's own code). A program that ends by a signal of the host's leaves no such account; with
`--fault-record` the host writes its own record, which the harness reads into the report and deletes. That record holds
no memory of the process: only registers, the mapped ranges and the mapped files' names, and the harness makes sure of
it before the host may write one. Such ends are faults on threads that the host's graphics driver makes for itself with
the Vulkan renderer, which Wine cannot take. With `--graphics software` there are no such threads. An end by signal 11
right at the time limit, after the program's last line, is Wine losing the exit status, and no fault.

**Comparing.** `--compare` puts two runs' frames side by side: those kept under one number, those with the same checksum
under any number, and screens with the same count of lit pixels. Each kept frame has two counts against the one before:
pixels that differ at all, and colour values that differ by 16 levels or more. The first says whether the picture moved,
the second whether it is another picture.

## The rules the harness plays by

### Presses

The game reads the gamepad once for each frame it draws, and takes a press as it goes down, by the screen that is up at
that moment. A press is lost when no frame is drawn while it is down, or when it goes down before its screen is there. A
busy machine draws a menu frame every few seconds, so:

- **`--script-delay auto`**, the default, moves the whole script later by the title screen's time as measured in this
  machine's earlier runs (`build/winplay/title-times.tsv`), 5 s after the latest of the newest 12. A run whose first
  press the title screen cannot have taken is started again, twice at most. This needs a frame asked for (`--every`).
- **`--script-hold 8`** holds every press at least 8 s, so that it spans two frames.

The run reads a changed copy of the script; port/play's file stays as it is. `--then` puts a second script after the
first, `--then-repeat` repeats it to the time limit.

**Who plays the pad** (`--pad`): `script`, the program's own script reader, as port/play uses it; `follow`, the same
reader on a copy that it goes on reading, to which the harness adds lines while the run goes; `live`, the harness
itself, through a stand-in gamepad library built from port/runtime's test, whose record it writes. The answers below
need `follow`. A line's length is given in the game's own reads of the pad, or in its ticks where frames come fast, so a
push is equally long at any speed of the machine.

### The first two levels

Each answer goes on where the one before it ends.

- **`--answer-view`**: the second level asks the player to look up, down, up and down. Each answer is a few short taps
  of the look stick, judged by the level's own two counts (`--look-by counts`): once the view is 15 degrees past level
  the way asked, the test passes. A push held too long counts as a wish for inverted look, so taps end at the threshold.
  Then the player walks, in a widening square, until the next answer takes over.
- **`--answer-device`**: walks to the tutorial's control, stands before its front within 0.72 of its middle (the game
  switches it on only then), looks at it, and presses the action button until its device group reads 1.
- **`--answer-volume`**, **`--volume-next`**: walks back by the player's own path into the volume the level waits for
  next, is lifted to the next floor, and walks into the volume there. A ride ends the level.
- **`--answer-follow`** instead walks after the level's guide. It is not needed to get on.
- **`--answer-revert`**: should the player die there, the look tests come again and are answered again.

### What a level waits for (`--answer-level`)

From the third level on, one answer plays every level. A level's story goes on when its scripts' waits pass, and most
wait for the player's unit to stand in a box, a *trigger volume*. With `--scripts` the harness reads the script threads
as they run, and with them the volume each one tests.

- It goes for a waited volume, stands in it until no thread has tested it for three reads in a row, and takes the next.
- **Order.** With `goals` in the way file only those volumes are gone for, in that order. Without them a volume that has a
  way near the unit goes first, then the nearest.
- **Standing.** When the script that waited goes on to something else (a squad's end, a machine), the unit stands where the
  wait passed until that script waits for a volume again or ends, 600 s at most and longer while the script gets on. The
  game moves a machine only while a player sees its part of the level, so walking off can stop the story. From 75 s on
  the view is turned now and then for the same reason.
- **A squad's end.** When a script counts the living, the unit goes for them after 20 s, by straight pushes and then by
  planned ways. If nobody is found for 60 s it looks three times as far, and after 150 s it goes back to the checkpoint,
  but not where the next goal is a flight that is still too early.
- **A change of structure.** A level is made of parts, and a script may wait for another part to be the current one. The
  level's own table says which volume changes it, and the unit goes there.
- **To be out of a volume.** Some waits pass only with the unit outside. It walks the file's way, which ends outside.
- **A volume on an object** goes where the object goes. Its place is worked out as the game does it, and the wait is taken
  up while the object stands.
- **A wait that can never pass** (a block that always ends in false) is left alone and named in the report.
- **A set back.** When the game's clock falls, the level went back to a checkpoint. All waits are read anew, and the unit
  stands until its shield is whole before it walks on, unless it is hit there. When the count of trigger volumes changes
  too, it is another level. The fall at the end of a level's opening scene is no set back.
- **Nothing to go for.** On a level with goals, when no script has asked for one for 6 s, the unit joins a way on that
  begins at once (`onward V W 0`) and passes near it, each once after a set back. It goes back for its shield there too.

### Going there

1. **The way file's way**, when one of its places is within 6.0 of the unit at its height. It is joined at the nearest
   place, with every way of the file that leads into it before it.
2. **A planned way** (`--plan-ways`): `plan.py` reads the level's collision mesh from the running game and finds steps,
   drops and jumps to a place in the box. It costs 0.1 to 10 s. For a way to a weapon the floors of an object that carries a
   volume's box count too: an arena can be one. Loose crates and vehicles are not in the mesh; what stands
   on a leg that holds the unit is read from the game and kept clear of in the next plan. Four plans for a wait. A plan
   that is answered after the unit has left the place it was asked from is dropped and asked for again.
3. **A straight walk**, then **a search** over cells 1.0 wide (`--level-cell`), each open until a step into it fails, and a
   finer one near a box on another floor (`--level-fine`). The search ends as soon as the unit comes across the file's way.

A push is the move stick straight at the next place, as long as the distance needs by what earlier pushes moved the unit.
It is judged from the unit's own record and not from the camera, whose direction is as old as the last frame drawn
(`--camera-walk` goes by the camera). Three pushes that gain nothing lead one place back; after three such steps the way
is left. A unit that falls off a way goes on from the nearest place at its height.

**Doors** are machines, and no part of the mesh. The harness reads each door's state. At a shut one the unit stands
beside it for up to 25 s, since most open for a unit that is near. A way left at a door that stayed shut is taken up
again when the door opens. Where the file has another way (`or`), that one is tried. A door whose own flag says that it
opens for nobody (a script lets one of two go, by chance) is not waited at: the other way is taken at once.

**The clock.** A unit that does not get on for 240 s goes back to the level's checkpoint, by the game's own save and quit;
so does one that dropped 2.0 or more off its way where no way leads up again. Getting on is: a new place, the next place
of a way, a wait passed, a script that does something else, a fight, a weapon fetched. The clock stands still at a door
that a group keeps shut, for 900 s at one door. Three times in a row from one checkpoint at most; then it is let be.
`--no-go-back` turns this off.

### Fights

- **Who is an enemy**: a biped whose team is not at peace with the player's, by the game's own table of teams. On the
  sixth level the player's friends are others than on the levels before it, and the table knows. With a planner, only
  one that a free line reaches counts, checked every 0.4 s; without one, everybody near does.
- **When**: with one within 4.0, or within 6.5 after a hit, 7.0 for one with a shield. The walk stops. A way that is run
  does not stop for a fight unless it is blocked.
- **The aim** is by the game's own rule for the look stick (dead zone, curve, speed, the help near an enemy), read from
  the running game and worked backward ten times a second, with the enemy's own movement led. The view comes from the
  player's control record. A push lasts three frames at the least: the game holds the stick for the whole of one, and on a
  busy machine shorter pushes would swing the view to and fro.
- **Fire**: the trigger is held while the view is on the enemy, for a weapon that fires on while it is held. One that gives a
  shot a pull is pulled every 8 of the game's ticks, one that gives a few a pull every 13. The weapon's own definition says
  which it is; where that cannot be read, a magazine of 40 or fewer means pulls. A weapon that heats is let go at 0.6 of its
  most and fired again at 0.25. An enemy whose shield is down is finished first. Grenades go at a shielded enemy or a group,
  2.8 to 7.5 away, three a fight.
- **Distance**: from an enemy with a shield the unit walks backward while it fires, since one stroke of such an enemy
  kills. One within 1.1 is struck when nothing is loaded.
- **Retreat** (`--no-retreat` turns it off): with a shield under 0.45 and no enemy within 3.0 the unit goes back along its
  own track to where its shield was last whole, or by a `cover` line's places, stands until it is whole again, and goes on.
  A track begins anew at a jump or a fall; one shorter than 4.0 is replaced by the way's own places, for 8.0. With nowhere
  to go back to the fight goes on.
- **Weapons**: the one in hand is changed when it is empty and loaded when nobody is near. With 40 rounds or fewer the unit
  goes to a weapon within 6.0, with 150 or fewer and nobody about to one within 14.0 by a planned way. One whose way is over
  4.0 and more than three times as long as the weapon is away is let be: it lies on another floor. The game gives rounds
  to a unit that passes within 0.66 of a weapon of a kind it holds. It takes an item for free only when its own flag says so
  or a crate or a machine holds it. A charge counts as rounds, 80 when whole. A kind that is held full is not gone for, and a
  weapon with a charge that fires nothing in 4 s of the trigger (a blade) counts as empty and is not picked up again, but
  for a `cut` line.
- **Vehicles** that will pass near the unit are stepped aside from.
- **A door held open.** A door does not shut while a unit that is not marked dead is in its reach, and a script may wait for
  the shut door behind the player. When the unit itself is what holds it, it goes on into the volume, to a place out of
  reach. With the unit 20 s in a waited volume and an enemy at the open door, the enemy is gone for, 90 s at most, also one
  with nothing left of its body that only seems dead; then the unit goes back into the volume.
- **After** 60 s, or when nobody is within 4.0 and nothing has hit the unit for 8 s, the walk goes on; not while the shots
  still tell on somebody within 6.5, whose shield would be whole again at the next meeting.

**On board of an object** (`deck` lines) the fight has rules of its own, since its floors have edges: one post where
enemies come singly, no backing away and no retreat, the roof or a pillar to hide at while the shield fills, a grenade
down the slope to call those below, and down into the volume only when it is quiet.

**A switch** is used from within 0.7 with the view on it, the action button held for 10 reads: at a way's end by a `use`
line, in the middle of a way by a `press` line. After a `press` the harness looks at the level's machines nearby and goes on
once one has moved; if none does it presses again, 6 times at most.

**In the air** (`fly` and `board` lines). The unit walks to a vehicle by the `board` line's place that nobody drives,
takes its seat from behind, and flies along the `fly` line's places: the move stick ahead, the view on the next place, by
the same rule as the aim. At the last place it leaves the seat. Fights, retreats and waits stand still meanwhile. While the wait
that leads to a flight is too early (`after`) the unit stays by the vehicles and goes after nobody.

### Way files

A way file is plain text with one line for each thing the harness should know. `#` begins a comment. Places are three
numbers, x forward, y left and z up, in the frame of the level's `start` line; each is a place of the unit's centre,
0.35 over the floor. A file is for one level, known by its count of trigger volumes. `--level-way` is given once for each
file. A file changed while a run goes on is read again before the next wait.

| Line | What it says |
| --- | --- |
| `level N` | the file is for the level with N trigger volumes |
| `start X Y Z DEGREES` | the frame: the player's start and which way it faces. `0 0 0 0` is the world's own |
| `goals V V/W sN sN/V ...` | the volumes the story leads through, in order. `V/W`: either will do; `sN`: the level's structure N; `sN/V`: structure N by volume V, for a level that goes back to one it has left |
| `way V  x y z  x y z ...` | the places to walk when a script waits for volume V; several lines go on from each other |
| `or V N  x y z ...` | the Nth other way to V, for when a door on the way before it stays shut |
| `run V`, `dash V` | the way is run: several places a push, no fight, begun with a whole shield. A dash keeps the stick over between pushes |
| `rest V  x y z` | on such a way, a place to stand at until the shield is whole |
| `jump V  x y z` | the leg to this place is a jump, crouched in the air: a step up of 0.9 to 1.3 |
| `leap V  x y z [RUN]` | the leg to this place is a run of RUN (1.2) and a jump over a gap |
| `hold V  global G is/not N ... [most S]` | the unit stands, and goes for nothing else, until these script globals read so, 900 s at most |
| `after V  global G is/not N ... [most S]` | the wait for V is too early until then; the others are gone for |
| `onward V W [S]` | after S seconds (40) of a stand for V's script, on by the way to W; with 0, from inside V's box at once. Where no script waits for the next goal, the level's story has to be walked by such lines. A W with a `fly` line is flown to, though no script asks for it yet |
| `once V V ...` | goals that are gone for once, whichever script asks for them again |
| `over V  global G is/not N ...` | the goal V is past once these script globals read so, though a script asks for it: a run from a save has not seen it pass |
| `edges V V ...` | on the way to V, and in a stand after it, the unit backs away from an enemy or steps aside from a vehicle only to where it or the way has been: there are edges beside the floor. A push that gained nothing is made again with a jump there only at a place that is higher, since a jump on to a window's sill ends outside it |
| `stand V  x y z` | where to stand once the wait for V has passed. With V in an `edges` line too, the unit goes back there and stays while every other wait is too early or none is asked for: a lift's plate with no rail, a door's cover beside a ledge under fire |
| `stay V  x y z` | while a door further on is shut the unit comes no nearer than this place, 300 s at most. For doors that the level's scripts open, not for one that opens when somebody comes near |
| `look V  x y z` | while the wait for V is too early the view rests on this place |
| `use V  x y z` | a switch at the way's end that sets going what carries the unit on |
| `press V  x y z` | a switch beside the way, used as the unit passes it |
| `board V  x y z ...`, `fly V  x y z ...` | where vehicles stand that the way to V is flown in, and the flight's places |
| `cut V [global G is/not N ...] A/B ...`, `blade V  x y z ...` | things that hang there and that only a blade takes anything from: script object A, struck from where script object B is. They are struck down before the walk to V goes on. The second line says where such blades lie; with more places than one, only a kind of weapon that lies at two of them counts as a blade |
| `deck V ...` | the box and the places of a fight on an object that moves, in that object's frame |
| `cover V X0 X1 Y0 Y1 [Z0 Z1]  x y z ...` | from inside this box a retreat goes by these places, out of the enemies' sight |
| `avoid V X Y R` | the search and the planner keep out of this circle |
| `hole X Y Z R` | a hole within R of a place on a floor of height Z: every push that would lead over it, in a fight, a retreat or a fetch too, is turned to pass by its rim |

**Checking a file.** `plan.py --check FILE --data DATA` reads the user's own copy of the level in place, with no game
running, and prints numbers only: the legs that cannot be walked on the level's floors, the places with no floor or an
edge within 0.25, and the weapons that lie within 3.0 of the way, with how near it passes. It takes 10 to 40 s. Jumps,
leaps, and legs over machines and objects are listed as legs that cannot be walked, and should be. A place on a lift's
platform is listed as one with no floor.

**Ways asked for.** With `--plan-ways` a file `plan-now` in the run's folder is answered in `plan-now.txt`. Each line is
`FROM TO`, each a volume's number or `X,Y,Z`; FROM may be `here`. The answers are places ready for a way file.

### Saves

The harness saves as a player does, with the pause screen's save and quit, and goes on from the menus. The game keeps
its newest checkpoint, **not the place the unit stands at**, and what was done after it has to be done again: a save too
early can cost a won room. `--save-at V,W` saves before the waits of these volumes are gone for, or before the first
wait after them at which the game's checkpoint is at most 30 s old, by the game's own record of it; `--keep-saves NAME`
keeps a copy of the player's profile each time, in `build/winplay/saves/NAME-V`; `--saves-from NAME-V` begins a run
there. Such a run is in play after about 145 s, against 900 s to the third level and some 8,600 s to the fifth from
start-up. A save that the Linux build's run made can be used too: copy its two folders to `build/winplay/saves/NAME-V`.

### Reading the game's own values

`--watch SPEC` reads one value of the running game every `--watch-every` seconds, through `/proc`. A spec is a global's
name in the game's source, then steps, then a kind.

| Step | What it does |
| --- | --- |
| `+N` | adds N to the address |
| `->N` | reads the pointer there and adds N |
| `@N`, `#N` | the object whose handle is there, N into its data or into its header |
| `%N` | the device group whose index is there |
| `!N` | the tag whose index is there, N into its data |

Kinds: `u8`, `u16`, `u32`, `u64`, `i16`, `i32`, `f32`, `f32x2`, `f32x3`, `f32x4`, and `unit`, an object's centre by its handle.
`camera` and `player` are ready-made specs. `sound-work` counts the game's calls for sound work.

`--scripts` reads the script threads with port/link.py's own reader, and `--script-bodies` every script's body once a
level. Neither stops the process.

## Every setting

| Option | Default | What it does |
| --- | --- | --- |
| `--name NAME` | `play` | the run's folder under `build/winplay/` |
| `--tag TAG` | `winplay` | the link's tag, `build/port/TAG` |
| `--library msvcrt/ucrtbase/both` | `msvcrt` | which C library's image runs; `both`: one after the other, then compared |
| `--image FILE` | | run this image, build nothing |
| `--rebuild` | | build anew |
| `--port-opt N` | 3 | the link's own option of that name |
| `--define`, `--link-arg` | | passed on to the link (`--link-arg=--game-opt --link-arg=1` for a game that is optimised less) |
| `--allow-left-out`, `--allow-missing` | | an image for a scratch run although files or names are lacking |
| `--jobs N` | | compilers at once |
| `--data FOLDER` | `$HALO2_PORT_DRIVE_D` | the folder that holds `maps` |
| `--no-data` | | run without it |
| `--xbe FILE` | `$HALO2_PORT_XBE` | the player's own executable |
| `--xbe-beside` | | do not name it to the program; put it beside the data by a link, so that the program finds it itself |
| `--graphics vulkan/software` | `vulkan` | the renderer |
| `--seconds N`, `--grace N` | 120, 180 | the time limit, and how long after it the harness waits before it stops the program |
| `--env NAME=VALUE` | | a setting for the program |
| `--prefix FOLDER` | `$HALO2_PORT_WINPLAY_PREFIX`, else the cache folder | the Wine prefix |
| `--wine COMMAND` | on the path | which Wine |
| `--wine-debug CHANNELS` | `-all` | Wine's debug channels |
| `--trace-files` | | list each file the game opened, by Wine's file channel; half as fast |
| `--fault-record` | | the host's record of an end by a signal |
| `--new-threads` | | a line for each thread as it begins and ends |
| `--script NAME` | | a gamepad script of port/play, or a path |
| `--script-delay`, `--title-margin` | `auto`, 5 | see "Presses" |
| `--script-hold N` | 0 | the least a press is held |
| `--difficulty easy/normal/heroic/legendary` | `normal` | taps added before the press on the difficulty screen |
| `--then`, `--then-at`, `--then-repeat` | | the second script |
| `--pad script/follow/live`, `--pad-library FILE` | `script` | who plays the pad |
| `--skip-scenes` | | taps the A button during the first scenes; one read long, it has not ended any |
| `--answer-view`, `--look-by counts/camera` | | the look tests |
| `--answer-device`, `--device-object`, `--device-group`, `--device-flag`, `--device-near` | 79, 6, 1, 6 | the tutorial's control |
| `--answer-follow`, `--follow-object`, `--follow-near`, `--follow-press`, `--follow-buttons`, `--follow-press-every` | 168, 1.5 | the guide |
| `--answer-volume [N]`, `--volume-player`, `--volume-global`, `--volume-wait`, `--volume-next` | 0, 166, 43, 600 | the second level's volumes |
| `--answer-revert` | | the look tests again after a death there |
| `--answer-level` | | the later levels |
| `--level-way FILE` | | a way file; once for each level |
| `--plan-ways [FILE]` | `port/online/menu_fight.py` | planned ways, and who can be seen |
| `--level-tests LIST` | 32,33,34 | the script functions that test a volume |
| `--level-cell N`, `--level-fine N` | 1, 0.5 | the searches' cells; 0 turns one off |
| `--no-fight`, `--no-retreat`, `--no-go-back`, `--camera-walk` | | turn a rule off |
| `--save-at`, `--keep-saves`, `--saves-from` | | see "Saves" |
| `--frames`, `--exact-frame`, `--every N`, `--at`, `--png` | | which frames to keep |
| `--watch SPEC`, `--watch-every N` | , 1 | values read |
| `--scripts [N]`, `--script-bodies`, `--script-places` | 2 | the script threads read every N seconds; their bodies; every thread's place |
| `--dry-run`, `--report-only`, `--compare A B`, `--clean`, `--delete-prefix` | | no run |
| `games.py --players split/network`, `--ends LIST` | split; pause,score,time | one program or two; how the games end, one after another |
| `games.py --score N`, `--time-limit N`, `--game-seconds N` | 5, 300, 45 | the score to win; the time limit in seconds, the nearest the game offers; the play before the pause screen ends a game |
| `games.py --keep`, `--drives-from RUN/COPY` | | keep the drives; begin with a kept run's |
| `games.py --draw-frames`, `--frame-every N` | 1s, 10 | `HALO2_PORT_DRAW_FRAMES`; seconds between two kept pictures |
| `driven.py --driver FILE`, `--script NAME`, `--opt NAME=VALUE` | port/play's, tutorial | the driver, the script it begins with, its options |
| `driven.py --record N`, `--sample N`, `--every N` | 600, 0.12, 20 | seconds between two rows of what the program holds, two readings, two kept pictures |
| `driven.py --draw-frames`, `--keep-root` | 11 | `HALO2_PORT_DRAW_FRAMES`; keep the drives |

`games.py` and `driven.py` have `--tag`, `--library`, `--data`, `--xbe`, `--seconds`, `--env`, `--wine`, `--name` and
`--dry-run` as `run.py` has them, `driven.py` its `--difficulty`, `--graphics`, `--saves-from` and `--keep-saves` too. Their
time limits are 3,600 and 1,800 seconds. They build nothing.

The harness reads three settings from the environment: `HALO2_PORT_DRIVE_D`, `HALO2_PORT_XBE` and
`HALO2_PORT_WINPLAY_PREFIX`.

## What the player reaches

With the software renderer, one frame in 11 drawn, on easy, on a machine of 32 to 56 processors that other work kept at a
load of 25 to 290. The player is `run.py`'s own, with its rules and way files, but where the table says "the driver": that
is port/play's, by `driven.py`. The levels from the eighth on were played on an image linked for trials, which can start at
a chosen level and is otherwise the same. "With help" is a trial in which nothing harms the unit and its enemies fall at
once: it shows what the program does, not that the level can be won. Seconds are a run's own. **Both C libraries play
alike:** no difference between the two images has been seen in any run, and none of these runs ended in a crash or a hang.

| Part of the game | `msvcrt` | `ucrtbase` |
| --- | --- | --- |
| Start-up, the menus, the first level | whole | whole |
| Second level | whole; the third begins at 620 to 950 s | the same |
| Third level (52 volumes) | whole, from start-up, at best with no life lost | whole, from start-up, at best with four lives lost |
| Fourth level (132) | whole, in the same sitting, at best with one life lost | whole, by the driver in one sitting from start-up; by `run.py` in three saved games one after the other |
| Fifth level (117) | whole, by saved games: its start to volume 69, then 70 to its end | whole, by the driver in the same sitting; by `run.py` in saved games: its start to volume 25 with no life lost, 70 to the gallery at 89, and the gallery to its end |
| Sixth level (123) | whole, by saved games, in eight pieces | whole, by saved games, in five pieces |
| Seventh level (130) | by saved games: its start to the core's top; by the driver: its start to volume 21, in one piece | by the driver, from a save at volume 21: the core's fight, the machine at its top cut down, the flight, the last building and the last fight, to its end |
| Eighth level (121) | whole, by the driver, from the level's own start in 51 minutes, seven lives lost; the ninth began by itself | by the driver, after the seventh's end: its start to volume 53 |
| Ninth level (112) | by the driver: from the level's own start to its last hall, 42 lives lost; the last hall and the last fight, by a unit helped to the ramp before them; the tenth began by itself | whole, by the driver, from the level's own start in 72 minutes, eight lives lost; the tenth began by itself |
| Tenth level (107) | whole, by the driver, from the level's own start in five saved games one after the other, 88 minutes together, eleven lives lost; the eleventh began by itself | whole, by the driver, from the level's own start in 77 minutes, twelve lives lost; the eleventh began by itself |
| Eleventh level (79) | whole, by the driver, from the level's own start in 64 minutes, thirteen lives lost; the twelfth began by itself | by the driver, after the tenth's end: its start to volume 6, on the way to 29 |
| Twelfth level (143) | by the driver, from the level's own start: to volume 14, reached after 112 minutes; fifteen lives lost in all; from saves before its last hall, once into its last fight, not won | by the driver, helped to volume 14: from there into its last fight without help, one life lost on the way, the fight not won; helped through its last hall, and from there without help through the last fight to the level's end; the thirteenth began by itself |
| Thirteenth level (75) | by the driver, from the level's own start: to volume 33 in 22 minutes with no life lost; 23 lives lost on the slope behind it; helped up that slope, from volume 34 to its end without help, one life lost; the fourteenth began by itself | whole, by the driver, from the level's own start in two saved games, 28 minutes together, one life lost; the fourteenth began by itself |
| Fourteenth level (74) | by the driver, from the level's own start: past the first control on the ring behind its first door in four minutes of play with no life lost; six lives lost between that and the second | whole, by the driver, from the level's own start in 43 minutes, eight lives lost; the last level began by itself |
| Last level (81) | whole, by the driver, from the level's own start in 66 minutes, nine lives lost; its last scenes and then the title came by themselves in a run from its last checkpoint | whole, by the driver, from the level's own start in 64 minutes, eight lives lost; its last scenes and then the title came by themselves, and in another run the film between them too |

**One sitting from start-up**, one harness from beginning to end. With `msvcrt`'s image, 9,000 s: the third level's end at
4,070 s, the fourth's at 7,781 s, and the fifth as far as volume 17, where the time limit ended it in play; six lives lost on
the way, five of them on the third level, and the harness went back to a checkpoint of itself once. With `ucrtbase`'s
image, 4,884 s: the third level's end at 4,324 s and the fourth's first wait behind it, five lives lost, all on the third level,
and one way back to a checkpoint; the machine was switched off then, not the game ended.

The driver has gone furthest in one sitting, with `ucrtbase`'s image, 6,600 s: the third level won at 2,348 s, the fourth at
4,450 s, the fifth at 6,343 s, and the sixth begun when the time limit ended it in play; seven lives lost.

**Two players on one screen.** The campaign for two, with `msvcrt`'s image, by the driver from start-up, nobody helped: the
third level won at 2,269 s, the fourth at 4,609 s and the fifth at 6,201 s, with two lives lost, one and none, and the sixth
begun and played as far as its lift. The second player only walks after the first and never fires. It falls more often, and
comes back beside the first one while no enemy is near. That is also how the first one comes back, and what ends such a
sitting: it fell with enemies round the second, who does nothing about them.

**Three and four on one screen**, by the driver with `--opt players=3` or `4`: through the lobby with as many gamepads into the
third level, four with `ucrtbase`'s image to its volume 34 in 45 minutes, three with `msvcrt`'s to its volume 17 in 20, both in
play when their time limit came. Every view is drawn, with its own rounds and shield. The first of the four lost no life, the
first of the three one; the others walk after it as the second one does for two.

What the program held in the sittings for one and for two, written down every ten minutes, did not grow: 189 open files of the
host's, 39 threads, 343 open files of Wine's server and 1,777 MB as the largest free piece, all the same from the first ten
minutes to the last, and between 373 and 492 MB of memory, up and down with the level that is loaded. With four it was the
same: 200 files, 40 threads, 1,777 MB and 361 to 401 MB.

**Where lives go.** In the third level's last fight and before volume 26, on the fourth level's open ground past volume 53,
on the fifth level's walk in the open from 70 to 0 and in its last fight, which was won in three of the eight lives fought
to an end there. On the sixth level more go over edges than in fights: under the roof, down the two shafts of the lowest
floor, and off the two platforms a vehicle lands on. The `edges` and `hole` lines are there for that. On the seventh the
lift of volume 17 has no rail, and squads board it; most lives go over the gaps at the core's top. On the ninth, volume 82
and the first ship; on the tenth volume 35's checkpoint, 7 of 12, and volumes 39 and 40; on the eleventh volume 42, 7 of 13;
on the twelfth its round room, 6 of 15, and its last hall one after the other; on the thirteenth volume 20, and the slope
behind volume 33 for a unit that fights there; on the fourteenth the bridge to its first room, whose sides a unit steps off
in a fight, the ring behind its first door and the rooms after it. On the last level the room at volume 53, whose squads are
to be met one after the other on the way through and not waited for; the ledge behind it; the hall with seven guards, where
rounds run out; and the last fight.

**Games of two people.** With one screen split for two and with two programs over the network, host and guest: a game ended
by its score, one by its time limit and one from the pause screen, in one sitting. Each time the results screen came up
with a row for each player, in both programs in the same second, then the lobby, and from it the next game. A time limit of
300 s ends a game at the game's step 9,001. No run ended in a crash or a hang.

**What a run costs.** The game runs at 30 steps a second on a quiet machine, at 15 to 25 under a load of 60 to 140, and at
12 under one of 170. The largest free piece of the program's 4 GB of addresses was never under 1,777 MB, after 9,000 s
either.

**The Vulkan renderer** (`--graphics vulkan`, on a software Vulkan driver): the fourth level whole, by the driver, with
`ucrtbase`'s image in 61 minutes with one life lost, and the fifth begun by itself; the pictures are right. It holds far more
than the software renderer does: 1,541 to 1,783 MB of memory, 3,079 to 3,290 MB of the addresses, in 5,000 to 6,070 pieces,
and the largest free piece was 357 MB from the first ten minutes to the last. The thirteenth level, played for 105 minutes,
gave the same numbers.

**Above easy.** On heroic, by the driver from start-up, the first two levels are done without a life lost, and the third is
played to its volume 16. On the way from there to volume 46 three to five enemies behind a corner took every life of 21; on
the default difficulty a few of `run.py`'s runs ended at that volume too.

**Films.** With the two files of the films' decoder beside it (port/library's README has how they are built) the Windows
program plays its three films whole. Two of them were seen with both C libraries: the one before the title, 556 pictures in
18.5 s, with the title behind it by itself; and the one the title shows when nobody has touched it for 75 s, 3,588 pictures
in 119.7 s, after which the title is back and the 75 s begin again. The third is the one after the last level's last scene,
10,375 pictures in 346 s; the game goes on behind it by itself, with one more scene. The sound of the first two, written into
a file (`--env HALO2_PORT_SOUND_WAV=FILE`), lasts as long as its pictures and has no gap. Without the two files the program
skips the films with one line about it, as an image does that is run straight from the link's folder.

**Sound.** The player's program was played with its sound in a file, from the first film through the first two levels to the
third level's volume 9. In those eleven and a half minutes there is no gap in play, and silence only where a scene or a level
changes. The music is silent under Wine, which has no decoder for it; Windows has one of its own.

## Open places

1. **The fifth level's road from volume 90 to 24.** A yard's group and two vehicles see most of it, and nothing on it can be
   driven: the two empty vehicles on the shore before 90 are fixed guns. With the way's two places to rest at it has been
   walked once, at the first try and with no life lost; without them it cost up to five.
2. **The fifth level's crossing from 70 to 0**, at the game's full pace. A unit that begins it with less than a third of its
   shield is mostly lost, so the harness goes back for the shield first where it can.
3. **The fifth level's last fight.** Two crews one after the other with no checkpoint between them. Won, not safely.
4. **The sixth level's edges.** The unit does not see an edge. It has been lost more than once into the pit under the
   roof, down the lowest floor's shaft at (150.7 -7.9), and off the platforms. An `edges` line stops it from backing
   away and stepping aside there, not from every push that goes too far; the `hole` line turns every push, but knows
   only the holes it is given. The gallery between 71 and 74 is the level's hardest fight: enemies fire along it from
   both ends, and the shield does not fill there.
5. **The harness's own search** does not find the third level's stair from its platform. The way file leads up it, so
   nothing waits for this.
6. **The parts of the sixth level's way that no check without a game can judge:** the roof, whose structure is another one,
   the drops, and what moves.
7. **The top of the seventh level's core, for `run.py`.** Three things hang there and have to be cut down. The floor is an
   arena with gaps, carried by moving objects and no part of the level's mesh. The unit falls through the gaps, in fights
   and on planned ways too, and enemies come without end; `run.py` has not cut one. The driver has a map of that floor and
   ways over it, and passes. What lies behind in the way file (the way down, the flight, the lower halls) only the driver
   has walked.
8. **The last level's ledge over the shore, for `run.py`.** It holds the ledge and goes no further. What is waited for
   there is a great vehicle that comes past; a scene of the game's own then puts the player on it. Later it stops until
   three crews in its way are beaten, which takes a boarding, and a grenade planted from on top. The driver does all that
   and what comes after it.
9. **The last level's hall of guards, for the driver.** Seven guards behind a shut door, and rounds for half of them. The
   unit wins there by blows and by what the beaten ones drop, about one life in eight; once it did so with its first.
10. **The ninth level's worst places.** The first ship before it leaves, where three of eight lives went, the pairs with
   blades on the way to the last hall, and the hall itself: one unit won the fight there with its first life in it, another
   needed some twenty lives for the last stretch.
11. **The eleventh level's volume 42**, where guns far out of reach took seven of thirteen lives before the unit ran in and back
   and waited in cover, and the ride over the gap, which took two, one of them with both weapons dry just before the landing.
12. **The twelfth level's last hall**, a bridge five wide with nothing beside it. Its volume 74 brings two groups and volume
   75 two more, however many of the first are left; two of the last lose nothing to shots from the front and end most lives.
   The last fight behind it need not be won: a unit with nobody left behind it stood on the bridge, untouched, for the ten
   minutes its script waits, and ran to the level's end. Two bridges before that are narrow and have no rail.
13. **The thirteenth level's slope behind volume 33.** New enemies come down it until the unit is at its top. It ran up the
   whole of it once, with rounds in hand, and lost no life; units that fought there, or came with nothing left to fire, lost
   one after the other. Before that, volume 20 can take many lives too.
14. **The fourteenth level's ring**, behind its first door: two controls, a dozen enemies and no checkpoint between, on
   floors with open sides. A unit steps off them in a fight, as off the bridge to the level's first room.
15. **Two of the driver's ways** were ahead of `port/play` in these runs: a jump onto a block, and a step of a fight that is
   stopped in time. Without them more units fall there.

## Never tried

- A real Windows PC. Everything here is Wine's.
- A window, sound that is heard, or a real gamepad: the runs have none, by the harness's own rule.
- A Vulkan driver of a real card. On this one a run can end by a signal in a thread of the host's graphics driver, which Wine
  cannot report; the software renderer makes no such thread. The driver's own setting for no drawing threads, given with
  `--env`, puts such a fault on the game's thread, where the crash report catches it.
- More than two players over a network, and two programs on two computers.

## Tests

    python3 port/winplay/test.py

One check, or a few, by a part of the name: `test.py -k level_door`. No game data, no Windows image, no Wine and no network is
needed; every `HALO2_PORT_` setting of the caller's is cleared first, and a check whose file of another folder is not there is
skipped with a word about it. There are 320 checks. They keep real time, since the harness does, so one after the other they
take about eight minutes; each is a function of its own, and twenty processes that share them out are through in one.

`tests/` has a file for each part of the harness: whole runs, the image, Wine, faults, memory, script threads, the gamepad,
the first two levels, and for the later ones waits, ways, searches, doors, things to use, hunts, weapons, fights, the fight
on board of a ship and saves; the planner, the games of two people, the join to port/play's driver and each of the rules it
gets. What the checks share is in `support.py`. `stage.py` stands in for the link and for Wine, so that a whole run can be
made against it, with its report, frames and clean-up. `worlds.py`, `level_worlds.py` and `fight_worlds.py` have the small
levels the player is let loose in, some seventy with those that a check makes for itself, each with the thing its rule is
about: a stair, a gap, a floor that moves, a shut door, a squad behind a wall, an enemy in its own fire. Most checks play the
same world once with the rule and once without it, and the second has to fail.

What the checks cannot show: that a way file's places are right in the real level, that a real enemy does what a stand-in
does, and anything about Wine itself. Those come from the runs.
