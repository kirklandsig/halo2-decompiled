<!-- port/play: the run harness and scripted-gamepad files that play the
     native port from start-up through the menus toward the first campaign
     level, how to use them, and how far a run gets. -->

# Playing the port (`port/play/`)

This folder plays the native port the way a player would: from start-up
through the menus to the first campaign level, and as far into it as the
port goes. It drives the port from outside, through port/link.py's run
and the port runtime's settings; it adds no code to the port's image and
changes no game file.

| File | What it is for |
| --- | --- |
| `run.py` | the run harness: builds the port with port/link.py (or reuses its objects), runs it on the user's own copy of the game's data with a gamepad script (with a time limit, or none until it is stopped), keeps the frames asked for, and writes a short run report under `build/play/NAME/`: with link.py's sampler, the time per frame by game call, and from the kept frames' notes the graphics device's work per frame; `--online-loopback` gives a copy port/online's native families on the loopback address with a port base of its own (two copies on one machine play a system link game), and refuses a base whose game ports another process holds (round 391); the map letters' key is shared safely by runs side by side (round 391); since round 392 the report gives each press's frames while held, and `--cache NAME` keeps the game's cache drives from run to run; since round 403 `--difficulty easy|normal|heroic|legendary` chooses the campaign's difficulty on its screen (taps of the direction pad before the script's press there; the run follows a copy of the script); since round 407 a link.py that ends without making a run is reported as that, with its last lines, and link.py is stopped with the harness whatever ends it |
| `scripts/campaign.txt` | the scripted gamepad that presses through the menus to the first campaign level (Vulkan, `--port-opt 3`, no file trace) |
| `scripts/campaign-slow.txt` | the same presses farther apart, for the software pixel stage or a run under the file trace |
| `scripts/title.txt` | start-up to the title screen and the profile choice only (a short run that checks the data and the first press) |
| `scripts/main-menu.txt` | start-up to the main menu, which the game then shows for as long as the run goes (a supervised run with no time limit, or a run that measures the menu) |
| `scripts/split-screen.txt` | start-up through the main menu's split-screen entry to its pregame lobby, and the start of a game there (offline build) |
| `scripts/system-link.txt` | the same through the system-link entry, for the build with port/online's native families on a loopback address |
| `scripts/system-link-host.txt` | the hosting copy of a two-copy system link run on one machine: a new system-link game's lobby, and its start once the other copy is in it |
| `scripts/system-link-join.txt` | the joining copy of the same run: the list of games found, and a join of the hosting copy's game |
| `scripts/system-link-host-slow.txt`, `scripts/system-link-join-slow.txt` | the same two copies paced for main's graphics device (round 392): presses 45 s apart from 60 s, longer d-pad holds, and the join's A right after its move |
| `scripts/resume.txt` | the presses from start-up into the campaign's saved game, for a run that begins from saves another run kept (`--saves-from`) |
| `scripts/tutorial.txt` | campaign.txt's presses, then the start of the second campaign level (it begins as the first level's opening ends; the runtime's level count does not see it begin, round 399), whose tutorial waits for the player to look, to walk, to go to a place and to use a control (rounds 393 to 399, with the player's executable named: `--xbe`): four full look pushes (up, down, up, down) from 640 s, the first three let go after a count of the game's reads; then (round 399) every step timed in the game's ticks, each as long as in round 398's s8: a step forward, a route round a table and behind a console into the box in front of the control (trigger volume 5), the view set, the action button held, and steps along the console with the action button; then a route through a doorway onto the lift (trigger volume 0), and a step right and one back off it on the level above into trigger volume 3, after which the level runs a car to the level's end; then (rounds 400 and 401) the next level's first steps, counted from `level5 mark` (the next level's play is the fifth level the runtime counts in a run of this file; round 400 took them 9,000 ticks after that stop), in the player's settled start frame: into trigger volume 27 and on into volume 28, where the player stands 600 ticks while the level's device comes down, then two legs that slide along the walls through an opening and down a ramp into volume 12 (one run of one; round 401's section has the way on from there, found by a driver beside the run); since round 402 three hand-overs (`# drive: hand over volume N` to `# drive: given back`) give the second level's legs into the device test's box, the route to the lift and the steps off its top to the driver under `run.py --drive` |
| `drive.py` | (round 402) the driver: from each of link.py's samples of a running game it walks the player's unit by pushes of the move stick appended to the run's followed gamepad script: in the second level into the device test's box at the kept script's hand-over, in the next level into the trigger volumes script 337 waits for, in turn (round 401's scratch driver, brought in with a test on a made-up world); since round 403 on through the low room's volumes 9 and 10 into volume 0 (the structure's switch), up to the door past it and through the waves of scripts 341 and 344 toward volumes 16, 46 and 2, with a retreat along its own trail, way places with a height, lane 6's way files (`--drive-opt ways=FILE`) and watches of the difficulty and 15 devices; since round 404 the waits between volume 2 and volume 4 (volumes 43, 42, 17, 41, 40, 39, 18, 24, 19, 20, 32, 34 and 35), waits for the doors scripts 344 and 346 unlock late, a stand after a restored save, a read of the game's first 32 actors (squad, team and place, logged with their bearings when the shield falls) and a first fight: the look stick turned at the nearest enemy and the trigger held; volume 15 as a goal of its own, heights on the stair to volume 7 and on the way into volume 2, a known way into volume 16, the walk forward again after a retreat, a fight from a retreat's end, and a look push away from a view that slows the game to a crawl; since round 405 it is link.py's own `--sample-module` (the wrapper it ran in before is gone), turns the view the way the walk goes, saves, quits and goes on from the save, keeps out of volumes that kill, throws grenades and strikes blows, and has ways past volume 2 to volumes 43, 42 and 17; since round 406 it reads whether an enemy sees the unit, what a burst takes from it and the rounds left in the unit's weapons, passes over enemies behind walls and those its bursts do nothing to, sizes its look pushes by the game's pace, answers the second level's look tests as they come, and has ways on to volumes 41, 40 and 39, the last by a jump onto a stair; since round 407 it fights the nearest enemy that sees the unit, turns the view to where the last hit came from after a second set back to one save, leaves alone two squads that cannot die, has the known ways from volume 18 to volume 21, and goes on past volume 4 by what the last structure's scripts wait for, to the level's last group; and it writes down what the threads of a slow run did |
| `ways.py` | (round 407) plans a way over a level's floors for the driver's `HINTS` before a run has been there: reads the user's map file in place and prints places, never names |
| `test.py` | checks the harness and the scripts with no game data present |

Nothing of the game's data is in this folder or written by it into the
repository. Map files are called map A, map B and so on, in the order
runs first open them from `d:` (the key stays in
`build/play/map-letters.tsv`, outside the repository): map A is the menus'
map, map B the common resources the menus open next, map C the first
campaign level and map D the common resources of the campaign.
port/link/README.md letters its maps by role instead (its map B is the
first campaign level). The cache partitions the game makes on `z:` and
`n:` keep the names the game's source gives them.

## Running it

From the worktree root, with Python 3 and the port's compilers (clang;
no Wine):

    python3 port/play/run.py --script campaign --seconds 480 --every 10 --png \
        --stand-in g_484b38 --name first        # the menus to the first level
    python3 port/play/run.py --script title --seconds 90 --at 20,40,60 --png
    python3 port/play/run.py --script main-menu --seconds 0 --no-trace --name demo  # the main menu until Ctrl-C
    python3 port/play/run.py --script main-menu --seconds 300 --sample 0.25 --no-trace \
        --name pace                                      # the main menu's time per frame
    python3 port/play/run.py --no-data --seconds 20     # start-up and the frame loop only
    python3 port/play/run.py --script campaign --dry-run # the command and settings, no run
    python3 port/play/run.py --clean                     # delete every kept frame and scratch root
    python3 port/play/test.py                            # the checks (no data needed)

Kept saved games (round 405): `--keep-saves NAME` copies the run's saved
games (the player's profile, which holds the campaign's state once the
player has saved and quit) to `build/play/saves/NAME` as the run ends, and
`--saves-from NAME` puts a copy of them in a later run's own scratch root,
so any number of runs can begin from one save. `--clean` deletes them.

Two copies on one machine, a system link game between them (one
terminal each, started together; each needs a tag of its own):

    python3 port/play/run.py --script system-link-host --online-loopback 47300,47400 \
        --seconds 2400 --every 15 --png --stand-in g_484b38 --no-trace --name host
    python3 port/play/run.py --script system-link-join --online-loopback 47400,47300 \
        --seconds 2400 --every 15 --png --stand-in g_484b38 --no-trace --name join

On main's graphics device (menu frames of 1 to 5 s with two copies at
once) the two use the slow scripts instead, with a longer limit
(round 392, "Two copies on main's device"):

    python3 port/play/run.py --script system-link-host-slow --online-loopback 47300,47400 \
        --seconds 900 --every 15 --png --stand-in g_484b38 --no-trace --name host
    python3 port/play/run.py --script system-link-join-slow --online-loopback 47400,47300 \
        --seconds 900 --every 15 --png --stand-in g_484b38 --no-trace --name join

Port bases: port/play's runs take 47300 to 47600 (the pairs above and
round 390's second pair) and 48720 and 48820 (rounds 391 to 393); round
394's run p1 held 48300 and 48400 once, which no port/play file names as
its own; port/menus's test refuses any base a port/play file names as its
own, so a clash is caught before a run (the table below).

Each copy takes its base plus the game's ports 1000 to 1006, so the bases
must be ones no other run on the machine uses (other lanes copy these
examples: pick others). port/menus takes 51300 (its single-copy
native-network scripts), 51500 and 51600 (its join pairs and its
three-copy lobby) and 51700 (the three-copy lobby's third copy), lane
13's rounds 245 and 246: pick none of these either. Since round 391
run.py refuses a run whose own base has one of those ports in use, before
anything is built or run.

**Network port bases** (round 395, lane 13's rounds 242 and 243). The
bases port/play's own runs take, and those other lanes' runs take, so a
lane can see a clash before a run (two bases clash when they are 6 or
less apart: each takes its game ports 1000 to 1006 above it). run.py
names port/play's in `PLAY_BASES` and the others in `OTHER_LANE_BASES`
(`bases_clash(a, b)` says whether two clash); `test.py` checks that the
two lists do not clash and that every base this README's commands give
is one of port/play's.

| Base | Taken by |
| --- | --- |
| 47300, 47400 | port/play: the two-copy examples above (round 390's first pair) |
| 47500, 47600 | port/play: round 390's second pair |
| 48720, 48820 | port/play: the pairs of rounds 391 to 393 |
| 51300 | port/menus: its single-copy native-network scripts (game ports 52300 to 52306) |
| 51500, 51600 | port/menus: its join pairs and its three-copy lobby (game ports 52500 to 52506 and 52600 to 52606) |
| 51700 | port/menus: the three-copy lobby's third copy (game ports 52700 to 52706) |

Round 394's pair (run p1) took 48300 and 48400 and so held port/menus's
base of the time while it ran (lane 13's first system link run was
refused); port/play does not take 48300 or 48400 again. port/menus has
not used 48300 since lane 13's round 243 (its round 246), so the table no
longer lists it. A run through port/play's run.py on another lane's base
is that lane's (port/menus runs on its bases this way), so run.py itself
refuses only a base whose ports are in use.
On main's device the lobby then waits a long time for the game's map
copies (stop S1, "Two copies on main's device"); `--cache host` and
`--cache join` (one name per copy) keep each copy's cache drives for the
next run, which then skips that wait; with `--freeze-preferences` each
such run also begins from the same preferences file (round 401: "The
preferences file on a kept cache").

The game's data is the folder that holds the user's copy of the disc's
`maps` folder: `--data DIR`, or `HALO2_PORT_DRIVE_D` from the environment
(the runtime maps `d:\maps\x` to `DIR/maps/x`). It is only read. The
writable drives go to a fresh scratch folder, `build/play/NAME/root`
(`HALO2_PORT_ROOT`, link.py's `--port-root`): the start-up makes its cache
partitions, saved-game buffers and the profile there, link.py deletes the
drive folders the run made once it has their numbers, and run.py deletes
what is left. link.py runs in a process group of its own: when run.py is
stopped (SIGTERM, Ctrl-C) it stops that group, link.py and the game's run
both, and deletes the scratch root itself, since link.py then cannot.
A run ended that way has no watch table and no report. To end one early
and keep both, interrupt link.py's own process and not run.py's (`kill
-INT` on run.py's child, round 406): link.py ends the run as at its time
limit, and run.py writes the report and keeps the saves as usual.

**The player's executable** (round 393). The physics library takes
start-up values that port/library's loader reads, at the run's start,
from the player's own copy of the game's executable
(port/library/README.md, "Physics start-up"); without them every path
stops in the level's first game tick (stop 9). `--xbe FILE` (or
`HALO2_PORT_XBE` in the caller's environment) hands that file to the run
as `HALO2_PORT_XBE`. run.py never opens it, and nothing it writes names
it or holds a value the run took from it: the dry run, the settings and
the report show it as "(the player's executable)", and after the run
the raw words link.py writes at a fault (the registers and the stack
words of `run.log`, which could hold such values) are taken out of
link.py's own `run.log` and the copy beside the report, a line counting
them in their place; the fault's place and its call chain by function
names (`run.txt`) stay. `--env` cannot name it, and a run without
`--xbe` gets no `HALO2_PORT_XBE`.

    python3 port/play/run.py --script campaign --seconds 900 --every 10 --png \
        --stand-in g_484b38 --no-trace --xbe FILE --cache camp --name first

What run.py passes to port/link.py: `--compiler clang` (the port's
compiler, msvc-elf), `--reuse` (an object whose command is unchanged is
kept: a rebuild of the same settings takes about a minute, the link
included), `--port-opt 3` and the Vulkan backend (`HALO2_PORT_GRAPHICS=vulkan`;
`--graphics software` leaves it off), `--run SECONDS`, `--trace-files`
(`--no-trace` leaves it out: strace slows the menus), `--pad-script`, and
`--frame` when frames are asked for. `--stand-in`, `--define`, `--sample`,
`--watch` and `--link-arg` reach link.py as they are, so a run can pass a
stop that one of link.py's settings answers. `--tag` names link.py's
folder (`build/port/TAG`, default `play-NAME`); two runs at once need
two tags. **Since round 394 a second run on a tag or a name in use is
refused** (lane 6's round 330: two runs of one tag share link.py's
objects, image, run files and frame file, and two of one name share
`build/play/NAME` and its scratch root, so each reads or deletes the
other's): a run holds a lock on its tag and one on its name while it
goes (folders under `build/play/locks/` that hold its process number,
as `--cache`'s lock does), and a run that asks for either is refused
before anything is built or written, with the holder's process number:

    run.py: --tag tg is in use by process 12345 (a run going now); two runs at once need tags of their own (each shares link.py's folder build/port/TAG)

A lock a stopped or killed run left is taken over by the next run, a
dry run and `--report-only` take none, and `--clean` leaves the folders
and cache of a run going now.

**A run whose game port could not be bound has failed** (lane 14's
round 249): when the run's standard error (link.py's `run.log`, or
`run-stderr.txt` when it is longer) has port/online's line
`port online: ERROR: cannot bind the game's port ...`, the report says
so on a line of its own (`failed: the game's port could not be bound:
...`) and run.py exits 1, whatever the run reached; the copies of a
system link run cannot find each other then. A line an earlier run of
the tag left is not counted.

**Frames.** The graphics device writes the newest presented frame at most
once a second to the frame file (`HALO2_PORT_FRAME_FILE`), with a note
beside it that gives its number. While the run goes, run.py copies it to
`build/play/NAME/frames/`: the first written frame at or after each number
of `--frames`, the newest at each run second of `--at`, and the newest
every `--every` seconds; `--png` adds a PNG copy to look at. The report
gives each kept frame's number, the run second, its size, the pixels that
are not black, its distinct colours and a checksum of its pixels (the same
picture seen again shows). Frames come from the user's data: look at them,
describe them in words, and delete them (`--clean`); never keep one.

**The report** (`build/play/NAME/report.txt`, and the same in
`report.json`):

- the settings;
- what the run reached: frames presented, the run second of the last one,
  draw calls (link.py's `progress.tsv`);
- where it stopped: at a fault, the signal, the function, offset and
  source file, and the call chain by the frame pointers (link.py's
  `run.txt`); at the time limit, what the main thread was doing and the
  image's code on its stack; at a missing function, the function and its
  caller;
- each gamepad step with the run second it reached the game and the
  comment of its script line (the screen it is meant for);
- since round 392, **each press's frames while held**: for every press
  (a button's down to its up, a stick's push to its centring), the
  frames the game presented in that time, which are about the number of
  the game's reads of the gamepad that saw it (one read a pass of its
  main loop, one frame a pass in the menus), and the pace 20 s around it
  (the median and the longest time between two frames, and the shortest
  two frames in a row). A d-pad press that three or more reads saw moved
  the focus more than once, and one that no read saw was lost
  ("Two copies on main's device" below);
- with `--sample` (link.py's sampler), **the time per frame**: the frames
  the game presented between two run seconds (`--profile-from`, by
  default 10 s after the gamepad's last step, and `--profile-to`, by
  default the last sample) and, for the main thread's samples in that
  window, the share and the milliseconds per frame of each game function
  they were in or under, of each call the game made into the port (the
  innermost game function and its offset, and the port function it led
  to), of the innermost port function, and of running against waiting;
- with frames kept in that window, **the graphics device's work per
  frame**: each counter of the device's frame notes that moved between
  the first and the last kept frame, divided by the frames between them
  (draws, vertices through the vertex stage, triangles, copies between
  the backend's images and the memory, and so on);
- the kept frames;
- every file the game opened, by its game path (`d:\maps\[map A]`), with
  its result (opened, failed and why, opened for writing).

link.py's own files of the run (`run.txt`, `progress.tsv`, `files.tsv`,
`run.log`, and with `--sample` `samples.tsv`, `scripts.tsv` and
`watch.tsv`) are copied beside the report, so a later run of the same tag
does not overwrite them. The map letters' key is
`build/play/map-letters.tsv`; letters are given in the order runs first
open the maps and stay the same from run to run. Runs side by side (two
copies of a system link game, or two lanes' runs in one worktree) share
the key: since round 391 a map not yet in it is looked for again in the
file under a lock (a folder beside the key, `map-letters.tsv.lock`, made
by one process at a time; one left by a killed run is taken over after
30 s) and given the letter after the last one there, so no two runs give
one letter to two maps or two letters to one map. `frames.tsv` lists the
kept frames' run seconds, so `--report-only` can write the report again
with them.

## A supervised run on the main menu

For a demonstration that someone watches, `main-menu.txt` takes the game
to the main menu and leaves it there, and `--seconds 0` gives the run no
time limit:

    python3 port/play/run.py --script main-menu --seconds 0 --no-trace --name demo [--every 5 --png]

The game shows the main menu about 100 s into the run (the presses come
at 20, 55 and 90 s) and then waits there with the gamepad plugged in and
no button down; the menus' 3D scene behind it keeps moving. The run goes
until run.py is stopped: Ctrl-C in its terminal (or SIGTERM) stops
port/link.py and the game's run with it, deletes the scratch root (the
cache partitions, saves and profile the run made) and the frame file,
and run.py says how long the run went; link.py writes no report then.
`--every 5 --png` keeps the newest frame every 5 s as a picture to look
at (from the user's data: delete them afterwards with `--clean`). Since
main's merge of 2026-12-15 the port's compiler layer declares `min` and
`max` (stop A below), so no run needs a `--define` for it any more.

The port opens no window today (the graphics device draws off screen),
and run.py takes `DISPLAY` and `WAYLAND_DISPLAY` out of the run's
environment, so nothing the run loads can open one; `--keep-display`
leaves them in, for the day the port has a window to show
(port/play's own runs never use it). The menus draw at about one frame a
second on a machine with no graphics processor (the Vulkan backend then
runs on the host's software Vulkan device; see "The time per frame"
below), so a viewer sees the menu move in steps; with lane 4's round 349
device (not on main yet) the main menu draws about 1.5 frames a second. Round 389 checked the
whole cycle: a run with `--seconds 0` stopped with SIGTERM 226 s in (the
main menu from about 100 s) left no process of the run, no scratch root
and no frame file.

## The scripts

The format is the port runtime's scripted gamepad
(port/runtime/README.md, "A scripted gamepad"): one step per line, times
in seconds after the game's input start-up (a fraction of a second after
the run's start), `+SECONDS` after the step before, `#` starts a comment.
Since round 395 run.py also reads lane 12's round 280 forms: a time or a
hold in the game's reads of the gamepad (`600r`, `+3r`, `press a-button
4r`: about one read a frame) and `tap` (one read exactly). A `+TIME` on
the other clock than the line before counts from the moment that line
is made, which only the run knows, so run.py gives it (and each `+TIME`
after it on the same clock) no time; the report takes each step's run
second from the runtime's log. Since round 397 run.py's reader also
takes lane 12's round 283 forms (lane 13's round 246 and lane 12's round
284 requests; on lane 12's branch, not on main yet): `pad N` (1 to 4)
between a step's time and its action, a time or a hold in the game's
ticks (`525t`, `+30t`, `press a-button 90t`), `level` (the next level's
start) and `levelN` as a time, and `mark`, a step that changes nothing.
The report gives such a step's tick and level and its pad from the
runtime's log. Until main's runtime reads these, a script that uses them
runs only on a runtime that does (main's leaves those lines out and says
so in the log). Each line of port/play's scripts ends with
a comment naming the screen the step is meant for; the report prints it
beside the second the step reached the game.

| Script | For | Presses |
| --- | --- | --- |
| `campaign.txt` | the Vulkan backend, `--port-opt 3`, no file trace | start, A, start, A, A, A, A at 30, 55, 80, 105, 130, 155 and 180 s (25 s apart), then three spare A presses; each held 8 s (round 391) |
| `campaign-slow.txt` | the software pixel stage, or a run under the file trace | the same seven, 45 s apart, from 60 s (after the title in every run so far), then three spare A presses; each held 8 s (round 391) |
| `title.txt` | a short run: the title screen and the profile choice | start at 8 s |
| `main-menu.txt` | start-up to the main menu, then nothing (a supervised run, or a measure of the menu) | start, A, start at 20, 55 and 90 s (35 s apart), each held 5 s |
| `split-screen.txt` | the main menu's third entry to a split-screen game's lobby (offline build; a long limit) | main-menu.txt's three, two d-pad downs held 3 s at 130 and 165 s, then A at 200, 240 and 280 s |
| `system-link.txt` | the fourth entry to a new system-link game's lobby (native families on a loopback address) | main-menu.txt's three, A on the sign-in offer at 130 s, three d-pad downs held 4 s at 170, 210 and 250 s, then A at 290, 330, 370 and 410 s |
| `system-link-host.txt` | the hosting copy of two on one machine (`--online-loopback`; faster frames): a new system-link game's lobby, started once the other copy is in it | start, A, start, A (the sign-in offer) at 20, 45, 70 and 95 s, held 4 s; two d-pad ups of 0.6 s at 120 and 145 s (the main menu wraps round to system link); A at 170, 195 and 220 s (system link, its profile choice, a new game); A on the lobby at 400 s |
| `system-link-join.txt` | the joining copy: the list of games found and a join of the hosting copy's game | the host's steps to 195 s; the left stick down for 0.24 s at 300 s (to the second entry, the host's game); A at 325 s |
| `system-link-host-slow.txt` | the hosting copy on main's graphics device (round 392) | start, A, start, A (the sign-in offer) at 60, 105, 150 and 195 s, held 8 s; two d-pad ups of 3.5 s at 240 and 285 s; A at 330, 375 and 420 s (system link, its profile choice, a new game); A on the lobby at 600 s |
| `system-link-join-slow.txt` | the joining copy on main's graphics device (round 392) | the host's steps to 375 s; a d-pad down of 1 s at 480 s (to the host's game); A at 481.6 s |
| `tutorial.txt` | the menus to the first level, its opening, and the second level's tutorial through its device test, then onto the lift and the level above (rounds 393 to 398; `--xbe`) | campaign.txt's ten presses at its times; nothing more before 640 s; the look stick up 4 reads at 640 s, down 6 reads at 660 s, up 6 reads at 680 s, down 3.5 s at 700 s (full deflection; round 398); the move stick forward at 795 s for 4 reads, then in the game's reads: right 7, forward 8, right 22, back 18, right 9, forward 6 into the console (each after a pause of 2 or 3 reads); a wait of 120 reads; the look stick down at half 30 s and up at half 16 s (about 12 degrees below level); the action button (X) held 4 reads, 14 times 3 s apart; then 24 steps along the console (7 left, 12 right, 5 left), each a side push of 2 reads and a push forward of 2 reads, with five holds of X after each; then back 8, left 7, forward 16, left 4, forward 20, left 6 (round 398), and forward and left (-0.7, 0.7) 19 (volume 0); 200 s later right 5 and back 40 off the lift (through volume 3; round 398); rounds 400 and 401: `level5 mark` (the next level's play), 300 ticks after it the move stick 27 degrees left 110 ticks (to an edge 3.6 on), 120 ticks still, 31 degrees left 115 ticks (through volume 27 into volume 28), 600 ticks still, 45 degrees left 200 ticks and 45 degrees right 60 ticks (into volume 12), then still; round 402: three hand-overs for `run.py --drive` (the two legs into volume 5, the route from the console into volume 0, the steps off the lift's top into volume 3), comments to a run without it |

Start and A both move a screen on in these menus (on the profile list
start selects too, and the name keyboard opens with its finishing key
focused), and
nothing in them goes back, so the scripts press only those two. A press
that comes while a screen changes, or before the title screen is up, is
lost; then every later press lands one screen early, and the spare
presses at the end finish the menus. Once the level's load has begun a
press does nothing. Under the file trace the title comes 30 to 50 s
after the start, so the slow script's first press is lost there: round
388's traced run with no spares ended waiting on the difficulty screen,
and the next one, with two spares, reached the level on the second
spare (the difficulty screen at about 351 s, the load from 381 s). The
slow script has three spares since.

**The campaign scripts since round 391** (requests from lanes 2 and 13,
whose campaign runs lost a press). A start press that comes before the
title screen has drawn is lost, and a press held down while the title
appears does not count either: the game reads the gamepad in the
start-up's loading loop too (`src/loading.cpp`, `function_124950`), so
by the title's first read the button has been down for more than one
read. So the first press now comes after the title in every run so far:
at 30 s in `campaign.txt` (the title came by 10 s on a quiet machine, by
16 s at a load of 50 to 60, and between 21 and 31 s on main's device at
a load of 90 in round 391's final run) and at 60 s in
`campaign-slow.txt` (by about 50 s under the file trace). And every press is held 8 s, with at
least 12 s up before the next: start and A act only on the first read
that sees them down, so a long hold never acts twice, and a hold of 3 s
can fall between two reads of a frame of 3 s or more (a busy machine,
the software pixel stage or the file trace). Both scripts have three
spares at the end.

**How long to hold a press** (round 389). The game reads the gamepad
once each pass of its main loop, that is once a frame (`function_124950`
calls `function_124c00` with the milliseconds since the last read, at
most 100), and the menus act on what each read sees
(`function_1907d6`). In the menus a frame takes 0.5 to 4 s here, more
on a busy machine, so a press held shorter than the time between two
frames can come and go between two reads, and the game never sees it.
Round 389's watch of the game's own gamepad state (`--watch` on
`g_4e61b8` and `g_55e758`) showed every press that a read caught reach
the menus, and a left-stick step held 2.5 s that no read caught. Start
and A act only on the first read that sees them down (frames down equal
to 1), so holding them longer is safe, and `main-menu.txt` holds them
5 s. The d-pad is different: the menus take it on its first read down,
and again as a repeat once its time down reaches 250 ms, which at 100 ms
a read is the third read; so a d-pad press that spans one or two reads
moves the focus once and one that spans three or more moves it again.
No fixed hold is safe at every frame pace: with the d-pad held 3 to 4 s
every move landed in round 389's offline runs (7 of 7 in three runs), and
held 1 s or 2.5 s one move in two was lost; the moves that seemed lost in
the two native-family runs were taken by the online sign-in dialog that
build shows first (below). A step that holds a button for a number of
the game's reads, not seconds, would make menu moves exact (a request
for port/runtime's scripted gamepad).

**Moves on faster frames** (round 390, lane 4's round 349 device: the
main menu at 1.5 to 2.6 frames a second, the list of games found at
about 6). The d-pad repeats on every read from the third on that its
time down (100 ms a read at most) has reached 250 ms, unless the list's
own move is still under way, so a hold that spans three or more reads
moves the focus two or more times. And some lists wrap round: a list's
wrap comes from its definition in the game's data (`list->value7c`,
`src/unknown_24c177.cpp:598`), and the main menu's list wraps (up from
the first entry gives the last). Round 390's first two-copy run held
the d-pad down 8 s on the main menu to stop on its last entry: one copy
stopped on the last entry and the other went round to the fourth, and
a press up of 1.3 s then moved it two entries. The scripts now make
each move a press of 0.6 s, one or two reads at those paces: two
presses up from the first entry reach system link (both copies, twice).
On the list of games found (about 6 frames a second) a d-pad press of
0.6 s did not leave the focus on the second entry: several reads saw
it, and on a list of two that wraps an even number of moves comes back
to the first. The thumbstick is steadier there: the menus move on the
read where a stick crosses its threshold (`function_190a3d`) and again
only once 250 ms of the menus' own clock (`g_54d5b8`, advanced by each
frame's time in `function_1479c3`) have passed, so a push held under
250 ms moves the focus once whenever one read sees it, which a screen
at several frames a second makes sure of (`system-link-join.txt`'s
`stick left 0 -1`, then `stick left 0 0` 0.24 s later). On a slow screen
(a frame of 0.4 s or more) such a push can fall between two reads; there
the d-pad press of 0.6 s is the better choice.

**The screens on the way** (round 388, `campaign.txt` with the Vulkan
backend and `--port-opt 3`, no file trace; the run seconds are those of
the kept frames, so each screen came at most 5 s before the time given).
Described by kind and count only: the words on them are the game's data.

1. 0 to about 7 s: black frames while the start-up reads the fonts and
   map A.
2. By 10 s (frame 144): **the title screen**: the menus' 3D scene in dark
   blue, a grey bar across its middle and one line of text under it, the
   prompt for the start button. The game waits here; the start press at
   8 s moves it on.
3. By 15 s (frame 148): **the profile choice**: a dialog over the dimmed
   title scene with a title, a two-line prompt, a list of two entries
   (the first, which makes a new profile, focused; the second dimmed) and
   two button hints (A to select, B to go back). A at 33 s.
4. By 41 s (frame 184): **the profile name keyboard**: a full-screen panel
   with a title, a two-line prompt, a text field holding the name the game
   offers (8 characters, selected), 36 character keys in four rows with
   five wider keys beside them and a bottom row of four (a wide key, two
   arrows and the key that ends the entry, which is focused), and two
   button hints. Start at 58 s ends it with the offered name: the profile is written to `u:`.
5. By 61 s (frame 200) the game's logo over the menus' 3D scene, and by
   66 s (frame 206) **the main menu**: the logo and five entries under it,
   the first (the campaign) focused. A at 83 s.
6. By 87 s (frame 237): **campaign options**: a dialog over the dimmed
   main menu (on black in every other frame, below) with a title, two entries (the first, a new campaign, focused; the second
   dimmed), a one-line description at its right and two button hints.
   A at 108 s.
7. By 113 s (frame 275): **select level**: a full-screen panel with a
   title, a list of one entry (the first level) focused, the level's
   picture at the right with a two-line caption under it, moving text
   lines behind, and two button hints. A at 133 s. (port/link/README.md's
   order of round 304 has no such screen: there "new campaign" led to the
   difficulty, and its seventh press was a spare.)
8. By 138 s (frame 426): **choose difficulty**: a title, four entries (the
   second focused), an emblem picture at the right, a four-line
   description and two button hints. A at 158 s.
9. By 159 s (frame 505): **the first level's load**: the logo on black
   with a panel at the left; by 164 s (frames 620 to 704) the logo over a
   blue background crossed by a bright vertical band of light, 16 to 23
   frames a second.
10. 173.2 s (frame 783): the level's first game tick, and the run's first
    stop (below).

Two things the frames show on the way (lane 4's to judge):

- **Every other menu frame has no scene behind it.** On each menu screen
  (the profile choice, the keyboard, the main menu, campaign options,
  select level, difficulty) the frames with an even number show the
  menus' 3D scene behind the screen's panels and those with an odd number
  show the panels on black (the profile choice: 306,463 against 51,756
  pixels not black). Over round 388's seven data runs 64 of the 64 kept
  even menu frames had the scene and 51 of the 51 odd ones did not (3
  more even frames without it are the load's first), with the Vulkan
  backend and with the software pixel stage alike. The game submits the
  same work for both: a median of 194 draw calls during an even menu
  frame and 196 during an odd one (83 frames of one run's
  `progress.tsv`), so the scene is drawn every frame and lost on the odd
  ones afterwards. The game's start-up (`function_14600`) makes texture
  views over the back and the front buffer's memory and picks "the
  current back buffer" among them by the parity of its frame count
  (`function_14f60`, `g_485aa0`, counted after each Swap), as the
  console's flip exchanges the two every frame; the port's Swap keeps the
  back buffer in the same memory and never writes the front one, so on
  every other frame the game samples black (lane 4's to change; lane
  4's round 349 makes Swap flip, and with it round 390 found no kept
  menu frame on black).
- **The menus draw at about one frame a second** with either backend
  (frames 148 to 237 in 72 s here; "The time per frame" below has where
  the time goes); the level's loading screen draws at 16 to 23 frames a
  second.

## The other menu paths (round 389)

Measured with exploration scripts (kept under `build/`, not here) on the
same settings as `main-menu.txt`'s runs: the Vulkan backend,
`--port-opt 3`, no file trace, the presses of `main-menu.txt` to the main
menu, d-pad presses held 3 to 4 s, A held 5 s, 35 to 40 s apart.
Described by kind and count only.

**The main menu** has five entries under the logo, the first focused:
the campaign, the online service, split screen, system link and the
settings. One d-pad press moves the focus one entry (the focused entry
gets a light band behind it).

- **The second entry (the online service)**, offline build: a
  network-problem dialog over the dimmed main menu (a title, two lines,
  two options with the second focused, two button hints); A on the
  focused option goes back to the main menu.
- **The third entry (split screen)**, offline build: A gives the split
  screen's profile choice by about 7 s (four quarters: the first with the
  player's model, the profile's emblem and name and a prompt for A, the
  other three asking for a controller to be plugged in), and A there the
  **pregame lobby** by about 9 s: two tabs (the first, to start the game,
  focused), a party list with one player, a status line, a panel with the
  game's type, map and the map's picture and five quick options, and two
  button hints. A on the first tab starts the game: the status line turns
  to a wait for every player to load the map and the hints to cancelling
  the countdown and going back. **The lobby then waits**: 75 s to the end
  of one run and 415 s (from 285 s to the limit at 700 s) in another, at
  about one frame a second. Stop S1 below says why.
- **The fourth entry (system link)**, offline build: a network-problem
  dialog (a title, three lines saying no network connection was found,
  one button hint to go on): port/online's offline answers are those of a
  console with no network cable, so this is the expected end there.
  With port/online's native families (`--link-arg=--online-native`, and
  `--env PORT_ONLINE_ADDRESS=127.0.0.1` so that nothing leaves the
  machine) the game first offers an online sign-in once the profile is
  made: a dialog over the main menu (a title, a notice, two options, the
  first, not signing in, focused, two button hints), which takes the
  next press before the main menu does. Past it (`system-link.txt`, a
  600 s run): A on the fourth entry gives the same four-quarter profile
  choice by 295 s; A there the list of games found by 336 s (one entry,
  to make a new game, focused, a map panel at the right with no game
  chosen, two button hints); A on that entry the pregame lobby of a
  system-link custom game by 377 s (the split-screen lobby's layout); and
  A on its first tab the same wait for every player to load the map, from
  about 411 s to the limit at 600 s.

**Stop S1: the lobby's wait is the game's map copies at the menus' frame
pace** (the port's pace, lane 4's; no fault in the game). Before a game
starts, the game copies the maps it needs from `d:` into its cache
partition on `z:` and `n:`: the copier (`function_2141f0`,
`src/unknown_2141f0.cpp`, stepped by the main loop `function_12b450`
once a pass when its last asynchronous step is done) moves one step a
pass, and its copy loop is two steps for each 1 MB (states 11 and 12, a
chunk of `g_448ff0[priority]` bytes). `map_load_request_get`
(`src/loading.cpp`) asks for four maps the game keeps in the cache, at
priorities 6, 5, 4 and 3, as long as one is not there yet, and for the
lobby's map (priority 0) only after them, since the copier copies one
map at a time and a request at priority 0 takes only a free slot. Round
389's watch of the copier's state (`--watch g_55b4f0+0x808:4` and on, a
main-menu run of 200 s): the map at priority 6 (59.7 MB) was done 5 s
in, while the start-up still drew fast; the one at priority 5 (183.4 MB)
began at 14 s and had 49 MB copied at 199 s, 1 MB every two frames, 0.28
MB a second, with the request at priority 3 queued behind it (the traced
run below opened maps A and B from `d:` and no other, so these two are
maps A and B). A copy of 1 MB a frame pair at many frames a second takes
seconds; here it takes many minutes. Here the lobby's map cannot
be copied before map B's copy and the next shared map's are done: in a
1,800 s split-screen run (`split-screen.txt`, the same watch) the map at
priority 5 was done at about 449 s, the shared map at priority 3 (428.0 MB) copied from
450 s to about 1,712 s (0.34 MB a second, the lobby drawing 0.68 frames a
second), and a 46.1 MB map at priority 1, the next, had 30 MB at the
limit. **A 2,400 s run waited it out**: the map at priority 5 done at
about 532 s, the one at priority 3 from 545 s to 1,605 s (0.40 MB a
second), the 46.1 MB map from 1,610 s (41 MB at 1,678 s); the frame kept
at 1,684.5 s was still the lobby, and at 1,686.4 s (frame 1452) the run
stopped in the multiplayer level's first game tick, at stop 9 (below),
the campaign's stop. A traced split-screen run (720 s, the file
trace slows the menus to 0.12 frames a second) opened no map but the
menus' and map B in that time.

With lane 4's round 349 device (below) the wait is gone: its lobby draws
5 to 6 frames a second, so the copies, which began at start-up, were
done before the lobby's start in round 390's system-link run. The
hosting copy's A at 400 s gave a start countdown of a few seconds, and
the multiplayer level's first game tick came at 412.1 s (frame 1668),
at stop 9.

## System link with two copies (round 390)

Two copies of the port on one machine play a system link game through
the game's own code: `--online-loopback BASE,OTHER` gives a copy
port/online's native families (`--online-native`), the loopback address
(`PORT_ONLINE_ADDRESS=127.0.0.1`, so nothing leaves the machine), its
own port base (`PORT_ONLINE_PORT_BASE`) and the other copy's base
(`PORT_ONLINE_LINK_BASES`), so each hears the other's broadcasts.
`system-link-host.txt` and `system-link-join.txt` are started together
(two run.py commands, each with its own tag; "Running it" above). Round
390 ran them with lane 4's round 349 device from a scratch copy of the
port (not on main yet), so the menus drew 1.5 to 6 frames a second. On
main's device the menus draw about a third as fast, so the steps' times
and the d-pad presses need stretching there: since round 392,
`system-link-host-slow.txt` and `system-link-join-slow.txt` ("Two copies
on main's device" below).

What the two copies did (round 390's fourth pair, with these scripts;
the fifth, the same scripts again, did the same to within a second;
the first three, with earlier scripts, lost their way in the menus'
d-pad moves, "Moves on faster frames" above):

1. Both: the title, the profile, the name keyboard and the sign-in
   offer, then two presses up on the main menu (it wraps round from the
   first entry to the last, then up to system link), A on system link
   and A on its four-quarter profile choice: the list of games found by
   about 205 s.
2. The host: A on the list's first entry (a new game) gave its pregame
   lobby by about 225 s (one player in its party list, the first tab,
   to start the game, focused, and two status lines).
3. The joining copy: the host's game was in its list by 227.5 s (the
   second entry: two lines, the host's profile name and its game's
   state), found by the system link search over the loopback network.
   The left stick down for 0.24 s at 300 s focused it (the panel at the
   right then showed its game type and map, and the players' list its
   one player).
4. **The join's stop**: A on that game at 325 s, and at 325.9 s
   (frame 1221) the joining copy stopped at signal 11 in
   `function_095580`+0x153 (`src/network_streams.cpp`): a read of
   address 0x52865c (the fifth pair: 325.7 s, frame 1340, the same
   place), under `link_connection_send_acknowledge`+0x68 <-
   `link_connection_establish`+0x7a <- `function_0785d0`+0x3e0 <-
   `c_class_938e0::function_938e0` <- the message gateway's
   `read_packet` <- `network_link_receive_packet` <-
   `network_link_receive` <- the main loop's pass (`function_12b450`).
   The cause is in the game source: `network_stream_allocate` (0x82150,
   `src/link_connection.cpp:113`, matched; the file is in
   `build/recomp/off-limits.txt`) stores retail's address of the
   message types, `(void *)0x528588` (`g_528000` + 0x588), in each
   stream it hands out. The literal gives retail's bytes, but nothing
   moves it with `g_528000`, so in the port's image it points at no
   object, and the join's first acknowledgement reads 0xd4 past it.
   port/online's own join test stands in for it (`system_link_test.cpp`,
   `stand_in_streams`); the whole-game run has no such setting yet.
5. The host, alone: its lobby still showed one player, and its A at
   400 s started the game: a countdown of a few seconds and the
   multiplayer level's first game tick at 412.1 s (frame 1668; the
   fifth pair 413.4 s, frame 1574), at stop 9 (the physics library's
   start-up values), as the campaign and split screen do.

### Past the join (round 391)

Neither of stop J1's fixes is on main yet (the game source naming the
message types' object, or a stand-in in port/link), so round 391
measured the rest of the path with a scratch stand-in outside port/: a
wrapper under `build/` that starts run.py and, in each copy's image as
it starts, replaces the one 4-byte operand 0x528588 in
`network_stream_allocate`'s code with the image's own address of
`g_528000` + 0x588, the way port/online's runner does on lane 14's
branch (the wrapper is the image's ancestor, so it may write the
process's memory). Both copies ran lane 4's round 350 device from a
scratch copy, with these two scripts unchanged:

1. The first pair, on bases 47300 and 47400: the host reached its lobby
   by about 227 s, but the joining copy's list never showed its game,
   and the joining copy's A at 325 s made a game of its own. In its
   lobby at about 380 s the host held one of its game ports (its base
   plus 1002), where a lobby holds five (plus 1000, 1001, 1002, 1005 and
   1006): the other four were most likely held by another process when
   it started, so the other copy's search never reached it. run.py now
   refuses a run whose own base has a game port in use
   (`ports_in_use`), and the commands above should use bases no one
   else on the machine uses.
2. The second pair, on bases 47500 and 47600, with the game ports
   logged every 5 s: both copies held 1000, 1001, 1005 and 1006 from
   their start-up, and the host 1002 from its lobby (224 s). The host's
   game was in the joining copy's list by 227.9 s; the stick push at
   300 s focused it and A at 325 s joined it (the joining copy took its
   1002 at about 327 s). By 333.5 s the joining copy was in the host's
   lobby: two players in the party list, the host named as party leader
   and a status line waiting for the players to load the map; the host's
   lobby showed the same two players. The host's A at 400 s started the
   countdown on both (a few seconds left on each by 408 to 409 s), and
   **both copies reached the multiplayer level's first game tick and
   stop 9**: the host at 420.0 s (frame 1469), the joining copy at
   423.3 s (frame 1613), each in `function_31c7d0`+0x63 under the same
   physics step as the campaign's.

So with stop J1 stood in for, system link between two copies goes
through the game's own menus from the title to the shared game's first
tick, where the physics library's start-up values (stop 9) end it as
they end every other path.

## Two copies on main's device (round 392)

Lane 4's faster device is not on main yet, so round 392 paced the two
copies for main's: `system-link-host-slow.txt` and
`system-link-join-slow.txt`, the same screens and presses as the faster
pair. Every pair ran on this branch's build (main's device, the Vulkan
backend on the host's software Vulkan device, `--port-opt 3`, no file
trace, `--stand-in g_484b38`), both copies started together, at a
machine load of 80 to 170 from other lanes, with stop J1 stood in for
by the scratch wrapper of round 391 ("Past the join").

**The pace.** With two copies at once on main's device, the title came
between 16 and 46 s (so the first press is at 60 s, as in
`campaign-slow.txt`); each menu screen came within 10 to 20 s of its
press, so the presses are 45 s apart. The menus' frames, from the
report's new section (each press's frames while held, "The report"
above):

| Screen | Time between two frames (two copies at once) |
| --- | --- |
| the title, the profile choice, the keyboard, the sign-in offer | 1 to 6.5 s (median 1.4 to 4.5) |
| the main menu | 1.0 to 3.9 s in the second pair (median 2.0); 2.0 to 5.2 s in the third (median 2.3 to 3.3); up to 6.2 s in the fifth (load 160) |
| system link's profile choice | 0.6 to 1.2 s |
| the list of games found | 0.5 to 2.1 s (median 0.7 to 0.8) |
| a system-link lobby (the host's) | 1.2 to 3.2 s (median 2.0) |

**The main menu's moves.** A d-pad press moves the focus on the first
read that sees it down, not on the second (its time down, counted at
most 100 ms a read, is then under 250 ms: `function_1907bf`), and
again on every read from the third (`function_1907d6`,
`function_190a3d`). So a press is one move only when one or two reads
see it: a hold no shorter than the longest frame and shorter than the
shortest two frames in a row. On the main menu with two copies that
window is empty (frames of up to 4 to 6 s, and two frames in a row in
as little as 2 s), so no hold is one move every time. Replayed against
the eight copies' measured main-menu frames of the second to fifth
pairs, a hold of 2.5 s is one move in 82 tries of 100 on average, 3 s
and 3.5 s in 87, 4 s in 84; the best hold grows with the machine's load
(2.5 to 3 s at a load of 80 to 100, 4.5 to 5 s at 160). Each press must
land on both copies:

| Pair | Hold | What the two moves did |
| --- | --- | --- |
| second | 3 s | the first press one frame on both, one move; the second three frames on both (the two copies' frames came fast at the same moment), two moves: both opened split screen |
| third | 2.5 s | one and two frames on both: both on system link |
| fourth | 3 s | two and one frames on both: both on system link |
| fifth | 3 s, load 160 | one frame, then none on both (frames of 4.7 to 5.2 s around it): the second move lost, both on the last entry |
| sixth | 3.5 s | one and one frame on the host, two and two on the joining copy: both on system link |
| seventh | 3.5 s | two and two frames on the host, one and two on the joining copy: both on system link |

The scripts hold 3.5 s.

**The list of games found, and its focus.** The list has the new-game
entry first and the hosting copy's game second, and wraps round. Its
frames take 0.5 to 1.1 s, where a stick push of under 250 ms is seen
by no read half the time, so the move is a d-pad press of 1 s (one or
two reads at that pace; 97 to 99 tries of 100 in the replay). In the
third pair the move (then 0.9 s) focused the host's game: the frames at
5 and 20 s after it showed it focused, with its game type, map and the
host's player at the right. But by 35 s after it the focus was back on
the new-game entry, with no press, and the joining copy's A at 45 s
made a game of its own. In the fourth pair (the move 1 s, A 5 s
after it) the frame just after the move showed the host's game focused,
and A still made a new game: the focus had gone back within 5 s.

The cause is the search's timing against main's frame pace, not a game
fault. The system link search (`function_b2ea0`,
`src/unknown_0b3570.cpp`), in the joining copy, broadcasts a query
every 1,500 ms and clears a game it has not heard from for more than
2,000 ms. The hosting copy answers once a frame, and its lobby's frames
took 1.3 to 3.2 s (median 2.0) in the fourth pair, so now and then its
game is cleared from the results until its next answer. The list is
made again on each of its updates from those results
(`function_252ed8`, `src/unknown_250155.cpp`): when its count of games
has changed, its rows are given again and the focus is set again to the
entry focused before, which a moment before was the cleared game, so
the focus lands on the new-game entry and stays there when the game
comes back. At the console's pace (answers many times a second) a game
is never cleared. So the joining copy's A now comes 0.6 s after the
d-pad is let go: a later read than the move's (both on one read would
take A first and skip the move), and as soon after the move as that
allows. Lane 4's faster device answers several times a second, and
round 391's pair joined with A 25 s after the move.

**The lobby's wait for the map copies (stop S1).** Once the host
starts the game, its lobby waits until every player has the map in its
cache partition. The game copies maps from `d:` into its cache at 1 MB
every two passes of its main loop (round 389: `function_2141f0`), so at
main's lobby pace of about 2 s a frame a map of several hundred MB
takes most of an hour; in the fourth pair the host's lobby still waited
at its 900 s limit (frames of 1.2 to 2.9 s from 620 to 900 s). Round
389 measured about 1,400 s for one copy at 1 frame a second. Since
round 392 run.py's `--cache NAME` keeps the game's two cache drives
(`z:` and `n:`, where the game keeps its map copies as `cache%03d`
files and, on `z:`, its preferences) in `build/play/cache/NAME` from
run to run, through `HALO2_PORT_DRIVE_Z` and `HALO2_PORT_DRIVE_N` (link.py
never deletes a drive named that way), so a later run finds the maps an
earlier one copied. The game keeps the copies only while its stored
preferences (on `z:`) stay the same: a changed preference deletes every
cache file (`function_2136c0`), so `z:` is kept with `n:`. The profiles
(`u:`) and `t:` stay in the run's fresh root, so the menus are the same;
`n:` also holds the game's two saved-game buffers, kept with it. Each
copy needs a cache of its own (a lock refuses a second live run), a run
that wanders into the settings screen should not keep its cache (its
presses there can change the preferences), and the kept drives hold
copies of the user's maps: `--clean` deletes them. The game takes them:
the seventh pair, on the caches the sixth left, wrote no cache file,
its lobby did not wait, and both copies were at the first tick 25 s
after the host's start (625 s into the run, against 3,106 s on new
caches). Its start-up check of the cache files (`function_213970`)
found them whole.

**The preferences file on a kept cache (round 401, lane 13's round 252
request).** The game writes its preferences file on `z:` again as each
game starts, with that game's settings (the session variant's name
among them), so on a kept cache a later run's lobby opens on the last
game's type. Deleting the file does not keep the map copies: the
start-up (`function_2136c0`, `src/unknown_2136c0.cpp`) compares the
stored language and version with its own and, when either differs,
deletes `cache000` to `cache005` on both drives (`function_2138f0`), and
without the file the defaults (no language, version 0) differ. Seen on
one kept cache: after a run into the first level, a second run left all
six cache files as they were (their times unchanged; it rewrote only
the two saved-game buffers), and a third, with the file deleted first,
made all six again in its start-up (four at the same hundredth of a
second, the two the menus use copied again 2 s and 129 s later) and
wrote a new preferences file. A file left by a run that never started a
game has the same effect (its language and version fields are still the
defaults: a 100 s run's file held -1 and 0, a full run's 0 and 0x2651).
So run.py has two options, both with `--cache` and both acting once the
run holds the cache's lock (never under a run going now), neither on a
dry run:

- `--freeze-preferences` keeps the copies: the first run that names it
  saves the file as the run before left it (`preferences.kept`, beside
  the two drives' folders), and every later run that names it puts the
  saved file back over `z:`'s before it starts, so each run begins from
  the same preferences whatever game the last one played. Save it after
  a run that started a game (the game stores its language and version
  only then).
- `--forget-preferences` deletes the file (its name in any letter case)
  and so the copies too: the run's lobbies open on the game's defaults
  and it copies its maps again, as on a new cache.

The report's settings line says which was done; `--clean` deletes the
saved file with the drives.


Lane 4's round 349 (on its branch, not on main yet) makes Swap flip the
back and front buffers and keeps a draw's render pass open across draws.
Round 390 measured it from a scratch copy of the port under `build/`
(this branch's `port/` with lane 4's `port/graphics/` laid over it), with
the same scripts and settings as main's runs: the Vulkan backend on the
host's software Vulkan device, `--port-opt 3`, no file trace, on a
machine at a load of 60 to 100 from other lanes. The device's frame
times file (`HALO2_PORT_GRAPHICS_TIMES`, passed with `--env`) gives the
time of every frame.

| What | Main's device | Lane 4's round 349 device |
| --- | --- | --- |
| The main menu, side by side (`main-menu.txt`, 300 s, both runs at once, from 100.8 to 301.4 s) | 143 frames in 200.6 s: 0.71 frames a second (1,403 ms a frame) | 448 frames: 2.23 frames a second (446 ms a frame) |
| The main menu, alone (round 389's p1; round 390's m1, from 121 to 302 s) | 0.78 frames a second | 268 frames in 181 s: 1.49 frames a second (670 ms) |
| The campaign's menus (from the profile choice to the difficulty screen) | 257 frames in 257.6 s: 1.0 frames a second (round 390's final run, `campaign-slow.txt`) | 337 frames in 133.1 s: 2.53 frames a second (`campaign.txt`) |
| The first level's load (the loading screen) | 218 frames in 20.6 s: 10.6 frames a second (round 390's final run; 16 to 23 in round 388, on a less loaded machine) | 196 frames in 20.2 s: 9.7 frames a second |
| The first level's first game tick (stop 9) | 312.7 s, frame 734 (`campaign-slow.txt`, presses 45 s apart); 194.8 s, frame 766 with `campaign.txt` in round 389 | 181.6 s, frame 736 (`campaign.txt`) |
| A system-link lobby's wait for the map copies (Stop S1) | about 1,400 s (round 389) | none: the copies were done before the start |
| Menu frames with the panels on black | every other one (the side-by-side run's odd frames: 38,300 pixels not black of 307,200) | none (every kept frame has the scene) |

Where a main-menu frame's time goes with lane 4's device (the frame
times file over the side-by-side window, 449 frames): the wait for the
host's Vulkan device 57% (255 ms a frame), the port's vertex stage 23%
(101 ms), the backend's recording 8% (37 ms), the textures' hash 3%,
their upload 2%, the draws' set-up 3%, the game's own code 2% (8 ms);
per frame 717 draws, 33,500 triangles, 14.7 render passes (among 13
framebuffer switches), 25 barriers, 4.4 copies and 4.1 waits. The
loading screen's frames were 95% waiting for the host device (98 ms a
frame) with no time in the vertex stage; main's device drew that screen
at about the same pace the same day (10.6 frames a second), and the
level's load took 20.4 s from its first frame to the first tick with
lane 4's device and 28.8 s with main's (two runs at different times of
a shared machine).

### Lane 4's round 350 device (round 391)

Lane 4's branch since round 350 also gives a present's commands to the
host device without waiting for them (and hands frames to the window,
which stays off unless `HALO2_PORT_WINDOW=1`). Round 391 ran it from a
scratch copy as round 390 did, side by side with main's device, at a
load of 85 to 105 from other lanes:

| What | Main's device | Lane 4's round 350 device |
| --- | --- | --- |
| The main menu, side by side (`main-menu.txt`, 300 s, from 100.8 to 299.9 s) | 95 frames: 0.48 frames a second | 309 frames: 1.55 frames a second (3.2 times main's; round 390's round 349 device: 3.1 times) |
| The main menu's frame times (frames 338 to 571) | - | 618 ms a frame: the wait for the host device 55% (341 ms), the vertex stage 23% (141 ms), recording 9% (55 ms), the game's code 2.5% (15 ms), the present 0.1 ms (round 349: 0.9 ms); 3.5 waits a frame (round 349: 4.0) |
| The campaign's menus (the profile choice to the difficulty screen) | 144 frames in 253.5 s: 0.57 frames a second (`campaign-slow.txt`) | 2.42 frames a second (322 frames in 133.2 s; round 349: 2.53); 4.05 in a later run at a load of 65 to 80 |
| The first level's loading screen | 6.5 frames a second (378 frames in 58.4 s) | 10.95 frames a second, 89% of it waiting for the host device (round 349: 9.7) |

So the present no longer waits, but the frame's time is still mostly the
waits for the host's software Vulkan device in the backend's flushes,
and both devices' paces follow the machine's load more than anything
else: the same device drew the campaign's menus at 2.42 and 4.05 frames
a second in two runs ten minutes apart.

## The time per frame (round 389)

Measured on the main menu (`main-menu.txt`, `--port-opt 3`, no file
trace, the machine shared with other lanes' runs at a load of 60 to 80),
from 105 s, after the last press, to 300 s. Read-only: from link.py's
sampler and the device's frame notes, with no change to any game file.

| Run | Backend | Sampler | Frames a second | ms a frame |
| --- | --- | --- | --- | --- |
| p1 | Vulkan (the host's software Vulkan device) | none | 0.78 (0.82 from 150 s) | 1,283 |
| p2 | software pixel stage | none | 0.65 (0.67 from 150 s) | 1,532 |
| p3 | Vulkan | every 0.25 s, 633 samples | 0.50 | 2,009 |
| p4 | software pixel stage | every 0.25 s, 658 samples | 0.58 | 1,725 |

The sampler stops the run for each sample, so it slows it (0.78 to 0.50
frames a second with Vulkan); its shares hold, its milliseconds are of
the slower run. Where the main thread's time goes, as a share of the
samples and milliseconds a frame:

- **Every sample is in the game's frame**: `function_12190` ->
  `function_12b690` -> `function_12b450` (the main loop's pass) ->
  `function_223240` -> `function_2234e0` -> `function_2b5d0` (the frame's
  draw).
- **The menus' 3D scene behind the menu takes most of it**:
  `function_2bcd0` (under `function_2b790` -> `function_2ba10` ->
  `function_13680`) is in 78% of the Vulkan samples (1,571 ms a frame)
  and 88% of the software ones (1,515 ms); the user interface's draw
  (`function_2c790` -> `c_window_channel::render`) in 17% (343 ms) and 11%
  (194 ms).
- **The game's calls into the port that the time is under**:
  `function_4daa0`+0x2cd and +0x79 -> the port's indexed draw call 55%
  with Vulkan (1,105 ms) and 59% with the software stage (1,022 ms);
  `function_34420`+0x416 -> the port's call that ends a draw block 19% (390 and 322 ms); a text
  widget's draw (`c_text_widget_45a5e0::v4`+0x1a8, a stale return
  address: the chain under it is not sure) -> the Vulkan flush 17%. The
  samples in the game's own code, outside the port, are 1% or fewer.
- **With Vulkan the main thread waits**: 80% of its samples (1,609 ms a
  frame) wait in the Vulkan backend's flush (`port_vk_flush`, which
  submits and waits for the device to finish), 19% run (the vertex
  stage, `port_program_run`, 9%: 175 ms). With the software stage it runs
  59% and waits 40%: the rasteriser `port_raster` 41% (708 ms), texture
  sampling (`port_sample_lod`, `port_texel` and the rest) about 25%,
  `port_program_run` 7% (126 ms).
- **The work a frame** (the device's notes, 91 and 84 frames apart):
  232 to 293 draws from vertex streams and 460 to 584 draws in all;
  119,000 to 140,000 vertices through the port's vertex stage; 31,000 to
  38,000 triangles, 18,000 to 23,000 of them dropped by the cull mode
  and 5,700 to 10,500 cut by the near plane; 107 to 135 draws with the
  stencil test; 34 render targets read as textures (Vulkan's count).
  The software stage
  counts 2.8 million pixels drawn a frame (9.2 times the 640 x 480
  screen), 3.0 million through a pixel program, 1.9 million blended, 1.3
  million kept out by the depth test and 0.7 million cube-map reads.

So the menus are slow because the port draws the menus' 3D scene on the
processor: its own vertex stage, then a software rasteriser (the Vulkan
backend's device here is itself a software one, and the backend waits
for it at every flush). A sampler run with `--sample 0.1`
in round 389's first measure (71 frames, 918 samples) put more of it
under the text widget (40%) and less under the scene (54%): the flush
waits for every draw submitted before it, so the call that happens to
fill the buffer or read an image is charged for the work queued ahead.

## Tests

`python3 port/play/test.py` (Python 3, standard library; clang for one
check). It needs no game data and clears every `HALO2_PORT_DRIVE_*`
setting first:

- every script reads with no problem, in time order on each of its two
  clocks (seconds and, since round 395, the game's reads), with the
  game's button names, a first comment line and a comment on every step;
- the campaign scripts' presses: start first, then only start and A
  (nothing that goes back), the keyboard's start right after the profile's
  A, at least 20 s apart; since round 391 each held 6 s or more with 12 s
  or more up before the next, the first at 28 s or later (55 s in the
  slow script) and three spares;
- the main-menu script: start, A, start only, the first at 15 s or later,
  each held 4 s or more, 30 s apart or more, nothing after the main menu;
- the split-screen and system-link scripts: main-menu.txt's three presses
  at its times, then only d-pad downs (held 3 s or more, two and three of
  them) and A, 30 s apart or more, A on the lobby last, and the native
  build's sign-in answered first in the system-link one;
- the two-copy system link scripts: the same steps at the same times to
  the system-link profile choice, the main menu's two presses up each held
  under 1 s, the host's new game and then its start in the lobby at least
  60 s after the joining copy's A, and the joining copy's list move a
  push of the left stick of under 250 ms, at least 60 s after the host's
  new game;
- the two-copy scripts for main's device (round 392): the faster pair's
  screens and presses, the same steps at the same times to the
  system-link profile choice, the first press at 55 s or later, presses
  40 s apart or more, start and A held 6 s or more, the main menu's two
  moves up each a d-pad press of 2 to 4 s, the joining copy's list move
  one d-pad press down of 0.5 to 1.5 s at least 45 s after the host's new
  game, its A 0.5 to 2 s after the move is let go, and the host's start
  at least 90 s after that A;
- the tutorial script (rounds 394 to 399): campaign.txt's presses at its
  times first, nothing in the level before 600 s, four full look pushes
  begun at seconds (up, down, up, down since round 397; pitch only; 15 s
  apart or more; the first three let go 4 to 6 of the game's reads after
  they begin, round 398, the fourth held 3 s or more), then the walk
  test's step forward and, since round 399, every later step timed in
  the game's ticks: a route of the move stick (right, forward and back
  only), ending with a strafe right and a push forward into the console
  (volume 5, round 396), a wait of 200 ticks or more, and only after it
  the action button (X) and the look stick at half deflection or less;
  X pressed before any step, each press held 4 ticks or more (round
  397), then steps along the console: a push right or left (both ways)
  and a push forward in turn, starting with a side push, each stopped
  after 8 ticks or less; then (round 397) a route to volume 0 that
  begins with a step back, moves left, forward and back, and ends with
  one full push forward and left (left at 0.6 or more), and 2,500 ticks
  or more later a step right of 4 to 12 ticks on the lift's top and a
  step back off it of 45 to 70 ticks (into volume 3, stopping in it);
  each push of the move stick stopped before the next, both sticks
  centred at the end, nothing else pressed; and (rounds 400 and 401) the
  next level's steps, all in ticks after one `level5 mark` (no press or
  look push after the mark): the first 250 to 450 ticks after it, two
  full pushes 20 to 40 degrees left of forward (volumes 27 and 28), each
  stopped, the first walk 70 to 140 ticks, a wait of 60 ticks or more,
  the second walk 80 to 140; any step after that 450 ticks or more
  later, full pushes only, the last a stop;
- `--online-loopback`: `--online-native` passed once, the loopback
  address, this copy's base and the other bases in the run's
  environment, a later `--env` of the same name winning, and bad lists
  (a base twice, not a number, empty, above 64529, below 0) refused;
- the runtime's own reader (`port/runtime/gamepad_script.c`, built for the
  32-bit host with the gamepad calls it never makes left empty) makes as
  many steps of each script as run.py counts, and of a file of lane 12's
  round 280 forms (and of its round 283 forms once the runtime reads
  them), and refuses the same lines of a bad script (skipped when clang
  or the runtime's file is missing);
- run.py's reader on a script with every action and five bad lines;
- run.py's reader on lane 12's round 280 forms (round 395, lane 12's
  diff for port/play adapted): times and holds in the game's reads
  (`600r`, `+3r`, `press a-button 4r`) and `tap`; a `+TIME` on the other
  clock than the line before, and each `+TIME` after it on its clock,
  has no time before the run; `plug` in reads, holds of `0r` and `2.5r`,
  a tap with a hold and an unknown button refused;
- run.py's reader on lane 12's round 283 forms (round 397, lane 13's
  round 246 and lane 12's round 284 requests): `pad N` (1 to 4) before the
  action, the step keeping its pad; times and holds on the game's ticks
  (`525t`, `+30t`, `press a-button 90t`); `level` and `levelN`; `mark`;
  and the refusals the runtime on lane 12's branch makes (`pad 5`, `pad`
  with no number, `level0`, `+level`, `2.5t`, a mark with more words, the
  first pad's `plug` in reads, a pad with no action). Round 397 built lane
  12's reader from its branch in a scratch folder: it made the same 8
  steps of the good lines and refused the same 8 bad ones;
- the network port bases (round 395): port/play's (`PLAY_BASES`) and the
  other lanes' (`OTHER_LANE_BASES`) share no game port, every base a
  command in this README or in run.py gives is one of port/play's, and
  the README's table names them all;
- the dry run's command and environment (no `d:` unless asked, the scratch
  root under the run's folder, the script, stand-ins and defines passed on,
  `DISPLAY` and `WAYLAND_DISPLAY` taken out unless `--keep-display`,
  `--seconds 0` as a limit of years and a negative one refused);
- a whole harness run against a stand-in for port/link.py that writes the
  files a run writes: frames kept at the numbers and second asked, the
  stop's function, offset, source file and chain, the gamepad steps with
  their screens (since round 397 also a step's tick and level and its
  pad, in lane 12's round 283 log forms), files by game path with map
  files by letter (no map name anywhere in the report), the scratch root
  deleted, link.py's `script-bodies.txt` kept with the run (round 397,
  lane 7's round 329), the report written again from the kept files, and
  `--clean`;
- run.py stopped from outside (SIGTERM) while a stand-in link and its
  child run: both are gone and the scratch root with them;
- the bind-failure line (round 394): a stand-in run whose standard error
  has port/online's bind-failure line exits 1 and its report (also when
  written again) says the run failed; a run without it exits 0, and an
  older run's line left in the tag's folder does not count;
- run.txt's `ended` row (round 396, lane 7's round 326): its kind and words
  give the stop when no signal or missing-function row does, the summary
  line's words stay the fallback without the row, a signal's stop keeps
  the row beside it, and the report shows it on a line of its own;
- the run locks (round 394): while a stand-in run goes, a second run with
  its name or its tag is refused, naming the holder's process number,
  before it writes its folder or starts link.py (and gives back the
  name lock it took); `--clean` leaves the live run's scratch root; both
  locks are given back when the run is stopped; a lock a gone process
  left is taken over; a dry run takes none;
- the time per frame from made-up samples (the frames and milliseconds
  of the window, the functions in every sample outermost first, the
  shares under each game function, of each call into the port and of the
  innermost port function, a stale sample left out) and the work per
  frame from made-up frame notes;
- each press's frames while held (round 392), from made-up frame counts:
  a button's down paired with its own up and a stick's push with its
  centring, several frames between two rows counted at that row's
  second, the pace around the press, presses with no up left out, and
  the report's section;
- `--cache` (round 392): the cache drives `z:` and `n:` pointed at
  `build/play/cache/NAME` in the run's environment, kept from one run to
  the next (the second run finds what the first left), nothing made by a
  dry run, bad names refused, the lock given back after a run, a lock
  held by a live process refused and one left by a gone process taken
  over, and `--clean` deleting the kept drives but not the reports;
- the preferences file on a kept cache (round 401): kept with the map
  copies by default; `--forget-preferences` deletes that one file (any
  letter case, never a folder or a map copy) once the run holds the
  lock, the report saying so, nothing deleted by a dry run or by a run
  the lock refuses, and refused without `--cache`;
  `--freeze-preferences` saves the file the first time and each later
  run finds the saved one on `z:` again whatever was written since, a
  run without the option finds the last run's, a dry run saves and puts
  back nothing, the saved file goes back under the name already there,
  and the two options together or without `--cache` are refused;
- `--xbe` (round 393), against a stand-in link that names the file it was
  given and writes raw fault words: the run gets `HALO2_PORT_XBE`, and no
  dry-run line, settings file, report or log (the copies and link.py's
  own) names the file or keeps the raw register and stack words; `--env`
  cannot name it, a missing file is refused, and a run without `--xbe`
  gets no `HALO2_PORT_XBE`, even one from the environment, and keeps its
  raw words;
- the frame counts and the PNG copy (top row first), and the map letters
  (stable from run to run, past Z);
- the driver (round 402): `driver_toy_world` walks `drive.py` through a
  made-up world with no game (the second level's device box at a
  hand-over, then every wait of the next level in order, never inside
  volume 13 while global 37 reads 1), and `driver_dry_run_and_beside`
  checks `--drive`'s command, settings and refusals, the hand-over's cut,
  the calls link.py makes and the report's lines from the driver's log
  ("The driver in port/play (round 402)"); since round 403 the toy
  world's waits go on through volumes 9, 10, 0, 45, 16, 46, 2 and 4, and
  the checks add the retreat along the trail (a made-up trail, the shield
  and then the body falling), a made-up way file in port/winplay's form
  (its ways and avoided places taken, a bad line and a missing file
  refused), way places with a height, and `--difficulty` (each
  difficulty's taps before the difficulty screen's press in the three
  campaign scripts, normal unchanged, refusals, and a dry run's copy of
  the script) ("The low room, volume 0 and the door past it (round
  403)"); since round 404 the toy world's waits go on from volume 2
  through 43, 42, 17, 41, 40, 39, 18, 24, 19, 20, 32, 34 and 35 to
  volume 4, and the checks add the waits before volumes 2 and 17 (for
  global 36 or device 416, for devices 445 and 446, each with its most
  ticks, none where nothing of them is read), the stand after a
  restored save (until the shield is full, longer for a later set back
  to the same save, ended by a falling shield), the actors read
  (records in use only, by squad and team, the nearest in the log with
  their bearings) and the fight (none without a hit, the walk's steps
  dropped, the look push to the enemy's side, the stick's rate learned
  from a push, the trigger only with the view on the enemy and no
  friend in the line, its end with no enemy near, the rest after it
  cut short only by a hit, a fight of a later game time dropped with
  its rates kept, a fight from a retreat's end, a much nearer enemy
  taken before the kept target, and the stick's sign turned over after
  two pushes the other way at half deflection), volume 15 put into a
  going game's goals, the look push of a crawling game (once in 30
  seconds), the walk forward again after a retreat, and a way's place
  given up after four tries from under it ("Past volume 2: the
  stair's waits, restored saves and a first fight (round 404)"); since
  round 405 the toy world has a look stick, and the checks add the wide
  turn (one long push, let go early by a sample that reads the view near
  its end, a turn past the back read as one), the step back from a near
  enemy (to the side after one that moved nothing, left alone when a
  retreat begins), the blow, the change of weapon, the goals' own
  distances, the view turned the way the walk goes (from goal 46 on
  only), the second way onto the way into volume 2, a search's blocked
  step made again with a jump (from goal 43 on only), and the volumes
  that kill (those whose bit is clear are logged and kept out of, those
  off and those without a number are not: "Into volume 2 facing the walk
  (round 405)"); a run begun from a kept save (the start's frame taken
  from two boxes, no walk before the ticks run on), and the state saved
  on the way (the pause's presses timed in seconds, the menus' once the
  level is gone, the walk taken up from the save's tick, once a goal, a
  save asked for by a file, and a pause that did not open given up:
  "Runs from a kept save (round 405)"); and the console presses dropped
  once the device test is passed, the sampler's call chains for the first
  thread only, its interval in and out of a fight, and the view on the
  floor (timed pushes that learn their rate, in a long stand and on the
  walk with no enemy near, level again for an enemy or a hit: "Where a
  run's time goes (round 405)"); since round 406 the checks add what an
  enemy sees of the unit (its references walked, one that sees nothing of
  the unit passed over, near or far), bursts that take nothing from their
  target, the rounds of the weapons (a dry one changed, one taken from
  where an enemy fell), look pushes by the game's pace, a place jumped up
  to (tried again from the place before it), the look tests
  answered as they come, pushes back and forth before a known way's
  place, a fight at the side of a retreat, the retreat's place farther
  from the enemies, volume 17 counted by global 24, and new watches added
  to a going run ("What an enemy sees, and whether a burst arrives (round
  406)" and the two sections after it); since round 407 the toy world goes
  on past volume 4 through 29, 21, 31, 26 and 22 to the level's last
  group, and the checks add the target taken among those that see the
  unit, the view turned to where the hit came from after a second set
  back, the two squads that cannot die, a taken weapon given up after 10
  bursts, the waits told by the scripts' frames, the hold at a shut
  device with the search for an enemy, the shorter reach before a jump
  and a begun jump let end, and the threads' times of a slow run (read
  from the test's own process), a unit held beside the second level's
  control taken round it, and the play's start told from the opening
  scene's when the level is first read late; a retreat to a place out of
  sight, an energy weapon's charge, the second weapon changed for a
  fallen enemy's, and each of the smaller rules; and `--difficulty`
  counted from every entry the screen can open on, the entry a kept cache
  remembers, and a report that names a difficulty not asked for ("The structure 3, from its
  scripts, to the level's end (round 407)" and the sections after it);
- ways.py (round 407, `ways_over_made_up_map`) on a made-up map file: no
  way over a gap, a way over a machine's tilted arm once its shape is
  added, round a wall, the lists of machines and volumes, no name out of
  the file and the file unchanged (skipped where port/online is missing);
- a link.py that ends without a run (round 407,
  `harness_link_makes_no_run`): with an older run's files in the tag's
  folder, a stand-in that refuses its options leaves a report that says
  so and gives its last lines, exit code 1, none of the older run's
  words, and both locks given back; and an error of the harness's own
  stops link.py before it goes on up;
- the presses into a saved game (round 405, `scripts_resume`): start on
  the title screen, one step down the profile list, then A on each entry
  of the way, held and apart as the campaign script's presses are, and
  nothing after them;
- a run's saved games kept and a copy of them begun from (round 405,
  `kept_saves`): with a stand-in for link.py that counts up a made-up
  save, `--keep-saves` keeps it, two runs with `--saves-from` each find
  it as it was kept, the kept copy is unchanged, a kept cache's
  preferences are deleted before such a run and no other, wrong names are
  refused and `--clean` deletes it;
- the map letters side by side (round 391): eight processes letter the
  same 40 maps in eight orders at the same moment, and the key ends with
  each map once and each letter once, the same as every process's view;
  an old key that names a map twice keeps the first letter and gives the
  next map the letter after the last in the file, and a lock left over
  from a killed run is taken over.

## Past the physics start-up (round 393)

Main has Codex lane B's loader since 2026-12-15 (port/library/README.md,
"Physics start-up"), and `--xbe` hands it the player's own executable,
so stop 9 is gone: every run of round 393 went past the first level's
first game tick, through the first level and into the second, with no
fault. The settings of every run below: main's graphics device with the
Vulkan backend, `--port-opt 3`, no file trace, `--stand-in g_484b38`
(stop 8), `--xbe`. Described by kind and count only.

**The first level** is its opening alone: from the load's end (about
190 to 200 s into a `campaign.txt` run) a letterboxed 3D scene plays
for about 195 s of game time (game time 5,732 at its end, the same as
port/link/README.md's measurements of round 306) and ends by itself:
the spare A presses that come during it do not cut it short. The frames
come at 1 to 5 a second.

**The second level's start.** A loading screen (one line of progress
text on a dark background) from about 400 s, a letterboxed opening of
a few seconds with a one-line chapter caption at the lower right, and
from about 437 s the player's view: a still picture of a wall and a
floor, 5 frames a second. From about 470 s a circle comes and goes at
the lower left, where the heads-up display's motion tracker sits (the
display's parts come on one by one). The level waits for the player:
its tutorial thread (script 76 in link.py's `scripts.tsv`, with
`--sample`) tests, in order:

1. three look tests (port/link/README.md, item 13): the player's unit
   sees an object within a few degrees, or looks down past a threshold;
   then up; then down again. The look stick pushed fully down or up for
   2 s passes each: in round 393's run t1 the presses at 470, 480 and
   490 s passed the three tests, which had been waiting since 466.7,
   473.3 and 484.0 s. **The tests branch after the third**: the thread
   compares two of the level's globals (script function 17, `>=`, of
   globals 17 and 18, which the level's other look threads keep) and goes
   on either to the walk test (item 2; runs t1, t2b and t3) or to a test
   of the player's view on another object within 5 degrees, with a script
   of its own beside it (t4, from 504.5 s to the limit; port/link/README.md
   saw the same, its item 13). In that branch the player's unit did not
   move at all (5.4 from the place of item 3 all run, the walks pushing
   the move stick), and its pitch went to -85 degrees from 607 s. The
   pushes and their times were the same in t3 and t4; what the two globals
   count, and so which push decides the branch, is not known yet.
2. a walk test: the players inside the level's first trigger volume
   (script function 33). It waited from 528.1 s, and the first push of
   the move stick forward, at 660 s, passed it at once (661.6 s): the
   volume is in front of the player's start.
3. a test of the players' distance to the level's cutscene flag 1
   (`objects_distance_to_flag`, script function 115,
   `src/unknown_29f5b0.cpp:750`) against 2.5, polled every 30 ticks,
   with a hint script every 150 s or so. Walks of 10 s forward with a
   quarter turn between them, round and round, never came within 2.5
   of the flag by t1's limit (1,150 s). Watched in run t2b (below): the
   player's unit is object 166, and the flag is 5.4 from its start, about
   a right angle to the right of its first walk. A square spiral of
   walks (4, 4, 8, 8, ... 24 s, a turn right after each) came within
   1.75 of it (flat distance) at 741 s, and the test passed then; in t3
   its second leg did, at 612 s. A turn
   of the look stick held 0.5 s turned the player by 30 to 160 degrees
   from one turn to the next (the game reads the stick once a frame, and
   frames come 0.1 to 0.5 s apart), so a walk aimed at the place from the
   start cannot be written in seconds; the spiral does not need to aim.
4. a test of a device group's value (`device_group_get`, script function
   259, against 1.0 with script function 13), from 762 s in t2b and from
   624 s in t3, polled every tick to the limit (900 and 1,100 s), with no
   other script thread changing it: the group's value (watched) stayed 0.
   The same loop gives a hint (a navigation point for the first player,
   script function 220) while the players are farther than 2.5 from an
   object of the level (`objects_distance_to_object`, script function
   114, with script function 15, `>`): the next step waits for the player
   to go to a control and use it. port/link/README.md's runs of round 307
   stopped at the same test (its item 14). In t3 the action button (X)
   from 815 s did not set it: by then the spiral had taken the player 4
   or more from the place of the third test, and the view was straight
   up (below).

The look phase leaves the view where its last push left it: in t3 the
player's unit's pitch (its facing at +0x18c of the object) stayed at
+85.5 degrees, straight up at the ceiling, from 583 s to the limit, so
every frame of the walks is a dark, nearly even picture. A push held 2 s
moved the pitch 55 to 120 degrees (27 to 60 a second); since round 393's
last change `tutorial.txt` pushes down for 1.8 s after its last look up.

How to watch the player (`--watch`, link.py's sampler; each a chain of
the game's globals, `src/unknown_29f5b0.cpp` and `src/unknown_0b58c0.cpp`
give the layouts): the player's unit index
`g_4e8c24->0x44->0x2c` (the players' pool, its data, the first player's
unit); an object's place `g_4e0300->0x44->OFFSET->0x64` (and `0x68`,
`0x6c`), where OFFSET is 12 times the object's index (its low 16 bits)
plus 8 (the object headers' pool, its data, the header's object); its
facing at `0x18c` to `0x194` of the same object; cutscene flag N's place
`g_4e0350->0x1e4->0x5c` for N = 1 (`0x24` + `0x38` N; the scenario, its
flags); device group N's value `g_4e0328->0x44->0x4c` for N = 6 (4 + 12 N).
A watch cannot take its offset from another watch, so round 393 watched
the place of every object header up to 511 once (1,030 watches, sampled
every 4 s; 2,054 every second slowed the menus threefold) to find the
player's unit, then only that one. The places are the level's data:
port/play keeps them under `build/` and reports distances and angles
only.

## The tutorial's look branch and its route (round 394)

Round 394 read the tutorial's look tests in the game's source, watched
the globals they keep, and found which pushes take which branch. Its runs
have round 393's settings (main's Vulkan backend, `--port-opt 3`, no file
trace, `--stand-in g_484b38`, `--xbe`), at a machine load of 50 to 190.
Distances are in the level's own units; angles are from the player's
facing at its start, a plus sign to the left.

**The look tests.** Each is a script of its own under the tutorial
thread (script 76 in `scripts.tsv`; its look scripts are 62, 61 and 68).
The first passes when the player's unit sees one of the level's objects
within 3 degrees, or when its pitch is at or below minus a threshold
(script function 500, `function_2a9430`, `src/unknown_29f5b0.cpp`); the
second, another object within 5 degrees or the pitch at or above the
threshold (script function 499, `function_2a9400`); the third, as the
first. The pitch is the unit's (`function_187f30`, from its facing), the
threshold the global `g_54e880`, which nothing in the port writes: it read
0.0 in every run, so any push down passes a "down" test and any push up
an "up" one. Two of the level's globals count the answers: global 17 those
that fit the normal look and global 18 those that fit an inverted one
(watch `g_4f9380->0x44->0x2174` and `0x217c`: the script globals' pool,
global N in slot 0x41d + N, eight bytes a slot, the value at +4).

**The branch.** After the third test, when every answer fitted the
normal look, the thread sets the look normal (script function 726 with
false, `function_187df0`: a bit of the player's profile) and goes on to
the walk test. Otherwise (script 67) it compares the two globals (script
function 17, `>=`), sets the look normal or inverted by the result, and
runs a test of the player's view on two other objects within 5 degrees
(script 66): round 393's "other branch". In runs t1 and s1 the look pushes
came at 470 to 502 s, before the tests had begun (the first began at 521.4
s in t1): the tests began with the look inverted, and both runs waited on
the second test to their limits. With no push before the tests begin and
pushes down (1 s), up (2.2 s) and down (1.0 to 2.0 s) at 660, 675 and
690 s, seven runs of eight that had them (t2 to t7, t9) took the normal
path: global 17 went from 1 to 2, 3 and 4, global 18 stayed 0, the
profile's look bit stayed clear, and the walk test followed. The eighth,
t8 (a load of about 186): the first two tests passed on the normal path
(global 17 to 3, the second at game tick 1,528), then instead of a third
pass global 17 went back to 0 at 742.9 s and the thread took the other
branch's comparison at 751.1 s. t9, as slow (its second pass at tick
1,505), passed the third test at 692.1 s on the third push, so the pace
alone does not explain it; why the count went back is not known yet. The first
look test begins at about game tick 525 of the second level in every run:
484.8 to 521.4 s into the run at this load, and 309.5 s in t2, whose first
level was cut short (below). `tutorial.txt` pushes from 660 s on since
round 394, and `test.py` checks that nothing in the level comes before
600 s.

**The walk test** passed on the move stick forward for 0.7 s at 740 s
in every run that took the normal path.

**The place test and what stands in the way.** From the player's start,
flag 1 is 5.40 away, 80 degrees to the right; the level's only control
(object 79, an object header of type 8) is 5.11 away, 85 degrees to the
right and 0.38 higher; the flag is 0.49 from the control, in front of it.
The test wants the player within 2.5 of the flag. A strafe right from the
start (the move stick right, held 5, 12 or 25 s in t3, t5 and t4) moved
the player 1.2 to 1.8 and stopped it 3.65 from the flag, at the same place
in t4 and t5, 3.39 from the control and straight toward it. A scan of
every object's place (run s1, 3,259 watches) gives what stands there: a
row of five equipment objects 0.34 higher, on the right ahead of the
stopping place (on a table, by their height), and a row of crates on
the right behind it, the gap between the rows narrower than the player;
the flag is in line with the row of equipment. Round 393's spiral passed
the test by walking forward first and then turning right.
Runs t6 and t7 went round instead: a strafe right of 2 s, forward 2 or
3 s (past the table's front), and a strafe right of 9 or 8 s along it.
**Both passed the place test** (t6 at 755.5 s, within 0.83 of the flag at
its nearest; t7 at 761.8 s, within 2.38), and the tutorial went on to the
device test (t6 from 780.1 s, t7 from 788.5 s). t6's strafe went on past
the flag and left the player 2.02 from the control, t7's 2.38.

**The device test** (round 393's item 4) waits for device group 6 to
read 1.0. The control's target group (its word at +0x13c) is group 6,
and using the control sets the group's value (`function_11b9d0` and
`function_11ba50`, `src/unknown_11b980.cpp`); `function_1078f0`
(`src/devices.cpp`) wants the user in front of the control. Watch it at
`g_4e0328->0x44->0x4c` and the control at `g_4e0300->0x44->0x3bc` (object
79's header). In t6 and t7 the action button every 1.5 s through a slow
turn (the control's bearing passed about every 38 s) from 762 s to the
limit (1,010 s) did not set the group: the player was 2.02 and 2.38 from
the control. Runs t8 and t9 stopped the strafe at 7 and 6 s and then
stepped back for 3 s toward the control, to be stopped at its console. t9
(at about 7 ticks a second) passed the place test at 758.2 s (1.58 from
the flag) and reached the device test at 811.8 s, but its strafe had
stopped short of the flag, with the control to its right rather than
behind it, so the step back took the player from 1.33 to 1.47 from the
control; the action button through the slow turn to the limit did not set
the group. t8 took the look tests' other branch (above). `tutorial.txt`
keeps t8's route (a strafe of 7 s, then back 3 s), which at t6's pace
(about 10 ticks a second) ends at the flag with the control behind the
player: untested on the normal path. **The device test is where the
furthest runs end**; what range and facing the control's use needs is
not known yet (`function_1078f0`, `src/devices.cpp`, and the unit's
action search would say).

**Turns and walks at this pace.** The game ran 3 to 17 ticks a second
in these runs, so a push held a number of seconds moves the player by
up to five times as much in one run as in another. The look stick fully
right for 0.55 s turned the player 58 degrees (t2; round 393 saw 18 to
113 for 0.5 s); at half deflection it turns about 9.5 degrees a second
(t4, t5); at a quarter it does not turn (t3: a dead zone). The pitch
moves 55 to 65 degrees a second at full and stops at 85.5 degrees either
way. A strafe moved the player about 0.5 a second at 9 to 11 ticks a
second.

**The first level's opening cut short once.** In t2 the last spare A
press (held from 230.2 to 238.2 s; four frames came in that time) ended
the first level's opening at its game tick 532, and the second level
began at 235.7 s instead of about 410 s. The same press, landing at about
tick 529, did not in t3, and the opening played to its end (game tick
5,732) in t1 and t3 to t7, and in s1 to 5,414 at least (its samples, slow
with 3,259 watches, came far apart); lane 6's round 330 saw no button
shorten it in six runs. One run in six is not a way through; `tutorial.txt`
does not count on it.

**Two copies with the slow scripts (run p1).** Round 393's next step,
re-run on kept caches without the scratch wrapper now that main has the
link connection fix: both copies passed the title, the profile choice
and the name keyboard, then the main menu's d-pad holds landed
differently in the two at a load of about 175 (the hosting copy's focus
on the campaign entry, the joining copy's on settings and then the
profile keyboard). Both were stopped from outside at 1,039 s, with no
fault; the menus' d-pad steps need the game's frames, not seconds (lane
12's frame-counted steps).

## The control's use, the look count and a route in the game's reads (round 395)

Round 395 read the control's use in the game's source and the tutorial
thread's scripts whole (a deeper `scripts.tsv`, below), found why runs
lose the look tests' count, and moved the tutorial's walking into the
game's reads (lane 12's round 280 forms, which run.py now reads). Its
runs have round 394's settings (main's Vulkan backend, `--port-opt 3`, no
file trace, `--stand-in g_484b38`, `--xbe`) at a machine load of 110 to
190. Distances are in the level's own units; places are from the player's
start, x along its first facing and y to its left.

**The control's use, from the source.** Each tick the player's action
search (`function_151110`, `src/unknown_1502e0.cpp`) gathers the objects
near the unit, and for a control (object type 8) keeps it only when the
two bounding spheres (the object header's `+0x30` centre and `+0x3c`
radius) come within 0.4 of each other: the centres at most the unit's
radius plus the control's plus 0.4 apart (0.44 + 0.50 + 0.4 = 1.34 here).
Then `function_1516c0` makes the control the player's action target
(priority 3) only when three things hold:

1. the segment from the unit's eye (`function_cafc0`) along its aim
   vector (the unit's `+0x168`, one unit long) meets the control's
   bounding sphere, or the eye is inside it (`function_11e5e0`,
   `src/unknown_11cb00.cpp`): the player looks at it;
2. the player is on its front: when the control has its marker and its
   flag bit 0 (`+0x1cc`) is clear, the aim must not point along the
   marker's forward (`function_1078f0`, `src/devices.cpp`: refused when
   the dot product is above 0);
3. `function_107870` (`src/devices.cpp`): the group at the control's
   `+0x13c` (group 6, the one the device test reads) is not flagged both
   1 and 2, the device's flag 2 is clear, and **the group at `+0x130`
   reads 1.0**. A device's two groups are made at its placement
   (`function_1076e0`): the `+0x130` one starts at 0.0 when the placement
   has flag 2 and 1.0 otherwise, the `+0x13c` one at 1.0 when it has flag
   1; using a control sets its `+0x13c` group (`function_11ba50`,
   `src/unknown_11b980.cpp`). So `+0x130` gates the use like a power and
   `+0x13c` is what the use sets (the source names the two fields the
   other way round; the offsets are what this README goes by).

The action button then uses the target (`function_14f820`,
`src/unknown_14b560.cpp`, through `function_151c90` and `function_107840`
to `function_11b9d0`). All these but `function_14f820` are byte-matched to
retail; `function_14f820` is not yet (`config/functions.csv`: todo). The
player's target can be watched at `g_4ed284->0x84` (its object index;
`g_4ed284->0x80` holds its priority).

**Where the control stands.** Object 79, the level's only control (a scan
of all 1,024 object headers in run h3: 73 machines, one control), is at
x +0.48, y -5.08 from the start, 0.38 higher. Its marker's forward points
back toward the start (180 degrees from the start's facing) and 45 degrees
down, so its front is the side toward the start. It sits on a console
about 0.9 by 1.4 that stops the player; flag 1, where the place test sends
the player, is 0.49 from the control on its back side, and so was round
394's route's end. A wall runs along x +1.8, and a table and a row of
crates stand between the start and the console (x about 0, y -1.8 to
-3.5). Group 6 is on the control alone (every machine's two groups
watched in run m5): nothing else in the level can set it.

**The route, in the game's reads.** The game runs exactly two ticks a
frame in the second level at every pace seen (1.98 to 2.00 in five runs
of round 394), and reads the gamepad once a frame, so a move held a
number of reads goes about the same way at any pace: 0.12 to 0.15 a read
strafing, one leg varying by up to 0.4 between runs. Since round 395
`tutorial.txt` walks in reads: right 7 (clear of the start), forward 8
(past the table's front, to the wall), right 22 (along the wall past the
crates, to y -3.9 to -4.4), back 18 (past the console's far side, to x
-0.5 to -0.7) and right 7, which leaves the player about 1.1 from the
control on its front with the control ahead. A right leg of 24 reads
ended once at y -4.65 (f2), where the back leg met the console at x 1.25;
22 reads never did in five runs (g2, v4, w4, x4, z5). Runs a1 and b1 (round
394's route, a strafe past the flag and back) stood 0.82 from the control
and looked at it 17 and 21 times, always from its back (the dot product
+0.31 to +1.00): refused by `function_1078f0`. h3 and i3 (a longer
forward leg) stopped at the console's corner and on its front, and
looked at it from the front 29 and 6 times (i3: -0.21 to -0.03); the
route's runs v4, w4 and x4 looked at it from the front 16, 2 and 1 times
(-0.76 to -0.50), and z5 (`tutorial.txt` as kept: the last leg 7 reads,
wider sweeps) 125 times from 1.08 away. **In every one the target stayed
empty**: the third condition failed.

**The control has no power.** The control's `+0x130` group (index 0x97,
private to it) is made at the level's load reading 1.0, and within the
level's first 12 to 33 game ticks it is set to 0.0 (its flags gain 2, the
mark `function_1071e0` leaves); it reads 0.0 to the end of every run that
watched it (e2, f2, g2, h3, i3, j3, k4, m5, z5: watch
`g_4e0328->0x44->0x718`).
Of the game's callers of `function_1071e0`, only `function_107190` (script
function 254) writes a device's `+0x130` group; in k4 the change came
between ticks 10 and 12, while the tutorial thread ran its start-up
statements (script 59 among them, which never sleeps, so its body never
shows). Script 70 (the place
tests and the device test, read whole in k4) calls script function 254
four times, all after the device test, on script object names 0x1b and
0x0f (two machines, objects 55 and 68: to 1.0, later to 0.0); the control
is object name 4 (run m6b, watching the names' objects at
`g_4de2d0->(name*4)`), and no expression read in k4 or v4 names it.
Nothing in script 70, in the reminder scripts (55, 56, 57) or in the other
threads powers the control before or during the test. (Round 396 read every
script whole and found this wrong: script 57's first step powers it, and
script 59 powers it off; see "The control's power" below.) So as the
level's scripts run in the port, the device test cannot pass: **the
control is unpowered from the level's start**. Either retail powers it
somewhere the port does not (a script or call the port runs differently),
or something the scripts seen do not show (an unseen start-up script, the
guide's command script 0x27 given just before the test) is meant to. This is the device test's stop, for the
game source's owners (below); no route can pass it until the control
reads 1.0.

**Why runs lose the look count.** The look tests are script 68, called
from the tutorial thread: four tests in turn, each started with a line of
dialogue, script 61 (up: the unit sees one level object within 5 degrees,
or its pitch at or above the threshold `g_54e880`) and script 62 (down:
another object within 3 degrees, or the pitch at or below minus the
threshold), 61 and 62 again. Then: global 17 at 2 or more sets the look
normal (script function 726, false), else global 18 at 2 or more sets it
inverted, else script 67 compares the two (round 394's other branch).
With the threshold reading 0.0 (nothing in the port sets it yet) and the
view level at the level's start, the first test passes by itself (global
17 to 1 at about tick 470 to 525 with no push), so the three pushes answer
tests 2 to 4; the next test begins as soon as one passes once its line has
played. Four runs lost the count, each while the view moved against the
test that was waiting:

| Run | What happened |
| --- | --- |
| t8 (round 394) | the third push (down, 1.5 s) left the view 7.8 degrees above level at a slow pace, so test 4 (down) waited; the push meant to level the view (up, 742 s) then moved it down to 63.9 below: global 17 to 0, global 18 to 1, then script 67 |
| j3 | push 2 (up, 2.2 s) passed test 3 1.1 s into it (the view at +16, push 1 having left it only 16 below); the rest of the push ran into test 4 (down), and by 678.1 s, the push let go at 677.2 s, the view read 13.3 below: global 17 to 0, 18 to 1, script 67, and the look inverted (push 3 down then moved the view up to +85.5) |
| v4, w4 | pushes at half deflection (7 s, 14 s, 14 s); push 1 passed test 2 within its first 2 s and ran on 5 s into test 3 (up), and the view moved up under the down push: global 17 to 0, 18 to 1; push 2 then moved the view down and passed test 4 the same way (18 to 2), so the tests set the look inverted |

In the runs that kept the count (every other run of round 395 with the
look pushes, and round 394's t2 to t7 and t9) each push was let go at most
about a second after its test's pass; j3's ran on 1.1 s and lost it, so
the margin is small. So: **let each look push go as its test passes**; a
push held on into the next test, which wants the other way, or a push
against the waiting test, counts as an inverted answer. (Which statement
counts it is not visible: scripts 61 and 62 never sleep after their
waits, so their bodies never show.)
`tutorial.txt` keeps full deflection (1.2, 2.2 and 4 s; the 4 s third
push took the view 41 to 85.5 degrees below level, past the threshold in
every run), and `test.py` checks that the first two let go within 3 s.
When `g_54e880` gets its retail value (15 degrees, the coordinator's
fix), the first test will no longer pass by itself, so the script will
need a fourth push (up) first, each reaching 15 degrees.

**Looks by seconds.** The look does not go by ticks: at half deflection
the view turns 9.3 degrees a second of the run sideways (round 394) and
about 4.5 up or down (e2, f2, g2), in every run; at full deflection it
speeds up while held, by frames (157 to 171 degrees for one push at 3 to
7 frames). So look pushes stay in seconds, and `tutorial.txt` sets the
view for the control from its bottom stop (85.5 degrees down): down at
half for 30 s, then up at half for 16 s, about 12 degrees below level
(the control is 8 to 14 degrees below the eye from 1.0 to 1.3 away).

**Reading a script whole.** link.py's `scripts.tsv` shows four levels of
a thread's innermost expression, eight arguments a call and 48 nodes
(`HS_TREE_DEPTH`, `HS_TREE_ARGUMENTS`, `HS_TREE_NODES`); lane 7's
`--script-depth` (its round 325) raises the first but is not on main yet.
For runs k4 and v4 round 395 passed run.py's `--link` (a hidden option
naming the link script) a scratch wrapper that loads port/link.py as a
module, raises the three to 40, 64 and 6,000 and calls its main: a
thread that sleeps directly in a script's statement list then shows the
whole list (script 76's, 68's and 70's above). A script that never sleeps
(59, 61 and 62 after their waits) never shows.

## The control's power: script 57, volume 5 and the guide (round 396)

Round 396 read every script of the second level whole, found what powers
the control and when, and passed the device test. Its runs have round
395's settings (main's Vulkan backend, `--port-opt 3`, no file trace,
`--stand-in g_484b38`, `--xbe`) at a machine load of 55 to 142. Places
are from the player's start as in round 395 (x along its first facing, y
to its left), distances in the level's own units.

**Reading every script whole.** `scripts.tsv` shows what a thread sleeps
in, so a script that never sleeps (59, and script 57's first step) never
showed. For this round's runs run.py's hidden `--link` named a scratch
wrapper (not in the repository) that loads port/link.py as a module and,
once for each map a run loads, prints every script's body by index: the
scenario's script block (`g_4e0350` +0x1b8 the count, +0x1bc the scripts,
0x28 bytes each, the root node at +0x24: `s_hs_script` in
`include/hs_scheduler.h`) walked through the runtime's node pool
(`g_4f9394`), each call by its function index and evaluator. No name or
string is read (a script by its index and type, a string constant by its
type only). The dumps were the same in every run. The second level has 77
scripts: 2 start-up scripts (60 and 76), 4 dormant, 23 command scripts (28
to 50) and 48 static.

**What powers the control.** Script function 254 (`function_2a4730`, which
calls `function_107190`: the device's `+0x130` group) names the control
(script object name 4) in two places only:

- script 59, which the start-up script 76 calls before the level's intro:
  to 0.0 (with script function 258 on object name 11, and the guide's
  first command script, 36). This is the change round 395 saw in the
  level's first 12 to 33 ticks;
- script 57's first step (its counter, global 26, at 0): to 1.0, then a
  line of the guide's.

So retail powers the control off at the level's start and on during the
device test, and the port does the same: no fault of the port or the game
source here. Round 395 read it wrong because script 57 never slept in its
runs. Scripts 61 and 62, which round 395 also asked about, are two of
the look tests (each waits for a look at an object and gives the guide a
command script) and name no device.

**The device test's loop** (script 70). After the place tests and two of
the guide's lines, the guide gets command script 39 (to a point behind the
console, facing another), and the tutorial thread waits a tick at a time
until, in this order:

1. group 6 reads 1.0 (the control used): the test passes;
2. else, while the player is more than 2.5 from the guide: wait;
3. else the timers: global 39 (the last line's length in ticks) counts
   down, then globals 40, 41 and 42 (set by scripts 55, 56 and 57 after
   their lines). The player looking at the guide cuts 40 short, standing
   in volume 5 cuts 41 short, and group 6 at 1.0 cuts 42 short;
4. else, if the player does not look at the guide, script 55 (a reminder
   line; its counter is global 24). "Looks" is script function 112: the
   guide's head is within 40 degrees of the unit's facing, seen from the
   unit's head (`function_29f850`, `function_cc2b0`);
5. else, if the player's centre is outside trigger volume 5, script 56
   (its counter is global 25; script function 33, `function_11c470`);
6. else script 57: the first time, the control's power to 1.0.

The player's use then sets group 6 (`function_11ba50`) and the test
passes on the next tick. Watch `g_4f9380->0x44->(0x20ec + 8 * N)` for
global N (its low half), and `g_4e0350->0x10c->...` for the trigger
volumes (0x44 bytes each: forward at +0xc, up at +0x18, position at
+0x24, extents at +0x30).

**Volume 5** is a box placed in the world (on no object), 0.72 by 0.72 and
1.25 high, turned 45 degrees to the start's facing. Its centre is 0.39
from the control's (flat), on the player's side of the console. The
guide's point is 0.77 from the control on the console's far side, 1.17
from the box's centre; the guide is object 168 (the player is 166, the
control 79). In front of the box the console's face, where a push
forward stops the player, is a straight line turned 45 degrees as the box
is: d6, e6, g6, h6, g7 and h7 first stopped on it with x - y between
5.23 and 5.32 (y from -5.1 to -5.6). The line runs parallel to two of the box's sides
through its middle, so along the face the box takes the player across a
stretch of up to 0.72 (y from -4.92 to -5.43 at most), with the control
and the guide ahead. Further left the face turns: c6's push forward
stopped at x = -0.2 with y at -4.54, left of the box's left corner. A
push forward into the line also slides the player left along it, a
little at a time.

**Why round 395's runs never passed.** z5 and this round's b6
(`tutorial.txt` as round 395 kept it) stood 0.2 outside the box (in its
frame 0.76 and -0.20, against 0 to 0.72). They looked at the guide during
the sweeps, so the loop chose script 56 three times (global 25 up to 3)
and never 57, and the power stayed 0.0.

**Passing it.** c6 (the last leg 8 reads, then forward 4) ended 0.26
outside the box on its left, against the console: the right leg along the
wall went 0.5 shorter than in b6 or d6. d6 (the last leg 9 reads, then
forward 6) stood in the box (at 0.25 and 0.47 in its frame) from 761.5 s.
Script 55 ran twice while the view was at its bottom stop. Once the view
came up to 12 degrees below level (the guide 12 degrees off the facing)
and the line's timer ran out, the loop ran script 57 at 843.8 s. The
control's power read 1.0, the player's action target was the control at
once (`g_4ed284->0x84`), and the next X used it: group 6 read 1.0 at
845.9 s. **The device test passed**, and the tutorial went on.

**Why g6 and h6 missed.** They ran the second kept form side by side and
ended the route against the face at (-0.22, -5.52) and (-0.24, -5.54):
0.13 and 0.16 to the right of the box, as e6 had ended (0.18). Their leg
along the wall went 0.4 further than d6's. The distance a read moves the
player varies with the load (the game ran about 3.5 ticks a second
through g6's and h6's device test, about 7 through d6's), so a route in
reads still spreads. Their
steps went right first and took the player past the console's right end
(x - y up to 5.8), where the console's side held the left steps that
followed (0.05 in nine). There the guide was 40 to 44 degrees off the
facing, so script 55 ran too (four and five times in all).

**The kept script.** `tutorial.txt` now ends its route as d6 did (right 9
reads, forward 6 into the console), sets the view as before and presses X
every second for 40 s while still. Then it steps along the console's face:
a push to the side for two reads, then a push forward for two reads (back
against the console), with 15 s of X after each step: seven steps left,
twelve right and five left. Left comes first because a push forward
slides the player left along the face, and every run that missed the box
ended on its right. Three lessons from the runs shaped it:

- e6: a single read's push from standing moves the player only 0.02 to
  0.04 (the walk speeds up over several reads), so a step is two reads;
- f6: the walk test begins at 700 to 725 s and lets the player move up to
  30 s later, so the walk step is at 780 s, not 740 s;
- g6 and h6: steps right first took the player past the console's right
  end, where its side held the left steps.

g7 and h7 ran it side by side and **both passed**. Their routes ended 0.13
and 0.16 right of the box, as g6's and h6's had. The second step left took
the player into the box (at 941.1 and 945.8 s). Script 57 powered the
control at 945.2 and 949.9 s, with the control as the action target at
once, and group 6 read 1.0 at 1,006.9 and 1,023.9 s. The use came 62 and
74 s after the power, through many presses of X with the control as the
target (in d6 the first X after the power used it). Why is not yet known.
One suspect is the presses' length in the game's ticks: g7 and h7 ran at
about 4.5 ticks a second there, d6 at about 7.

`test.py` checks the new form: the route ends with a strafe right and a
push forward, X comes before the steps, and the steps are side pushes
(both ways) and forward pushes in turn, each stopped after two reads or
less.

**After the device test.** Script 70 goes on with the guide's lines. Two
machines (object names 0x1b and 0x0f) are powered, and later off again.
The guide gets command scripts 32 and 31, and the second character (AI
1) gets 42, 41, 30 and 28. Device name 6 is set to 1 (script function
256), with a wait for it to read 1. Then comes a wait of 90 ticks at
most for the player to look at the second character. Then the start-up
script calls script 27 and script 72. Script 72 sends the second character to volume 0
(command script 29) and waits for it to be in the volume (script function
34, which tests each object's centre, not the whole object: round 397's
correction). Further on it waits for the players in volume 0, with script 58's
reminders. d6 was at the first of these waits from 1,074 s to its 1,100 s
limit. g7 and h7 passed it (the second character in volume 0 at
1,246 and 1,281 s) and were at the second, the players in volume 0, to
their 1,300 s limit: the next stop.

## Four look pushes, the control's hold and the lift (round 397)

Round 397 played the second level past the device test and onto the lift.
Its runs have round 396's settings (main's Vulkan backend, `--port-opt
3`, no file trace, `--stand-in g_484b38`, `--xbe`, kept caches, the
script-body wrapper) at a machine load of 77 to 210. Places are in the
player's start frame as before (x along its first facing, y to its left,
in the level's own units). The frame is taken from the first sample whose
facing is set: on the level's first sample the facing can still read
along the world's x axis (d7 and f7), 135 degrees off.

**Main's look threshold.** Main now starts the look tests' threshold
(`g_54e880`) at its retail value: it read 0.262 (15 degrees) from the
first sample of every round 397 run, where it read 0.0 before. So the
first test no longer passes by itself, and `tutorial.txt` pushes four
times. The level's scripts (read whole in round 396) give the order:
the look script (script 68) runs script 61, 62, 61 and 62 in turn, each
after a line of the guide's.

- **Script 61** (the up test) starts its record afresh (script function
  479 clears the player-control record, `g_4ed284` +4), sets the record's
  bit 21 and the two clamps of the record's third word (+0xc bits 12 and
  13: script function 501), gives the guide command script 33, and waits
  (once a tick, 360 ticks, then a hint and the same wait with no limit)
  for the player to look at the test's object within 5 degrees (script
  function 112) or for the unit's pitch to reach the threshold (script
  function 499, `function_2a9400`). Script 62 (the down test) is the same
  with bit 22 (script function 502), command script 34, its object within
  3 degrees, and the pitch at or below minus the threshold (script
  function 500).
- **The answer.** The player-control update (`src/unknown_185b00.cpp`,
  around line 590) sets the record's bit 23 or 24 by the sign of one of
  the look input's fields. When the wait ends, script 61 counts a normal
  answer (global 17 up by one, global 18 to 0) if bit 24 is clear, an
  inverted one (global 18 up, global 17 to 0) if only bit 24 is set, and
  sets both globals to 0 if both bits are set; script 62 the same with the
  bits the other way round. So a test that sees the look go both ways
  resets the count: that is round 394's t8, whose count went back to 0.
- **The decision.** After the four tests script 68 sets the look normal if
  global 17 is 2 or more, inverted if global 18 is 2 or more, and
  otherwise runs script 67, the other branch (below). Only the last two
  answers decide.
- In round 397's runs the record showed bit 24 during a push down in
  script 62 (a7 at 700.9 s), so on this branch a push up answers script
  61 normally and a push down script 62: up, down, up, down, as lane 6
  found on Windows.

**Push length.** A push held on past its test's pass runs into the next
test, which wants the other way: that test then sees both bits and
resets the count. How soon the next test begins varies with the pace. In
a7 it began 26 to 29 ticks after each pass (about 5 s at a7's pace), so
four 3.5 s pushes answered all four tests (global 17 to 4 by 702.9 s).
In c7 and d7 it began 12 to 22 ticks after (2 to 3 s), and the same
pushes reset the count: d7 once (its last two answers set the look
normal), c7 twice, so c7's count ended at 1 and it took the other branch.
`tutorial.txt` now lets go after 1.6, 2.8 and 2.8 s and holds only the
last push 3.5 s (nothing follows it). e7 and f7 counted four normal
answers with it (global 17 to 4 by 702.5 and 701.2 s).

b7 counted every answer it was seen to give as inverted (global 18 to 3
by 684.3 s) and set the look inverted. Its walk, place and device tests
still passed. This round did not explain it.

**The other branch (scripts 67 and 66).** Script 67 sets the look by the
count so far (normal if global 17 is at least global 18: script function
726), gives two of the guide's lines, and waits on script 66. While
global 19 is 2 or less, script 66 asks the player to look at four markers
(objects named 7 to 10), each within 5 degrees. Each marker seen is
destroyed (script function 52) and another object made in its place
(script function 48). Script 52 gives reminders when global 36 runs out.
After the four, global 19 goes up by one, and there is a line and a
hint. The record is cleared (script function 479), and the script waits
for the record's bit 2 or 3 (script functions 489 and 490, set from the
action flags' bits 4 and 5, `g_4ed284` record +0x1c). Bit 2 ends the
branch; bit 3 flips the look (script function 726 with the opposite) and
the markers come round again. c7 stayed in script 66 from 740 s to its
1,800 s limit. Its frames at about 990 s show the ring apparatus ahead
with three red lights and the bottom one green. `tutorial.txt` does not
play this branch.

**The control takes a hold.** Lane 6 found that the control wants the
action button held several of the game's reads (four on Windows). With
round 396's half-second presses every second, the control's group went to
1.0 62 to 74 s after the power came on (g7, h7) and 68 s after (a7). With
holds of 4 reads every 3 s (c7 onward) it took 2.1 s in d7 (the power at
967.8 s, group 6 at 969.9 s), none in e7 (both at 887.0 s, one sample)
and 2.1 s in f7 (935.0 and 937.1 s). `tutorial.txt` now holds X for 4
reads.

**Scripts 72 and 73: volume 0 and the lift.** After the device test,
script 70 goes on to its end and the start-up script calls scripts 27 and
72. Script 72 gives the second character (AI 1) command script 29, to
volume 0, and waits for it there (script function 34; if it is not there
in time it is moved there). It then waits for the players in volume 0,
with script 58's reminders each time global 43 runs out. Next come script
function 752 with 3, a new object (object name 12), global 33, and a wait
of 210 ticks at most for the guide within 2.5 of flag 0. Then there are
lines, device 11 set to 1 (the lift, by what follows) and device 6 set to
0. Script 73 waits for device 11 at 1 and gives the second character
command script 45. It then waits for both the players and the second
character in volume 3, which is on the level above. Then device 0 is
set to 1, with waits from 0.08 to 0.975 of its travel and lines between,
and last a wait of 150 ticks at most for no player in volume 6.

The trigger volumes, in the player's start frame (x forward, y left),
in the level's units:

| Volume | Size (x, y, z) | Place |
| --- | --- | --- |
| 0 | 1.89 x 3.83 x 1.86 | x 3.68 to 5.58, y -0.67 to -4.51 (its centre at 4.63, -2.59), on the floor |
| 1 | | around the start |
| 2 | | its centre at 1.40, -4.62 |
| 3 | 1.71 x 3.43 x 1.00 | x 0 to 1.74, y -1.03 to -4.48, 3.9 to 4.9 above the floor (the level above) |
| 4 | 3.49 x 3.38 | x 1.89 to 5.32, y -0.76 to -4.30 (a room) |
| 5 | 0.72 | its centre at 0.09, -5.13 (the device test's box) |
| 6 | | about 47 to the right, 3.9 to 4.98 above the floor |

Volume 7's fields did not read as a box in any run.

**The route to volume 0.** At the end of the steps along the console
the player is mostly against the console's face, near volume 5. Volume 0 is
ahead and to the left, past the console's left end and a wall with a
doorway, where the guide stands. The second character went in at 1,181
to 1,186 s of d7, crossing the wall's line (x about 3.0) at y -3.0 to
-3.2. The guide followed it and stopped just short of the doorway, at
(2.58, -3.50). d7's legs, in reads (its scratch script, which then
rocked the player back and forth to its end) were these:

- back 8 reads: 0.40;
- left 7 reads: 0.36;
- forward 16 reads: 0.32, to x 0.68, where the console's left end
  stopped the player;
- left 4 reads: 0.59, to y -4.00;
- forward 20 reads: to (2.88, -4.00), against a closed door panel right
  of the doorway (its frames at 1,352 and 1,372 s show the panel filling
  the view), 0.8 to 1.0 right of the second character's way in.

So `tutorial.txt` ends with a push forward and left from there: the
forward part holds the player against the panel while the left part
slides it to the doorway.

**e7 and f7.** e7 (`tutorial.txt` as kept, but without the step off
the lift, which came after it; the last push at (-0.7, 0.7) for 15
reads) went in. Its steps along the console had taken it past the
console's end and forward (to x 2.71), so its forward leg reached the wall at (2.89, -4.21) and its
left leg took it to -3.63. On the next forward leg it crept left along
the wall to -3.51, 0.28 from the guide's centre. The last push took it
through the doorway at 1,308 s: in volume 0 (its centre 1.3 into the
box's length, 1.4 into its width) from 1,310.2 s. Script 72 went on, and
the lift rose at 1,361 to 1,382 s, taking the player up 4.0 to the level
above. Script 73 then gave the second character command script 45. The
character walked from the lift's top to (0.35, -2.61) on the level above,
in volume 3. The player stayed on the lift's top, its centre at (4.23, -2.04) and
4.2 above the start's floor, outside volume 3 (2.5 past its x range). From 1,388.0 s to the
1,800 s limit the start-up thread waited in script 73 for the players
and the second character in volume 3: the next stop.

f7 (the same with a push at (-0.5, 0.85) for 18 reads, the second
character's own heading) came to the wall at (2.89, -4.00). Its last push
slid it only to (2.89, -3.72), 0.30 from the guide at (2.64, -3.55),
where it stalled. f7 waited at script 72's players' wait from 1,165 s to
its limit. So the kept push is (-0.7, 0.7), and `test.py` wants the last
push's left part at 0.6 or more.

**Volume 3 and the step off the lift.** Volume 3 is 1.71 by 3.43 by 1.00,
at x 0 to 1.74 and y -1.03 to -4.48, 3.9 to 4.9 above the start's floor.
The player stood at x 4.23 on the lift's top, and the second character
walked straight from the lift to x 0.35 along y -2.6 to -2.9. `tutorial.txt` now waits
200 s after the push into volume 0 (e7's lift was up 71 s after it), then
steps back 30 reads, about 3.2 at the forward leg's 0.1 a read, which
would put the player near x 1.0 at y -2.04, inside the box.

## Read-counted look pushes and the level above (round 398)

Round 398 finished round 397 (its last two runs, i7 and j7) and played
the second level again at a faster pace. Its runs have round 397's
settings (main's Vulkan backend, `--port-opt 3`, no file trace,
`--stand-in g_484b38`, `--xbe`, kept caches, the script-body wrapper), at
a machine load of 3 to 81. Places are in the player's start frame as
before (x forward, y left, in the level's units).

**Round 397's last runs.** i7 (`tutorial.txt` as round 397 kept it) took
the tests' other branch: its second push (2.8 s) was still held when the
third test began, so the third test saw both ways and reset the count.
j7 (the same with one more step, left 6 reads along the wall before the
last push) went into volume 0 at 1,380.7 s and up the lift (by 1,444 s).
Its step back off the lift (30 reads, 200 s after volume 0) put it in
volume 3 at 1,600.4 s (x 1.65 on entry, 1.02 where it stopped), and
script 73 went on. `tutorial.txt` now has j7's extra step.

**Device 0: a car.** Script 73 then sets device 0 to 1 and waits for it
at 0.08, 0.175, 0.275, 0.415, 0.7, 0.75 and 0.975 of its travel, with
the guide's lines and checkpoints between. In j7 it passed 0.08 at
1,616.9 s and 0.415 at 1,733.9 s, and waited for 0.7 at its 1,800 s
limit. All that time the player stood still, 3.9 above the start's
floor, and was carried from y -2.06 to -34.33 (32 to the right). The
frames show the inside of a closed car: a pale window frame at the left
and two pale struts at the right. Through the window, at 1,632 s, is a
grated gate with striped bars in a bay; at 1,753 s, girders and a tall
beam going past. Volume 6, which script 73's last wait wants the player
out of (150 ticks at most), is about 47 to the right on the same level.
After script 73 the start-up script (76) gives a line, calls script
function 615 with a string and 15, then script 9 and its ending calls:
the level ends there.

**The look pushes in reads.** Round 397's pushes were timed in seconds,
let go after 1.6, 2.8, 2.8 and 3.5 s. At round 397's pace (5 to 6 ticks a
second) that passed in e7, f7 and j7 and failed in i7. This round's
machine was quieter, and the game ran 12 ticks a second. k8 and l8 (the
same pushes, with the second and third shortened to 2.0 s) both took the
other branch: even the first push (1.6 s) was still held when the second
test began. The next test begins 12 to 29 of the game's ticks after a
pass, so in seconds its start moves with the pace. Round 395 found that a
full push speeds up by the game's frames, not by seconds, and the second
level runs two ticks a frame, so a push counted in reads goes the same
way at any pace. Three short runs at 12 ticks a second, each to 780 s
with the look record sampled every 0.5 s, tested this:

| Run | Pushes 1 to 3 | Result |
| --- | --- | --- |
| ma | 0.75, held 6 reads | test 1 passed (pitch +5); in test 2 the view went only from +5 to -12, so it did not pass, and push 3 (up) came in test 2: the count reset, then one inverted answer, then one normal (global 17 at 1): the other branch |
| mb | full, held 4 reads | **all four passed** (global 17 to 4 by 701.2 s): test 1 at pitch +25, test 2 at -27 (from +25 in 4 reads), test 3 at +31, test 4 at -40 |
| mc | 0.75, held 4 reads | as ma (test 2 reached -8): the other branch |

So at 0.75 the view turns about 3 degrees a read, and at full about 13.
`tutorial.txt` now pushes full and lets go after 4, 6 and 6 reads: the
second and third tests need about 52 degrees (4 reads), and a push let go
6 reads or fewer after its start ends before the next test, which begins
6 reads or more after a pass. The fourth push is still held 3.5 s
(nothing follows it). `test.py` checks this (4 to 6 reads, full). With
it, p8 (780 s, at 5.7 ticks a second), n8 and o8 (at 12) passed all four
tests, and both long runs passed the device test (group 6 at 932.0 and
874.1 s).

**The route's last legs at this pace.** n8 went into volume 0 at
1,280.6 s, and the lift took it up (3.9 above the start's floor by
1,485 s). Its step back of 30 reads went only 2.94 (j7's went 3.97) and
left it at x 1.89, 0.16 outside volume 3, where it stayed to its 2,700 s
limit; script 73 waited for it there. o8's last push stopped at (3.48,
-2.81), 0.22 short of volume 0: the second character (object 167, which
script 72 sends into volume 0) stood 0.45 ahead of it at (3.93, -2.86),
inside the box's near edge, from about 1,030 s on (in n8 it stood at
(4.88, -2.73), deeper in). o8's frame at 1,310 s shows a figure in white
close ahead, facing the player, and the low striped barrier and the hall
beyond it. `tutorial.txt` now holds the last push 19 reads (15 before)
and the step back 36 reads (30 before): at j7's 0.13 a read, 36 reads
take the player from the lift's top (x about 5.0) to x 0.3, still inside
volume 3 (x 0 to 1.74); at n8's 0.098, to x 1.3. The wait polls while
the player crosses the box, so a step that goes on past it still passes.

**The lift's top.** q8 and r8 (19 reads, 36 reads) both went into volume
0 (by 1,276.8 and 1,271.7 s). The longer push carried them 0.5 further
left than before, to (4.51, -1.55), and the lift took them up from
there. Their step back stopped after 0.6, at x 3.89 (2.15 outside volume
3), in both runs: at y -1.55 something on the level above blocks the way
back. j7 and n8, at y -2.06, went back freely, and the second character
walked from the lift along y -2.6 to -2.9. So `tutorial.txt` now steps
right 5 reads on the lift's top (about 0.5) before the step back. s8 and t8 tried it:
s8, from (4.50, -1.55), stepped right to y -2.08 and back into volume 3
at 1,485.8 s; script 73 went on, and the car carried the player through
all its waits to the last one (no player in volume 6) by the 1,580 s
limit. t8, from (4.99, -2.06), stepped right to y -2.58, but its 36 reads
back went only 3.19 (0.088 a read; j7's went 0.13) and left it 0.08
short. A read's distance has spread from 0.088 to 0.13 in rounds 397
and 398, so `tutorial.txt` now steps back 40 reads (not yet run): 3.5 at
the shortest, into the box from x 5.0; at the longest it goes on past
the box's back edge, but the wait polls every tick and passes while the
player crosses it. Lane 6 (its round 337, on its branch) saw on Windows
that the car then ends the level: the next level loaded 125 to 247 s
after the player entered volume 3, with an opening scene of about 220 s.

**Lane 6's questions (round 336).**

- **The countdown after group 6** is script 72's wait for the players in
  trigger volume 0 (script function 34 on the player list: each unit's
  centre in the box). While no player is in it, global 43 counts down;
  when it runs out, script 58 gives the reminder (global 27 counts them,
  and global 44's low bit is the hint). Volume 0 is a box 1.89 by 3.83 by
  1.86 on the floor, x 3.68 to 5.58 and y -0.67 to -4.51 in the start
  frame. From flag 1 (at 0.90, -5.32 in the start frame), its centre is
  4.63 away (flat) and its nearest point 2.91. Its centre is 3.73 further
  along the start's forward and 2.73 to its left: 36 degrees left of the
  start's forward, 0.43 above the flag. It lies through the doorway that
  the guide stops in front of: the guide's stop, about (2.58, -3.50), is
  2.48 from flag 1, and the box begins 1.1 beyond it. The players' wait
  passed in e7 and j7 by the route in `tutorial.txt` (forward and left
  along the wall past the guide).
- **Group 86** is the `+0x13c` group of machine object 46 (round 396's m5
  scan of every machine's two groups; no other device names it). Object
  46 stands at (3.27, -2.58) in the start frame, between the guide's stop
  and volume 0, 3.63 from flag 1 and 49 degrees left of the start's
  forward, 0.35 below the flag: the door of that doorway, by its place.
  Script 70 sets its device 6 to 1 and waits for it, after the group 6
  wait and 195 ticks of sleeps and lines, which fits group 86 at 1.0 32
  to 81 s after group 6, so device 6 is likely this door (group 86 was
  not watched here: its value is `g_4e0328->0x44->0x40c`). Script 72
  sets device 6 back to 0 once the players are in volume 0.

## Steps in the game's ticks (round 399)

Round 399 ran `tutorial.txt` as round 398 kept it (the step back off the
lift 40 reads), twice, with main's `--script-body all` in place of round
397's scratch wrapper (the bodies come out in `script-bodies.txt`, beside
the report), `--xbe`, `--stand-in g_484b38`, main's Vulkan device,
`--port-opt 3`, no file trace and fresh caches. The machine was quieter
than in round 398 (a load of 1 to 37), and the game ran about 25 ticks a
second near the route (round 398's s8: about 10), with 17 to 18 of the
game's reads a second (s8: about 6.5).

| Run | Script, limit | Furthest point |
| --- | --- | --- |
| a9 | `tutorial.txt` (steps counted in reads), 2,600 s | the second level from 379.1 s; **all four look tests passed** (global 17 to 4 by 702.5 s); the route's legs went about half as far as s8's: it ended at (-0.49, -2.74), 2.93 from flag 1, and the place test (the players within 2.5 of flag 1) never passed; script 76 waited there from 801 s to the limit; 26,014 frames, game time 32,283 |
| b9 | the same, beside a9 | from 378.8 s; all four passed by 701.0 s; the route ended at (0.68, -4.67), 0.69 from flag 1: the place test passed (804 s), but 0.76 from where s8's route ended; the device test's loop ran its reminders to the limit and the control was never switched on (group 6 stayed 0); 27,605 frames, game time 32,958 |
| c9 | `tutorial.txt` with every step after the walk test's in ticks (below), look pushes at 640 s as before; 2,700 s | the second level from 379.7 s; **the first look test began only at about 643 s**, after the first push (640.0 to 640.7 s): its answers came out of step (global 17 to 1 at about 711 s) and the tests took their other branch (script 65); the player was held at the start to the limit (the steps in ticks were all made, at the right ticks, with nothing to move); 33,416 frames, game time 44,302 |
| e9 | c9's script, beside c9 (in d9's place); 2,500 s | from 379.7 s; all four look tests passed (global 17 to 4 by 724.8 s); the route in ticks ended at (-0.24, -5.46), 0.45 from s8's end and 0.10 outside volume 5 (s8's ended inside it); the steps along the console then took the player into volume 5 (from 860 s), but **the view stood at -51 degrees**, where s8's stood at -11 when the control came on: 155 ticks of the half push up took 7.6 s and turned the view 34 degrees (s8: 16 s, 74 degrees); the control never came on (group 6 stayed 0), and the route to the lift ended where b9's did; 34,864 frames, game time 45,293 |
| d9 | the steps in ticks (below) with the look pushes keyed to the first campaign level's ticks (`level2 mark`, then `+6450t`, about tick 750 of the second level); 2,700 s | stopped from outside at 740 s: the view was still the start's at 720 s, where c9 (pushes at 640 s) had already looked down: the runtime never made the `level2` line (below) |

**Why the route failed: the player moves by the game's ticks, not its
reads.** Each leg of the route is a push held for a count of the game's
reads. In s8 a read was 1.5 to 1.9 of the game's ticks, and between the
legs (the `+2r` and `+3r` gaps) 4 to 9 ticks passed; in a9 a read was
about 1.4 ticks and a gap 2 to 3 ticks, so the legs were shorter in
ticks and, since the player speeds up through a push, shorter still in
distance: the two legs to the right before the step back (7 and 22
reads) went 3.8 together in s8 and 2.3 in a9, the next one (9 reads)
1.3 and 0.45, and the route ended 0.76 (b9) and 2.46 (a9) from s8's
end. The walk test's step, held 10 ticks in s8 and 8 in a9, went 0.60
and 0.38 (0.055 and 0.049 a tick): close per tick. The look pushes,
counted in reads, passed in both paces (a9, b9 and e9 this round, with
round 398's eight), and stay so.

So `tutorial.txt` now times every step after the walk test's in the
game's ticks (lane 12's round 283 forms, on main), but for the device
test's look: each step is the number of ticks s8 took over it, read from
s8's step times and its game time (`watch.tsv`, interpolated between its
2 s samples). The legs of the route are 10 to 42 ticks, the gaps 1 to 9;
the wait for the device test 241 ticks; the action button held 4 to 12
ticks, 14 to 53 ticks apart; the steps along the console 1 to 7 ticks;
the wait for the lift 3,061 ticks; the step right on its top 6 and the
step back 55 ticks (s8 stopped 0.95 into volume 3's 1.74).

**The view turns by seconds at half deflection.** c9 and e9 had the
device test's look in ticks too (down at half 373 ticks, up 155: s8's
30 and 16 s). In e9 the 155 ticks took 7.6 s (828.0 to 835.6 s) and
turned the view from its bottom stop (-85 degrees) to -51; s8's 16 s
turned it to -11: 4.6 degrees a second in s8 and 4.5 in e9, the same per
second (per tick 0.48 and 0.22). The control never came on in e9 (its X presses
looked at the console's foot). So the look at half deflection stays in
seconds (30 s down, 16 s up), as rounds 396 and 397 found it ("steady in
seconds"), and `test.py` checks that those steps are in seconds. The
full look pushes of the look tests are counted in reads, which passed at
both paces; the moves are in ticks.

**The look tests begin at about 640 s.** In c9 the first test's wait
began only at about 643 s, after the first push (640.0 to 640.7 s), and
the tests went out of step (global 17 to 1) and took their other
branch; the player was held at the start (a9, b9, e9 and round 398's
runs had begun it before 640 s). The test begins about 260 s after the
second level does at any pace (its guide's lines come first), so the
pushes now begin at 670 s (then 690, 710 and 730 s) and the walk test's
step at 825 s: the tests wait for the player, and a late push is safe.
`test.py` checks this form.

**The runtime's level count misses level starts.** With a step timed on
the game, the scripted gamepad counts levels by the game's time globals
(port/runtime/README.md, round 283). In a9 it logged level 1 at 2.32 s
(the menus) and level 2 at 186.63 s (the first campaign level); in b9
only level 1, though the campaign began at the same second. Neither saw
the second level begin at about 379 s, where the game time went from
5,697 to 3, the scenario's script count from 165 to 77 and the trigger
volume count from 0 to 7 (a new scenario: a level by every other sign).
So d9's `level2 mark` was never made, and its look pushes never came.
Two short runs checked the tick steps themselves: tt9 (the title screen,
60 s) made `+10t` and `+40t` at the right ticks (30 a second there), and
tt9b (campaign.txt's presses, then steps at 420 s and `+10t`, `+50t` and
`+200t` after it, with the time globals' first two bytes watched every
second) made them at the second level's ticks 427, 477 and 677, still
counted as level 2: steps timed in ticks work in the second level. Its
watch read the time globals' first byte (set while a level runs) as 1 at
every sample from 3 s to 520 s, across both level starts (190.5 and
383.2 s): the byte is cleared for less than a second at a level's end, so
the runtime's 50 ms look sees it only sometimes (tt9b saw level 2 begin,
at 189.81 s; b9 did not), and a new level whose byte it never sees
cleared reads as the old one going back. The look pushes stay at seconds
(640 s on; the tests wait for them).

**Lane 6's questions (round 337).**

- **(a) Volume 3** is the last test that needs the player, and it wants
  the second character too. Script 73 (its body by main's
  `--script-body`) first waits for device 11 (the lift) to read 1, sets
  ai 1 (the character script 72 sent into volume 0) on its command script
  45, and then waits, every tick, for both every player in volume 3 and
  any unit of ai 1 in volume 3 (script function 5, and, over 34 and 33).
  No look or guide test is in it. Then it waits up to 150 ticks for ai
  1's command script to end, sets device 11's power group to 0 and device
  0's to 1 (the car), and waits for device 0 at 0.08, 0.175, 0.275,
  0.415, 0.7, 0.75 and 0.975 with lines between, then up to 150 ticks for
  not every player in volume 6. The start-up script (76) then prints a
  line, fades a sound class over 15 ticks (script function 615,
  `function_2aa2c0` calling `function_221980`), runs script 9 (fades and
  a 15-tick sleep) and ends the level with script function 566
  (`function_2a99b0`: `game_finish`). So after volume 3 the level ends by
  itself: nothing more is asked of the player.
- **(b) The next level's first wait** (run i9, below): the next level
  (52 trigger volumes) began at 1,438.2 s, played its opening scripts and
  began again at 1,653.1 s (the game time back to 2, the volumes the same).
  From there its own script (337) sets global 37 true and sleeps until any
  player is in trigger volume 27 (checked every 10 ticks); after it come
  two devices, volume 28, ai orders and volume 12. Beside it, script 338
  waits for any player in volume 7 and script 387 for script function 510
  to read 2. The hints are script 327, a loop the whole level long: while
  global 22 is above 0 it takes 1 off each tick; at 0 it plays the line
  global 46 chooses and counts global 46 on, and global 22 starts again
  (about 860 ticks). In i9 the player never moved there (the script has no
  steps for it), so global 46 went 1 to 6 by 1,910 s and global 37 was
  cleared at 1,910.8 s.

## The next level's first steps (round 400)

Round 400 ran `tutorial.txt` with the next level's first steps added, two
runs at a time, each with the player's executable named (`--xbe`), main's
Vulkan device, `--port-opt 3`, no file trace, `--sample 2` (about 400
watches) and `--script-body all`. Main's link has retired the stand-in
for `g_484b38` (lane 7's round 333: the game fills it itself), so the
runs pass none. The machine's load was about 2 when a0 and b0 began and
35 to 45 later; the game ran 13 to 15 ticks a second in the second
level and about 27 in the next.

**The route into volume 5.** The leg before the step into volume 5 is 3
ticks shorter (18, was s8's 21), so that the route's ends, which in round
399 lay 0.67 apart along the console's face, would centre on the box.
Along the box's 0.72 the four runs ended at 0.82 (a0: 0.10 outside, as
e9; h9 was at 0.87), 0.14 (b0; i9: 0.20), 0.33 (c0) and 0.38 (d0): three
inside, and the steps along the console that follow carried a0 into the
box. **All four switched the control on** (group 6 at 927.2, 919.5, 896.3
and 912.9 s), rode the lift, passed volume 3 and the car, and the level
ended by itself (the next level from 1,695.0, 1,745.7, 1,568.5 and
1,618.7 s).

**The next level's start is later in ticks than it looked.** a0 and b0
kept round 399's guess (steps 7,200 ticks after the stop in volume 3,
about the play's tick 740 in i9). Both lost them: the opening scene lasts
about 216 s of the run at any pace (i9 214.9 s, a0 216.2 s, b0 217.2 s),
so its ticks follow the pace (i9 4,725 at 22 a second; a0 and b0 past
5,800 at about 27), and the four steps came at the opening's ticks 5,476
to 5,806 (a0) and 5,478 to 5,810 (b0), about 22 s before the play began
(a0 at 1,911.2 s, b0 at 1,962.9 s; about 8,100 ticks after the stop, i9
6,475; the watch writes a row only when a watched value changes and has
none in those 30 s, so the runtime's step log gives the ticks). The game runs at most 30 ticks a second (a slow
frame runs several, never ahead of the clock), so an opening of 217 s
ends at most about 8,230 ticks after the stop;
`tutorial.txt` now takes the first step 9,000 ticks after it (a late
step only waits: the level's script waits for the player). In a0 the
runtime saw the next level begin (its log: `level 2 began`, 1,693.46 s),
in b0 too (as its `level 3`: b0 had seen the campaign's start), and
neither saw the play's start, where the game time went back to 3 and 5:
a `level` step would have come at the opening's start and `levelN`
names a different number in each run.

**The start's frame was 57.5 degrees off.** The player's facing in the
first sample of the play is still the default (along the level's first
axis); from the next sample (2 s, the play's tick 27) on it is the
settled facing, 57.5 degrees to the right of that. Round 399's places for
the next level (volume 27 "3.42 forward, 3.07 right, its centre at -31
degrees") were in the default's frame. In the settled frame (x forward,
y left, z up from the start's centre):

| Volume | Box | Centre, distance, bearing | Floor (box base) |
| --- | --- | --- | --- |
| 27 | 9.05 by 4.21 by 4.28 | (8.42, 4.22), 9.42 away, 27 degrees left | 2.07 below the start's centre |
| 28 | 8.47 by 5.62 by 1.56 | (12.52, 7.01), 14.34 away, 29 degrees left | 2.01 below (its top 0.45 below) |
| 8 | 2.00 by 0.80 by 1.33 | (7.45, 0.42), 7.46 away, 3 degrees left | 2.03 below |
| 7 | 2.02 by 3.18 by 1.42 | (17.36, 2.73), 17.57 away, 9 degrees left | 2.01 below |
| 12 | 16.53 by 9.41 by 4.24 | (24.06, 4.30), 24.44 away, 10 degrees left: 17.7 to 30.4 ahead, 4.8 right to 13.4 left | 4.22 below (its top level with the start's centre) |
| 13 | 4.55 by 4.65 by 1.54 | (27.77, -1.66), 27.82 away, 3 degrees right | 4.02 below |
| 9 | 4.74 by 8.18 by 6.75 | (13.71, -6.23), 15.06 away, 24 degrees right | 4.03 below to 2.72 above |
| 10 | 14.28 by 2.25 by 6.29 | (14.37, -14.36), 20.31 away, 45 degrees right; its length along 13 degrees left of forward | 4.04 below to 2.25 above |

So a0's and b0's searches (written in the default's frame) went 57.5
degrees further right than meant: a0's push at 45 degrees right (meant
for volume 12) went from the start to (6.59, -4.20), where it stepped
0.30 down and stopped against a wall on its right (the frame shows a
dark wall at the right, a light door frame ahead with a striped edge on
the floor before it and a lit room beyond, at the left); b0's at 70
degrees right stopped at (4.08, -4.13). Neither moved again; volume 27
was never reached. `tutorial.txt` now walks at 27 degrees left for 110
ticks into volume 27, waits 120 ticks, and walks at 31 degrees left for
115 ticks to volume 28's middle, where it stands. `test.py` checks these
forms (the first step 8,500 to 10,000 ticks after the stop in volume 3,
the pushes full and 20 to 40 degrees left).

**c0 and d0: volumes 27 and 28 and the device.** With the fixed file
(2,900 s each, every trigger volume watched) the next level's play began
at 1,784.2 s (c0) and 1,833.8 s (d0), its opening 4,714 and 4,715 ticks
by the watch. The first step came at the play's tick 855 and 860 (1,854.8
and 1,905.5 s); both walks went into volume 27 (the floor going down
toward 28: d0 at (7.53, 3.22) was 1.74 below the start's centre) and on
to (10.31, 4.48) and (10.25, 4.45), 2.00 below, inside volumes 27 and 28.
Script 337 passed both waits (volume 28's by the play's tick 1,216 and
1,219), set its devices and ran script 334: device 467 was made 35.3 to
35.4 away, at (45.1, -1.7), 2.5 below the start's centre, its position
(the device's +0x140) went from 0.94 through 0.26 to 0 while the player
stood still, and 334's wait (the position at 0.1 or under) passed by the
play's tick 1,672 (c0) and 1,673 (d0), about 450 ticks (25 s) after 28's.
**Script 337 then waits for any player in volume 12** (from 1,915.6 and
1,968.8 s, its check every 10 ticks) to the limit. The stand before the
searches was 3,000 ticks, far more than the 450 the device took.

**Lane 6's round 339 question: a way to volume 12.** From where 28's wait
passed (about (10.3, 4.5), 2.00 below the start's centre), every push
stayed on that floor (2.00 below in every sample):

- c0, straight ahead: stopped at (14.04, 6.07) and (13.98, 6.73), 3.7
  to 4.3 short of volume 12's near face (17.7 to 21.2 ahead); pushes
  forward and left (+45 degrees) and forward and right (-45) slid along
  it between y 3.9 and 6.7; a push left (+80) slid to (13.25, 10.63). So
  a wall runs across at about 13.3 to 14.0 ahead from at least 3.9 to
  10.6 left of the start's line (the frames: a dark red wall beside a
  pillar, a striped sign beyond at the upper right).
- d0, right (-80 degrees): stopped after about 1.0, at (9.30, 3.49): a
  wall about 3.4 left of the start's line on 28's right; a push forward
  along volume 10's line (+13) did not move it, and left (+80), forward
  and right kept it between x 9.3 and 13.9 and y 3.2 and 5.8 (forward
  stopped at the same wall as c0's, at 13.90); back (0, -1) went up the way it came (1.0
  below at (3.44, 3.97)) and down again under the start's floor to (0.20,
  1.40), 2.00 below (its frames: the underside of a stair overhead, crates,
  a large closed double door ahead, two soldiers on a balcony above).
- From the start's floor in a0 (a push at 45 degrees right in the
  settled frame, from the start): (6.59, -4.20), 0.30 below the start,
  against a wall on the right, with a light door frame ahead and a
  striped edge on the floor before it; volume 9's nearest corner, (9.2,
  -4.7), is 2.6 beyond.

No push reached a floor lower than 2.00 below the start's centre, so the
runs found no ramp or drop from 28's floor. Volume 12's box reaches from
4.22 below the start's centre to its level (0.02 above), so a player on
28's floor would be inside it once over its footprint (17.7 to 30.4
ahead, 4.8 right to 13.4 left): the wall about 14 ahead is what stands
between, not the height. The level's volumes that span from the lower
floor to above the start's are 9 (4.74 by 8.18 by 6.75, 4.03 below to
2.72 above, 9.2 to 18.2 ahead and 3.1 to 9.4 right) and 10 (14.28 by
2.25 by 6.29, 4.04 below to 2.25 above, 7.4 to 21.6 ahead and 12 to 17
right, its length along 13 degrees left of forward): the likeliest way
down, reached from the start's floor by the door frame a0 stood at
(right of 28's wall, not from 28). No device or door was seen to open
for it (only device 467 moved; script 337 opens none before volume 12).

## The driver in port/play (round 402)

Round 401's scratch driver is now `drive.py`, and `run.py --drive` puts
it beside a run:

    python3 port/play/run.py --script tutorial --drive --xbe FILE --seconds 3400 \
        --no-trace --cache c0 --name walk               # the kept script, the driver beside it
    python3 port/play/run.py --script tutorial --drive --drive-opt cell=1.5 \
        --drive-opt hold13_max=4000 ...                 # its options (drive.py's DEFAULTS)

With `--drive` the run's gamepad script is a copy in the run's folder
(`build/play/NAME/followed.txt`; the kept file is never written), which
the runtime follows (`HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1`, lane 12's
followed form); since round 405 run.py names `drive.py` to link.py's
`--sample-module` (lane 7's round 339, port/link/README.md), which loads
it once and calls its `sample(view)` after every sample (one a second
unless `--sample` says otherwise), with the watched values, the script
threads and the run's new output lines; before it, a wrapper of this
folder's ran link.py's main and hung the driver on its sampler. The
words after the file are the driver's own: the followed script, its log,
the held lines and its options. A run has one sample module, so
`--drive` refuses another in `--link-arg`. The driver's watches
(`drive.WATCHES`: the player's unit, its place, facing and vitality, the
trigger volume count and the first 52 volumes' boxes (48 before round
405), device 467, the
structure's index, script globals 19, 21, 24, 33, 35 and 37, cutscene
flags 28 and 29 and the structure switch records) are added to the run's
`--watch` list, so `watch.tsv` keeps them too. The driver appends pushes
of the move stick to the copy and writes what it does to
`build/play/NAME/drive.log` (places, distances, ticks and counts only);
the report ends with the log's milestones (the levels it saw, its
hand-back, each wait passed, set-backs and stands). The driver (class
`Driver`) is loaded again when the file changes, keeping what it knows,
so a driver put right reaches runs already going. A run without
`--drive` is as before.

**The hand-over.** The runtime makes a followed script's lines in the
file's order, so a line the driver adds cannot come before a kept line
still waiting (round 401). A kept script can therefore mark lines for
the driver: the lines between `# drive: hand over` and `# drive: given
back` are left out of the copy, and the lines after the second marker
are held (`build/play/NAME/held.txt`) until the driver has done its part
and appends them itself. Both markers are comments, so a run without
`--drive` plays every line. A script may hand over more than once: a
later hand-over's lines are left out of the held lines, and its first
marker stays among them, so the driver gives the held lines back one
part at a time and knows from the marker (`# drive: hand over volume N`)
what its next part is. It knows when the runtime has made the lines it
gave back from the runtime's own line for each step it makes (`port
runtime: gamepad script: ... (line N ...)` on the standard error, which
link.py hands each sample's call as its new lines; the followed
file's lines keep their numbers across reads). `tutorial.txt` has three
hand-overs, all in the second level: the two legs into the device
test's box (volume 5), the route from the console to the lift (volume
0), and the steps off the lift's top into volume 3.

**Why the second level's device box.** Round 401 counted six runs of
fifteen that "missed the lift". Their watches and script threads show
the lift was not the cause: in each, the level's start-up thread was
still in script 70 (the device test, with its reminders) when the route
reached the doorway, so script 72 never began, the second character
never went to the lift and the door before it stayed shut; the last push
then slid the player left along it. The device test failed because the
player was not in volume 5 when the action button was held: every route
step from the walk test on is timed in the game's ticks, and a step is
made at the first look at or past its tick (several ticks run in one
slow frame), so each leg's end varies by a few ticks of walking. The
strafe along the wall (42 ticks) went 2.73 to 3.11 in round 401's runs,
and the strafe into the box ended between 4.73 and 5.48 to the right of
the start, where the box spans 4.77 to 5.49 (its middle at 5.13): run w
stopped 0.04 short of it and never passed the test, while runs b, d, t,
v and x ended inside. So the driver now takes the two legs into the box:
once the kept steps before the hand-over are made (their ticks after the
walk test's step, which it sees as the unit's first move from its start,
plus 20, and the unit still for a sample), it pushes at the box's middle
in pushes of 0.8 of the distance (2 to 40 ticks) until the unit is
inside within 0.25 of the middle (flat), and gives back the held lines
(the wait for the device test, the view, the action button, the steps
along the console, the route to the lift and the next level's steps).
The console's face runs through the box's middle (round 396), so a walk
at the middle ends against the console inside the box; there is no push
forward after it, since along the face the stick's forward part would
slide the unit out of the box. If the box cannot be read it gives the
lines back at once, and after 12 pushes it gives them back wherever the
unit is, saying whether it is inside.

**The route to the lift.** With the unit centred in the box, the steps
along the console move it along the console's face (in round 401's
riding runs it started at the box's edge and hardly moved), so the kept
route from the console to the lift starts from another place and its
legs, timed in ticks, end elsewhere. So the route is the driver's too:
once the runtime has made the last line given back at the box (the
device test's view, the action button and the steps along the console),
it walks the way round the console's end and through the doorway that
round 401's run t took (`HINTS2`, places of the second level's start
frame), then the walk and search if the way is blocked, goes on to the
volume's middle (up to three pushes; a unit that stopped at its near
edge was carried up there and its step back ended 0.2 short of volume
3), and stands 30 ticks. The lift then rises with the player (script
72's lines and device 11); once the unit is 3.5 or more above where it
stood and still for two samples, the driver walks back off the lift's
top along the line the second character takes (y -2.75, round 398) into
volume 3, stands 40 ticks there and gives back the rest: the next
level's steps. The box's floor is about where the unit stands, so a
walking unit is inside it for a few ticks at a time; the game counts
those (round 402's m, n and o) and the car goes, so once the unit has
been inside and is carried 5 or more from the box's middle on the
level above, the driver gives back at once. Without the runtime's line (a runtime that does not write it), it
waits instead for the level's start-up thread in script 72 (the wait for
the player in volume 0) and the unit still for five samples. If the
second level ends while it still holds lines, it gives them all back at
once.

**The next level.** As in round 401: the driver counts the waits script
337 makes while the kept next-level steps run (their ticks from `level5
mark`), then walks into each volume it waits for in turn: the ways found
before as places, a straight walk at the box's middle, then the grid
search; a level set back puts it at the restored wait; under a shield of
0.45 it goes back to where the shield was last full. New this round:

- *Before volume 13* it stands on the ramp inside volume 12 (18.8, 9.9),
  where no run lost anything, until script global 21 is set and script
  global 37 reads 0 (it reads 1 from the play's start; round 401 saw it
  clear 2,388 to 2,612 ticks after global 21 while the unit stood there),
  or `hold13_max` ticks (3,000) after global 21 at most; then the way
  through the door as before. In round 402's three runs that stood
  there global 37 did not clear in 3,000 ticks (so the cap, first 5,000,
  was cut to 3,000 while they ran).
- *Near the box it walks to* (within 2.5 of its middle) the unit goes on
  in whatever its shield, where it used to turn back to its last full
  shield: round 402's g and l were shot dead at volume 13's door, one
  0.35 from the box after 20 ticks there, while k, hit, went on in.
- *A way blocked before one of its places* (round 401's run j, held at
  (23.9, -2.5) in the room beyond the door) gets a side step 1.5 to the
  right of the way and then 3.0 back to its left, each followed by the
  way again, before the search takes over.
- *The search keeps out of a circle* of radius 2.5 round the rise at
  (20.7, -13.9), where run b's shield drained and it died (`avoid`),
  except for cells inside the box it looks for.

The options (`--drive-opt NAME=VALUE`, repeatable; a wrong name or form
is refused before the run): `cell` (the search's cell, 1.0), `reach`
(cells each way, 40), `start_tick` (with no kept next-level steps, the
first tick it walks at, 200), `hints` (1: walk the known ways first),
`fire` (1: hold the trigger on the platform before volume 13), `stand13`
(the ramp's place), `hold13_max`, `avoid` (`x,y,radius` places split by
`/`), `shield_low` (0.45) and `level2` (1: take the device box's legs;
0 gives the held lines back at once).

**The start's frame.** Places in the logs and the known ways are in
the play's start frame. The unit's facing settles some ticks into the
play: round 401's driver read it at ticks 17 to 25 (57.5 degrees right),
round 402's first runs at ticks 2 and 3, where it still read the
default, and their frame came out 57.5 degrees off; the driver now turns
the frame by the first facing it reads from tick 15 on (nothing turns
the view in the next level). The second level's frame is taken at the
last sample before the walk test's step.

**Its test.** `test.py`'s `driver_toy_world` walks the driver through a
made-up world with no game: a point that moves by the copy's stick lines
(seconds, `+seconds`, `+Nt` and `level5 mark`, read as the runtime reads
them, at 27 ticks a second), walls it slides along and floors at three
heights joined by a ramp. A second level with a console wall and a
device box: the kept part of a small script with a hand-over is made,
the driver steps into the box and gives back the held lines, inside
it, then once the runtime has made them walks into the lift's volume,
waits for a made-up lift to carry it 4 up and walks into a volume 3 on
the floor above, each part given back with the unit inside; then the next level's opening and play,
with boxes for every wait in `drive.GOALS`, a device that reads 0 and
globals 21 and 37 set and cleared after the unit's first time in volume
12: the driver passes 27, 28, the device, 12, 13, 7, 8 and 0 in order,
never stands in volume 13 while global 37 reads 1, and appends only
stick lines, the trigger's hold and the held lines. `driver_dry_run_and_beside`
checks the command (link.py with one `--sample-module`, `drive.py` and
its words, the copy as the runtime's script, the options, a sample a second, the watches, the
followed setting), the settings, that a dry run writes nothing, the
refusals (`--drive` without a script, `--drive-opt` without `--drive`, a
wrong option, another sample module, a broken hand-over), the driver
called as link.py calls it (its words read, the script's lines made, the
driver loaded again when its file changes with what it knew, a file that
does not load and a driver that raises kept out of the run's way) and
the report's lines from a driver's log.

## The next level's rooms: volumes 12, 13, 7 and 8 (round 401)

Round 401 walked the next level's first rooms with a scratch driver
beside the run (not in the repository): a wrapper round the link step,
given to `run.py --link`, called it after each sample (one a second); it
read the player's unit (place, facing, body and shield), every trigger
volume's box, device 467, a few script globals and the script threads'
frames, and it appended pushes of the move stick to the run's followed
gamepad script (the runtime's followed form, lane 12). Its walk is lane
6's round 340 search: a straight push at a box's middle until two pushes
in a row gain nothing, then a search over a grid of cells (1.0, 1.5 or
2.0 wide) in which a step that does not arrive shuts that edge, the
cells nearest the box tried first; a push that brings the unit nearer
the box's height is made again the way the unit went (a stair or a
ramp), and a level set back (the game time 50 ticks or more below the
highest seen) puts the driver back at the wait the restored state is
at. For a script that has next-level steps of its own the driver only
counts the waits passed while they run and walks on from wherever they
end (the runtime makes a followed script's steps in the file's order, so
an added line cannot come before one still waiting), and a way already
found can be given to it as places to push at in turn. Places below are
in the settled start frame (x forward, y left, z up from the start's
centre; round 400's table has the boxes), ticks are the play's (the
runtime's fifth level of the run), and a run's letter is its row in the
round's table further down.

**The runtime counts the play's start now** (lane 12's round 292, on
main): every run's log has `level 4 began` at the next level's load
(its opening scene, 6,416 ticks) and `level 5 began` at the play's start
(the game's tick count back to 1), so `tutorial.txt` keys the next
level's steps to `level5 mark` and no longer to 9,000 ticks after the
stop in volume 3 (the five runs that had the time made all four of them at the play's
ticks 300 to 645, and two more made the first before their limit). The player can move from about the play's tick 250. The first
push (27 degrees left) stops against an edge 3.6 from the start, at
(3.37, 1.29) in every run of both rounds; the second (31 degrees left)
clears it and ends at (10.25, 4.45) to (10.74, 4.64), inside volumes 27
and 28.

**The device wait depends on where the player stands.** Standing at
(10.71, 4.66) (run b), as at round 400's (10.31, 4.48) and (10.25,
4.45), device 467's position went from 0.95 at tick 784 to 0.06 at tick
1,050 and script 337 was at volume 12's wait by tick 1,251; in the
five runs that stood where the script's own two pushes end ((10.25,
4.45) to (10.74, 4.64)) it was at 0.1 or under 346 to 380 ticks after
volume 28's wait passed (the play's ticks 1,091 to 1,105). Standing 0.33
further on than run b, at (11.01, 4.80) (run d), it stayed at 1.00 for
916 ticks,
and script 337 stayed in script 334's device wait until the player was
down the ramp at about (21.5, 7.0) (tick 2,796). So the stand is the
place the script's two pushes end at, not volume 28's middle.

**Volume 12: an opening in the wall, a balcony, then a ramp.** The wall
across at 13.3 to 14.0 ahead (round 400) has an opening at about 8.6 to
9.0 left of the start's line (run d crossed it from (13.58, 9.00) to
(16.72, 9.03), run e at 8.95). A push straight ahead that comes to it
lower, at about 8.5 left, slides into its near corner at (14.98, 8.32)
and stays (runs g, i and j, and run b's search); from that corner a push
ahead and left goes on (b, to (15.81, 9.90)). Beyond the wall is a
balcony on the same floor (2.00 below the start's centre), from about
15.4 to 18.4 ahead and 7.0 to 10.7 left, with a rail along its far side
(a push ahead at 8.6 to 9.0 left stops at it at 17.8 to 18.1 ahead and
slides right along it to (18.4, 7.4)); the ramp down begins at the far
side between about 9.6 and 9.9 left (2.22 below the start's centre at
18.8 ahead, 2.69 at 19.8, 3.93 at (21.5, 7.0)). The player is inside
volume 12 on the ramp from about 18.1 ahead (first samples inside:
(18.06, 9.90), (18.28, 9.90), (18.51, 9.90), (18.66, 9.59), (19.18,
9.70)) and also on the balcony at the rail, at (18.45, 8.16) (run e).
Six searches from the stop at (14.04, 6.07) or from where the fixed legs
below ended found it in 7 to 15 steps (6 to 10 failed); the wait passed
in the same sample, or as soon as script 337 came to it.

**Fixed legs from the stand to volume 12.** Four runs' scripts went on
from the stand with fixed legs (after a 600-tick stand: 61 degrees left
for 80 ticks, then straight ahead for 88): one passed the opening and
stopped at the balcony's rail at (17.82, 8.93), outside the box (e), and
three slid into the opening's near corner at (14.98, 8.32) (g, i, j):
where the first leg ends along the wall follows the stand, which varies
by 0.5. Legs that slide along the walls do not depend on it: 45
degrees left for 200 ticks (run t: to the wall at (13.23, 7.13), left
along it, through the opening, at (15.67, 10.01) 105 ticks on, and along
the balcony's left side to (17.37, 10.93)), then 45 degrees right for 60
ticks (along the far rail, (17.80, 10.24), into the ramp's mouth, inside
volume 12 at (18.38, 9.66) 28 ticks into the push, and on down to the
low room's floor at (20.27, 7.88), 4.00 below the start's centre and
still inside the box; the ramp itself is at about 2.9 below that far
ahead, so the unit left it by its right side). Run t, the one run of the
last batch that had the time for them, passed volume 12's wait by the
script alone at the play's tick 1,473; script global 21 was set 481
ticks later and the unit had lost nothing when the run ended 389 ticks
after that. `tutorial.txt` has these two legs on that one run's
evidence; whether the place they end at, 10 from the door, is as safe
as the ramp once the squad is there was not seen.

**Volume 13's wait is two tests, and the door is held for a time.** The
wait is a conjunction (script function 5: `function_2081e0` in
`src/unknown_209520.cpp` evaluates both): script global 21 set and any
player in volume 13. Script 337 comes to it about 240 ticks after
volume 12's wait passes; script 335, which it wakes, sets global 21
about 240 ticks later still (475 to 492 ticks after volume 12's wait
passed, in seven runs), after it has applied a damage effect at
cutscene flags 28 and 29 (at (27.63, 0.75) and (27.04, 0.62), 3.8 below
the start's centre: a breached door on volume 13's near face, which
lies at 0.41 left) and placed a squad there. The game saves its state
about 190 ticks after volume 12's wait passes, about 950 ticks after
the global, and again about 1,600 after it (the states the runs were set
back to). What the squad did to a player who came, by the ticks since
the global was set:

| Run | Ticks after global 21 | Where | What happened |
| --- | --- | --- | --- |
| d | 553 | at the door, outside the box, (27.12, 1.10) to (28.46, 1.19) | shield 0.89 to nothing and body to 0.04 in about 80 ticks; killed, set back to game time 3,206 |
| d again | 455 | inside at (26.48, 0.40) | the wait passed; shot from 21 ticks later, to a body of 0.12; lived |
| b | 1,060 | inside at (27.24, 0.41), then 113 ticks there and on through the room beyond | nothing lost |
| g, seven times | 1,311 to 1,578 | stepping off the low platform at (24.74, 1.98), 3 short of the door; once at the door, (26.33, 0.86); the last three on the platform itself, (23.3 to 23.7, 1.0 to 1.5) | shield 0.89 to 0.29 in 22 ticks, dead 4 ticks later; set back to game time 6,327 six times (the seventh death was at the run's limit) |
| e, four times | 1,387 to 1,543 | on the floor past the platform, (25.98, 2.29) and (24.77, 1.41), and on the platform, (23.47, 1.79) and (23.57, 0.51) | killed; set back to game time 7,377 each time |
| i | 3,130 (it left the ramp at 2,500) | inside at (27.33, 0.18) | nothing lost on the platform, at the door or inside; the wait passed |
| j | 4,639 (it left the ramp at 4,003) | inside at (27.50, 0.66) | nothing lost; the wait passed |

So a player who came between 455 and 1,578 ticks after the global was
shot within a second or two of coming into the open (twelve deaths and
one wounding in fourteen approaches; run b's at 1,060 is the one that
walked in untouched, for a reason the runs did not show), and the two
that stood on the ramp 2,500 and 4,000 ticks first walked in untouched.
While those two stood, script global 19 was set 1,579 and 1,531 ticks
after global 21 and script global 37 cleared 2,388 and 2,612 after it
(in runs b and d the same two changed in the sample the wait passed in):
global 37 cleared is the sign the driver should wait for. Standing in
volume 12 (on the ramp at (18.8, 9.9) or at the rail at (18.46, 8.17)),
9 or more from the flags, lost nothing in any run, for 4,000 ticks in
run j; the low platform, 4 to 5 from the door, lost nothing up to about
1,050 ticks after the global (run b stood on it 800 ticks) and was
deadly from 1,387 to 1,578. Inside volume 13 the wait passed in the same
sample (globals 33 and 35 set, 19 and 37 as above) and script 337 went
on to volume 7's wait. Runs i and j held the right trigger for 150 ticks
on the platform in line with the door before they stepped off (the
view level, along the start's forward); nothing in the reads showed it
change anything, and no squad was in the frames.

Between the ramp and the door lies a platform 0.5 above the room's
floor (3.50 below the start's centre against the floor's 4.00), from
about 19.4 to 23.9 ahead and 0.4 right to 4.9 left. A straight push from
the ramp at volume 13's middle comes onto it and stops at its corner at
(23.69, 2.47). The ways off it that worked: from its corner at (23.86,
0.15) ahead and left to (24.97, 2.33) on the floor (b, i, j), and from
its corner at (19.41, 4.83) 38 degrees right to (24.29, 2.98) (d); from
the floor a push 53 degrees right goes along the wall to the door and
in. The way the driver was given for runs i and j, as places to push at
in turn, which both walked: from the ramp at (18.8, 9.9) to (22.4,
4.6), (23.35, 1.5), the trigger's place at (23.57, 0.68), (23.2, 0.05),
(23.86, 0.15), off the platform to (24.97, 2.33), (26.2, 0.7) and into
the box at (27.25, 0.2): 630 and 636 ticks from the ramp to the box,
150 of them the trigger's.

**Volume 7 is up a stair of two flights, back on volume 28's floor.**
Its base is 2.01 below the start's centre, the level of the floor the
player came from. A straight push at it from volume 13 stops at the
platform's edge at (24.26, 1.43) (no step up from that side). The way:
through the breached door into the room beyond it, back along that room
3 or so right of the start's line to its far wall at about 17.5 ahead,
left along that wall to the stair's foot at about (18.3, 3.4), up the
first flight to the right (2.95 below at its landing, (18.3, -0.9)),
and up the second flight to the left along 17.2 ahead to the upper floor
at (17.0, 1.9). Run b was inside volume 7 at tick 10,597 (2,609.8 s)
after 131 steps (55 failed); its first 129 were on the room's floor
(twice a third of the way up the first flight and down again), and the
last took four pushes once the driver repeated a push that gained
height. Run d (218 steps to its limit) did not get there. The game
saves its state as volume 7's wait passes (run b's later set back
returned to tick 10,616 at (16.92, 2.25)).

The room beyond the door was not empty for the two late runs. Given
run b's way as places to push at ((26.9, -2.6), (24.0, -2.9), (21.5,
-3.4) and on), both stopped at (23.9, -2.5): run j's three pushes on at
the next place moved it 0.25, 0.10 and 0.06 (it lost nothing in the 240
ticks it stood there before its run's limit), and run i lost its whole
shield there and its
body to 0.12 in 44 ticks, 3,375 to 3,419 ticks after the global, was
killed and set back to game time 8,097 (the state saved 21 ticks after
global 19 was set). The frames of both at that place: a dark wall under
a row of lit panels, and low at the view's left a small group of red and
yellow lights close by, in a different place in each frame (the same
lights as in run b's frame at the rise near volume 0, below). So
something stands at that place in the room beyond from about 3,000
ticks after the global that was not there for run b at 1,200; the next
run should go round it (the room's floor is wider on both sides: run
b's search walked it from 4.9 right to 7.1 left, and passed that place
at (23.86, -2.10) and (23.37, -2.61)).

**Volume 8 is a straight walk back from volume 7** along the upper
floor: (16.92, 2.25), (11.17, 2.05), (7.84, 1.00), inside at (7.52,
0.31) 268 ticks after volume 7's wait (tick 10,865; again at 10,906
after the set back). The frame there: a corridor with a closed double
door at its end and a row of lights over the door. Script 337 then
waits for the current structure's index to equal 2.

**Lane 6's round 340 questions.**

*What makes the structure's index read 2, and where is it from volume
8?* Script 337's last wait and script 387's first are for the index to
equal 2 (script function 13 is the equality: it compares the two values'
bytes; function 14 is its negation), not to be 2 or more; script 387
then waits for it to equal 0 and then 3. No script of the level sets it
on this path: scripts 388 to 396 call script function 508 (a structure
switch by index) but are static scripts no other script calls, and
scripts 181 and 298 (function 509, by name) are called from script 387
for its scenes. The game's own players' update makes the change
(`src/unknown_14b560.cpp`): the scenario has a list of structure switch
records (count at the scenario's +0x130, records of 14 bytes at +0x134:
a trigger volume's index, the structure it counts in and the structure
to switch to, three shorts), and a player's unit inside a record's
trigger volume while the current structure is the record's first calls
the switch (`function_12b850`). Read from the running level there are
three:

| Record | Trigger volume | In structure | To structure | The volume |
| --- | --- | --- | --- | --- |
| 0 | 0 | 0 | 2 | 4.38 by 2.43 by 3.61, its middle at (24.75, -10.99), its base 4.21 below the start's centre (the low room's floor level) |
| 1 | 2 | 2 | 0 | 8.84 by 5.52 by 3.01, its middle at (22.50, -44.46), 5.55 below |
| 2 | 4 | 0 | 3 | 1.87 by 3.08 by 1.03, its middle at (20.69, -80.28), 3.52 below |

So the wait after volume 8 is for a player in trigger volume 0: from
volume 8's middle it is 20.7 away, 17.3 further forward and 11.4 to the
right, and 2.2 lower (the low room's level). A straight push at it from
volume 8 went down from the upper floor ((12.68, -1.63) 2.50 below,
(16.91, -4.36) 4.00 below) and stopped at (17.38, -6.20), 8.8 short.

*What kills the player's unit, and is standing somewhere safe?* Three
places were seen. At volume 13, the squad script 335 places at the
breached door as it sets global 21 (the table above): a unit that came
into the open before the door, onto the low platform or inside the box
455 to 1,578 ticks after the global lost its shield in under a second
and was dead in one to three (twelve deaths, each set back to the last
saved state, and one wounding in fourteen approaches); two that came
3,130 and 4,639 ticks after it, and one at 1,060, lost nothing.
Standing in volume 12 (the ramp at (18.8, 9.9), the rail at (18.46,
8.17)) lost nothing in any run, for as long as 4,000 ticks: that is the
safe place, and script global 37 reading 0 (about 2,400 to 2,600 ticks
after global 21) the sign to leave it. In the room beyond the door, at
(23.9, -2.5), run i was shot dead 3,400 ticks after the global and run
j was held but unhurt 4,800 to 5,050 after it (above). And on the way
to volume 0: on a rise at about (20.7, -13.9), 3.30 below the start's
centre and 5 short of the volume's middle, run b's shield went down by
about 0.1 every 27 ticks whenever it stood there and came back when it
stepped off to (20.3, -11.9); kept there by its search, it died at tick
14,432 and was set back to volume 7's saved state. Its view faced away
from the volume (the frame there: a dark wall with three small red and
yellow lights low at the left, as in the room beyond the door), so what
fires was seen only as those lights, if they are it.

## The low room, volume 0 and the door past it (round 403)

Round 402's runs came no nearer than 4.6 to trigger volume 0 and were
killed in the low room between volume 8 and it. This round read the
next level's scripts for what they wait for there (the script bodies
link.py's `--script-body all` read in round 400's runs, by number and
kind only), chose the campaign's difficulty on its screen and gave the
driver the waits and ways found. **All five runs given the easy
difficulty came into volume 0 and switched the structure's index from
0 to 2** (the first runs to), found the door past it, saw scripts 341
and 344 through their waves into volumes 16 and 46's rooms, and one
(e) came into volume 2, where the structure's index went back to 0.

**Script 338 waits for two more volumes before the structure.** After
volume 7 it places two squads; then it waits for any of: the player in
volume 8, the player in volume 9, or a squad's strength at 0.35 or
under; then for the player in volume 9 (it sets script global 26 and
places another squad); then for the player in volume 10 (it saves the
game, places up to two more squads while fewer than seven of a group
live) and only then powers device 417 (script function 256, the power
setter: `function_2a47f0` calls `function_107140` in
`src/devices.cpp`) and waits, as script 337 does, for the structure's
index to equal 2. Volume 9 is a tall box over the low room's north end
(its middle at (13.72, -6.23), 2.0 below the start's centre to 4.0
below at its base, about 8.2 by 4.7, turned 12 degrees off the start's
line like the level's walls); volume 10 a long narrow one along the low
room's south side (its middle at (14.37, -14.35), 14.3 by 2.3). Device
417 (at (14.16, -19.50), beyond volume 10) rose from power 0 to 0.95 in
the first few ticks after each run's unit came into volume 10. Volume 0
itself (the structure switch, 4.4 by 2.4 at (24.75, -10.98)) lies at
the north end of the room volume 1 spans (6.4 by 10.8, its middle at
(24.14, -14.28)); the searches' stall in round 402 at about (20.0 to
20.2, -10.6 to -11.6) is that room's west wall, and the way in runs
round the south: from volume 10 by (15.97, -16.11), (17.76, -17.21),
(20.49, -17.40) and (25.00, -17.63), then north along x 25 into the
box (run d's search, the first in; a push north from (23.1, -16.2), the
end of round 402's run m's search, moves nothing).

**Global 19, not global 37, is the door's sign.** Script 335 (the
breach at volume 13's door) places a squad, sets global 21, then places
squad after squad while a group's count is 2 or under (at most 300
ticks each), and sets global 19 once that group's count is 0 or its
other count 2 or under: global 19 is the end of its waves. Global 37 is
only the reminders' flag: script 327 plays one of five reminder lines
by global 46's count while it is set and clears it after the fifth;
script 337 sets it at the play's start and clears it after volume 13's
wait. So the stand on the ramp now ends when global 19 is set, global
37 clears or the cap (3,000 ticks after global 21) comes, whichever is
first. In this round's five runs global 19 was set 1,437 to 1,864 ticks
after global 21 and every run then walked to the door and into volume
13 (one shot on the way and set back once, then in).

**After volume 0: script 341's waves and device 418.** Once the
structure reads 2, the level's start-up script (387) runs script 382,
calls script function 263 on device 418 (`function_2a4aa0` calls
`function_107590` in `src/unknown_107590.cpp`, which sets or clears bit
0 of a machine's flags) and wakes scripts 341 and 344. Script 341 is
the room's fight: from the play's start it has made object 50 (object
names list index 50); it waits for the player in volume 15 (at volume
0's place), saves the game, places three squads, then repeats a wave:
it waits on comparisons of a group's counts (with 4; behind a test
script 6 makes, a squad's count with 0; then with 2, or another count
with 1), places the next squad, removes object 50 (script function 52),
waits until **neither the player nor that group is in volume 45** (a
long narrow box east of the room, its middle at (41.42, -8.59)), makes
object 50 again, and so on. After its last wave it sets global 24,
waits for the group's counts to fall to 0 (one wait capped at 900
ticks), runs script 340 (spoken lines, each wait for the player near
an object capped at 60 or 120 ticks) and script 308, clears global 24,
sets global 31, places one more squad, plays an effect and damage at
two cutscene flags, removes object 423 (the breach), sets global 26 and
waits for the player in volume 16 (at (35.78, -28.26), south-east).
Script 344 is the next room's: it waits for volume 16, saves, and
repeats the same waves with object 49 and **volume 46** (its middle at
(49.11, -43.27)); after them it sets global 36, unlocks devices 415 and
416 (script function 263 again; at (33.89, -44.78) and (32.62,
-39.02)), wakes two scripts and waits for the structure's index 0, the
switch at volume 2 (its middle at (22.51, -44.46), 5.55 below the
start), and then locks them again.

For thousands of ticks after the switch script 341 stood at its first
volume 45 wait in every run, while the driver searched volume 1's room
for a way east and found none on its floor (a push east at (25.0,
-9.4) slides south at x 25.5). The way is above the floor. Run c's
search climbed a ramp south from (23.83, -10.48) on the floor (4.0
below the start) along x 24 to a walk 3.0 below the start over the
room's floor ((24.27, -12.49), then east to (25.38, -13.12)), and a
second ramp north along x 25.7 to a landing 2.0 below the start at
(25.58, -10.87), beside **device 418, a door**: its power (read by its
object name, watched since this round) rose from 0 to 1 in about 30
ticks while the unit stood beside it and fell back to 0 once it left.
Through it the unit came to (28.35, -9.92) and on east, down to a floor
4.2 below the start. **The waves wait behind that door**: in all five
runs script 341's first volume 45 wait passed 90 to 260 ticks after
the door's first opening (in b the next wave's own volume 45 wait
passed 50 ticks after that). The driver shoots nothing (what brought
the groups' counts down was not read), yet in all five runs script
341 then went through all its waves, ran script 340 and made the
breach; the driver walked the door's way from the moment it was found
(the runs reloaded it) and counted volume 45 passed once script 341
waited for volume 16. All five then came into volume 16, script 344's
waves went the same way (the driver walking at volume 46 and counting
it passed once script 344 stood at a top-level wait on an equality),
devices 415 and 416 opened in the runs that saw its end, and run e's
search came down to a floor 6.5 below the start, west through device
416's place along y -39 and **into volume 2 at tick 18,906 (5,486.6
s): the structure's index went from 2 to 0**, scripts 341 and 344
ended and the two doors closed again. Volume 4 (at (20.70, -80.27),
the switch from 0 to 3) is 40 on; e walked 8 toward it, met fire,
went back along its trail and was killed, and the game put it back at
script 344's save after volume 16 (tick 13,123), from where it came
through volume 46's waves again before the limit.

**The difficulty.** `run.py --difficulty easy|normal|heroic|legendary`
puts taps of the direction pad before the script's press on the
difficulty screen (the first line whose comment names the screen):
the first comes 8 s before that press, the others a second apart, up or
down from the entry the screen opens on. Until round 407 that was taken
to be always the second, normal, and it is not (see "The difficulty
asked for is not always the one played (round 407)"). The run then
follows a copy of the script in its
folder (`script.txt`, or the driver's `followed.txt`), and the report's
settings line names the difficulty. The driver reads the game's own
value (the game options' short at +0x132, 0 easy to 3 legendary) and
logs it at each level: it read 0 in all five runs given easy and 1 in
the two given normal, from the first level on. The two normal runs
(f and g, beside the five) never came to the next level: both stood at
the second level's look tests (the first look push's ring on screen)
until stopped by hand; the second level's scripts test the difficulty
only for legendary, so the choice is not the cause, and two short
normal runs on fresh caches (h on f's port tag, i on another) passed
the look and device tests. f had a fresh cache too; g reused f's,
whose profile may have kept a look f's pushes turned over (round 395
saw a push held into the next test invert the look). f's own cause
was not found.

**The driver's changes** (all reach running games, the wrapper loading
`drive.py` again):

- *Goals.* After volume 8: volume 9, volume 10, volume 0, volume 45
  (passed when script 341 waits for volume 16), volume 16, volume 46
  (passed when script 344 stands at a top-level wait on an equality),
  then script 387's next two structure waits, volume 2 (structure 2
  back to 0; run e) and volume 4 (0 to 3), which no run has reached.
- *Ways.* Into volume 9 from volume 8 (lane 6's round 342 places,
  which pass through volume 9's box at (16.9, -4.36): a straight walk
  at its middle meets a wall); from the low room's north end into
  volume 10; from volume 10 round the south end into volume 0 (run d's
  search); from volume 0 up the two ramps, through the door and east
  to volume 45's end (run c's); and from volume 46's room through
  device 416's place into volume 2 (run e's, added after the runs). A way's place may now have a
  height as its third number: the unit must be within 0.6 of it as
  well, since the walk and the landing lie over the room's floor; a
  unit under or over its next place (fallen off the walk) walks the
  way again from the nearest place, the height counting four times
  (at most three times). When the known way to the present goal
  changes in a running game, the walk begins again.
- *The retreat.* Under a shield of 0.45 the unit used to go back to
  where its shield was last full; in round 402's run m that place was
  1.07 away and still under fire, and it died standing there. It now
  keeps a trail of the places it walked (0.5 apart, the latest 120,
  each marked if its shield was full there) and goes back along it, in
  the reverse of the order it came, to the latest full-shield place
  4.0 or more away (`retreat_min`); a place it cannot reach after two
  pushes is skipped, the retreat ends when the shield is back to 0.95
  or after 900 ticks, and if its body falls by 0.2 more while it
  stands, it goes on to an older place.
- *The trigger on the low platform* is off by default (`fire=0`): in
  round 402's run m the facing's height went from 0.0008 to 0.558
  (about 34 degrees up) after the 150-tick hold, the weapon's climb,
  and the frames after it look at the ceiling; the hold changed
  nothing at the door. This round's five runs held it (they had passed
  the platform before the change).
- *Watches.* The difficulty, and devices 408 to 418, 464, 465, 470 and
  471 by their object names: each one's place, position and power,
  logged when they change (287 watches in all).
- *Lane 6's way file.* `--drive-opt ways=FILE` reads a way file in
  port/winplay's form (its `ways/level-way.txt`): its `way N` lines
  replace the driver's ways for those volumes and its `avoid` lines add
  to the avoided places (the other lines are left alone; a bad line or
  a missing file is refused). The kept tutorial script reaches volume
  12 by itself in every run that comes to the next level (eleven of
  eleven in rounds 402 and 403), so this round's runs kept the
  driver's own ways; lane 6's way 12 is there for a script that does
  not.
- *Scripts watched.* 334, 337, 338, 341, 344 and 387: the driver logs
  each one's place in its body (the functions it is inside) when it
  changes.

## Past volume 2: the stair's waits, restored saves and a first fight (round 404)

Round 403's run e came into trigger volume 2 (the structure's index
back to 0), walked 8 on at volume 4's middle, stood against a wall
while its shield fell, went back along its trail to a door that had
shut behind it and was killed there; the game put it back 5,800 ticks,
at the save script 344 makes at volume 16. This round read the scripts
the level's start-up script wakes at that switch (by number and kind
only, from the bodies round 400's runs read), gave the driver the
waits between volume 2 and volume 4 in their order, two waits for
doors, a stand after a restored save, a read of the game's actors and
a first fight.

**What waits between volume 2 and volume 4.** At the structure's index
0 the start-up script (387) runs script 383 and wakes five scripts;
three of them make the way:

- *Script 346* places a squad five ticks later, then waits for the
  player in **volume 43** (8.7 by 8.3 round (17.88, -45.62), on the
  same floor as volume 2, 6.5 below the start, and reaching west of
  it), sleeps three ticks, places two more squads and marks both with
  script function 293 (with true; with false again after the doors),
  sets global 24, waits for the player in **volume 42** (5.2 by 8.2
  round (16.60, -45.69), its base 5.5 below the start: a landing 1.0
  above that floor), plays spoken lines at the second squad, sleeps 60
  ticks, **unlocks devices 445 and 446** (script function 263), waits
  until one of them reads 0.1 or more (at most 150 ticks), plays more
  lines, waits until one reads 0.3, and then for a group's count at 0
  or the player in volume 17.
- *Script 349* waits for the player in **volume 17** (4.2 by 4.1 round
  (21.13, -44.58), its base 4.0 below the start: 2.5 above volume 2's
  floor and over it), places three squads and sets global 26, then
  waits in turn for **volume 41** (12.1 by 8.3 round (22.67, -56.65),
  tall), a squad's strength at 0.25 or under **or volume 40** ((32.02,
  -61.33)), **volume 39** ((26.50, -62.83), its base 2.6 below the
  start), a group's count at 0 or volume 18, **volume 18** (2.0 by 1.5
  round (19.56, -66.57), its base 2.0 below the start), and the
  structure's index 3.
- *Script 366* waits for volume 18 too, then **volume 24** ((20.79,
  -69.37)), a group's count at 0 or **volume 19** ((28.54, -68.70)),
  that count at 0, **volume 20** ((33.44, -66.44)) and **volume 35**
  (16.1 by 9.5 round (38.79, -75.63), 7.4 tall from 4.5 below the
  start); *script 369* waits for **volume 32** ((44.17, -73.48); all
  players inside, or 90 ticks), moves the others to a cutscene flag,
  takes device 440's power and gives device 439 its power 45 ticks
  later (a lock: one door shuts behind, the other opens), places two
  squads, and waits for **volume 34** ((48.75, -78.82)) and then a
  squad's strength or volume 35.

Volume 4 itself (1.9 by 3.1 round (20.70, -80.27), the switch to
structure 3) is 14 south of volume 18 in a straight line, but by the
boxes' places the way to it runs east through 24, 19 and 20, through
the lock at 32, on to 34 and back west through 35. The driver's goals
after volume 2 are now 43, 42, 17, 41, 40, 39, 18, 24, 19, 20, 32, 34,
35 and 4 (volume 43 also counted passed once global 24 reads 1 again,
volume 40 once script 349 stands at a wait for one volume again).

**Two waits for doors.** The walk at a volume behind a door a script
unlocks late now waits (`Driver.hold`):

- *Volume 2.* Goal 46 passes at script 344's last wave's count; its
  spoken lines, global 36 and the unlocking of devices 415 and 416 come
  about 1,100 ticks later, and round 403's run e pushed at the shut
  door for that long. The walk at volume 2 now stands until global 36
  reads 1 (watched since this round) or device 416 reads 0.5 or more,
  at most `hold2_max` (1,500) ticks after goal 46.
- *Volume 17.* The walk stands until device 445 or 446 (watched since
  this round) reads 0.1 or more, at most `hold17_max` (400) ticks after
  goal 42; once one has opened the walk goes on though it shuts again.

With none of these read (an older watch list) there is no wait.

**A restored save.** After a set back the unit now stands until its
shield is full (at most `restore_full`, 600 ticks), and
`restore_stand` (300) ticks more for each earlier set back to the same
save, at most five (round 403's run d walked on at once each time and
was killed seven times soon after two saves); a shield that falls under
0.7 while it stands ends the stand.

**The game's actors.** The driver's watches now read the first 32
records of the game's actor pool (`g_4f55f0`, 0x888 bytes a record,
`include/squads.h`): each record's first word (nonzero while in use),
its unit (+0x18) and squad (+0x30), and that unit's place and team
(the unit's +0x138, `include/slot_handler.h`), with the player's own
team beside them: 161 more watches, 465 in all (this round's first
three runs began with 296 and read no actors, its last three with 457,
before the lock's two devices were added; since round 406 a driver
loaded again adds its new watches to a going run, where link.py can,
"What an enemy sees" below). Every 150 ticks, and whenever the shield has
fallen since the last sample, the log gives the count by team and the
nearest six within 30: squad, team, distance, bearing from the unit's
facing and height over it.

**A first fight** (`Driver.fight`, the `fight` option, on by default
where actors are read). An enemy is an actor whose team is neither the
player's own nor one the `friends` option names (team 2: the next
level's first script allies teams 1 and 2 with script function 309,
and 3 with 7). With an enemy within `fight_range` (9.0) and the shield
hit in the last 150 ticks, or one within `fight_near` (4.0; 2.5 in the
runs until their last quarter hour), the walk
stops (a `+0 drop` and both sticks centred) and each sample makes one
push of the look stick at the nearest enemy, sideways first and then
up or down, as many ticks (1 to 8) as the pushes before say the view
needs: the driver keeps what a tick turned the view for each
deflection (three quarters for more than 50 degrees to the side, half
otherwise) and turns the stick's sign over when two pushes at half
deflection go the other way. Half deflection turned the view 1.2 to 2.3
degrees a tick sideways and 0.3 to 0.6 up or down in the runs; full
deflection turned it 10 to 21 a tick after its first ticks, which is
past the back within one sample and reads as a turn the other way, so
no push is faster than three quarters and the sign is judged at half
only. With the view within 6 degrees of the enemy to the side (more
for a near one: the angle 0.45 to its side makes at its distance) and
8 up or down, and no friend nearer within 10 degrees of that line, it
holds the trigger 15 ticks. A fight ends with no enemy in range for three samples, with the
shield not hit for 250 ticks (an enemy behind a wall), after
`fight_max` (450) ticks, or when the shield is low (the retreat then
runs as before); `fight_rest` (200) ticks of the walk follow, cut short
by a hit with an enemy within `fight_near` (run f walked on through its
rest with three of them 0.7 to 1.3 away). The last target is kept from
sample to sample unless another enemy is much nearer (the kept one more
than one and a half times as far, and outside `fight_near`). The goals
a script's state passes (45, 46, 43, 40) are counted before the fight's
and the shield's rules: run f fought through the samples in which
script 344 stood at its last wave's count, and goal 46 passed 1,335
ticks late, at the script's last wait.

The six runs' fights: 102 in the three runs that read actors (34, 30
and 38), 2,734 bursts of the trigger. The count of enemy records fell
during a fight in most of the long ones (5 to 0 in 280 ticks with 11
bursts, 7 to 6 in 452 with 39, 11 to 8), and run f, the one run with
fights from the start of the wave rooms, came through volume 0, script
341's waves, volume 16 and script 344's waves to volume 2 with no set
back at all (round 403's five runs had 2 to 9 set backs each).

**Volume 15, script 341's first wait.** Script 341 does not begin its
waves at the structure's switch but at the player in volume 15, a box
inside volume 0's and 0.2 to 0.4 smaller on each side (3.8 by 2.2
round (24.66, -10.63)). Round 403's five runs happened to stop inside
both; three of this round's first runs to the switch (a, b and f)
stopped in volume 0 0.2 to 0.7 south of volume 15's edge, script 341
stayed at its wait for volume 15, and that wait (for one volume) read
to the driver as its later wait for volume 16: goal 45 was counted
passed 5 to 11 ticks after goal 0, and the runs searched for volume 16
with no wave ever placed. Volume 15 is now a goal of its own after
volume 0: the unit walks on into it and stands until script 341 is
seen past that wait (or 300 ticks inside). A game that was going when
the goal came in is put right as it loads the driver again (a goal 45
counted within 60 ticks of goal 0 is taken back): all three then
walked into volume 15 and script 341 placed its squads at once.

**The stair to volume 7.** Three of the six runs (c, d and e) walked
the known way's last places at the floor's height, beside or under the
stair, and then searched under the box for 4,000 to 9,000 ticks (lane
6's round 342 saw the same stair climbed in 8 of 11 runs). Three
causes, each put right during the runs: the way's stair places had no
heights, so a unit on the floor under them counted as arrived (they
have heights now, and a unit under one walks the way again from its
nearest floor place); from the east side of the stair's half-way
landing a straight push at the next place went back down the first
flight (a place on the landing's west side, (17.35, -0.82), comes
first now); and a push of 30 ticks down the first flight drifted 0.4 to
one side and off it (toward a place with a height a push is now 14
ticks at most, each aimed again). A unit that is still under a place
after four tries gives the way up for the search (before, it pushed at
the place from under it without end). All three then climbed the stair
at the next try.

**After a retreat.** A retreat used to end where the shield was full
again, and the walk then pushed at its way's next place from there:
run c went 14 back round two corners and pushed at a place behind two
walls until the way was given up. The unit now walks forward again
along the places it went back by, to where the shield fell, and takes
the way up at its nearest place (`Driver.returning`). The way to
volume 0 also begins with the low room's own places now, and where a
door shuts behind the player (volume 2, and volume 32's lock) the
trail is forgotten, so no retreat leads back to a shut door.

**A way into volume 16.** From volume 45's west end south along x 38,
west through a dip in the floor at (35.2, -21.1), on west along y
-23.6, south at x 28.5 and back east along y -28.4 into the box: the
places round 403's searches found in 320 to 480 seconds, as a known
way.

**A view that costs seconds a frame.** Run e's fight on the landing
past volume 8 left its view on the trees in the middle of that room;
from then on the run made 10 to 24 frames in 30 seconds (others beside
it 75 to 100) and under one tick a second, for 180 seconds, with the
game's process as busy as before. A look push to the right, appended
by hand, brought it to 159 frames in 30 seconds within a minute. The driver now turns
the view away itself (`Driver.pace`): under `pace_low` (2.5) ticks a
second over 20 seconds, and no fight on, a look push of 12 ticks to
the right, at most one in 30 seconds. The cost is the graphics
device's (a request for lane 4 is in the round's report).

**The way into volume 2.** The ramp down to the door (device 416)
begins at (38.52, -37.73) and is reached from the east along y -37.7
only. Run f came to the sunken walk south of it, at (39.6, -41.1), and
pushed at a wall there until the way was given up. The way now begins
with that walk's places and the room's east side, north to y -37.7
(eight places before the ramp's top), and the ramp's and the lower
floor's places have their heights (4.3, 6.3 and 6.5 below the start),
for the room's floor goes on over the door: 16 places in all. Run f
took it up at its first place and was in the box 2,290 ticks later, a
fight and a retreat on the ramp between; all 13 of the round's entries
into volume 2 came by it (run b's five from the save's place north of
it, each past one side step at (41.46, -28.93): a second way onto it,
from the north, is still wanted).

**Inside volume 2.** Four of the six runs came into volume 2 (the
structure's index 2 to 0; device 416 reads power 0 at the same tick:
the door behind is shut), 13 times in all, and none came to volume 43,
7.4 to 7.8 on: 11 of the 13 ended in a restored save 106 to 1,122 ticks
after the switch (b: 194, 146, 327, 426 and 279 ticks; c: 591, 556 and
106; f: 167, 1,122 and 379), and two were going at the run's limit, one
with its shield at 0.17 and one with its body at 0.56. What the actor
reads show there (run f): three enemy records in two squads from the
switch on, one of them 4.5 away behind the player 28 ticks after it,
2.4 away 100 ticks after it, and 0.4 to 1.6 away all through the third
time in; five more are on the lower floor from the door's opening on
(read 2.5 below the room above; run e, which went down the ramp to
them, was killed past the door, 6.4 short of where the others came
into the box, with three of them within 1.6). Six of the eleven ended
between two samples with the body whole and the shield read at 0.49
to 1.00 (in run f's two an enemy was 1.3 and 2.4 away): one blow from
close by, not fire. The other five fell under fire over 279 to 1,122
ticks. Three of the driver's own faults showed there and are put
right:

- *An old target kept.* Run f's first time in, the fight took up the
  target of the fight before, 7.2 away, with another 2.4 away behind
  it (hence the rule above).
- *A set back in a fight.* The fight's ticks were the old game time's:
  after the set back of 4,646 ticks the driver waited for a look push
  that would end at the old time, and run f stood 2,600 ticks with no
  line. A set back now drops the fight's state but what its pushes
  taught (and a fight whose ticks lie ahead of the game's is dropped
  whenever it is met).
- *A retreat with nowhere to go.* The trail is forgotten at volume 2
  (the door shut), so the retreat went one place back, 0.6 away, and
  the unit stood there 800 ticks, an enemy 2.7 away, until its shield
  and then its body were gone. Standing at a retreat's end and hit in
  the last 100 ticks, with an enemy in range, the unit now fights from
  there, the rest after a fight not kept.

What is not put right: the turn. Run f's third time in began its fight
at once, the nearest enemy 1.6 away and 173 degrees behind; pushes of
8 ticks at three quarters turned the view 21 to 33 degrees each (2.6
to 4.2 a tick there, against 10 to 15 in the first fights), one push
every 11 to 18 ticks, so the turn took 235 ticks, and the run ended 69
ticks after it with one burst fired.

## Into volume 2 facing the walk (round 405)

Round 404's thirteen entries into trigger volume 2 all ended in its
room, and its report put that down to a slow turn at an enemy behind the
player. This round read the kept watch table of its run f again, with
every actor's place in the start's frame, and found the cause one step
earlier: the walk never turned the view. The unit came down the ramp and
west along the corridor walking backwards, its view still 170 degrees
off the way it went (east, where the last fight had left it). The first
enemy the switch places stands 4.6 ahead of the unit, at (20.0, -41.9)
on the edge of the landing, comes on at 0.03 to 0.04 a tick and arrives
about 150 ticks later, all of that time behind the view. The second
stands at (21.0, -47.6). Neither fires on the way in: the one blow that
ended six entries came from the first, 0.4 to 0.6 away.

What the driver does now:

- **The view goes the way the walk goes** (`Driver.face`, the `face`
  option's goal, 46, and every goal after it): before a push of the walk
  more than `face_off` (50) degrees off the view, the unit stands and
  turns, three look pushes at most, and the view is levelled when it is
  20 degrees or more up or down.
- **A wide turn is one long push** (`Driver.look_push`): over 50 degrees
  the look stick is held at three quarters for four fifths of the turn
  wanted, up to `turn_most` (30) ticks, and `look_judge` lets it go at
  once when a sample reads the view within 15 degrees of the end or past
  it. What reads as 40 degrees or more the other way is a turn past the
  back. The long pushes' degrees a tick are learned apart from the short
  ones'.
- **Close to an enemy** the unit steps back while it turns (`step_away`,
  2.2; to one side and then the other when the last step moved nothing),
  strikes a blow at one within `melee` (1.3) in front, at most every 25
  ticks, and takes the other weapon after `swap_bursts` (12) full bursts
  of 15 ticks at one target. (Counted by samples at first, it changed
  weapons every 25 ticks in this round's first fights.)
- **A fight begins farther off** on the way to volumes 43, 42 and 17
  (`NEAR`, 5.5; `fight_near` elsewhere), so it begins while the first
  enemy is still 4.6 away. And 6.0 on the way to volumes 45 and 46
  (`WAVES`), which are waits for a script's waves of enemies to be
  beaten: round 404's three runs that fought were through the first in
  525 to 908 s, the three that did not in 744 to 2,170.
- **Known ways to 43 and 42**: west along y -41.9, the line the first
  enemy came along, and up the landing's east edge where it stood.
- **A second way onto a known way** (`LEADS`): the walk takes up
  whichever line has the place nearest the unit. Volume 2's second line
  begins at the save north of the room, (42.4, -28.4), where round 404's
  runs b and c were put back nine times, and goes round the wall at
  (41.4, -28.9) that each of them pushed at first. A third begins in the
  south end of volume 46's room, where the last wave often ends.
- **A fight that does no harm ends** after `fight_well` (150) ticks with
  the shield at 0.8 or more and no enemy within `step_away`, the waves
  apart: one of this round's fired 98 bursts in 400 ticks at an enemy 3.5 away that it did
  not bring down, at 2.2 game ticks a second. And a friend in the line of
  fire for 30 ticks has the unit step to one side, then the other.
- **Three places of the known ways moved**, each a snag of several
  rounds: the stair to volume 7 climbs 0.5 inside its open west edge (at
  0.3 one run fell off it twice); the walk before volume 9 no longer
  stops at (14.3, -2.7), against a low lip that held most runs since
  round 403 for 300 to 500 ticks; and the way to volume 10 begins at
  the ramp's foot and goes through the gap at x 17.2 (a wall at y -5.58
  held runs 200 to 700 ticks).
- **A known way from volume 16 to volume 46's room**: round 404's runs
  pushed three times at a wall and then searched for 1,000 to 2,000 ticks;
  the line their searches all found is a way now.
- **The walk goes on while device 416 is shut** (`Driver.hold_walk`), by
  the known way as far as the foot of the ramp before it. The door unlocks
  900 to 1,300 ticks after script 344's last wave, and round 404's runs
  stood all of that where the wave had ended, with 25 still to walk.
- **The rest after a fight ends with an enemy within `fight_close` (3.0)**,
  hit or not. The normal run died from a full shield inside a second, in
  that rest, with an enemy 1.6 behind it. Deaths from a full shield all
  had one close behind the view, here and in round 404's volume 2: a blow
  from behind seems to kill at once (read from the runs, not found in the
  game's source).
- **An enemy that stands still under eight full bursts and hits nothing
  is left alone** while it stays there (a body whose record is still in
  use, or one behind something): one run fired 260 bursts at such a one.
- **A push along a known way that moved nothing is made again with a
  jump**, before any goal, ahead of the side steps.
- **A retreat leaves out places more than 1.0 above the unit**, and so
  does the walk forward again: a unit that fell off a ledge on the way
  back pushed at five of them for 600 ticks with its shield full.
- **What to do when the weapons do little.** The group of six that holds
  the ramp and the door of device 416 took hundreds of bursts from runs
  begun at the save there without falling. Not for want of rounds: a
  frame of run f, 1,650 s in, reads a full magazine. Two later frames
  show the cause of some of it: the bursts go into a wall a step ahead.
  The driver knows where an enemy stands and not whether anything is in
  between. A burst may also start with the view 6 degrees off, 0.4
  beside a target 4 away. So a fight also throws grenades, up to three
  (`throws`), when another enemy stands within 2.0 of the one aimed at,
  2.5 to 7.0 away, and no friend is within 2.5 of it; and after four full
  bursts at one target that still stands (`charge`) the unit walks up to
  it and strikes, with its shield at half or more and the target within
  1.0 of its own height. In the retreat a unit that is being hit with an
  enemy within 1.5 strikes first and goes back after.
- **Past enemies on the floor above** (`DASH`). At volume 43 the script
  places two enemies 2.4 above the landing's edge, over volume 42. Runs e
  and f shot it out with them from below and lost a full shield four
  times, 2.3 short of the volume. On the way to volumes 42 and 17 an
  enemy more than 1.5 and 1.0 above the unit is walked past now, and on
  the way to 42 the unit turns back at a shield of 0.12, not 0.45. All
  three runs were in volume 42 on their first walk after that.
- **A hit does not take the view back in a fight.** The level view that a
  hit asks for after a stand (`Driver.risen`) also ran while the fight
  was lifting the view at an enemy above, each undoing the other: run f
  stood 200 ticks under fire between the two.
- **The wait before volume 17 is 120 ticks** (`hold17_max`, 400 before).
  Devices 445 and 446 are unlocked about 60 ticks after volume 42 is
  entered. In these runs one or the other began to open 75 to 370
  ticks after that, most often as the unit came by an end of the
  landing, and took about 110 ticks. The way up goes through no door.
- **The way from volume 42 to 17.** Volume 17 lies on the floor above,
  4.0 below the start. A wall runs under its edge at x 18.5, and a run
  pushed at that for 400 ticks. The stair is at the landing's south end:
  its foot is round (19.3, -48.8) and it climbs west to (15.6, -49.5).
  Run g walked it to its top at tick 23,845, seconds before its limit,
  then took the straight line to the volume and fell off that floor's
  edge. The known way (`HINTS`) goes on from the stair's top by the
  places where the other units stood on that floor (95 half-unit cells
  in the three runs' watch tables); that last part is not walked yet.
- **A jump** (`jump`, from goal 43 on): a search's step that does not
  arrive is made once more with the jump button before its edge is shut.

**Volumes that kill** (lane 6's question). A trigger volume of the level
can carry a kill number (its short at +0x40, -1 for none); while that
number's bit is clear in the game's kill volume globals
(`include/kill_volumes.h`: all clear as a level starts, set and cleared by
the level's scripts), a unit inside the box is killed, whatever its
shield (`function_1ec500`, which tests one such volume a tick, in turn). The game then restores its save, so to a harness it is a set
back with full vitality and no enemy near. The driver reads every
volume's number and the bits now (54 more watches), logs which volumes
kill and which are on when either changes, and a search keeps out of
those on, with 0.4 round them on its own floor (`Driver.kills`).

In the second level one volume of the 52 kills: 48, its middle at
(-59.86, -32.53, -22.16) in the start's frame, 11.0 by 17.3 by 13.6, and
on from the level's first tick. That is far below the route and 81 to the
right of its first door. The place where lane 6's runs were set back,
(20.9, 5.5, -3.5), is inside volume 12 and no other, so no kill volume
sets the level back there. A dead unit's record stops being readable at
once, so the last sample before a set back can still show it whole.

## Runs from a kept save (round 405)

A run from start-up takes about 1,900 seconds to the next level's play
and 3,000 to 5,000 more to volume 2, so a change to the driver there cost
an hour and a half a try. The game's own saved game does away with that:

- The pause screen's last entry of five saves and quits. Its dialog
  opens on cancel, the second choice, so a press up comes before the A.
  The quit goes back to the game's last checkpoint and writes that state
  to the player's profile (`function_1241b0`, `src/unknown_123b30.cpp`),
  not the moment of the pause. The main menu is back within 15 s.
- With a saved state on the profile, the campaign screen's first entry
  goes on from it (`src/unknown_2b116a.cpp`: item 0 is there when the
  profile holds one). Save, quit, the menus and the load took 100 s
  together in the run that first did it. In play it took 105 to 107 s.
  It gave back 40 and 99 ticks before volumes 2 and 13, but 1,643 and
  2,505 before volume 17: the game writes no state of its own between
  volume 2's room and there, so 17 is not one of the save's goals.
- The pause does not open during a scene (`function_13cb40`), and the
  presses that pass the menus do not cut a scene short.
- A paused game makes no ticks, so these presses are timed in seconds.

In a run with the driver, `--keep-saves NAME` has it save before the
goals in `SAVE_GOALS` (volume 2) once their way is open (`--drive-opt save_at=`
names others, `save_by=` a second of the run at which it saves wherever
it is, and a file named `save-now` put in `build/play/RUN/` asks a going
run for one), go back in from the menu and walk on (`Driver.save`,
`Driver.saving`). The run's own profile is copied to
`build/play/saves/NAME` when it ends. Any number of runs can begin from
that copy:

    python3 port/play/run.py --script tutorial --drive --difficulty easy \
        --seconds 7200 --keep-saves door ...            # plays to the save and on
    python3 port/play/run.py --script resume --drive --drive-opt resume=2 \
        --seconds 1800 --saves-from door ...            # begins at volume 2's door

`scripts/resume.txt` presses start, one step down the profile list (its
first entry makes a new profile, the kept one is the second), and A
three times. (A kept cache's preferences can name the profile last
played, where the list then begins, so `--saves-from` deletes them
first.) `resume=N` tells the driver which goal the save stands
before; it takes the start's frame from two of the level's boxes, counts
the goals before N as passed, and walks once the ticks run on.

## Where a run's time goes (round 405)

Runs with the driver made 2.5 to 4 game ticks a second in this round's
first half hour, against 6 to 11 in round 404, on a machine with a load
of 150 to 190. Part of that was the harness. link.py stops the run
(SIGSTOP) for each sample, and at `--sample 0.5` the driven runs were
found stopped about 40 per cent of the time, 0.27 to 0.47 s at each sample. Timed inside
the runs, the 465 watched places took 0.004 s of processor time a sample;
the call chains of the 70 threads that were waiting, 65 of them the
graphics driver's, took 0.06 s, and 0.2 to 0.4 s by the clock on that
machine. The driver now has the sampler work out the first thread's
chain only, the game's own (`quick_chains` in `drive.py`; a run says so
in its `drive.log`): the stops fell to 0.03 to 0.12 s. The chains need
nothing from the stopped process (they are worked out from a copy of each
stack), so link.py could do them after the run goes on, which would serve
every sampled run.

Outside a fight the driver now takes a sample a second whatever `--sample`
says, and the run's own interval in a fight and for 150 ticks after a hit
(`Driver.sample_rate`).

What is left is drawing. In round 404's run f, from 2,500 to 6,400 s of
the run, 93 per cent of the main thread's 3,672 samples were in the
graphics device and 80 per cent were waiting for the host's driver (half
of them in the game's indexed draws, 13 per cent in its reads of the
visibility tests, 14 in clears). In a scene the same runs make 30 ticks a
second, in play 4 to 8. Fewer drawing threads in the host's software
driver do not help on a busy machine: at the same menus a run with the
driver's own count made 1.5 to 2.8 frames a second, one with
`LP_NUM_THREADS=4` 0.7 to 1.6 and one with 0 0.3 to 1.0.

The second level's console was the other wait. The kept script's action
presses there are many, since the device test's end varies, and the walk
to the lift began only once all were made: 3,500 ticks after the test had
passed in round 404's run f. The driver now drops the presses still to
come 20 ticks after the level's start-up thread is in script 72, the wait
for the lift (`Driver.level2_lift`). In the four runs that had it first
the ride began at ticks 6,571 to 6,891, against 9,741 to 10,958 in round
404's six.

**The view on the floor.** What the view holds sets the cost of a frame:
on the same ramp a run made 4.4 ticks a second with the view level and
7.6 to 7.9 with it on the floor. So the driver looks down to 60 degrees
below level (`rest_down`) in a long stand (300 ticks after the last hit),
and on the walk before goal 46 while no enemy is read within 12; it
levels the view again at 9 (`quiet`, the distance of a fight), at a hit, and before a fight's
first turn (`Driver.rest`, `Driver.quiet`, `Driver.risen`). The up and
down pushes are timed and their degrees a tick learned (`Driver.tilt`):
a push held at full deflection until the view read right went from one
stop to the other, 170 degrees in 12 ticks. What a push turns a tick
differs by half from one to the next, so a turn of 40 degrees or more
goes four fifths of the way first; and a fight that finds the view more
than 25 degrees up or down of its enemy makes one such push before its own
small ones.

The older rule that turns the view away to the side when the game crawls
(`pace_low`) now waits, with the view on the floor or past goal 46, for
less than one tick a second: on the loaded machine a run turned away and
back again all the way down a ramp.

## What an enemy sees, and whether a burst arrives (round 406)

Round 405's runs fired hundreds of bursts at enemies that did not fall,
and two of its frames showed why: the bursts went into a wall a step
ahead. The driver knew where an enemy stands and not whether anything is
in between. It reads more of each actor now, and what the unit's own
weapons hold (1,961 more watches, 2,496 in all):

- **How well it sees the unit** (`sight`). An actor keeps a reference to
  each object it knows of (`include/props.h`: the pool `g_502418`, 0x3c
  bytes each, chained from the actor's +0x58 by their +0x2c): the object
  at +0x20, and at +0x27 how well the actor sees it now, 0 for not at
  all (`src/unknown_265cb0.cpp` takes under 1 for not visible). The first
  20 of the chain are read (the newest comes first, and beside friends an
  enemy knows of a dozen objects and more: with 8 read, 97 of the first
  two runs' 100 enemy readings gave no answer); the one whose object is
  the player's unit is the answer, and a chain that ends without it is
  one too: that enemy knows nothing of the unit. A wall between two
  units hides each from the other, so an enemy that has not seen the unit
  for `unseen` (45) ticks is passed over (`Driver.hidden`): no fight
  begins for it, and one that is on ends when no other is near. Within
  `step_away` (2.2) it is still fought, until it has not seen the unit
  for 150 ticks and nothing has hit the unit in as many (run e stepped
  back from one 1.6 away behind a wall and walked up again for 1,200
  ticks). One whose chain is longer than what is read is fought as
  before. (0 can also mean an enemy that has not noticed the unit yet; the
  walk goes past it.)
- **Its body and shield** (the same four numbers as the player's, at its
  unit's +0xe4). A target that loses nothing to `dry` (4) full bursts is
  left alone while it stays where it is, whatever stands between. The log
  gives what a fight took from its targets, and each target's sight and
  what it has left.
- **The rounds left** (`rounds`: the weapon in the unit's hand by its
  number at the unit's +0x212, its four weapons' handles from +0x218, and
  the first magazine's two counts in each). Bursts that did an enemy in
  plain sight no harm turned out to come from an empty weapon, with 99
  rounds in the other. A dry weapon is now changed at once for one that
  has rounds. With both dry the unit goes to where an enemy fell within 7
  of it and holds the action button there for its weapon (`Driver.take`,
  the `take` option). Run k did so once, at volume 40, and got one; it
  read no round and did no harm.
- **The aim follows the game's pace** (`Driver.look_push`). The view turns
  by time and not by ticks. In round 405's runs, at 2.5 to 5 ticks a
  second, the shortest push at half deflection (one tick) turned the view
  7 to 11 degrees at the median where 4.5 to 5.8 were wanted (663 pushes
  in six runs), past the target and back again. Where one tick at half
  would pass the target, the push is now made at `fine` (0.38; the
  stick's dead zone ends at 0.275, `src/unknown_1248b0.cpp`), its rate
  learned apart. At the console's 30 ticks a second it is the other way
  round: this round's quick runs (24 to 28 ticks a second) turned 0.3
  degrees a tick at half and 1.4 at three quarters, 102 of 123 pushes to
  the side turned less than half of what was wanted, and 20 fights fired
  41 bursts. So a push may last 0.4 s of the game's pace, a wide turn
  1.5 s, and where half would not turn 0.6 of the way in that time the
  push is made at three quarters, up and down as well. Over 12 ticks a
  second a turn of more than 70 degrees is made at full deflection, and
  so is a tilt that would take three quarters over 20 ticks.
- **Close by.** The unit steps back from a near enemy while its view is
  still coming up or down too (run c stood under one for 34 ticks). A
  blow reaches 1.5 (1.3 before). A retreat that finds an enemy within 1.5
  turns on it, and that fight now goes on until none is within 3.0 (run b
  turned to one and away again five times in 200 ticks, without a blow).
- **A retreat goes away from the enemies.** Of the trail's places where
  the shield was full it takes the latest that is at least 1.0 farther
  from every enemy near than the unit is, where there is one: after an
  earlier retreat the trail doubles back, and run b went "back" into the
  room its enemies stood in. And when a place up a stair is not reached
  from the floor below, the path's other places up there go with it
  (`skip_place`; run e pushed at five of them for 100 ticks each).

**Back and forth before a known way's place.** A known way was given up
after three pushes in a row that moved the unit under 0.3. Run c was
knocked off the low platform before volume 13 to the floor beside it and
pushed at the way's first place, up on the platform, for 3,700 ticks: each
push moved it 0.58, from one spot to another and back. Now four pushes
that bring the unit no nearer to a place send it on to the way's later
place nearest to it (three times a goal, then the way counts as blocked);
c went from there into volume 13 within 640 ticks of the change.

**Watches that come in while a run goes.** A run's watch list was fixed
when it started, so a driver loaded again could not read anything new.
Where link.py's view has `watch` (its round 341), the driver now adds its
file's watches when it is loaded again, and its log says how many cannot
be read; with an older link.py the new places stay unread until the next
run.

## The look tests answered as they come (round 406)

`tutorial.txt` pushes the look stick for the second level's four look
tests at 670, 690, 710 and 730 seconds of the run. Two things are wrong
with a time in seconds there. The first test begins at about the level's
game tick 525, so a slow run's pushes come before it: this round's first
run from start-up, on a machine loaded to 175, made 0.6 to 2.5 ticks a
second in the level's opening, was at tick 377 when the last push had
gone, and could not get on. And a quick run stands and waits: one that
began the level at 231 s had its first test waiting from about 260 s.

A run with the driver answers the tests itself now
(`Driver.level2_looks`, the `looks` option). As the level begins it drops
the script's pushes (none is made yet) and watches the level's start-up
thread, script 76: while it waits in script 61 the push is up, in script
62 down, full, for 4 of the game's reads the first time and 6 after that,
as the kept script has them, and again after 60 ticks while the same test
still waits. Once the thread waits in script 69, the walk test, the rest
of the script goes on from its step forward. In the first two runs that
had it the four tests took 5 and 7 pushes; one was through them at 248 s
of the run, where the script's last push comes at 733 s. A run without
the driver plays the script as before, and so does one whose script
threads are not read.

## Into volume 17, and on to the outer lock (round 406)

Script 349 waits for one volume after another from 17 on. Round 405's
runs ended on the stair before volume 17; what lies past it, in the
start's frame (x forward, y left, z from the start's floor):

- **Volume 17** is a floor 4.0 below the start, over the room volume 42
  is in. Its stair begins at (19.3, -48.8), climbs west to (15.6, -49.5)
  and comes back east along y -47.6; round 405's known way holds. As the
  script leaves its wait it clears global 24 (script 346 set it at volume
  43), so the driver counts the volume from that as well: enemies on the
  floor push the unit off its open edge within a second or two, before
  the walk had seen it inside.
- **Volume 41** lies south of it. The straight way, over the south end of
  volume 17's floor, is a dead end: a wall 0.7 north of the volume's own
  edge, which held two runs for 4,000 ticks and more. The way goes east
  out of volume 17 to (23.5, -45.4), south along x 23.3 on the same floor
  to (23.3, -51.3), and by (24.2, -52.2) and (25.7, -54.2) into the
  volume's east side, all 4.0 below the start. (A second way, farther
  east, goes up a low step at (27.0, -46.0) onto a floor 3.3 below the
  start; the step held run e for hundreds of ticks.) `LEADS` has a line
  from the dead end back north. Script 349's next wait is for volume 40
  and a squad's strength together, which its thread's frames show, so
  the driver counts volume 41 from that as well: run b was driven out of
  it before the walk had counted it.
- **Volume 40** is reached over the floor 4.0 below: (24.2, -52.3),
  (25.7, -54.2), (27.0, -57.1), (29.8, -57.9). Run b read ten enemies
  there, some of them shooting down from the platform south of it.
- **Volume 39** is on that platform, 1.5 over volume 40's floor. The
  floor below ends in walls at y -64.7 and at (22.0, -60.6), and at the
  platform's north edge even a crouched jump from the lip at its foot
  (25.3, -59.9, -3.6) is stopped. The way up is an open stair on the
  east side, which the walk passes under without touching: it comes down
  north along x 31.4 from (31.4, -62.6, -2.07) and ends at a landing at
  (31.1, -60.0, -3.05), 1.0 over the floor. A jump from (31.2, -58.5)
  reaches the landing; then up, and west along y -63.5. (Run b got up
  that way after several tries; run k, under fire there, had not when its
  time ended.)

- **Volumes 18, 24, 19, 20, 32 and 34** lie on one floor 2.0 below the
  start, and run b found its way through them by the search, with no
  known way: from the platform west and up by (25.3, -64.0) to 18 at
  (20.0, -67.2); round the wall south of it on its west side by
  (17.8, -66.9), (17.9, -67.6) and over something low at (18.5, -68.5)
  into 24 at (19.3, -68.7); east along y -68.7 into 19 at (27.0, -68.2);
  by (29.7, -71.2) to 20 at (32.5, -66.3); past a wall at x 38.8 by
  (41.0, -65.7), (41.6, -68.4) and (40.9, -69.4) into 32 at
  (41.0, -70.7); and on by (43.1, -73.4), (45.4, -75.1) and
  (47.9, -76.7) into 34 at (48.8, -78.1). (In the driver's `HINTS` since
  round 407.)
- **Volume 34 is a lock** (script 369): once the unit is in, the door
  behind it, device 440, loses its power and the outer one, 439 at
  (49.4, -79.2), opens. The game saves at volume 32 as it begins. Volume
  35 counts from the corridor of 32 already, at (42.6, -73.7), since its
  box is tall. Then volume 4 alone is left before the structure's index 3.
- **The way outside to volume 4.** The outer door opens on an edge, and
  the way is over it: 2.0 lower a floor goes back north under the lock.
  From (49.7, -80.5), once down, by (49.2, -78.7, -4.2),
  (47.0, -75.8, -4.4) and (46.6, -70.7, -4.4) up to (45.1, -69.5, -4.1),
  then west along y -70 on the floor 4.0 below the start, by
  (38.6, -69.7), (33.7, -70.1) and (30.9, -70.8), to (28.5, -72.9). Off
  that floor's other sides, at (50.7, -82.0) and (46.0, -81.3), there is
  nothing: two of run b's walks ended there, 4 to 6 lower, with its save.
  From (28.5, -72.9) on by (24.5, -72.9), (23.3, -78.0) and
  (19.7, -77.6) into **volume 4** at (20.7, -80.0). Three enemies held b
  on that floor for 17,000 ticks.
- **The structure's index is 3** from there (tick 111,646 in run b): the
  scripts 349, 366 and 369 are over, and the game saves. The driver's
  list ends with volume 4, so it stands there. With a longer list tried
  in run b's last minutes it went on west through volume 29 at
  (16.3, -80.8), down through 23 at (9.1, -77.4, -6.9) and by
  (-3.0, -67.2, -13.0) into 21 at (-8.8, -67.8, -13.0). What waits for
  the player there is in the next section (round 407).

**Jumping up to a place.** A known way's place may be marked `"jump"` as
its fourth part (round 406). The walk never takes a way up there; it
comes to the place before it, and from that one makes a single push with
the jump button, and the crouch button held in the air: that reaches 1.3
where a plain jump reaches 1.08. Not up, it goes back for another run at
it, twelve times at most; up or past the place, it goes on from the later
place nearest to it.

The actors' lines in the driver's log give each one's place in that frame
now: where the others stand is floor. The step east of volume 17 and the
stair to volume 39 were found that way: one enemy had come down the stair
and stood at its end for 500 ticks.

## The structure 3, from its scripts, to the level's end (round 407)

What waits for the player past volume 21 was not known after round 406,
and its run b spent its last 10,000 ticks on a search for volume 48.
The scripts' own bodies say it (link.py's `--script-body all`, read
again from round 400's kept output; by number and kind, as before).
Script 387, the level's own, starts scripts 373 and 376 as the structure's
index becomes 3, and calls script 380 last:

- **Volume 29** (script 373): the player in the box. Two groups of
  enemies are placed round it. Then the wait is not for a place: **a
  group down to 0.35 of its strength or less**. Only then does device 424
  open, the door in front of volume 21. Run b searched round it for 1,100
  and 500 ticks as round a wall. A walk that goes past the enemies on the
  slope is stopped there until they are down.
- **Volume 23**, on the slope between, is no wait for the player: script
  373 tests a squad of its own there, for 20 s at most.
- **Volume 21** (script 376): every player in the box, one alive. Device
  424 shuts behind them; the game saves; device 425, on the box's other
  side, is opened with a blast.
- **Volume 31**, the hall beyond: any player in it. Then **within 4 of
  device 427**, a door that opens by itself for a unit from then on.
- **Volume 26**, the floor of a lift (device 410) at
  (-42.6, -56.2, -12.0): every player on it. The lift goes down.
- **Volume 22**, round its lower end, 27.0 below the start (script 380):
  every player in it. The game saves, and the level's last group is
  placed. **When none of it is left**, and after about 300 ticks more,
  the level ends.
- **Volume 48 kills.** It is the drop under the way to volume 21, from
  2.3 below that floor on, and read as on in all eight of round 406's runs
  that came to this level.

`GOALS` goes on past volume 4 by these now: 29, 21, 31, 26, 22 and
`"last"`, the last group. The scripts' frames count the waits
(`Driver.told`), as they did volume 41's: a unit driven out of a box again
is not sent back into it. Before device 424 the driver walks as far as the
door, and as long as it is shut it goes for the nearest enemy
(`Driver.hunt`: a straight walk to where one stands, then the search, the
fight taking over when it is near); the same is all it does at `"last"`.

**Past volume 21 the way was planned before a run had been there**, with
`ways.py` (next section). The two platforms of that hall, 13.0 and 10.0
below the start, have a gap of 5 between them, no floor of the structure's
joins them, and the floor under the gap leads up to neither the second
one nor the lift. What joins them is **an arm of the big gun in the hall's
middle** (device 412): a part of that machine's own shape, 10 wide and 24
long, tilted up by 8 degrees. The way goes from (-15.5, -63.4, -13.4) onto
it at (-16.7, -63.6, -12.8), by (-27.0, -57.5, -11.0) to (-34.4, -52.1,
-10.1), down to the floor of 12.0 below at (-35.5, -52.2), and by
(-41.0, -53.8) through the door (device 427, at (-41.6, -54.8)) onto the
lift at (-42.6, -56.2). At the lift's lower end the hall of the last group
is out through the same side, by (-41.0, -53.8, -27.0). Script 376 sets
the gravity to 0.75 of what it was as the door opens with its blast, and
back to 1 as the lift goes down (its script function 127): a jump goes a
third higher there.

**Runs j, k and l walked it**, and it holds, but for three things that the
map alone does not tell:

- **The arm moves.** Its floor was read up to 4 apart in height at one
  place, so the places on it have no heights in `HINTS`: with them the
  driver took itself for under or over the way.
- **The way down off the second platform** has to end under its edge, at
  (-36.2, -52.25, -12.0). At x -35.5 run j was held on the edge, went off
  it to the south and stood on a floor at -20.0 that no way leads up from.
- **The lift goes down under the unit** some 30 ticks after it stepped on,
  so volume 26 counts as passed once device 410 moves.

**The level's end.** The last group is 8 enemies (squads 97 to 101),
with 3 friends that stay at the hall's side. Rounds decide it: run l
came there with 111 and beat the group at the first try, run j with 105
and 180. Run k's save at the lift's foot was made with both its weapons
dry, so each of its lives there began dry, and the group set it back
seven times. A unit should come to the lift with rounds; the driver has
no rule for that yet. In run l the last fight took 2,680 ticks, from
volume 22 to the last one's fall. Script 387 was past script 380 172
ticks later, with the shield filled up, and the closing scene began.
`GOALS` ends in `"end"`: from there on the driver sends nothing and only
logs what is loaded next. What counts is script 387 asleep outside
script 380. "Script 380 not in its frames" was wrong: four frames are
read of a script, and its wait on the last group is one deeper at times.
Run k took such a reading for the end, stood still and was set back.

**The ways from volume 18 to volume 21** are in `HINTS`: run b's walk,
with its search's wrong turns left out. The way to volume 35 is the way
out of the lock's outer door and back under it, since the box is tall
enough to hold both floors and that way leads on to volume 4.

## Planning a way before a run has been there (`ways.py`, round 407)

Rounds 401 to 406 found each way by a search in a running game, some of
them after thousands of ticks. `ways.py` plans it from the level itself:

```
python3 port/play/ways.py --data FOLDER --structure 3 \
    --region=-46,25,-88,-45,-16,2 --machines 23,0,7 -- \
    -7.7,-67.1,-13.0 -41.0,-53.8,-12.0 -42.6,-56.2,-12.0
```

It reads the user's own map file in place (`FOLDER/maps`; the level is the
one with `--volumes` trigger volumes, 52 for the third), lays one
structure's collision mesh out on a grid with port/online's
`menu_fight.py` (lane 14's round 268), and prints the cheapest way between
the places given, in the start's frame, as `HINTS` has them. It writes
nothing and prints numbers only. The command above takes under 2 seconds.

- `--region` (x0,x1,y0,y1,z0,z1) keeps the grid to what is needed; a
  surface that reaches out of it is cut at its sides.
- `--machines` adds the shapes of placed machines: the structure's mesh has
  neither doors nor lifts nor the gun's arms. `--list` gives the machines
  in the region with their numbers, `--boxes 21,26` the corners of trigger
  volumes. A shape stands as the model has it at rest; an animation may
  move it.
- The third level's structures by index: 0 holds the start to volume 0 and
  volumes 43 to 4, 2 the rooms between volumes 0 and 2, 3 all past volume
  4 (the driver's log has the switches). Another level needs `--frame`,
  the start's place in the world and its facing, which that log has too.
- What it was checked against: the 125 steps between the places of the
  known ways from volume 42 to the lift, most of them walked by runs. 124
  have a planned way as short; the other is the jump before volume 39. The
  ones past volume 4 need the shapes of the car, the gun and the lift
  (machines 23, 0 and 7).
- What it does not know: enemies, crates and other loose things, doors that
  are shut, and ledges that only a pushed-up crouch passes.

## A fight aims at one that sees the unit (round 407)

Round 406's run j was set back 20 times to one save because the fight
turned to the nearest enemy, which had not seen the unit, while another
one shot it. `Driver.fight` takes the nearest **of those that see the unit**
now, unless one is within `step_away` (2.2); a target that has stopped
seeing the unit is left for one that does. From the second set back to one
save on, the view is first turned to where the one stood that last hit the
unit, and the stand there is 300 ticks at most (before, 300 more for each
set back, 1,500 at the most, which changed nothing).

Three smaller rules came with it:

- **Script 346's two squads cannot die** (its script function 293) from
  volume 43 until device 445 or 446, the doors past volume 42, are 0.3
  open; lane 6's round 345 found the same. No burst is fired at them
  before that (`UNDYING`), but at one within 2.2.
- **A weapon taken from an enemy** counts as dry after 10 full bursts that
  do no harm; 40 were allowed before.
- **The way to the next volume begins inside each box** from volume 2 on
  (lane 6's round 346): 5 ticks inside count, not 30.

## The jump before volume 39 (round 407)

Runs b and k of round 406 and run c of this round made 11 clean tries at
this jump, up to a landing 1.0 over the floor with nothing below it. What
their logs and the level's collision mesh say:

- **The run-up has to be short.** Four tries began at y -58.6, about 1.2
  before the landing's edge: one came up, two were over the edge in the
  air, one went off to the side. Seven began up to 0.4 farther back, and
  all came down under the landing. A place of a way counted as reached
  within 0.45, so most tries began too far off. The place before a
  `"jump"` is now reached within 0.15, by up to eight short pushes
  (`Driver.arrived`).
- **Two tries were cut off in the air.** In run k a hit began a fight,
  whose first act is to drop the steps still to come: a jump that has
  begun is now let end before any fight or retreat. In run c the driver
  read the unit 0.3 over the landing after 37 ticks, took it for up, and
  its next push turned it off the edge: a jump is now judged after 50
  ticks, when it is over (one lasts about 46 on the flat).
- **The way aimed at the landing's west corner**, x 31.1, where the mesh
  has it from 31.0 to 32.3. **Its west part cannot be jumped onto.** Run j
  of this round made eleven tries, all from the right distance: from x
  31.48 to 31.70 none of seven came up, each stopped at the edge and slid
  along it to about x 31.2; from 31.73 to 31.84 two of three did, and the
  third had its view 12 degrees too far that way. Something stands there
  that the collision mesh does not have. It held the unit at (31.8, -61.0)
  too, on its way west to the stair's foot, both times it was up, and the
  way round it is north, by (31.5, -60.15). **The jump is now at x 31.9**,
  and from there the first try, the eleventh, came up. Run k's first try,
  from 31.80, did not come up and its second did; run l's from 31.76 did
  not, and the one from 32.02 did. So between 31.73 and 31.84 it is two of
  five, and from 31.9 on every one.
- **The view has to be right.** The walk stick's few hundredths to the
  side that would make up for a view 6 to 12 degrees off are too small for
  the game to read. Before a jump the view is turned to within 5 degrees,
  by six look pushes at most (`face`, with `close`).
- **The run-up's own place used up the way's tries.** A unit within 0.45
  of a place but not yet at it counts as under or over it, and four of
  those end the way for the search. Standing 0.3 beside the run-up's place
  at its own height had counted. It does not now, and a way with a jump in
  it has twelve such tries.

Run j was in volume 39 twice: at 1,171.9 s, before these last three
rules, and at 2,345.1 s, with them. Runs k and l, from start-up, were in
it at 2,774.2 and 2,240.0 s.

## What a slow view's threads do (round 407)

Where a view slows the game to a crawl (`pace_low`), the driver pushes
the look stick away from it (round 404). Lane 4's round 370 asked what the
run's threads do while such a view is still up, since that tells whether
the drawing works all that time or waits for a processor. So before the
push the driver now writes down where the unit stands and which way it
looks, reads each thread's running and waiting time from the kernel
(`schedstat`), and reads them again 20 seconds later; the line in
`drive.log` gives both sums and the six busiest threads
(`Driver.slow_view`). Then the look push comes as before. Without a
process number of the run (a driver used by itself) there is no wait.

## Two faults before the play begins (round 407)

**The second level's control.** Run b stood 0.62 from the middle of
volume 5 and pushed at it twelve times without moving: something beside
the control's box held the unit, and the lift never came. Run c had come
to the same box from the left. So a walk to volume 5 that moved less than
0.05 and ended outside the box now goes back and round by two places on
run c's way (`CONTROL_ROUND`), one push at each, and then to the middle
again; and the driver gives the walk 24 pushes, not 12.

**The opening scene taken for the play.** The next level's play begins
when the game's tick goes back, at the opening scene's end (from about
6,400). Run d's first look at the new level came while the tick was still
the second level's last, 7,064. So the drop to 1 at the scene's *start*
was taken for the play: the driver pushed at a unit no push moves, and the
start frame it took in the scene faced 0 degrees, not -57.5, so every
known way would have been turned by that much. A level just loaded reads
0 to 27 ticks in every other run. A load read above 1,000 now waits for
one drop more.

## The difficulty asked for is not always the one played (round 407)

The difficulty screen opens on **the difficulty chosen last**
(`c_difficulty_list::v1`, `src/unknown_2c4e9c.cpp`), which the game keeps
in its preferences file on z: (`function_121060`,
`src/unknown_120d80.cpp`), and the list goes round at its ends. A game
with no such file begins on normal. `--difficulty` always counted its taps
from normal. So a second run on a kept cache (`--cache`) that asked for
easy, one tap up, went from easy round to legendary, and a third from
legendary to heroic.

Five runs called easy were not: c and i of round 406 and d of round 407
played legendary, j of round 406 and e of round 407 heroic. Every run of
rounds 403 to 407 whose log is kept fits the rule (a run from kept saves
deletes the file first, so the run after it begins on normal again).

- `run.py` now reads the difficulty the kept cache remembers
  (`remembered_difficulty`) and counts the taps from there. The settings
  line says so when that is not normal.
- The report of a run with the driver gives the game's own difficulty in
  the play, and says in capitals when it is not the one asked for.
- A run from kept saves plays the difficulty of the save, whatever is
  asked for.

## Cover, and what is left in an energy weapon (round 407)

**Places out of sight.** On volume 17's floor the game writes a checkpoint
in a doorway, at (19.75, -45.49), open to the room its enemies stand in.
A run set back there has no trail to go back along, and enemies set run c
back to it 14 times. `COVER` in `drive.py` now holds ways to two places
out of their sight, each with the box from which its first step is
straight: the corner behind the doorway, (17.75, -43.2), and one beside
the volume's south wall, (21.75, -48.7). They come from the collision mesh
and 2,916 readings of where that floor's enemies stood in the first 1,000
ticks after a set back, in four runs: those places see 22 in a hundred of
the doorway and 3 or fewer of the two corners. A first choice was wrong,
since the map counted a place inside a pillar as seen from nowhere: a
place's own surroundings have to be free too.

**The doorway's corner is the better one.** Of run j's retreats to it
from the room the two that came round the loose thing before the doorway,
at (21.0, -45.4), were there in 200 ticks and had a full shield about 60
later. Of its seven to the corner in the room, with the enemies coming
after it, five were its end. So from the room's near half the way is back
out by (21.9, -44.35) and (21.1, -44.45), and the room's own corner is for
a unit south of y -47.4. Both this way and the known way to volume 41 now
pass the loose thing on its north side: run k, going in by y -44.7, was
held against it at (21.13, -44.61).

**On volume 39's platform the cover is the stair** the unit came up by:
none of the 42 places its enemies stood at in run j sees any of it, from
(31.45, -62.4, -2.2) down to the landing. From the platform's east half
the way goes round the stair's head, at (31.5, -63.3).

**Before volume 21 it is round the corner at the ramp's head**, at (13.2,
-81.9). A second group comes with the opened door. Of the 139 places run k
read it at, all see the ramp's head up to x 11.5, and 4 in a hundred see
the hall from x 12.5 on. Before this place was known run k went back to
(10.8, -77.2), was hit there from 8.9 away and was set back. With it runs
j and k had a full shield some 190 to 240 ticks after each retreat. Two
older rules had to give way to a known cover: a place more than 1.0 over
the unit was dropped (a ramp leads up to this one), and a body still
falling sent the unit back to an older place of its trail, down among
those that shot at it.

**Before volume 31 it is the south corner of volume 21's room**, at (-8.3,
-68.3), beside the door that opens with a blast. The game writes a
checkpoint in the middle of that room. The 91 places where runs k and l
read the hall's first group see 80 to 91 in a hundred of most of the room
and of the platform before it, and 11 of that corner.

**Against the level's last group it is the pocket on the west side of the
hall's near end**, by (-40.4, -50.0) and 0.5 down to (-41.7, -49.6): seen
from none of the 108 places where runs k and l read that group, while 50
to 75 in a hundred see the ground before it. Straight at it from the north
a corner stands in the way, and run k was held there once.

**The charge.** An energy weapon has no rounds, so it read 0, like a dry
weapon. The share of its charge that is spent is at +0x184 of the weapon
(`function_101db0` adds each shot's), and what is left now counts as
rounds, in hundredths. A full one still reads 0.

**The second weapon.** With no enemy near, the second weapon dry and 60
rounds or fewer in the first (`take_under`), the unit now takes one from
where an enemy fell. It changes to the dry one first, since the button
changes the weapon in hand for the one on the floor. Before, both had to
be dry.

**Weapons the level keeps.** Before volume 17's floor stand two rows of
four placed racks, script objects 451 to 458, at x 18.3 to 18.9 north of
the doorway and at x 20.1 to 20.7 south of it (`ways.py --list` shows
them). Run j, both its weapons dry, was pushed against the first row and
came away with 240 rounds, by the button that takes a weapon, held at
(18.58, -42.70). `ARMS` holds the ways there, from outside the room and
through its doorway, one from the head of the stair at volume 17, and one
to the second row, where it later took one with 220.
A unit with 100 rounds or fewer in both weapons (`arms_under`), its shield
up and no hit for 150 ticks, goes there first: to each place once in 3,000
ticks, and again after a set back.

## Smaller rules of the driver (round 407)

- **Any drop of the shield or the body is a hit.** Until now a drop of
  0.02 of the shield or less between two samples was none, and with the
  shield gone nothing was. Run j, the first to come to volume 39's
  platform in this round, spent its last 1,640 ticks there without a
  burst, 213 rounds in hand: small shots took its shield from 0.25 to
  nothing and then its body, the driver saw no hit, so it never fought
  from there, and the run went back to volume 17's floor (1,280.2 s).
  Every driver since round 404 had this fault.
- **A target is kept through a sample without sight.** It counts as
  seeing the unit for 40 ticks after it last did, and a new one is kept
  for 60. Run j had swung between two enemies 20 to 36 degrees apart for
  80 ticks under fire and fired nothing.
- **A fight that goes well goes on.** One with the shield at 0.8 or more
  ended after 150 ticks, meant for bursts that do no harm; now it ends
  150 ticks after the last harm done.
- **Three enemies that see the unit** within the fight's range begin a
  fight before the first hit (`crowd`); samples come quickly while one
  within 12 sees it.
- **A look push over a stall teaches nothing.** The view turns by time, not
  by ticks. Run j's game stood 5 seconds during one push of 8 ticks, which
  turned the view 181 degrees; the rate learned from it cut every turn
  after it short, 110 ticks for 85 degrees under fire. A push with such a
  gap in it is not learned from now (`Driver.stalled`), a long push's rate
  is held to 2.5 times the short one's, and the pace is the last second's
  once a stall is over. (The stalls come from the scratch build these runs
  use, which draws in 3 seconds of every 30.)
- **A turn over 25 degrees is one long push** at 16 ticks a second or more
  (over 50 before), watched at each sample and let go within 8 degrees of
  its end. In short pushes run j took 100 ticks over 46 degrees.
- **A sample every 0.12 s** is now `--drive`'s own (`DRIVE_SAMPLE`; it was
  1 s). A look push is aimed from one sample to the next, and three runs
  of this round started without `--sample` (f, h and i) turned to an enemy
  for 200 ticks and hardly fired.
- **A sight of -1** (the enemy knows nothing of the unit) had counted as
  seeing it. It does not now.
- **Both weapons dry and no harm done** in a fight: up to the enemy for a
  blow at once, not after 4 bursts.
- **A retreat ends** as soon as the shield is full again, wherever on the
  way back the unit is.
- **Close to a volume** (`near`) the unit goes on in whatever its shield,
  but only at that volume's own height: run a had stood under volume 17's
  floor and taken itself for there.
- **Off the side of a stair**: a unit more than 0.6 below the known way's
  next place and 0.6 beside it goes back to the way's nearest place on its
  own floor, four times at most.
- **A known way given up for the search** is tried again after 1,200 ticks
  of searching.
- **The pace** is measured anew after a set back. The tick going back had
  read as a view that slows the game (run e, 915.9 s).
- **No change to a weapon that reads no rounds** after 12 bursts at one
  target while the one in hand has some: run k put away 180 rounds so.
- **On from a retreat's end under the fire of squads that cannot die.**
  Before volume 17 the driver does not fire at script 346's two squads,
  and run k stood 500 ticks under theirs at its retreat's end, until it
  was dead. After 60 ticks there it now goes on along the way, with no
  retreat for 500 ticks.
- **After a trip for a weapon the way is taken up anew**, at the place then
  nearest, and so is the line onto it when a way given up is tried again.
  Run j came away from the second row of racks with 220 rounds and pushed
  for 700 ticks at its old place of the way, behind a wall, and later
  took the same line again with the right one 0.4 away.
- **Four more lines into the known ways** (`LEADS`): two to volumes 17
  and 41, from the low floor east of the landing back up volume 42's
  slope (a placed thing 2.5 across stands in the straight way at (21.7,
  -47.5)), one to volume 40, from the room before volume 41, where a unit
  goes back for a weapon, and one to volume 21, off the deck of the big
  machine beside the ramp (-4.0), where the fights there end up.
- **The group that opens the door before volume 21 flies.** An enemy more
  than 3.0 over or under the unit was not fought; before that volume the
  limit is 7.0 (`HIGH`). Runs k and l had walked about under the group.
- **In a fight too, an enemy keeps a unit from its retreat only within
  2.2** (`step_away`; it was 3.0 there). Run j, its shield gone, stood 220
  ticks before volume 4 between two that fired from 2.5 to 2.8 away, and
  was set back.
- **The last stretch to volumes 4 and 29 is run** (`RUSH`): from 10 away,
  with 0.6 of the shield or more, there is no fight and no way back until
  the unit is inside, for 900 ticks at most (at 600 run l was stopped 0.5
  before volume 31). The same holds for the hall past volume 21: from 29.5
  to volume 31 and from 23 to the lift, and there from a retreat too, with
  a full shield. Two squads follow the unit
  from volume 35's room to volume 4's door. With the rule above run j
  turned to one of the two, broke off with its shield low and was caught
  again, six times in 580 ticks and for one burst, within 4 of the volume.
  Its body lasted 500 ticks there without a shield; the stretch is about
  200 long, and round 406's run b had a checkpoint soon after it.
- **A retreat's end that is no cover is left at a run**, for 400 ticks
  along the way: after 60 ticks there, with the body 0.15 lower, still
  hit, and no harm done by its bursts. Run j had come down 2.0 off the
  floor its trail was on, so no place of the trail could be reached, and
  it stood in the open before volume 35 for 270 ticks, until it was dead.
  Two of the three that hit it were 10 and 12 away.
- **A fight's step has a footing** before volumes 34, 35, 31 and 26
  (`EDGES`), whose halls have open edges: it goes only to where
  the unit has walked, and there is none where no side has one. Run j
  stepped back from one 2.1 away at (49.7, -80.6), and off the floor.
- **Over a drop of the way: slowly on, not back.** A place at the foot of
  a drop had counted as missed once the unit was at the edge above it, so
  run j went back from the one past volume 34, at (49.75, -80.5), five
  times, 0.1 short of the edge, and gave the way up. A full push over it
  was wrong too: the unit flew 1.8 on, past the ledge below, which is some
  1.5 wide, and down. It goes on now at half a stick, 8 ticks at a time.
- **No walk up to one enemy** that stands after its full bursts while
  three or more see the unit and it has rounds left: 3 of run j's first 25
  such walks ended in a set back. With both weapons dry the walk begins
  after two bursts without harm, also where a grenade did some, and such
  an enemy is no longer left alone.

What a burst does, from 1,406 bursts of runs c, g, j, k and l between two
readings of one target 90 ticks apart or less (a whole enemy's body and
shield count as 2): 0.111 within 2.0, 0.041 at 2 to 4, 0.025 at 4 to 6,
0.035 at 6 to 8. How far the view was off its target made no clear
difference up to 0.6 to the side of it, so the aim was left as it is. 492
of them were made with both weapons reading empty, at 0.030 each; those
with rounds did 0.054.

A "save and quit" writes the game's **last checkpoint**, not the present
moment, and puts the run back to it. So a save asked for by hand (the
file `save-now` in the run's folder) keeps the very place where a run is
set back again and again, and a later run with another driver can begin
there. The same holds for the saves `--keep-saves` makes before volume 2:
run k's cost it 64 ticks, run l's 4,252 and the waves of script 344 again,
since the game's last checkpoint was the one before them.

## How far a run gets (round 407, 2026-12-22)

On this branch (round 406's with main 2bbe27f71 merged), with `--xbe`,
main's Vulkan device, `--port-opt 3`, no file trace, the kept tutorial
script (or `resume` from a kept save) and the driver as link.py's sample
module, at most three runs at a time. The machine's load was 44 to 114,
most of it other lanes' runs. As in round 406 the runs leave most of the
drawing out (a scratch form of the graphics folder's draw file, by
link.py's `--source`), so seconds and frame counts are not to be compared
with a whole run's. They made 20 to 30 ticks a second, and no run stopped
in a fault. The difficulty is the one the game played.

| Run | Difficulty, driver | Furthest point |
| --- | --- | --- |
| a | easy, changed as it went | play from 683.6 s; 13 at tick 6,095, 10 at 10,377 (1,075.2 s), 16 at 16,774; set back three times in script 344's waves; 46 at 23,021 (2,055.1 s); 2 at 25,837 and again at 25,397, 42 at 25,575 (2,304.7 s); on the stair to 17 and its floor, set back twice to 42, both weapons dry; ended by hand at 3,360 s |
| c | easy, one version | play from 691.4 s; 13 at tick 6,201, 10 at 9,952 (1,058.5 s), 0 at 15,245, 16 at 21,953, 46 at 28,304 (1,916.2 s); 2 at 30,713, 42 at 31,385 (2,134.2 s), **17 at 34,907 (2,262.0 s), 41 at 43,254 (2,570.2 s), 40 at 44,447 (2,615.9 s), with no set back by an enemy from start-up to there**; three tries at the jump below 39, none up; a save asked for by hand put it back to the game's last checkpoint, on volume 17's floor at 35,356; set back to that 14 times more, until its limit of 4,500 s |
| d | legendary (easy was asked for), one version | took the opening scene for the play (see "Two faults before the play begins"); ended by hand at 947 s |
| e | heroic (easy was asked for), one version | play from 676.6 s; 13 at tick 6,157 (901.0 s); killed six times by the group at volume 13's door and set back to one save; that save kept by hand; ended at 1,233 s |
| g | heroic, one version, from e's save | play from 116.2 s; **past the door where e was killed six times with no set back**: 13 at tick 6,385, 7 at 9,433, 10 at 12,267 (344.2 s); set back twice to a save at volume 10, then into volume 0 (656.3 s); set back seven times in script 341's waves, once after 15,800 ticks there; ended by hand at 2,139 s |
| f, h, i | easy, from c's save on volume 17's floor | started without `--sample 0.12`: they turned to their enemies too slowly to fire, and say nothing of the driver; set back 3, 2 and 5 times; ended by hand |
| j | easy, from the same save, changed as it went | set back eight times on volume 17's floor; 41 at tick 49,596 (2,081.6 s), 39 at 56,377 (2,345.1 s), 32 at 59,974 (2,477.5 s), 35 at 62,648 (2,575.4 s); set back seven times to the save at volume 32, twice by the driver's own steps over an open edge; 4 at 63,567 (3,468.8 s), 21 at 70,591 (3,744.6 s), 31 at 71,961 (3,885.6 s); off the hall's second platform to a floor with no way up, and back by a save asked for by hand; **the lift at 72,228 (4,102.9 s), the last group from 4,217.4 s**, three of its eight enemies left at its limit of 4,300 s |
| k | easy, from start-up, changed as it went from tick 14,900 on | play from 690.3 s; 13 at tick 6,638, 0 at 12,001, 16 at 17,541, 2 at 26,765 (2,044.0 s), 17 at 31,989 (2,474.4 s), 39 at 40,002 (2,774.2 s), 35 at 48,984 (3,110.4 s), 21 at 58,851 (3,672.5 s), **the last group from 64,578 (3,931.7 s)**; set back four times before volume 17, once each after volumes 29 and 21, and seven times by the last group, one of them while the driver stood still (the end's rule, above); its limit of 4,700 s |
| l | easy, from start-up, changed as it went from tick 1,800 on | play from 676.3 s; 13 at tick 6,903, 0 at 14,009, 16 at 17,954, 2 at 24,723 (1,840.2 s), 17 at 25,661 (1,878.2 s), 39 at 35,493 (2,240.0 s), 35 at 43,705 (2,543.9 s), 21 at 52,406 (2,872.6 s): **from start-up to there no set back by an enemy**; set back three times before volume 31, then 31 at 54,117 (3,085.7 s), 22 at 56,416 (3,169.8 s); **the last group down at 59,098 (3,278.1 s), the level over; the campaign's next level loaded at 3,461.4 s and its play begun at 3,541.5 s**; a save there, and first steps in it; its limit of 4,000 s |
| m | easy, from that save at the next level's start | with a scratch driver: see "The next level" below; its limit of 600 s |

(Run b never came to the next level: something beside the second level's
control held its unit.)

Fights, by the drivers' logs: c 172 (1,373 bursts, 43.7 of body and
shield taken, a whole enemy being 2), a 91 (614, 38.5), g 64 (307,
13.6), j 168 (1,283, 65.7), k 153 (1,366, 92.7), l 117 (986, 67.3), m 14
(83, 3.5). A burst took 0.032 in run c, whose driver was this round's
first, and 0.068 in runs k and l. Run l, the one that finished the
level, had its driver changed under it some forty times. So its time is
no measure of the final driver, which **has not yet been run from
start-up unchanged**.

What the kept frames show, in words: the second menu's animation, a blue
grid with ships in outline and red marks; the level's opening scene, a dim
grey hall with a pillar, lit desks and three figures; from volume 17's
floor, a raised platform with panelled sides and a clear rail, a winged
figure in green armour crouched on it with a long weapon, and dark steel
walls with lit strips. Frames kept later in the round are black: the
scratch draw file had left that part of the time's drawing out.

**The next level.** It has 132 trigger volumes and four structure
switches (by volumes 0 to 3, between structures 0, 1 and 2), against 52
volumes before. It loads 177 s of a run after the third level's closing
scene began, and its own opening scene is over 2,234 ticks later. The
unit stands at (-592.15, -629.95, 1.57) in the world, in volumes 9, 10
and 11, with four of squads 0 to 2 beside it. The driver has no goals
there yet: it stops at `"end"`. In runs l and m a scratch driver went on
from there with the driver's own walk, fight and retreat, by a way from
`ways.py --volumes 132 --structure 0`: out by the gate at (9.2 to 9.9,
4.05), down to -1.56 at (10.45, 11.45), and on by (10.45, 16.45) to
(12.25, 23.65), as places from the start with the world's axes. Squads 5
and 8 stood there first, then 6 and 7 came. Run l fought ten times in
4,900 ticks (111 bursts, 4.6 of body and shield taken) with its body
whole. It then stood under one of squad 7 that fires from a place 1.7
higher, at (9.2, 31.7), and found no way up: that is a ramp, by the
planner, from (7.45, 28.65) by (7.65, 31.05) to (8.25, 31.45), not yet
walked. Run m met the same waves and those after them, squads 9, 14 and
17, and all of them fell, with its body whole and no set back. It did
only a small part of that itself (14 fights, 83 bursts, 3.5 of body and
shield taken, some two enemies' worth); the four beside it did the rest.
Five of squad 16 were coming in by the start's own gate when its time
ended (tick 11,491).

**What its scripts wait for**, from the bodies run m read (419 scripts;
by number and kind, as for structure 3). Script 411 is the first
structure's and wakes the others. The level begins with waves and no
place to go to: scripts 404, 405 and 409 wait for groups down to one or
none, and script 406 places men by where the player is (volumes 78, 79,
129, 108 and 4). In run m script 404's first such wait was over at tick
9,909, and squad 16 came with the next. The last of these waits are
script 409's, for globals 50, 53 and 54. What follows is put here in
falling order of the scripts' numbers, since the numbers of the squads
and volumes in them rise that way from the start's on. That order is a
reading, **not yet walked**: volume 67 with nobody in 68 (377), 15 or 16
(362), 17 (357 to 361), 18 (342), 19 (338), 20 (337), 22, 23 or 130
(330), 27 (327), 21 (324), 28, 29 or 30 (312), 34 and 31 (310), 37
(297), 38 (295), 41 (287), 47 (266), 48 and 49 (262 and 264), 50 (245),
51 (230), 88 and 89 (225), 52 (221), 53 (201), 54 (197), 56 to 58, 61
and 98 (196), 63, 69, 62 and 64 (178). `ways.py --volumes 132 --boxes N`
prints where each is.

## How far a run gets (round 406, 2026-12-22)

*(Corrected in round 407: runs c, i and j asked for easy but played
legendary, legendary and heroic. What this section said of j's and k's
being two runs alike does not hold.)*

On this branch (round 405's with main 54e1c3cf8 merged), with `--xbe`,
main's Vulkan device, `--port-opt 3`, no file trace, the kept tutorial
script and the driver as link.py's sample module, at most three runs at a
time. The machine's load was 130 to 230, most of it other lanes' runs,
and fell to 52 in run k's last hour.

**These runs leave most of the drawing out.** Round 405's made 2.5 to 5
game ticks a second at such a load, and this round's first run 0.6 to
2.5: too slow for the script's look pushes. The others were built with a
scratch form of the graphics folder's draw file (link.py's `--source`)
that skips the draw calls but for the last 3 to 6 seconds of each 30, so
that a kept frame can still be a whole one. They made 10 to 31 ticks a
second, near the console's 30, and were in play after 720 to 1,140 s
where round 405's took 1,810 to 2,490. The price is fewer looks: at that
pace the samples come 7 to 10 ticks apart, where round 405's runs had one
every tick or two. Rooms its easy runs passed with no set back (volumes
7 to 10) set runs c and j back, which played legendary and heroic, and
not the two that did play easy (b and k). What the game's code does in a
tick is the same; seconds and
frame counts are not to be compared with other rounds'. No run stopped in
a fault.

| Run | Furthest point |
| --- | --- |
| k | **the committed driver, unchanged from start to end, samples asked for every 0.12 s**, easy, from start-up, 3,300 s: play from 781.1 s; 13 at tick 6,078, 8 at 9,098, 10 at 10,239 (1,337.2 s), 0 at 12,521, script 341's waves over at 14,845, 16 at 16,175, script 344's over at 21,621 (1,851.1 s); saved, quit and gone on from its save (100 s, 18 ticks lost); volume 2 at 23,345, 42 at 23,713, **17 at 25,610 (2,111.0 s), and no set back from start-up to there**; killed on its floor 65 ticks later and set back to 22,743; 17 again at 29,119; set back from 33,774 to 29,715; **41 at 38,085 (3,023.9 s), 40 at 41,355 (3,187.7 s)**; at the landing below volume 39 under fire, not up it, when its time ended (tick 43,793); 77 fights, 467 bursts; 61,843 frames |
| j | **the same driver file as k, unchanged, samples asked for every 0.25 s**, heroic (easy was asked for), from start-up: play from 761.0 s; 13 at tick 6,279 (1,026.0 s), 8 at 8,633, 9 at 9,048, **10 at 10,831 (1,600.6 s)**; set back three times to volume 7's save, then 20 times to one save the game made just past volume 10, at (15.95, -14.55), as four enemies came up; ended by hand there at 3,264 s |
| b | easy, from start-up, the driver changing as it went: play from 1,138.5 s; volume 13 at tick 6,407, 10 at 11,285, 16 at 19,816, script 344's waves over at 25,431; saved, quit and gone on from its save (100 s, 74 ticks lost); volume 2 at 27,799, **17 at 34,147 (3,007.6 s)**, 41 at 51,503, 40 at 54,722; set back from there to 34,168; 41 and 40 again at 39,871 and 42,861; 39,000 ticks in the room below volume 39 until the stair was found; **39 at 82,139 (6,066.6 s), 18 at 84,792, 24 at 86,494, 19 at 87,011, 20 at 87,292, 32 at 89,859, 34 at 90,855, 35 at 94,349 (6,587.3 s)**; out of the lock and set back to volume 32 three times; **volume 4 at 111,678 (8,022.3 s), the structure's index 3 at 111,646**; from there with a longer list: set back twice near volume 4, 23 at 113,800, 21 at 115,736 (8,552.0 s); searching for a way on to volume 48 beside it, at tick 125,992, when its time ended; 8 set backs past volume 2's door in all, and its own save; 224 fights, 1,595 bursts |
| c | legendary (easy was asked for), from start-up: play from 745.0 s; knocked off the platform before volume 13 (see above), 13 at tick 12,561; set back six times, five of them to one game save made at volume 7 with an enemy beside the unit; ended by hand at 1,812 s |
| d | normal, from start-up, one sample a second and the sound channels watched too: play from 722.3 s; 13 at tick 5,730, 8 at 7,444, 10 at 9,649, structure 2 at 11,843, 16 at 16,212; set back five times, three of them in script 344's waves; ended by hand there at 2,031 s; 42,833 frames |
| e | easy, from b's save at volume 2's door: play at 117 s; 2 at tick 30,349, 43 at 30,777, 42 at 30,986; **in volume 17 at 34,750 (510.9 s)**, held at the dead end north of 41 and at the low step; set back twice (at 51,966 to volume 43, at 48,955 to volume 17); on the way to 41 when ended by hand at 2,497 s; 46,001 frames |
| f | easy, from the same save, samples asked for every 0.12 s and all 2,496 watches: 2 at tick 32,347, 43 at 33,433, 42 at 33,973, **17 at 35,663 (706.2 s)**; set back four times; on the stair to 17 again when ended by hand at 1,074 s; 21,182 frames |

Fights, by the drivers' logs: b 224 (1,595 bursts), c 17 (57), d 45 (189),
e 116 (524), f 32 (274), j 58 (107), k 77 (467). What they took from
their targets, a whole enemy's body and shield counted as 2: d 17.8, e
24.3, f 10.6, j 2.5, k 39.0 (b began before that was read). Fights with six
bursts or more that did no harm: 3 of k's 77, 0 of j's, 18 of e's 116.

**Two runs of one driver.** Runs j and k had the same driver and went at
the same pace (23 ticks a second at the median). Volumes 7 to 10 set j
back 3 times and k not once. Just past volume 10 the same squads came up
at both: j was killed and set back there 20 times, k fought them from
about the same spot and went on. They asked for samples 0.25 s and 0.12 s
apart, but that made little difference to what they got: a sample takes
about 0.1 s itself, and while the shield fell j's came 8 ticks apart and
k's 7. (Round 407: j played heroic and k easy, so the two say nothing
about chance. This section had put the difference down to it.)

**Why j did not get past that save.** It holds the unit 4.1 from an enemy
that does not see it, with two squads around the corner. A step out, and
those hit it; the fight then turned the view to the nearest enemy, 88
degrees to the left, that had not seen the unit, while one that had stood
38 degrees to the right, and the shield was gone before the first burst.
The target is still the nearest enemy, whether it sees the unit or not.
Taking one that sees the unit first, and facing where the last hit came
from before the step out, is written down here and not in the driver: no
run could try it, since the kept save folder holds what the game has
written to the file, not this save.

**The first weapon taken from an enemy** (run k, tick 40,925, at volume
40): with both weapons empty the unit went to where one fell and had its
weapon after 255 ticks, seen in its hand in the last frame. That weapon
reads no round, and its first 21 bursts took nothing from two targets, so
the 40 bursts a taken weapon is allowed before it counts as dry are too
many.

One fault of the driver's own: b's failed five samples in a row at
3,414 s, when the way to volume 41 gained a second line while the unit
walked it (put right and checked), and stood about 600 ticks.

Frames seen before they were deleted: on the stair to volume 17 (run e),
a high hall with round yellow frames under its ceiling, a grey pillar, the
floor above with a yellow and red edge, stairs and two green lamps below;
at the dead end north of volume 41 (run b), a wall's corner, nearly
black; on the floor outside the lock (run b, 7,771 s), a wide grey hall
under a low concrete floor, pillars, a yellow and black edge, an enemy's
blue shot on its way; at volume 4 (8,042 s), a red door with a yellow
warning sign between white riveted walls; past it (8,254 s), a wall
close up, nearly black; at the run's end, near volume 21, a slanted wall
with a shot's mark in it, the whole picture one blue-green; and in run
k's last, below volume 39, a hall with planters and tall plants, lit
frames above, and in the unit's hand the weapon taken from an enemy.

Next: a fight aimed first at an enemy that sees the unit, tried in
several runs of one driver; the places from volume 18 to volume 4 as
known ways in `HINTS`; and what waits for the player in the structure 3
past volume 21.

## How far a run gets (round 405, 2026-12-21)

On this branch (round 404's with main 54e1c3cf8 merged), with `--xbe`,
main's Vulkan device, `--port-opt 3`, no file trace, `--sample 0.5`, the
kept tutorial script and the driver given to link.py by `--sample-module`:
four runs from start-up side by side (7,200 s; a, b and c easy, n normal),
a fifth (d, easy, 7,000 s asked for, ended by hand at 4,817 s to leave the
machine to the others), and three of 2,700 s begun from run a's save at
volume 2's door (e, f and g). The machine's load was 145 to 265, most of
it other lanes' runs, so a second made 2.5 to 5 game ticks (6 to 11 in
round 404): ticks are the fairer measure. No run stopped in a fault and no
run's driver failed. The driver changed during the runs (each reloads it),
as in round 404; the ways and rules above came in one after another.

| Run | Furthest point |
| --- | --- |
| a | the second level's device test at 1,200.5 s; the next level's play from 2,474.5 s; volume 13 at tick 3,947, 7 at 5,856, 10 at 7,653; volume 0 (the structure 2) at 8,653; script 341's waves over at 11,878; 16 at 12,853; **script 344's over at 15,949** (round 404's best run: 23,886); device 416 unlocked at 17,241; saved, quit and gone on from its save (106 s); on the ramp before the door at its limit (tick 17,936); 16,233 frames; **no set back** |
| b | play from 2,482.6 s; 13 at tick 3,788, 10 at 7,681, structure 2 at 8,501; 341's waves over at 12,008, 16 at 13,224, **344's at 16,303**; in the wait for device 416 at its limit; 15,200 frames; **no set back** |
| c | play from 2,493.0 s; 13 at tick 4,329, 10 at 8,689, structure 2 at 10,110; 341's waves over at 14,596 (its view stuck on its lower stop for 600 ticks, put right), 16 at 17,568; on the way to volume 46 at its limit; 16,164 frames; **no set back** |
| n | normal: **the look tests and the device test passed (1,199.9 s)**; play from 2,486.0 s; 13 at tick 4,194, 9 at 8,227, 10 at 9,351, structure 2 at 11,648; twice set back in script 341's waves (5,988 s and 6,522 s, both to tick 12,104); there again at its limit; 16,045 frames |
| d | play from 1,812.6 s (the console presses dropped sooner); a save asked for by hand before volume 13 and gone on from (105 s, 99 ticks lost); structure 2 at tick 10,276; in 341's waves when ended; 11,761 frames; no other set back |
| e | from a's save, at tick 17,263, 229.1 s in; through the ramp's group; **volume 2 at tick 19,385 (1,287.7 s)**, 43 at 19,921, 42 at 20,954; its requested save before 17 went back to 19,722 (107 s), then 43 and 42 again within 290 ticks; on the stair to 17 (0.85 up it) at 22,094; 5,448 frames; **no set back** but its own save |
| f | from a's save; **volume 2 at tick 19,466 (1,155.5 s)**, 43 at 19,612, 42 at 21,307; its requested save went back to 19,068, before volume 2's switch; volume 2 again at 19,468, 43 at 19,700, 42 at 20,212; at the stair's side at its limit; 5,419 frames; **no set back** but its own save |
| g | from a's save; **volume 2 at tick 20,345 (1,718.9 s)**, 43 at 20,686, 42 at 20,788; no save; **up the stair to the floor of volume 17 at 23,845**, off its edge again at 23,890; 5,245 frames; **no set back** |

Fights: 102 in the five runs from start-up (21, 22, 23, 25 and 11), 5,023
bursts. The easy runs a, b, c and d met no set back in 11,700 to 18,100
ticks of the next level's play; round 404's three with the fight on had 1,
2 and 0 up to volume 2, its three without 9, 5 and 2.

The runs from the save went into volume 2 four times and none was killed
there; round 404's thirteen entries ended in eleven restored saves, and
two were going at their limit. Volumes 43 and 42 were reached five times
each, for the first time. The three made 53 fights, 1,450 bursts and 30
blows. From the switch to volume 42 took 1,563, 1,835 and 437
ticks, and 738 the time run f made it again after its save.

Next: walk the known way over the upper floor into volume 17 and go on to
41 (the first place nobody has seen); teach the fight whether a wall is
in between before it fires; then one run from start-up all the way, with
the save before volume 2 left on.

## How far a run gets (round 404, 2026-12-21)

On this branch (round 403's with main b89f8908c merged), with `--xbe`,
main's Vulkan device, `--port-opt 3`, no file trace, `--sample 1`, the
driver beside each run and the kept tutorial script with its three
hand-overs, six runs side by side beside other lanes' runs, all with
`--difficulty easy`: a, b and c (8,400 s each; 296 watched places, no
actor reads and so no fights) and d, e and f (8,300 s each; 457 watched
places with the actors' reads, the fight on). All six were still going
at their limits, with no fault, and no run's driver failed. All six
passed the second level's look tests and its device test (the
start-up thread in script 72 at 987 to 1,078 s): round 403's run f's
stop there was not seen (that run was a normal one; these are easy). The driver changed during the runs (each
reloads it): everything in the section above but the scripts' waits,
the two door waits and the stand after a restored save, which were
there from the start (the actors' reads and the fight from d, e and
f's start).

| Run | Furthest point |
| --- | --- |
| a | the next level's play from 2,004.3 s; volume 13 at 2,568 s, 7 at 2,707, 10 at 2,856; **volume 0 (the structure 2) at 3,069.1 s**; outside volume 15, so script 341 never began (put right at 4,060 s); 4 set backs to volume 8's save and 5 later ones; 16 at 6,826 s, 46 at 7,692; **into volume 2 at 8,358.9 s (tick 21,096)**, its shield at 0.17 there at the limit; 9 set backs; 39,948 frames |
| b | play from 1,992.6 s; 13 at 2,529 s, 10 at 2,811; **0 at 2,878.6 s**; volume 15 at 4,090 s; 16 at 5,320, 46 at 6,375; **volume 2 at 6,945.1 s (tick 19,951)** and four times more, each ended 146 to 426 ticks later; 11 set backs (8 of them to the save before the door); 39,753 frames |
| c | play from 1,948.6 s; 13 at 2,456 s; missed the stair to volume 7 for 9,300 ticks (put right during the run: 7 at 3,770 s); 10 at 3,940; a retreat of 14 left it behind two walls (put right: the walk forward again); **0 at 4,535.7 s**, 15 at 4,585, 45 passed at 5,329, 16 at 5,663, 46 at 7,196; **volume 2 at 7,440 s (tick 34,145)** and three times more, the last going at the limit (shield gone, body 0.56); 5 set backs; 39,451 frames |
| d | play from 1,892.4 s; 13 at 2,425 s; the stair missed too (7 at 3,354 s), 10 at 3,852; one set back (3,972 s); **0 at 5,259.6 s**, 15 at 5,322, 45 passed at 6,230, 16 at 7,063, 46 at 8,180; on the way to volume 2 at the limit; **34 fights, 1,145 bursts; 1 set back**; 32,493 frames |
| e | play from 1,905.7 s; 13 at 2,520 s; the stair missed (7 at 3,572 s), 10 at 4,104; one set back (4,284 s); the view left on the hall's trees: 10 to 24 frames in 30 s for 180 s (put right by a look push); **0 at 4,876.8 s**, 15 at 4,950, 45 passed at 5,629, 16 at 5,908, 46 at 6,825; down the ramp and through the door, killed 6 short of volume 2 (7,460 s) and set back 8,892 ticks to the save at volume 16; at goal 2 again at the limit; 30 fights, 871 bursts; 2 set backs; 33,717 frames |
| f | play from 1,887.8 s; 13 at 2,469 s, 7 at 2,668, 10 at 2,914; **0 at 3,476.5 s**; 15 at 3,827 s; 16 at 4,807; 46 at 5,661 (script 344's waves over at tick 22,551); **volume 2 at 6,399.2 s (tick 28,383), the first of the six and with no set back before it**; three times in, each ended 167 to 1,122 ticks later; 38 fights, 718 bursts; 3 set backs; 37,942 frames |

Frames seen before they were deleted: inside volume 2 at run a's
limit, a dark corridor's wall with a row of orange panels, a strip of
blue-white light along the floor at the right, a lamp above, the
player's weapon low in the middle; at run c's, a wall close up, nearly
black; in the hall past volume 8 (run e), leafy trees in the middle
under a bright lamp, a ramp at the left, a marked platform in front.

Next: the room inside volume 2 (the turn at an enemy behind: longer
or faster look pushes for a wide turn, or a step away from one that
close; then volumes 43, 42 and 17 with the door wait, not yet reached),
a north lead onto the way into volume 2 (a way has one line of places:
a second way onto it wants a form), and a run of the last
quarter hour's fight rules from a level's start.

## How far a run gets (round 403, 2026-12-20)

On this branch (round 402's with main de4d9d022 merged), with `--xbe`,
main's Vulkan device, `--port-opt 3`, no file trace, `--sample 1`, the
driver beside each run (287 watched places by the end) and the kept
tutorial script with its three hand-overs, seven runs side by side
beside other lanes' runs: five with `--difficulty easy` (a to e, 6,600
s each) and two normal (f and g); then two short normal runs (h, i). Every run that reached its limit
ended at it, with no fault. The driver changed during the runs (each
reloads it): the retreat along the trail and its two fixes, the walk
begun again when its goal or known way changes, the ways to volume 0,
up to the door and past it, way places with a height, the platform's
trigger off, and goals 45 and 46 passed by scripts 341 and 344.

| Run | Difficulty, limit | Furthest point |
| --- | --- | --- |
| a | easy, 6,600 s | the next level's play from 2,021.2 s; volume 12 by the script at tick 1,568; the stand until global 19 (1,566 ticks after global 21); 13 at 4,132 (killed just after, set back to 3,537, 13 again at 4,184), 7, 8, 9 and 10 by 6,950; **volume 0 at 7,476 (2,900.1 s), the structure 2**; killed, set back to volume 8's save (5,082), into 0 again at 8,908; set back to the save after it (9,319); **45 passed at 13,103, 16 at 16,531, 46 at 21,364** (5,489.2 s), script 344's end (devices 415 and 416 opened at 22,659); searching for volume 2 at the limit; 43,551 frames |
| b | easy, 6,600 s | play from 1,988.8 s; global 19 1,864 ticks after 21; 13 at 4,464, 10 at 7,320; **0 at 7,837 (2,732.1 s)**; set back to 5,398, 0 again at 6,883; three set backs to the save after 0 (7,296 to 7,301); through the door, **the first past script 341's waves** (global 24 set at 8,812, script 340, the breach; 45 passed at 11,390, 4,430.8 s); **16 at 17,610, 46 at 24,220**, devices 415 and 416 opened at 25,337; searching for volume 2 at the limit; 44,578 frames |
| c | easy, 6,600 s | play from 1,995.7 s; global 19 1,669 ticks after 21; 13 at 4,294, 10 at 7,088; the retreat's first form stalled it (put right during the run); **0 at 17,181 (3,405.1 s)**; **the first through device 418's door** (its search, tick 24,272); killed at (37.20, -9.17), 0.6 from volume 45, set back to 17,608; 45 passed at 20,605; **the first into 16** (24,363, 4,750.5 s); set back to 24,366; 46 at 31,639 (5,930.6 s); searching for volume 2 at the limit; 44,233 frames |
| d | easy, 6,600 s | play from 1,902.7 s; global 19 1,437 ticks after 21; 13 at 4,077, 10 at 6,198; **the first into volume 0, at 8,270 (2,630.8 s)**; searched volume 1's room until the door's way was found; set back to 11,862; 45 passed at 15,497; four set backs to 15,516 to 15,523, each 300 to 2,900 ticks after the save; 16 at 19,940 (5,677.7 s); three set backs to it; walking at volume 46 at the limit; 49,513 frames |
| e | easy, 6,600 s | play from 2,021.8 s; global 19 1,458 ticks after 21; 13 at 4,068, 10 at 6,872; **0 at 7,390 (2,751.2 s)**; three set backs to volume 8's save (5,087 to 5,097), 0 again at 6,771; four set backs to the save after it (6,916 to 6,931); 45 passed at 9,491; 16 at 13,133; 46 at 17,310; **volume 2 at 18,906 (5,486.6 s): the structure's index 2 to 0**; toward volume 4, killed and set back to 13,123; 16 and 46 again (6,067.2 s); walking to volume 2 at the limit; 44,814 frames |
| f | normal (stopped by hand at 942 s) | the second level's look tests: the first look push's ring on screen, the unit never past it |
| g | normal, 5,400 s (stopped by hand at about 2,050 s) | the same stop; a look-down push and the walk test's legs added to its followed copy turned the view to the floor and the unit did not move |
| h, i | normal, 1,300 s each, with fresh caches (h on f's port tag), two side by side after the others | **the look tests passed in both**; volume 5 after 2 walks and the device test passed (the start-up thread in script 72 at 1,007 and 1,020 s) |

The runtime's level count (lane 12's round 294 rule): five level starts
in each of a to e, the next level's play counted at tick 1 (the count
back to 1 from 6,416 in all five); the 26 restores of saved states (ticks
3,536 to 24,366, 2 to 9 a run) were each "a saved state restored, not a
new level". Its `+0 drop` and `pad N drop` lines (lane 12's round 295)
were not needed by the driver, which keeps the step line form.

Next: volume 4 (the structure 0 to 3, 40 past volume 2, run e met fire
there); deaths after a save (d's seven set backs to two saves) want a
wait for the shield before walking on from a save; the door into
volume 2 opens only after script 344's spoken lines (goal 46 is passed
at its last wave's count, a little early); run f's look-test stop in
the second level is not explained (h and i passed).

## How far a run gets (round 402, 2026-12-19)

On this branch (round 401's with main 6401fe65d merged), with `--xbe`,
main's Vulkan device, `--port-opt 3`, no file trace, `--sample 1`, 226
watched places and the driver (`--drive`, the section above) beside each
run, in three batches of six, six and three side by side, at a machine
load of 70 to 101 (other lanes' runs). No run stopped at a fault; every
run that reached its limit ended at it.

| Run | Script, limit | Furthest point |
| --- | --- | --- |
| a to f | the tutorial file with one hand-over (volume 5), the driver's search cells 1.0 (a to c) and 1.5 (d to f); 3,500 s | the driver's walk into volume 5 after 2 or 3 pushes, 0.05 to 0.21 from its middle; **the device test passed in all six** (the level's start-up thread at the wait for volume 0 from 1,054 to 1,065 s); the tutorial's own route then took all six into volume 0, a riding the lift up; stopped by hand at 1,344 to 1,349 s (a mistake: the route's slow last legs were taken for a miss) |
| h, i, j | two hand-overs (volumes 5 and 0), cells 1.0; 3,500 s | volume 5 after 2 pushes (0.11 to 0.15 from its middle), the device test passed, the driver into volume 0 in 12 to 14 s, up on the lift; the kept steps back off its top stopped 0.2 short of volume 3 (x 1.95 against its 1.74); stopped by hand at 1,833 to 1,841 s |
| g | as h; 3,500 s | the next level's play from 2,040.3 s; volume 27 at tick 677, 28 at 720, the device down at 1,093, **volume 12 at 1,559 by the script alone**; stood on the ramp at (18.88, 10.14) from 1,562 (global 21 at 1,955, global 19 later; global 37 never cleared); to the door at 5,227; shot at (25.40, 1.71) turning back from the shield's low and set back to 3,663; to the door again at 4,959; the limit at tick 4,972; 17,422 frames |
| k | as h, beside g; 3,500 s | play from 2,005.5 s; 27 at 674, 28 at 720, the device down at 1,106, **12 at 1,564**; the ramp from 1,574; to the door at 5,025 (3,068 ticks after global 21); **volume 13 at 6,080** (hit, body 0.85), **volume 7 at 6,935, volume 8 at 7,183** (the level's script at its last wait); the search for trigger volume 0 from (17.29, -5.32) at 7,603; killed near (18.24, -10.11) about 7,850 and set back to 6,917; volume 7 again at 6,957, walking to 8 at the limit; 17,928 frames |
| l | as h, beside g; 3,500 s | play from 2,052.4 s; 27 at 675, 28 at 722, the device down at 1,104, **12 at 1,562**; the ramp from 1,567; to the door at 4,955; killed 0.35 from volume 13's box after 20 ticks beside it (about 5,593), set back to 3,467; on the ramp again at the limit (tick 4,465); 16,861 frames |
| m, n, o | three hand-overs (volumes 5, 0 and 3), cells 1.0 (m, n) and 1.5 (o); 3,500 s | volume 5 after 2 pushes (0.07 to 0.22 from its middle), the device test passed, volume 0 centred (0.05 to 0.14 from its middle), the lift up at 1,646 to 1,666 s, **inside volume 3 a few ticks and the car went in all three**; the next level's play from 2,114.5, 2,134.1 and 2,127.7 s; 27, 28, the device down at 1,090 to 1,101 and **volume 12 at 1,559 to 1,565 by the script alone in all three**; the ramp from 1,564 to 1,569. m: **global 37 read 0 2,574 ticks after global 21**, to the door at 4,530, **volume 13 at 5,196, 7 at 6,051, 8 at 6,319**; the way to volume 0: straight walks to (17.38, -6.20), then the search; killed three times (about 7,622, 10,361 and 10,565; the nearest it came was 4.58 from volume 0's middle, at (20.20, -11.54)); at the limit, tick 9,853, set back to 9,693; 15,873 frames. n and o: to the door at the 3,000-tick cap (global 37 still 1), **volume 13 at 5,580 and 5,623, 7 at 6,509 and 6,555, 8 at 6,804 and 6,846**; the same stop at (17.38, -6.21) and the search to 4.58 and 4.57 from volume 0; each killed twice and set back to volume 7's or 8's state; at the limit going for volume 0 again (ticks 9,275 and 7,100); 15,536 and 15,146 frames |

The driver's changes during the runs (each run reloads it when it
changes): the next level's frame from the facing at tick 15 or later (g,
k and l began with the facing of tick 2 or 3, which reads 0, before the
driver walked; the reload turned it before their first push); the stand
on the ramp held at most 3,000 ticks after global 21 (from 5,000, since
global 37 did not clear in g, k or l); no turn back from the shield's low
within 2.5 of the goal's box (l died at the box's edge turning away); the
ride's start after volume 3 (m, n and o were inside its box a few ticks
only, as its floor is about where the unit stands, yet the game counted
it and the car went; the driver searched on until the next level; it now
gives back when the unit is carried 5 or more from the box).

Next: the way down to trigger volume 0: every search (k, m, n, o)
stopped about 4.6 from its middle at (20.2, -11.6), at the edge of the
circle kept round the rise at (20.7, -13.9), and the deaths came in the
low room at (17.8 to 18.2, -8.0 to -10.1) and (23.0, -16.2); the room's
own danger needs a wait or another way (the circle's edge may be the way
down). Global 37 cleared in one run of six (m, 2,574 ticks after global
21); n and o went at the cap and passed too, so the cap of 3,000 is
kept. The ride rule after volume 3 is new since m, n and o and has had
no run yet.

## How far a run gets (round 401, 2026-12-18)

On this branch (round 400's with main e4d295fde merged), with `--xbe`,
main's Vulkan device, `--port-opt 3`, no file trace, `--sample 1`, 202
watched places and the scratch driver beside each run (the section
above), four or five runs side by side (the first two batches on fresh
caches, the last on kept ones), at a machine load of 16 to 74. No run stopped at a fault; every run that reached its
limit ended at it.

| Run | Script, limit | Furthest point |
| --- | --- | --- |
| a, c | the kept file without next-level steps, the driver from the play's start (search cells 1.0); 3,000 s | the tutorial's route ended 1.06 from where the runs that ride the lift end it, outside the lift's volume, and the lift went up without the player (the driver's search there, 261 steps in a, did not get in); stopped by hand at 2,306 and 2,300 s |
| b | the same, cells 1.5; 3,000 s | the tutorial from 380.5 s, the next level from 1,699.0 s, its play from 1,914.2 s; volume 27 at tick 357, 28 at 589, the device down by 1,050, **volume 12 at 2,224, volume 13 at 3,763 (untouched), volume 7 at 10,597, volume 8 at 10,865; script 337 at its last wait (the structure's index equal to 2)** from there; the search for trigger volume 0 stopped 8.8 short, the unit died on a rise near it at tick 14,432 and was set back to volume 7's state; volumes 7 and 8 again, searching at the limit (tick 16,144); 30,170 frames |
| d | the same, cells 2.0; 3,000 s | from 380.0 s, 1,587.2 s and 1,802.2 s; 27 at tick 364, 28 at 613, the device still up at 1,572 (the stand 0.33 too far on); **volume 12 at 2,630**; killed at the door at 4,123 and set back to 3,206; **volume 13 at 3,951** (shot to a body of 0.12); the search for volume 7 to the limit (218 steps); 27,616 frames |
| e | the kept file's steps to the stand keyed to `level5 mark`, then fixed legs from there on (600 ticks' stand, 61 degrees left for 80 ticks, ahead for 88, and further legs to volume 8), the driver after them (cells 1.0); 3,400 s | from 380.6 s, 1,830.1 s and 2,046.9 s; the stand at (10.67, 4.61), the device down 380 ticks after volume 28's wait; the fixed legs through the opening to the rail at (17.82, 8.93), outside volume 12, and the later ones against walls; the driver: **volume 12 at tick 5,941**; killed four times at the platform before the door (1,387 to 1,543 ticks after global 21); 20,304 frames |
| g | the same, cells 2.0; 3,400 s | from 380.6 s, 1,836.4 s and 2,053.0 s; the stand at (10.50, 4.55), the device down; the fixed legs into the opening's near corner at (14.98, 8.32); the driver: **volume 12 at 4,893**; killed seven times before the door (1,311 to 1,578 after the global); 19,964 frames |
| i | the same with a 1,700-tick stand on the ramp in its fixed legs; the driver with the ways found as places, a 2,500-tick hold on the ramp after global 21 and the trigger's hold; 3,300 s | from 383.3 s, 1,767.1 s and 1,983.1 s; the stand at (10.25, 4.45), the device down; the corner again; **volume 12 at 6,005; volume 13 at 9,627, untouched**; shot dead in the room beyond at 9,916 and set back to 8,097; holding on the ramp again at the limit; 19,057 frames |
| j | the same with another way off the platform in its fixed legs and a 4,000-tick hold; 3,300 s | from 384.7 s, 1,733.0 s and 1,948.5 s; the stand at (10.50, 4.55), the device down; the corner again; **volume 12 at 5,686; volume 13 at 10,806, untouched**; held at (23.94, -2.48) in the room beyond, unhurt, to the limit (tick 11,216); 19,690 frames |
| f, h, q, s | as e, g and i with other fixed legs | f, q and s missed the lift as a and c did (the same place, to 0.01); h's looks did not pass the tutorial's look tests; stopped by hand at 1,440, 1,440, 1,350 and 1,424 s |
| t | the kept file as it now is: after a 600-tick stand, 45 degrees left for 200 ticks and 45 degrees right for 60, then the driver; 2,360 s | from 384.6 s, 1,884.8 s and 2,101.5 s; the stand at (10.74, 4.64), the device down 359 ticks after volume 28's wait; **the two legs through the opening and into volume 12 at tick 1,473, by the script alone**; stopped at (20.27, 7.88) on the low floor; global 21 at 1,954; nothing lost to the limit (tick 2,343); 13,217 frames |
| u, v, w, x | the same, beside t | u's looks did not pass the tutorial's look tests (at its start to the limit); w missed the lift; v and x rode it late (the machine's load about 70) and reached the play at 2,313.3 and 2,297.1 s, with time for the first push only (to (3.37, 1.10) and (3.36, 1.26)); all four ended at the limit; 10,080, 11,312, 13,182 and 11,232 frames |

Five more starts were stopped by hand inside the first 700 s, before the
tutorial's route, to change their fixed legs. The lift's miss (six of the fifteen runs
that came to it) and the look tests (two runs of seventeen) are the kept script's
own: the route's last push ends 1.06 from where it ends in the runs
that ride.

Six more runs on one kept cache are the preferences file's check (the
cache's paragraphs under "Running it"): 300, 130 and 130 s (into the
first level, a control, and one with `--forget-preferences`), then 300,
130 and 130 s (into the first level, then two with
`--freeze-preferences`); all six ended at their limits.

Next: more runs of the kept legs into volume 12 (one of one so far);
from their end a safe stand (the ramp at (18.8, 9.9)) until script
global 37 reads 0 (2,400 to 2,600 ticks after global 21); the
platform's way through the door; round whatever stands at (23.9, -2.5) in the room beyond, to the
stair and volumes 7 and 8; then down to trigger volume 0 at (24.75,
-10.99) for the structure's switch.

## How far a run gets (round 400, 2026-12-18)

On this branch (round 399's with main 9b5ff3222 merged), with `--xbe`,
main's Vulkan device, `--port-opt 3`, no file trace, `--sample 2` and
`--script-body all` (no stand-in: main's link retired `g_484b38`'s), at a
machine load of 2 to 70. No run stopped at a fault.

| Run | Script, limit | Furthest point |
| --- | --- | --- |
| a0 | `tutorial.txt` with the next level's steps at 7,200 ticks and 31 and 25 degrees right (as the stopped start left them, the second leg 110 ticks), then a search, 2,400 s | the second level from 380.4 s; route end 0.10 outside volume 5, inside by the console steps; control on at 927.2 s; lift, volume 3, car; the next level from 1,695.0 s, its play from 1,911.2 s; the steps lost in the opening; the search from the start stopped at (6.59, -4.20) against a wall; script 337 waited for volume 27 to the limit; 22,438 frames |
| b0 | the same with another search, beside a0 | from 379.4 s; route end inside (0.14); control on at 919.5 s; the next level from 1,745.7 s, play from 1,962.9 s; steps lost; the search stopped at (4.08, -4.13); volume 27's wait to the limit; 20,039 frames |
| c0 | the kept file (first step 9,000 ticks after volume 3, 27 and 31 degrees left), then search C, 2,900 s | from 382.2 s; route end inside (0.33); control on at 896.3 s; the next level from 1,568.5 s, play from 1,784.2 s; **volumes 27 and 28 passed, device 467 down, script 337 waiting for volume 12 from 1,915.6 s** to the limit; search C held by a wall about 14 ahead; 27,038 frames |
| d0 | the kept file, then search D, beside c0 | from 382.4 s; route end inside (0.38); control on at 912.9 s; the next level from 1,618.7 s, play from 1,833.8 s; **volumes 27 and 28, the device, volume 12's wait from 1,968.8 s** to the limit; search D held by walls right and ahead of 28, then back under the start's floor; 21,900 frames |

Next: the way to volume 12 from the start's floor by the door frame
right of the start (a0's stop at (6.59, -4.20), toward the tall volumes 9
and 10), after the device has come down (stand in 28 about 600 ticks,
then walk back up the way in), keyed to the next level's ticks.

## How far a run gets (round 399, 2026-12-17)

On this branch (round 398's with main 5139bea05 merged), with `--xbe`,
`--stand-in g_484b38`, main's graphics device (Vulkan), `--port-opt 3`,
no file trace, `--sample 2` and `--script-body all`, at a machine load of
1 to 37; the game ran about 25 ticks a second in the second level. No run
stopped at a fault.

| Run | Script, limit | Furthest point |
| --- | --- | --- |
| a9, b9 | `tutorial.txt` as round 398 kept it (steps in reads), 2,600 s each | the four look tests (by 702.5 and 701.0 s); a9 missed the place test (2.93 from flag 1), b9 passed it and missed the device test |
| c9 | every step after the walk test in ticks, look pushes at 640 s, 2,700 s | look test 1 began at 643 s, after the first push: the tests took their other branch and the player was held at the start |
| d9 | C's script with a `level2 mark`, stopped at 740 s | the mark never fired (the runtime missed the level start) |
| e9 | C's script with the pushes at 670 s and the device look in ticks, 2,500 s | the four look tests (724.8 s); the route ended 0.10 outside volume 5 and the view only came up to -51: the device test never passed |
| f9, g9 | e9's file, stopped at about 430 s | stopped when e9 showed the device look in ticks was wrong |
| h9 | the kept file (the device look in seconds), 2,400 s | the second level began at 189.9 s (the opening was not played: the level count and the game time show one start, not two); the four look tests by 730.8 s; the route ended at (-0.24, -5.53), 0.15 outside volume 5, with the view at -11: the device test never passed; 31,016 frames, game time 38,818 |
| i9 | the same, beside h9, 2,400 s | **the whole level and into the next**: the four look tests by 732.5 s; inside volume 5 at (0.21, -5.04) from 840 s, the view at -11 and the device test passed at 906.4 s; the lift wait from 1,195.5 s, volume 3 from 1,201.7 to 1,338.5 s, the car to 0.975 by 1,423.6 s, volume 6 and `game_finish`; the next level from 1,438.2 s (52 volumes; begun again at 1,653.1 s), where it waited for volume 27 to the limit; 24,879 frames, game time 12,227 |

i9 and h9 ran the same file at the same pace: the route's end differed by
0.66 (inside volume 5 against 0.15 outside), so a route in ticks still
varies from run to run. Next: stop the route's last leg a little shorter
(or add a short step back toward the control) so it ends in the middle of
volume 5, and add the next level's first steps (toward volume 27).

## How far a run gets (round 398, 2026-12-16)

On this branch (round 397's with main ab9de6398 merged), with `--xbe`,
`--stand-in g_484b38`, main's graphics device (Vulkan), `--port-opt 3` and
no file trace, at a machine load of 3 to 81. The game ran 12 ticks a
second near the look tests in most runs (5.7 in p8; 5 to 6 in round
397). Two or three copies ran at a time, with the campaign, kept caches
and `--sample 2` (the short runs: 0.5, 12 watches). No run stopped at a
fault: each went to its time limit.

| Run | Script, limit | Furthest point |
| --- | --- | --- |
| k8 | `tutorial.txt` with the second and third look pushes let go after 2.0 s (the first 1.6 s), and j7's extra step; 2,400 s | the second level from 382.8 s; the first push was still held when the second test began (both ways seen): the count reset twice; the other branch (script 67 from 703.4 s, script 66 from 713.6 s) to the limit; 16,679 frames |
| l8 | the same, beside k8 | from 379.4 s; the same: the other branch (scripts 67 and 66 from 703.3 and 713.5 s) to the limit; 16,837 frames |
| ma, mb, mc | the look pushes counted in reads (0.75 for 6, full for 4, 0.75 for 4); 780 s | the second level from 383.5, 382.5 and 388.5 s; **mb passed all four tests** (global 17 to 4 by 701.2 s) and went on to the walk test; ma and mc did not pass the second test and took the other branch; 4,381, 5,034 and 4,884 frames |
| p8 | `tutorial.txt` with pushes of 4, 6 and 6 reads; 780 s | from 380.0 s; **all four passed** (by 701.6 s) at 5.7 ticks a second; the walk test from 710.7 s; 4,493 frames |
| n8 | the same; 2,700 s | from 382.1 s; four normal answers by 701.4 s; group 6 at 932.0 s; script 72 from 1,038.5 s; **in volume 0 from 1,280.6 s**; script 73 from 1,311.3 s; the lift up by 1,485 s; the step back (30 reads) stopped 0.16 outside volume 3; script 73's wait for the players there to the limit; 18,534 frames |
| o8 | the same, beside n8; 2,400 s | from 381.6 s; four normal answers by 701.4 s; group 6 at 874.1 s; script 72 from 972.6 s; the last push stopped 0.22 short of volume 0, against the second character; the players' wait from 999.6 s to the limit; 12,674 frames |
| q8 | `tutorial.txt` with the last push 19 reads and the step back 36; 1,850 s | from 387.2 s; four normal answers by 701.5 s; group 6 at 885.8 s; script 72 from 955.5 s; **in volume 0 by 1,276.8 s**, at (4.51, -1.55); script 73 from 1,309.8 s; the lift up by 1,478 s; the step back stopped after 0.6, at x 3.89, 2.15 outside volume 3; script 73's wait to the limit; 10,218 frames |
| r8 | the same, beside q8 | from 384.0 s; four normal answers by 702.0 s; group 6 at 873.6 s; script 72 from 949.6 s; in volume 0 by 1,271.7 s, at (4.50, -1.55); script 73 from 1,300.3 s; the lift up by 1,464 s; the step back stopped at x 3.89 as in q8; script 73's wait to the limit; 10,819 frames |
| s8 | `tutorial.txt` with a step right of 5 reads on the lift's top before the step back (36 reads); 1,580 s | from 381.4 s; four normal answers by 702.7 s; group 6 at 893.8 s; script 72 from 998.7 s; in volume 0 by 1,282.9 s at (4.50, -1.55); script 73 from 1,309.3 s; the step right to y -2.08 and back: **in volume 3 at 1,485.8 s** (x 0.95); device 0 (the car) carried the player from y -2.08 to -46.51: 0.08 of its travel by 1,489.9 s, 0.415 by 1,522.7 s, 0.7 by 1,541.5 s, 0.75 by 1,551.9 s, 0.975 by 1,560.2 s; **script 73's last wait (no player in volume 6) at the 1,580 s limit**; 11,038 frames |
| t8 | the same, beside s8 | from 379.6 s; four normal answers by 702.2 s; group 6 at 930.1 s; script 72 from 1,024.3 s; in volume 0 by 1,273.6 s at (4.99, -2.06); script 73 from 1,295.9 s; the step right to y -2.58, then back 36 reads only 3.19 (0.088 a read): stopped at x 1.80, 0.08 outside volume 3; script 73's wait to the limit; 10,888 frames |

## How far a run gets (round 397, 2026-12-16)

On this branch (round 396's with main 192cb4391 merged), with `--xbe`,
`--stand-in g_484b38`, main's graphics device (Vulkan), `--port-opt 3` and
no file trace, at a machine load of 77 to 210. Two copies ran at a time,
with the campaign, kept caches, `--sample 2` (b7: 4), 95 to 239 watches and
the script-body wrapper. No run stopped at a fault: each went to its time
limit. Main's look threshold read 0.262 in every run.

| Run | Script, limit | Furthest point |
| --- | --- | --- |
| a7 | round 396's `tutorial.txt` with four look pushes of 3.5 s (up, down, up, down), X in half-second presses; 1,650 s, 95 watches, a cold cache | the second level from 409.0 s; the first look test from 581.7 s; four normal answers (global 17 to 4 by 702.9 s); the device loop from 826.4 s; the power at 993.0 s, **group 6 at 1.0 at 1,061.0 s** (68 s of presses); script 72 from 1,343 s; the players' wait from 1,392.3 s to the limit; 3,860 frames |
| b7 | the same, beside a7, `--sample 4`, 239 watches, a cold cache | from 466.0 s; the first look test from 623.7 s; three answers seen, all inverted (global 18 to 3 by 684.3 s): the look set inverted; the device loop from 822.3 s; the power at 972.1 s, group 6 at 980.3 s; script 72 from 1,252 s; the second character in volume 0 by about 1,290 s, then the players' wait to the limit; 4,385 frames |
| c7 | a scratch form: the same pushes, X held 4 reads every 3 s; 1,800 s, 170 watches (with the trigger volumes and the second character) | from 409.3 s; the first look test from 516.1 s; the first two pushes ran on into the next tests and reset the count, global 17 at 1 after the fourth: the other branch (script 67 from 707.1 s, script 66 from 740.2 s) to the limit; 4,648 frames |
| d7 | another scratch form, beside c7, with a first route to volume 0 | from 405.3 s; the count reset once, then two normal answers: the look normal; the device loop from 823.7 s; the power at 967.8 s, group 6 at 969.9 s (2.1 s of holds); script 72 from 1,155 s; the players' wait from 1,189.8 s; the route stopped against a closed panel right of the doorway, at (2.88, -4.00); to the limit; 5,404 frames |
| e7 | `tutorial.txt` as kept, without the step off the lift (the short pushes; the last push at (-0.7, 0.7) for 15 reads) | from 386.2 s; four normal answers (global 17 to 4 by 702.5 s); the power and **group 6 at 1.0 at 887.0 s**; script 72 from 1,020.5 s; through the doorway, **in volume 0 from 1,310.2 s**; script 73 from 1,369.3 s, **the lift up 4.0 by 1,382 s**; the second character into volume 3 on the level above; from 1,388.0 s waiting in script 73 for the players in volume 3, to the limit; 6,315 frames |
| f7 | the same with the last push at (-0.5, 0.85) for 18 reads, beside e7 | from 384.9 s; four normal answers by 701.2 s; the power at 935.0 s, group 6 at 937.1 s; script 72 from 1,130.1 s; the last push stalled beside the guide at (2.89, -3.72); the players' wait from 1,165.2 s to the limit; 5,755 frames |
| i7 | `tutorial.txt` as kept (with the step off the lift); 1,800 s | from 396.5 s; the second push (2.8 s) was still held when the third test began, which then saw both ways and reset the count; global 17 at 1 after the fourth: the other branch (script 67 from 705.4 s, script 66 from 726.0 s) to the limit; 4,710 frames |
| j7 | a scratch form: the same with one more step (left 6 reads along the wall) before the last push, beside i7 | from 401.2 s; four normal answers by 701.7 s; group 6 at 934.0 s; script 72 from 1,101.1 s; **in volume 0 from 1,380.7 s**; script 73 from 1,433.9 s; the lift up by 1,444 s; the step back: **in volume 3 at 1,600.4 s**; script 73 went on, and device 0 carried the player 32 to the right on the level above (below); at the limit waiting for device 0 at 0.7 of its travel; 4,380 frames |

## How far a run gets (round 396, 2026-12-16)

On this branch (round 395's with main e9b6fc59e merged), with `--xbe`,
`--stand-in g_484b38`, main's graphics device (Vulkan), `--port-opt 3` and
no file trace, at a machine load of 55 to 142; one copy each (two at once
from d6 on), the campaign, kept caches (`--cache`), `--sample 2` with 80
watches (the player, the guide, the control, trigger volume 5, flag 1, the
device groups, the level's globals 17 to 44) and the script-body wrapper.
The scripts were `tutorial.txt` as round 395 kept it (b6), scratch variants
of it (c6, d6), and the three forms this round kept in turn (e6 and f6 the
first, g6 and h6 the second, g7 and h7 the last, as kept). No run stopped
at a fault: each went to its time limit. In every run the look tests kept
their count (global 17 to 4 by 693 s, the normal path).

| Run | Script, limit | Furthest point |
| --- | --- | --- |
| a6 | round 395's `tutorial.txt`; stopped by me at 580 s | the second level's scripts read whole (the dump), nothing else kept |
| b6 | round 395's `tutorial.txt`, 1,100 s | the second level from 209 s (the spare A at 205 s skipped the first level's opening); the device loop from 762 s; the player 0.2 outside volume 5 (0.76, -0.20 in its frame); script 55 once and 56 three times, never 57; the power 0.0; 3,194 frames |
| c6 | last leg 8 reads, then forward 4 | from 392 s; the right leg along the wall 0.5 shorter; against the console 0.26 outside the box on its left; the guide 1.5 away, 19.5 degrees off the facing; scripts 55 and 56 only; 3,065 frames |
| d6 | last leg 9 reads, then forward 6 | from 443 s; in volume 5 from 761.5 s; script 57 at 843.8 s: the control's power 1.0 and the target set; **group 6 at 1.0 at 845.9 s: the device test passed**; script 70 on to its end, scripts 27 and 72; at 1,074 s waiting for the second character in volume 0 (script 72), to the limit; 3,608 frames |
| e6 | the first kept form (9 and 6 reads, 40 s of X, single-read steps 4 right and 6 left), 1,300 s | from 239 s; the route ended 0.2 right of the box; the single-read steps moved 0.02 to 0.04 each, 0.06 short of it; script 56 three times; not passed; 2,241 frames |
| f6 | the same | from 238 s; the walk step at 740 s came before the walk test let the player move (script 69 from 722 s, the first move at 753 s), so the route went astray: the first place test (flag 1) not passed, to the limit; 2,142 frames |
| g6 | the second kept form (the walk at 780 s; steps of two reads to the side and two forward: 5 right, 9 left, 4 right), 1,450 s | from 238 s; the look count to 4 by 692 s; the walk test passed at 788.5 s, the place tests by 796.6 s, the device loop from 806.9 s; the route ended against the console 0.13 right of the box (the leg along the wall 0.4 longer than d6's); the right steps took the player past the console's right end, where the left steps were held; scripts 55 four times and 56 twice; not passed; 2,912 frames |
| h6 | the same, beside g6 | from 241 s; the look count to 4 by 692 s; the device loop from 809.1 s; the route ended 0.16 right of the box; the same past the console's end; scripts 55 five times and 56 once; not passed; 2,824 frames |
| g7 | `tutorial.txt` as kept (the steps 7 left, 12 right, 5 left), 1,300 s | from 400 s; the look count to 4 by 692 s; the device loop from 805.6 s; the route ended 0.13 right of the box; the second step left into the box at 941.1 s; script 57 at 945.2 s (the power 1.0, the target set); **group 6 at 1.0 at 1,006.9 s: passed**; script 70 to its end, scripts 27 and 72; the second character in volume 0 by 1,246 s; then waiting for the players in volume 0 (script 72) to the limit; 3,099 frames |
| h7 | the same, beside g7 | from 399 s; the look count to 4 by 693 s; the device loop from 808.1 s; the route ended 0.16 right of the box; into the box at 945.8 s; script 57 at 949.9 s; **group 6 at 1.0 at 1,023.9 s: passed**; the second character in volume 0 by 1,281 s; then the players' wait to the limit; 2,968 frames |

## How far a run gets (round 395, 2026-12-16)

On this branch (round 394's with main d1a907ff1 merged: the coordinator's
port pull request #2163), with `--xbe`, `--stand-in g_484b38`, main's
graphics device (Vulkan), `--port-opt 3` and no file trace, at a machine
load of 110 to 190; one copy each, the campaign, kept caches (`--cache`),
1,100 s unless named, `--sample 2` with 106 to 223 watches (the player, the
control, flag 1, the device groups, the level's globals). The scripts were
scratch variants of `tutorial.txt`: campaign.txt's presses, the look
pushes down 1.2 s, up 2.2 s and down 4 s at 660, 675 and 690 s (full
deflection) unless named, a step forward at 740 s, a route in the game's
reads (the legs named in reads: right, forward, right, back, right), a
wait of 120 to 150 reads and an action phase with X every 1 or 1.5 s. No
run stopped at a fault: each went to its time limit.

| Run | Route (reads), action phase | Furthest point |
| --- | --- | --- |
| a1 | 7, 8, 34, back 10; sweeps of the view at half with X | the second level from 404.2 s; look tests (global 17 to 4) and walk test passed; the place tests passed by 761.9 s; **the device test from 788.6 s** to the limit: the player 0.82 from the control on its back, 17 looks at it refused; 4,580 frames |
| b1 | as a1; turns with X | the second level from 427.1 s; the same tests; the device test from 799.0 s: 0.81 away on its back, 21 looks refused; 5,020 frames |
| c1 | 7, 8, 36, back 16; sweeps | from 428.9 s; the device test from 807.2 s; ended 1.24 away past the console's far end, no look at it; 5,122 frames |
| d1 | 7, 8, 32, back 16; turns | from 426.4 s; the forward leg went half as far (something in the way), the strafe stopped at the table: the place test not passed, 3.81 away at the limit; 4,957 frames |
| e2 | 7, 8, 24, back 17, 11; sweeps up and down at half with X, yaw steps | from 421.1 s; the device test from 831.9 s; on the control's front 1.24 away, but the view stayed 40 to 85 degrees down (the sweeps never brought it up): no look at it; 4,171 frames |
| f2 | 7, 8, 24, back 20, 13 | from 478.3 s; the right leg ended at y -4.65, the back leg met the console at x 1.25; the device test from 839.7 s, 1.28 to 1.59 away on its back; 4,050 frames |
| g2 | 7, 8, 22, back 18, 14 | from 479.0 s; the back leg passed the console's far side, the last leg went on past the control (1.04 to 1.69 away); the device test from 870.1 s; first sight of the control's power (0.0); 3,902 frames |
| h3 | 7, 12, 21, back 17, 5; every object header's first word watched (1,132 watches) | from 444.3 s; the device test from 795.1 s; stopped at the console's corner 0.69 away, 29 looks at it, side-on; the level's objects by type: one control (79), 73 machines; 3,849 frames |
| i3 | as h3, 106 watches | from 445.4 s; the device test from 807.2 s; on the front 1.21 away, **6 looks at it from the front**, no target (the power); 3,863 frames |
| j3 | 7, 12, 22, back 18, 4 | from 464.0 s; push 2 passed test 3 early and ran on into test 4: the look count lost (global 17 to 0, 18 to 1 at 678.1 s), the other branch; the player never moved; 4,130 frames |
| k4 | as i3, 1,000 s, through the deep-read wrapper (scripts.tsv's expressions up to 8,227 characters) | from 402.4 s; the device test from 764.4 s; the tutorial thread's scripts 76, 68 and 70 read whole; 2,913 frames |
| m5 | campaign.txt alone, 560 s; every machine's and the control's flags and two groups (223 watches) | the second level from 402.4 s to the limit; group 6 is on the control alone; no group shared; 1,111 frames |
| m6b | campaign.txt alone, 540 s; the objects of the first 64 script object names (`g_4de2d0`) | the second level from 422.7 s to the limit; 17 names hold objects; the control is name 4, the machines the device test's later lines power are names 0x1b and 0x0f (objects 55 and 68); 1,048 frames (a first try, stopped by me while it still compiled, watched the wrong words) |
| v4 | 7, 8, 22, back 18, 5; look pushes at half (7, 14, 14 s); the view set from its bottom stop, then yaw sweeps with X; deep-read wrapper | from 429.3 s; the look count lost the same way (push 1 ran on into test 3), the tests set the look inverted, and the tutorial went on: the device test from 789.2 s; on the front 1.25 away, 16 looks from the front, no target; 2,662 frames |
| w4 | as v4, 106 watches | from 427.2 s; the same loss of the look count; the device test from 842.3 s; on the front 1.24 away, 2 looks from the front; 2,745 frames |
| x4 | as v4 with the full look pushes | from 427.3 s; look tests on the normal path; the device test from 845.0 s; on the front 1.26 away (the control about 30 degrees right), 1 look from the front; 2,622 frames |
| z5 | `tutorial.txt` as kept (7, 8, 22, back 18, 7; the view set from its bottom stop; sweeps of 28 degrees each way with X at five heights) | the second level from 421.3 s; look tests on the normal path (global 17 to 4 by 692.2 s); the place tests passed by 782.6 s; **the device test from 782.6 s** to the limit; the player 1.08 from the control on its front, **125 looks at it from the front** (the dot product -0.73 to -0.26, the view 15 to 27 degrees down), the target never set, the control's power 0.0 throughout; 3,442 frames |

**What is left before the second level plays on**: the control's power.
With `tutorial.txt` the player reaches the control's front, in range,
and looks at it (z5: 125 times), but its `+0x130` group reads 0.0 from
the level's first ticks, so `function_107870` refuses the use and the
device test waits to the limit. Which statement powers it off at the
level's start, and what should power it back, needs a script's whole
body by index (scripts that never sleep never show in `scripts.tsv`):
for the game source's owners and lane 7. Then: the fourth look push
once `g_54e880` has its retail value.

## How far a run gets (round 394, 2026-12-16)

On this branch (round 393's with main 5ada79565 merged: the link
connection fix is on main), with `--xbe`, `--stand-in g_484b38`, main's
graphics device (Vulkan), `--port-opt 3` and no file trace, at a machine
load of 40 to 190; one copy each, the campaign, kept caches (`--cache`)
warm from round 393's. No run of the round stopped at a fault: each went
to its time limit, or was stopped from outside (p1).

| Run | Script, settings | Furthest point |
| --- | --- | --- |
| t1 | the look pushes at 470, 485 and 500 s (one a test), a push up at 520 s, a spiral of walks; 1,100 s, watches of the player, the flag and the level's globals | the second level from 415.8 s; its look tests from 521.4 s, after the pushes: the look inverted, waiting on the second test to the limit; 3,423 frames |
| s1 | the same script, 3,259 watches (every object header's place, to 639) | the same: the second level from 451.5 s, waiting on the second look test; the scan of every object's place; 4,489 frames |
| t2 | the look pushes at 660, 675 and 690 s, a turn right of 0.55 s and a walk of 7 s; 1,060 s | the first level's opening cut short (the second level from 235.7 s); the look tests (from 309.5 s) on the normal path, the walk test passed; the place test not passed (the player 2 nearer); 3,492 frames |
| t3 | the same look pushes, a strafe right of 5 s, a turn at a quarter deflection | the second level from 412.8 s; look tests and walk test passed; the place test not passed (the strafe 1.2 nearer; the quarter turn did not turn); 2,989 frames |
| t4 | the same look pushes, a strafe right of 25 s, then a turn at half deflection held, the action button every 1.5 s; 1,150 s | the second level from 408.9 s; look tests and walk test passed (by 731.7 s); the place test from 746.1 s to the limit: the strafe stopped 3.65 from the flag (between a table and crates); 4,392 frames |
| t5 | as t4 with a strafe of 12 s | the second level from 410.5 s; the same tests, the same stopping place; the place test from 750.0 s to the limit; 4,411 frames |
| t6 | the look pushes at 660, 675, 690 s; a step forward; the view levelled; right 2 s, forward 2 s, right 9 s; a turn at half held, X every 1.5 s; 1,010 s | the second level from 385.5 s; look tests and walk test passed; **the place test passed at 755.5 s** (0.83 from the flag at the nearest); **the device test from 780.1 s** to the limit, the player 2.02 from the control; 4,471 frames |
| t7 | as t6 with forward 3 s and right 8 s | the second level from 386.0 s; the same tests; the place test passed at 761.8 s; the device test from 788.5 s to the limit, the player 2.38 from the control; 4,353 frames |
| t8 | `tutorial.txt` as kept: as t6 with right 7 s, then back 3 s; at a load of about 186 | the second level from 409.5 s; the first two look tests on the normal path, then global 17 back to 0 and the other branch (from 751.1 s) to the limit; the player never moved; 2,382 frames |
| t9 | as t8 with right 6 s | the second level from 410.1 s; look tests and walk test passed; the place test passed at 758.2 s (1.58 from the flag); the device test from 811.8 s to the limit, the player 1.47 from the control (the strafe stopped short, the step back went away from it); 2,743 frames |
| p1 | the two slow system link scripts on kept caches, no scratch wrapper; stopped from outside at 1,039 s | both copies past the title, the profile and the name keyboard; the main menu's d-pad holds landed differently in the two (load about 175): the host's focus on campaign, the join's on settings and then the profile keyboard; no lobby |

**What is left before the second level plays on**: the device test (the
control's use: how near and how faced; a route that ends at the control
whatever the pace); the look tests' other branch in t8 (global 17 going
back to 0); and, for a script that lands the same in every run, steps
keyed to the game's ticks or reads rather than seconds (lane 12).

## How far a run gets (round 393, 2026-12-15)

On this branch (round 392's with main c9db9c772 merged: the physics
library's loader is on main), with `--xbe`, `--stand-in g_484b38`, main's
graphics device (Vulkan), `--port-opt 3` and no file trace, at a machine
load of 100 to 140. No run of the round stopped at a fault: each went
to its time limit.

| Run | Script, settings | Furthest point |
| --- | --- | --- |
| c1 | `campaign.txt`, 900 s, `--cache camp` (cold) | the first level's opening to its end (about 396 s), the second level from about 437 s, its tutorial waiting on its first look test; 4,490 frames |
| t1 | round 393's first `tutorial.txt` (walks of 10 s with quarter turns), 1,150 s, `--sample 1`, the cache warm | the three look tests and the walk test passed (by 492 and 662 s); the test of the place (flag 1) not passed by the limit; 4,749 frames |
| t2b | the look phase and a square spiral of walks, 900 s, `--sample 4`, 1,030 watches | the look tests, the walk test (604 s) and the test of the place (742 s) passed; the device group test from 762 s to the limit; 4,274 frames |
| t3 | `tutorial.txt` with the spiral and an action phase from 815 s, 1,100 s, 10 watches at `--sample 2` | the look tests (492 s), the walk test (604 s) and the place test (612 s) passed; the device group test from 624 s to the limit; 6,099 frames |
| t4 | round 393's last `tutorial.txt` (the view levelled at 592 s, the action button after every leg), the same watches | the look tests passed, then the other branch (a view test on another object) from 504.5 s to the limit; the player never moved; 5,139 frames |
| mvvk, l2sw | `campaign.txt`, 600 s, side by side, cold caches of their own: main's Vulkan backend against lane 2's software pixel stage with its spans on (a scratch copy of the port with lane 2's two graphics files) | both in the second level: Vulkan from about 406 s (3.7 frames a second there; the menus 3.2), the software stage from about 506 s (1.2; the menus 1.2) |

**What is left before the second level plays on** (the first level is
its opening alone, and it plays): the look tests' branch (which of the
two the tutorial takes after its third look test), the tutorial's device
group test (item 4 of "Past the physics start-up"), and, for a script
that lands the
same in every run, steps keyed to the game's own state rather than to
seconds (port/runtime's scripted gamepad; requests in round 393's
report).

## How far a run gets (round 392, 2026-12-15)

On this branch (round 391's with main merged at cbd799bc6; neither the
physics library's loader nor the join's game-source fix is on main),
with `--stand-in g_484b38`, main's graphics device and the scratch J1
wrapper:

- System link, two copies, `system-link-host-slow.txt` and
  `system-link-join-slow.txt` (the sixth pair): both copies through
  the game's own menus, the search and the join to one pregame lobby
  with two players (by about 485 s), and the host's start at 600 s;
  then the lobby's wait for the map copies (stop S1) on both, about
  2,500 s at 1.2 to 4.4 s a frame (the joining copy's copies were done
  6 minutes before the host's). **Both copies reached the multiplayer
  level's first game tick and stop 9**: the host at 3,106.3 s (frame
  1461), the joining copy at 3,118.3 s (frame 1587), in
  `function_31c7d0`+0x63 under the same physics step as the campaign's.
  This is the whole two-copy path on main's device, with the same stops
  as round 391's on lane 4's device.
- The same pair again on the caches the sixth left (`--cache`, the
  seventh pair): the same menus and join, and no wait in the lobby;
  both copies at the first tick and stop 9 about 25 s after the host's
  start, at 624.9 s (frame 334) and 611.6 s (frame 399) of their runs.
- Of the five pairs before it, one lost a main-menu move, one doubled
  one, and two lost the join to the list's focus ("Two copies on main's
  device").

## How far a run gets (round 391, 2026-12-15)

On this branch (round 390's, main at 1405fa302), with `--stand-in
g_484b38` (stop 8) and no `--define`, every path ends at stop 9, the
physics library's start-up values, in the level's first game tick (the
loader, Codex lane B's `port/library/`, is not on main yet):

- `campaign-slow.txt` (round 391's: first press at 60 s, presses held
  8 s) on main's device at a load of about 90: the title by 31 s (later
  than any run before without the file trace), every press landed, the
  load from about 345 s and stop 9 at 403.4 s, frame 734.
- `campaign.txt` (round 391's: first press at 30 s, held 8 s) on main's
  device: stop 9 at 248.8 s, frame 734, every press landed (round 390's
  run of the old script at a load of 100 never got there).
- `campaign.txt` with lane 4's round 350 device: stop 9 at 253.1 s,
  frame 1608 (the level's copy into the cache held the load's first
  screen for 50 s; an earlier run of the 20 s script reached it at
  191.0 s, frame 740).
- System link, two copies with lane 4's round 350 device and a scratch
  stand-in for stop J1 ("Past the join"): both copies in the shared game
  and at stop 9, the host at 420.0 s and the joining copy at 423.3 s.

## How far a run gets (round 390, 2026-12-15)

On this branch (round 389's with main merged at 1405fa302), with no
`--define` (stop A is gone: main's compiler layer declares `min` and
`max`) and `--stand-in g_484b38` (stop 8): `campaign-slow.txt` at a
720 s limit reached the first level's load from about 284 s and its
first game tick at 312.7 s, frame 734, and stopped at stop 9, the
physics library's start-up values (the final run; the menus drew about
one frame a second at a load of 50 to 60, and the kept frames show the
title by 16 s, the profile choice by 21 s, the name keyboard by 68 s,
the main menu by 114 s, campaign options by 155 s, select level by
196 s and the difficulty screen by 238 s).
`campaign.txt` at a load of 100 did not get there in 420 s: the menus
drew 0.3 frames a second and the difficulty screen came after its last
spare press (use `campaign-slow.txt` on a busy machine). With lane 4's
round 349 device `campaign.txt` reaches the same stop at 181.6 s,
frame 736. Two copies with `system-link-host.txt` and
`system-link-join.txt` reach the join (stop J1, "System link with two
copies"), and the host alone reaches the multiplayer level's first tick
and stop 9 at 412.1 s. The loader for stop 9 (Codex lane B's,
`port/library/`) is not on main yet.

## How far a run gets (round 389, 2026-12-15)

The same as round 388's (below): on this branch (round 388's with main
merged at 950aac1d6) `campaign.txt` with stop A's `--define` and
`--stand-in g_484b38` reaches the first level's load and its first game
tick, and stops at stop 9, the physics library's start-up values: 194.8
s, frame 766, at a 420 s limit beside other runs. The loader for those
values (Codex lane B's, `port/library/`) is not on main yet, so the
player's path goes no further this round. `split-screen.txt` with a
2,400 s limit goes through its lobby's wait (Stop S1, about 1,400 s at
the menus' pace) to the multiplayer level's first game tick and the same
stop 9: 1,686.4 s, frame 1452. `system-link.txt` reaches the same wait
in its lobby (600 s run).

## How far a run gets (round 388, 2026-12-15)

Measured on this branch (round 387's with main merged on 2026-12-15),
`campaign.txt`, the Vulkan backend, `--port-opt 3`, no file trace, a
420 s limit. Each attempt passes the stops before it with a run setting;
none changes a file of the game or of another lane:

| Attempt | Settings | Furthest point | First stop |
| --- | --- | --- | --- |
| 1 | main as it is | nothing: before the game's main | stop A: a missing function at the start-up (below) |
| 2 | `--define 'min(a,b)=(((a)<(b))?(a):(b))'` | the first level's load to its end and its first game tick: 185.1 s, frame 763 (under the file trace with `campaign-slow.txt`: 446.5 s, frame 735) | stop 8 (below) |
| 3 | 2 and `--stand-in g_484b38` | the first level's load to its end and its first game tick: 173.2 s, frame 783 (two repeats, each beside another run: 186.8 s, frame 770, and 185.5 s, frame 739; the software pixel stage with `campaign-slow.txt`: 375.7 s, frame 735) | stop 9 (below) |

The stops, in the order a run meets them:

- **Stop A** (new on 2026-12-15; the port's platform layer).
  `src/unknown_01cf50.cpp:8955` and `:8957` on round 389's branch
  (`:8934` and `:8936` on round 388's; the function at 0x1f5c0)
  call `min` of two `long` values, which the console's own headers give
  and the port's headers do not declare. The port's compiler then
  refuses the file ("platform layer", `use of undeclared identifier
  'min'`), its object is missing, and the run image stops in the static
  constructors, before the game's main: the missing
  `s_shader_cache::s_shader_cache`, called from
  `c_shader_cache_initializer::c_shader_cache_initializer`+0x23
  (`src/unknown_043a40.cpp`), with or without the data. The link lacks
  134 game names. `--define` with the two-argument form above passes it:
  every file compiles and no game name is missing.
- **Stop 8** (the game source: the physics solver's scratch block
  `g_484b38`, `src/unknown_31c100.cpp`, which nothing in the source
  writes; port/link/README.md, item 7). In the level's first game tick
  the physics step (`simulation_316a20::function_316a20`+0x1cd,
  `src/unknown_316a20.cpp`) calls `function_31c100`, whose first write
  through the null block (`scratch->active = 1`) faults at
  `function_31c100+0x80`: a write at address 0x10. `--stand-in g_484b38`
  passes it.
- **Stop 9** (the physics library's start-up values). In the level's
  first game tick the physics step needs them; the port loads the
  physics library's start-up values from the player's own executable
  (Codex lane B's loader in `port/library/`), and port/play goes no
  further on this path until that loader is on main
  (port/library/README.md will say how to point it at the player's
  own executable).

**What is left before the first level plays:** stop A in the port's
headers (until then `--define`), stop 8 in the game source (until then
`--stand-in g_484b38`), and the start-up values loader. Past those, lane 7's
measurements of round 307 (port/link/README.md, "Where the run stops")
have the first level's opening play to its end and the second level
start, at these settings about 375 s into the run.

