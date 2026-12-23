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
| `scripts/level-list.txt` | the presses from start-up to the start of the last level a kept profile has come to, by the campaign's level list (`--saves-from`) |
| `scripts/tutorial.txt` | campaign.txt's presses, then the start of the second campaign level (it begins as the first level's opening ends; the runtime's level count does not see it begin, round 399), whose tutorial waits for the player to look, to walk, to go to a place and to use a control (rounds 393 to 399, with the player's executable named: `--xbe`): four full look pushes (up, down, up, down) from 640 s, the first three let go after 8 and 12 ticks (round 408); then (round 399) every step timed in the game's ticks, each as long as in round 398's s8: a step forward, a route round a table and behind a console into the box in front of the control (trigger volume 5), the view set, the action button held, and steps along the console with the action button; then a route through a doorway onto the lift (trigger volume 0), and a step right and one back off it on the level above into trigger volume 3, after which the level runs a car to the level's end; then (rounds 400 and 401) the next level's first steps, counted from `level5 mark` (the next level's play is the fifth level the runtime counts in a run of this file; round 400 took them 9,000 ticks after that stop), in the player's settled start frame: into trigger volume 27 and on into volume 28, where the player stands 600 ticks while the level's device comes down, then two legs that slide along the walls through an opening and down a ramp into volume 12 (one run of one; round 401's section has the way on from there, found by a driver beside the run); since round 402 three hand-overs (`# drive: hand over volume N` to `# drive: given back`) give the second level's legs into the device test's box, the route to the lift and the steps off its top to the driver under `run.py --drive` |
| `drive.py` | the driver (round 402 on): from each of link.py's samples of a running game it plays the levels after the first by pushes and presses appended to the run's followed gamepad script. It answers the second level's look tests, uses its control and rides its lift; it walks the third level from trigger volume to trigger volume to its end, the fourth from its start to its end (rounds 408 to 410; in the vehicles the level leaves it from volume 43 on), the one after it on foot (rounds 411 and 412), and the start of the sixth (round 412), by the waits of the levels' own scripts, known ways and a search; it fights, retreats, takes weapons, and saves the game for later runs. "The driver's rules" and "The third level, place by place" say what it does; given to run.py with `--drive` |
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
  apart or more; the first three let go 8 to 12 ticks after they
  begin, rounds 398 and 408, the fourth held 3 s or more), then the walk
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
- the driver (round 402 on): `driver_toy_world` walks `drive.py` through a
  made-up world with no game, from the second level's look tests and
  control through every goal of the third level in order to its last group,
  and checks each rule of "The driver's rules (rounds 403 to 407)" by
  itself: ways, heights and jumps, waits told by the scripts' frames, doors,
  volumes that kill, retreats, covers and restored saves, whom a fight takes
  and how its look pushes learn, blows, rounds and taken weapons, saves on
  the way, the pace and the threads' times, and new watches in a going run;
  the aim on both axes, the trigger's pulls, the racks and the way back from
  them, the platform, a blocked walk and the skipped scene (round 409);
  `driver_look_rule` holds `Look` to the game's rule and a short made-up
  fight; `driver_dry_run_and_beside` checks `--drive`'s command, settings and
  refusals, the hand-over's cut, the calls link.py makes, the report's lines
  from the driver's log, and `--difficulty` from every entry the screen can
  open on;
- the fourth level (round 408, `driver_fourth_level`), with no game: its
  play told from its opening scene's end or taken up from a kept save (a
  goal by its name or number), its goals kept apart from the third level's
  rules, each known way going on from one before it, the stand between the
  first waves, the look at the gate, a section's volume counted by the box
  or by the global its script sets; the volumes that kill read up to the
  level's own count; and the weapons a unit takes on the way to the third
  level's lift;
- a vehicle (round 410, `driver_vehicle`), in a made-up world with a made-up
  one: only a whole, upright, still one of a known kind with its driver's
  seat free is gone to, it is boarded from another side when the first one
  fails, driven along `ROAD4` to the end with every goal by the way counted
  as passed, backed out where it is held, and left when it is held too long
  or lies on its side; the walk goes on from there;
- a vehicle that tips (round 411, `driver_vehicle_tips`): one that rides up on
  a rock turns over with the rule turned off and does not with it on, and the
  stick is back within `TIP_LONG` ticks on a slope;
- a unit that is shut in (round 411, `driver_shut_in`): back to the last
  checkpoint once, twice at most before one goal, and not in a fight, in a
  wait, on a way that goes on or with a checkpoint made there;
- the fifth level (round 411, `driver_fifth_level`): begun after the fourth's
  end or taken up from a kept save, each known way going on from the one
  before it, no vehicle looked for, the wait at the deck's doors, and the walk
  onto a made-up platform and down inside it;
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
- the presses to the level list (round 410, `scripts_level_list`): the same
  as far as the campaign screen, one step down there, then A on the list, the
  level and the difficulty, whose line `--difficulty` finds;
- the menus by their screens (round 412, `driver_menus_by_their_screens`): the
  presses that `--drive` takes out of a kept script's copy and leaves in it with
  `--menus timed`, and the driver's own on made-up screens: none before a screen
  is up, the focus moved first from whatever row a list opens on, a press that
  changed nothing made again;
- the sixth level (round 412, `driver_sixth_level`): its opening skipped, each
  known way going on from the one before it, its friends not fought, a blade
  found out and laid by, no step off its narrow floors, and each of its waits
  (door, lock, lift, control, room) on made-up readings of the level's devices;
- the seventh level (round 412, `driver_seventh_level`): its play begun from the
  sixth's end and from the level list, its known ways, its waits (room, lift,
  hall) on made-up script threads, and what of the sixth level's rules must not
  reach into it;
- lives lost quickly from one save (round 412, in `driver_toy_world`): no stand
  after the third, and a fight from farther off;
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

## The third level, place by place (rounds 403 to 407)

What the level's scripts wait for, and the way from each place to the
next, in the start's frame (x forward, y left, z from the start's
centre). The scripts are given by number and their functions by kind, read
with link.py's `--script-body all`. The driver has the goals in `GOALS`,
the known ways in `HINTS`, the lines onto them in `LEADS` and the scripts'
waits that pass a goal in `Driver.told`. "How far a run gets (rounds 403
to 407)" has the runs that found all this.

| Goal | Where (middle, or a place in it) | What the script waits for, and what is known of the way |
| --- | --- | --- |
| 27, 28, 12, 13, 7, 8 | see round 401's section | **13:** the stand on volume 12's ramp ends when script 335's waves are over (global 19), 1,437 to 1,864 ticks after global 21 in round 403's runs, or after 3,000. **7:** the stair climbs 0.5 inside its open west edge, by a place on the landing's west side, (17.35, -0.82) |
| 9 | (13.72, -6.23) | script 338, after 8 or 9 or a squad down to 0.35 of its strength. The way passes the box at (16.9, -4.36); a straight walk at its middle meets a wall |
| 10 | (14.37, -14.35), 14.3 by 2.3 | the same script; it then powers device 417. The way begins at the ramp's foot and goes through the gap at x 17.2 (a wall stands at y -5.58) |
| 0 | (24.75, -10.98) | the structure switch 0 to 2. Round the south: (15.97, -16.11), (17.76, -17.21), (20.49, -17.40), (25.00, -17.63), then north along x 25 |
| 15 | (24.66, -10.63), inside 0's box and 0.2 to 0.4 smaller a side | script 341 begins here and not at the switch: a unit in 0 and south of 15 waits for ever |
| 45 | (41.42, -8.59) | script 341's waves; passed when that script waits for 16. The waves wait behind **device 418, a door above the floor**: up a ramp south from (23.83, -10.48) along x 24, east over the walk 3.0 below the start by (24.27, -12.49) and (25.38, -13.12), up a ramp north along x 25.7 to (25.58, -10.87); the door opens beside a unit |
| 16 | (35.78, -28.26) | script 344 begins, and the game saves. From 45's west end south along x 38, through a dip at (35.2, -21.1), west along y -23.6, south at x 28.5, back east along y -28.4 |
| 46 | (49.11, -43.27) | script 344's waves; passed at its last wave's count. Devices 415 and 416 are unlocked 900 to 1,300 ticks later (global 36); the walk goes on as far as the ramp's foot meanwhile |
| 2 | (22.51, -44.46), 5.55 below | the switch 2 to 0, through device 416: the ramp down begins at (38.52, -37.73) and is reached from the east along y -37.7 only. The door shuts behind the unit, so the trail is forgotten. The first enemy stands 4.6 ahead, at (20.0, -41.9), and one blow of it kills |
| 43 | (17.88, -45.62) | script 346 places two squads that **cannot die** (script function 293) until device 445 or 446 is 0.3 open |
| 42 | (16.60, -45.69), 1.0 up | 60 ticks later 445 and 446 are unlocked; the walk waits for one of them 120 ticks at most |
| 17 | (21.13, -44.58), 4.0 below the start | the stair's foot is at (19.3, -48.8); it climbs west to (15.6, -49.5) and comes back east along y -47.6. Passed also when global 24 clears: enemies push the unit off the open edge within a second or two |
| 41 | (22.67, -56.65) | east out of 17 to (23.5, -45.4), south along x 23.3 to (23.3, -51.3), then (24.2, -52.2) and (25.7, -54.2). The straight way is a dead end |
| 40 | (32.02, -61.33) | (24.2, -52.3), (25.7, -54.2), (27.0, -57.1), (29.8, -57.9), or a squad down to 0.25 |
| 39 | (26.50, -62.83), a platform 1.5 up | **a jump** up to a stair's landing at (31.1, -60.0, -3.05); see "The jump before volume 39" |
| 18, 24, 19, 20, 32 | 2.0 below the start | west and up by (25.3, -64.0) to 18 at (20.0, -67.2); (17.8, -66.9), (17.9, -67.6), over something low at (18.5, -68.5) into 24 at (19.3, -68.7); 19 at (27.0, -68.2); (29.7, -71.2) to 20 at (32.5, -66.3); past a wall at x 38.8 by (41.0, -65.7), (41.6, -68.4) into 32 at (41.0, -70.7). |
| 34 | (48.75, -78.82) | a lock (script 369): device 440 shuts behind the unit, 439 opens. The game saves at 32 as it begins |
| 35 | (38.79, -75.63), 7.4 tall | outside: 2.0 down over the edge past 439, at half a stick from 1.5 before it on (a full push from 0.65 went 0.88, past the ledge: round 410's run a), onto a ledge 1.5 wide at (49.7, -80.5), and back north under the lock by (49.2, -78.7), (47.0, -75.8), (46.6, -70.7) to (45.1, -69.5, -4.1). Nothing is under the floor's other sides. **Round 411's run b fell there five times**: it left by the door's north side, where a rail stands (the unit jumped it and went 1.7 on, over the ledge), and once went for a weapon that a falling enemy had let go of beyond the edge. The way leaves by the door's middle now, and no weapon within 2.0 of (50.4, -82.2) is gone to (`NO_FLOOR`) |
| 4 | (20.70, -80.27) | the switch 0 to 3, and the game saves: west along y -70 to (28.5, -72.9), then (24.5, -72.9), (23.3, -78.0), (19.7, -77.6). No floor south of y -78.5 east of the door: a search there fell |
| 29 | (16.3, -80.8) | script 373: two groups come, and **one of them has to be down to 0.35 of its strength** before device 424, the door in front of 21, opens. One group flies |
| 21 | (-8.8, -67.8, -13.0) | script 376: every player in the box; 424 shuts, the game saves, and device 425 on the other side opens with a blast. Gravity is 0.75 of itself from here to the lift |
| 31 | the hall beyond | any player, then a unit within 4 of device 427, a door |
| 26 | (-42.6, -56.2, -12.0) | a lift, device 410: every player on it. It goes down some 30 ticks after the unit steps on, which counts as passed |
| 22 | the lift's lower end, 27.0 below | script 380: the game saves and the last group is placed |
| "last" | the hall there | **none of the group left** (8 enemies, squads 97 to 101), and about 300 ticks |
| "end" | | script 387 asleep outside script 380: the closing scene has begun (5,223 ticks). From 300 ticks on the driver presses A every 150, which skips it (`skip=0` watches it), and logs what is loaded next |

Device 424's volume 23, on the slope between 29 and 21, is no wait for the
player. **Volume 48 kills** ("Volumes that kill", below).

**The hall past volume 21** has two platforms, 13.0 and 10.0 below the
start, with a gap of 5 between them. What joins them is an arm of the big
gun in the hall's middle (device 412), a part of that machine's own shape.
The way: from (-15.5, -63.4, -13.4) onto it at (-16.7, -63.6, -12.8), by
(-27.0, -57.5, -11.0) to (-34.4, -52.1, -10.1), down under the second
platform's edge at (-36.2, -52.25, -12.0), and by (-41.0, -53.8) through
device 427 at (-41.6, -54.8) onto the lift. The arm moves (its floor was
read up to 4 apart in height at one place), so the places on it have no
heights. At x -35.5 the edge holds a unit, and south of it is a floor at
-20.0 that no way leads up from.

**Volumes that kill.** A trigger volume can carry a kill number (its short
at +0x40, -1 for none); while that number's bit is clear in the game's kill
volume globals (`include/kill_volumes.h`), a unit inside the box is killed,
whatever its shield (`function_1ec500`). The game then restores its save, so
a harness sees a set back with full vitality and no enemy near. The driver
reads every number and the bits, logs which are on, and its search keeps out
of those with 0.4 round them (`Driver.kills`). In the third level only 48
is on, from the first tick: the drop under the way to volume 21, 11.0 by
17.3 round (-4.7, -68.0), from 15.3 below the start down to 28.9. (Round
405's section had another middle for it, which was wrong.)

**A dead unit's record** stops being readable at once, so the last sample
before a set back can still show it whole.

## The driver's rules (rounds 403 to 407)

What `drive.py` does now, by what it is for. Where an older round's section
says otherwise, this holds.

**Walking.**

- A known way is a list of places; a third number is a height, and the unit
  must be within 0.6 of it. A unit under or over its next place takes the
  way up again from the nearest one, the height counting four times. A push
  toward a place with a height is 14 ticks at most.
- Four pushes that bring the unit no nearer to a place send it on to the
  way's later place nearest to it, three times a goal; then, or after three
  pushes that move nothing, the way is given up for the search and tried
  again after 1,200 ticks. A push that moved nothing is first made again
  with a jump, then with side steps.
- `LEADS` has more lines onto a known way (where the game saves, where
  fights end up, the floor under volume 39's platform); the walk takes the
  line with the place nearest the unit, a height counting four times. A unit
  1.2 or more under its line goes over to another line that has a place
  within 0.6 of its height (round 408: a fall off that platform cost an
  unchanged run 43,869 ticks).
- From volume 2 on, the next way begins 5 ticks inside a box, 30 before it.
- From goal 46 on the view goes the way the walk goes (`face`): a push more
  than 50 degrees off the view is preceded by a turn.
- **Over a drop** the unit goes on at half a stick, 8 ticks at a time, and
  not back. **Off the side of a stair** (0.6 below the next place and 0.6
  beside it) it goes back to the way's nearest place on its own floor.
- **The last stretch to volumes 4 and 29 is run** (`RUSH`), from 10 away with
  0.6 of the shield: no fight and no way back until inside, 900 ticks at
  most; so are the hall from 29.5 to volume 31 and from 23 to the lift.
- A volume whose box is within `near` is entered whatever the shield, at the
  box's own height only.
- A wait for a door does not search round it: the unit walks as far as the
  door (device 416, 445 or 446, 424) and, where a group has to fall first,
  goes for the nearest enemy (`Driver.hunt`).

**A retreat** begins under a shield of 0.45. It goes back along the trail of
places walked, to the latest where the shield was full and which is 1.0
farther from every enemy than the unit is, or to a place of `COVER` where
there is one (below). It ends when the shield is full, wherever the unit
is; the walk then goes forward again along the same places. Places more
than 1.0 above the unit are left out, but not a cover's. An enemy within 1.5
is fought first. Hit at the retreat's end for 60 ticks with the body 0.15
lower and no harm done, or under the two squads that cannot die, the unit
goes on along the way instead, with no retreat for 400 or 500 ticks.

**After a set back** it stands until its shield is full (600 ticks at most),
from the second set back to the same save on for 300 at least, turned to
where the one stood that last hit it. A fight's state is dropped, what its look pushes
taught is kept. When two lives from one save were each lost within 400 ticks
(`QUICK`), the save itself stands in someone's view: the unit then does not
stand there, and a fight begins from as far as 14 off, before the first hit;
every fourth such life goes by the old rule (`Driver.early`, round 412: run a
lost 54 lives in a row at one save of the third level, made in the view of two
that shoot from 11 off, where it stood for its shield 130 ticks each time; then the
game itself went back to the save before that one).

**When it fights** (`Driver.fight`). An enemy is an actor of neither the
player's team nor a friend's (`friends`, team 2). A fight begins for one
within 9.0 and a hit in the last 150 ticks; for one within `fight_near` (4.0;
`NEAR` and `WAVES` have 5.5 and 6.0 for volumes 43, 42, 17 and 45, 46); or
for three that see the unit (`crowd`). Any drop of the shield or the body
is a hit. One that has not seen the unit for 45 ticks is passed over, but
within 2.2; one over or under it by more than 3.0 too (7.0 before volume
21, `HIGH`; and on the way to 42 and 17 those 1.5 above are walked past,
`DASH`). A fight ends with no enemy in range, 150 ticks after the last harm
done with the shield at 0.8 or more, 250 without a hit, or in a retreat. 200
ticks of walk follow, cut short by an enemy within 3.0.

**Whom and how.** The target is the nearest of those that see the unit, or
any within 2.2; it is kept 40 ticks after it last saw the unit, and a new
one 60. The trigger is held 15 ticks with the view within 6 degrees to the
side (more for a near one) and 8 up or down, and no friend nearer within 10
degrees; a friend in the line for 30 ticks has the unit step aside. Within
2.2 it steps back, within 1.5 it strikes a blow, 25 ticks apart. A target
that loses nothing to four full bursts is left alone where it stands. After
four at one that still stands, the unit walks up to it, with its shield at
half and fewer than three that see it (with both weapons dry after two).
Grenades (three at most) go at one with another within 2.0 of it, 2.5 to 7.0
away. Before volumes 34, 35, 31 and 26 a step goes only to where the unit has
walked (`EDGES`). A jump that has begun is let end before any of this.

**Look pushes.** By the game's own rule for the look stick since round 409
("The aim by the game's own rule", below). Where the rule is not read
(`model=0`, and the checks' toy worlds) they are as until round 408: what a
push turned is learned for each deflection (`fine` 0.38, half, three
quarters), the long ones apart; a push lasts 0.4 s of the game's pace at
most, one axis at a time; and a turn over 25 degrees (50 under 16 ticks a
second) is one long push, let go by the sample that reads the view within 8
degrees of its end.

**Samples** come every 0.12 s (`DRIVE_SAMPLE`) in a fight, for 150 ticks
after a hit and while an enemy within 12 sees the unit: three runs with one a
second turned to an enemy for 200 ticks and hardly fired. Four ticks is the
least (`fight_ticks`, 0.4 s at most): below 15 ticks a second they had come
2 ticks apart, each a stop of the game. On a calm walk
they come every 10 of the game's ticks at its pace, a second apart at most
(`calm_ticks`, round 408; a second at any pace before: at 26 ticks a second
pushes of 22 to 25 ticks came 35 to 37 apart, the unit standing until the
next sample).

**Rounds.** The weapon in hand is at the unit's +0x212, its four weapons'
handles from +0x218, the first magazine's two counts in each; an energy
weapon's spent share is at +0x184 (`function_101db0`), and what is left
counts as rounds, in hundredths. A dry weapon is changed at once for one
with rounds. With no enemy near, a dry second weapon is changed for one
where an enemy fell within 7 (`Driver.take`; the button changes the weapon
in hand). `ARMS` has the ways to weapons the level keeps; a taken one counts
as dry after 10 full bursts without harm.

**Until round 412 no run had read an energy weapon's charge**: link.py gives a
float as its four bytes and `rounds` took only a number, as its check gave it,
so each one read 0, was changed at once for any weapon with a round in it, and
was never changed to. 22 of the weapons round 411's runs took read 0; how many
of them had a charge is not known. The charge is unpacked now, and a full one is
told from a dry weapon by the game's own rule for one that can fire
(`function_100f00`, `src/weapons.cpp`): its definition has no magazine (the
count at +0x2c0, `magazine_specs`), or a first one that holds no rounds
(`charged`). Its trigger is held: a few hundredths gone in a hold do not say
that it fires once a pull, as a few rounds do. The log has a line at each change
of weapon. A **blade** fires from a charge too, and spends none of it on air: the
sixth level begins with one in hand, and four pulls that spend nothing show it
(`Driver.blade`); it counts for no rounds from then on.

**The view and the pace.** In a long stand, and on the walk before goal 46
with no enemy within 12, the view goes 60 degrees down (`rest_down`): the
same ramp made 4.4 ticks a second with it level and 7.6 to 7.9 with it on
the floor. Under `pace_low` ticks a second over 20 seconds the driver logs
what the run's threads do for 20 seconds (`Driver.slow_view`, for lane 4)
and turns the view away; it had cost run e of round 404 180 seconds at
under one tick a second.

**Two faults before the play.** A walk to the second level's control
(volume 5) that moves nothing goes back and round by `CONTROL_ROUND`. And
the play begins when the game's tick goes back at the opening scene's end; a
level first read above 1,000 ticks still shows the last level's count, so
one drop more is waited for. After a skipped closing scene the fourth level's
opening scene is not played out: its tick never went back in one run and went
from 499 to 4 in another, so its play is taken to begin at tick 400 (2,400
after a watched one; the scene there is 2,234 ticks long), and a drop after
that is met as a set back.

**What an enemy sees.** An actor keeps a reference to each object it knows
of (`include/props.h`: the pool `g_502418`, 0x3c bytes each, chained from
the actor's +0x58 by their +0x2c): the object at +0x20, how well it is seen
at +0x27, 0 for not at all (`src/unknown_265cb0.cpp`). The driver reads the
first 20 of each chain; a chain that ends without the player's unit is an
enemy that knows nothing of it (-1). The actors themselves are the first 32
records of `g_4f55f0` (0x888 bytes, `include/squads.h`): in use at +0, unit
+0x18, squad +0x30; the unit's team is at its +0x138, its body and shield at
+0xe4.

**What a burst does**, from 1,406 bursts of round 407's runs (a whole
enemy's body and shield count as 2): 0.111 within 2.0, 0.041 at 2 to 4,
0.025 at 4 to 6, 0.035 at 6 to 8; 0.054 with rounds and 0.030 with both
weapons reading empty. How far the view was off made no clear difference up
to 0.6 to the side of the target.

**Cover** (`COVER`). Places out of sight, from the level's collision mesh and
where the runs read each group: on volume 17's floor, where the game saves
in an open doorway at (19.75, -45.49), the corner behind it, (17.75, -43.2),
by (21.9, -44.35) and (21.1, -44.45) from inside the room, or (21.75,
-48.7) for a unit south of y -47.4; on volume 39's platform the stair the
unit came up by; before volume 21 the corner at the ramp's head, (13.2,
-81.9); before 31 the south corner of volume 21's room, (-8.3, -68.3);
against the last group the pocket by (-40.4, -50.0) and down to (-41.7,
-49.6). Round 407's runs had a full shield 60 to 240 ticks after they came
to the first or the third.

**Weapons the level keeps.** Before volume 17's floor stand two rows of
racks, script objects 451 to 458 among them, at x 18.3 to 18.9 north of the
doorway and x 20.1 to 20.7 south of it; round 407's run j took 240 rounds at
(18.58, -42.70) and later 220 at the second row. All of them, and the others
of the level, are in "Rounds for the lift (round 408)".

**Watches.** A driver loaded again while a run goes adds its new watches
(link.py's `watch`, its round 341) and logs how many cannot be read.

## The jump before volume 39 (round 407)

The landing is 1.0 over the floor with nothing below it. From some 25
tries in six runs and the level's collision mesh:

- the run-up has to begin within 0.15 of its place (`Driver.arrived`, eight
  short pushes), about 1.2 before the landing's edge: seven tries from up to
  0.4 farther back all came down under it;
- **from x 31.9**: from 31.48 to 31.70 none of seven came up, from 31.73 to
  31.84 two of five, from 31.9 on every one. Something stands on the
  landing's west part that the mesh does not have; the way on from there is
  north round it, by (31.5, -60.15);
- the view has to be within 5 degrees, since the stick's few hundredths to
  the side that would make up for more are too small for the game to read;
- it is judged after 50 ticks (one lasts about 46 on the flat).

A place marked `"jump"` in a way is one the walk takes with a single push,
the jump button, and the crouch button held in the air: that reaches 1.3
where a plain jump reaches 1.08. Twelve tries, then the search.

## Planning a way before a run has been there (`ways.py`, round 407)

`ways.py` plans a way from the level itself:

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
  volumes, `--weapons` (round 408) the weapons the level keeps, by type and
  script object. A shape stands as the model has it at rest; an animation
  may move it.
- The third level's structures by index: 0 holds the start to volume 0 and
  volumes 43 to 4, 2 the rooms between volumes 0 and 2, 3 all past volume
  4. `--volumes 132` is the fourth level, with structures 0, 1 and 2 and
  the driver's own start frame for it. Another level needs `--frame`, the
  start's place in the world and its facing (the driver's log has both).
- What it was checked against: the 125 steps between the places of the
  known ways from volume 42 to the lift. 124 have a planned way as short;
  the other is the jump before volume 39.
- What it does not know: enemies, crates and other loose things, doors that
  are shut, and ledges that only a pushed-up crouch passes.

## Runs from a kept save (round 405)

A run from start-up takes over half an hour to volume 2, so a change to the
driver there is tried from the game's own saved game:

- The pause screen's last entry of five saves and quits. Its dialog opens on
  cancel, so a press up comes before the A. It writes the game's **last
  checkpoint**, not the moment of the pause (`function_1241b0`,
  `src/unknown_123b30.cpp`), so a save asked for by hand keeps the very
  place where a run is set back again and again. It gave back 18 to 7,448
  ticks (round 408's run b, 73 s of the run and all of script 344's waves
  again). So the driver's own save waits (`SAVE_AGE`) until the last
  checkpoint is at most 600 ticks old, for up to two goals more
  (`SAVE_LATE`), and is else not made. The game keeps that checkpoint's
  tick (`CHECKPOINT`, set by `function_123e20`), and the driver's log has a
  line at each new one.
- With a saved state on the profile the campaign screen's first entry goes
  on from it (`src/unknown_2b116a.cpp`). Save, quit, the menus and the load
  took 100 to 107 s together.
- The pause does not open during a scene (`function_13cb40`). A paused game
  makes no ticks, so these presses are timed in seconds.

In a run with the driver, `--keep-saves NAME` has it save before the
goals in `SAVE_GOALS` (volume 2) once their way is open (`--drive-opt save_at=`
names others, `save_by=` a second of the run, and a file named `save-now`
put in `build/play/RUN/` asks a going run for one), go back in from the
menu and walk on (`Driver.save`, `Driver.saving`). The run's own profile is
copied to `build/play/saves/NAME` when it ends. Any number of runs can begin
from that copy:

    python3 port/play/run.py --script tutorial --drive --difficulty easy \
        --seconds 7200 --keep-saves door ...            # plays to the save and on
    python3 port/play/run.py --script resume --drive --drive-opt resume=2 \
        --seconds 1800 --saves-from door ...            # begins at volume 2's door

`scripts/resume.txt` presses start, one step down the profile list (its
first entry makes a new profile, the kept one is the second), and A
three times. (`--saves-from` deletes a kept cache's preferences first: they
can name the profile last played, where the list then begins.) `resume=N`
tells the driver which goal the save stands before; it takes the start's
frame from two of the level's boxes, counts the goals before N as passed,
and walks once the ticks run on. Such a run plays the difficulty of the
save.

**From a level's start, by the level list** (round 410). A profile that has
come to a level can begin it with no save there:

    python3 port/play/run.py --script level-list --difficulty easy --drive \
        --drive-opt resume=1079 --seconds 6900 --saves-from door ...

`scripts/level-list.txt` is `resume.txt` with one step down on the campaign
screen, whose entries are, with a saved game, that game, the level list and
one more (`c_campaign_options_list`, `src/unknown_2b116a.cpp`). The list holds
the levels the profile has come to and **opens on the last one it played**
(`c_campaign_level_handles_list`, `src/unknown_2c4e9c.cpp`, and
`function_1910d9`). The profile is written as a level is begun, so the
copy `--keep-saves` makes of a run that finished the third level is enough,
though its saved game is of the third. The fourth level's opening scene came
162.9 s into round 410's run d, which walked from 177.4 s on; by way of the
third level it takes 2,500 s. `resume=1079` is its first goal. The third level
has not been begun this way.

## The difficulty (rounds 403 and 407)

`run.py --difficulty easy|normal|heroic|legendary` puts taps of the
direction pad before the script's press on the difficulty screen (the first
line whose comment names the screen), in the run's own copy of the script.
The screen opens on **the difficulty chosen last** (`c_difficulty_list::v1`,
`src/unknown_2c4e9c.cpp`), which the game keeps in its preferences file on
z: (`function_121060`, `src/unknown_120d80.cpp`), normal without one, and
the list goes round at its ends. Until round 407 the taps were counted from
normal, so a second run on a kept cache that asked for easy played
legendary, and a third heroic. `run.py` now reads what the cache remembers
(`remembered_difficulty`) and counts from there, and the report of a run
with the driver gives the game's own value in the play (the game options'
short at +0x132, 0 easy to 3 legendary), in capitals when it is not the one
asked for.

## The menus by their screens (round 412)

A kept script presses its way through the menus at set seconds, 20 to 25 apart.
On a busy machine a screen can come later than its press: lane 8's runs lost
the press on the profile list so, and round 411's run m made all of its
script's presses in their seconds and no level was loaded. And the main menu
opens on the choice of the last start where a run keeps its preferences (lane
5's round 350), so a press that counts on its first entry chooses another one.

With `--drive`, the driver makes these presses itself (`Driver.menus`):
`run.py` takes the lines whose comments name a menu's screen out of the run's
copy of `campaign`, `campaign-slow`, `tutorial`, `resume` and `level-list`
(`menu_cut`; each stays as a comment, so the line numbers stay too) and gives
the driver the way (`--drive-opt menus=new`, `saved` or `levels`, with the
difficulty after a colon). At each sample the driver reads which screen is in
front (`g_54d598`, the front window's first, the screen's number at +0x70)
and which row has its focus (the focused widget, or the first one over it that
is a list's item: `Driver.menu_row`), as lane 8's `port/longrun/evening.py`
does. A screen that has been up for 1.5 s gets its press (`MENUS`), after the
focus was moved to the row the way wants, one tap a second; one that is still
up 15 s later gets it again. Every press is a tap, so the game sees it once
however slow a frame is. The campaign being on ends it.

`--menus timed` leaves the presses at the script's seconds, as a run without
`--drive` always has them. `driver_menus_by_their_screens` in test.py goes
through made-up menus that open on other rows, come late, or take no notice
of a press.

## The look tests answered as they come (round 406)

`tutorial.txt` pushes the look stick for the second level's four look tests
at 670 to 730 seconds of the run: too soon for a slow run and too late for a
quick one. A run with the driver drops those pushes and answers the tests
itself (`Driver.level2_looks`, the `looks` option): while the level's
start-up thread, script 76, waits in script 61 the push is up, in script 62
down, for 8 ticks the first time and 12 after that, and again after 60 ticks
while the same test still waits. (Until round 408 it was 4 and 6 of the
game's reads, which last half as long with few frames drawn: in both of
that round's long runs each test but the first took two pushes.) Once the thread waits in
script 69, the walk test, the script goes on from its step forward. The
driver also drops the presses at the console that are still to come once
the thread is in script 72, the wait for the lift (`Driver.level2_lift`).

## Where a run's time goes (round 405)

link.py stops the run (SIGSTOP) for each sample. The call chains of the 70
threads that were waiting took most of it, so the sampler works out the
first thread's chain only, the game's own (`quick_chains`): the stops fell
from 0.27 to 0.47 s to 0.03 to 0.12 s. What is left is drawing: in round
404's run f 93 per cent of the main thread's samples were in the graphics
device, and 80 per cent were waits for the host's driver. Fewer drawing
threads do not help on a busy machine. Rounds 406 and 407 left most of the
drawing out with a scratch copy of the graphics folder's draw file; that is
a setting now (`HALO2_PORT_DRAW_FRAMES`, "How far a run gets (round 408)").

**The driver's own store of built shaders** takes the most of the rest (round
412). One stretch, the fifth level's first 780 s, was played three times, one run
after the other, and the stands of the game of 2 s or more were counted from
187 s on:

| Shapes file (`HALO2_PORT_SHAPES`) | Graphics driver's store (`MESA_SHADER_CACHE_DIR`) | Stands | Time stood | Load, middle (least to most) |
| --- | --- | --- | --- | --- |
| empty | empty | 14 | 118 s | 98 (72 to 132) |
| kept | empty | 11 | 113 s | 99 (75 to 134) |
| kept | kept | 3 | 15 s | 98 (86 to 116) |

So a run whose time matters keeps the graphics driver's store from an earlier
run; the shapes file alone changes little.

**The batches of lines** the driver appends are held to the time they are read
(`now mark` before each, lane 12's script words): their pushes keep their
lengths when the game stood still between two samples.

## The aim by the game's own rule (round 409)

Until round 408 a fight's look pushes turned the view to the side first and
up or down after, each push waited for before the next, and what one turns
was learned from the pushes themselves. In round 408's five long runs the
middle one of 1,482 pushes up or down turned a third of what it was meant
to, that of 5,004 to the side seven tenths, and 597 fights took 0.22 to 0.27
of an enemy's body and shield in 100 ticks (a whole one is 2).

The game's code says what a push does (`src/unknown_1248b0.cpp`,
`unknown_217c40.cpp`, `function_185be0`), and `drive.py`'s `Look` does the
same sums, with every number read from the running game (`LOOK_READS`; none
is written down in the driver):

1. each axis loses a dead zone of 9,000 of the stick's 32,767;
2. the two axes together are stretched twice, from the stick's round to a
   square: a push on both turns each faster than alone, twice as fast on the
   diagonal;
3. what is left goes through a curve to a share of the player's look speed,
   so many degrees a **second** (not a tick: that is why a push turned so
   differently at each pace);
4. an axis held past a threshold speeds up over a set time, and starts again
   when it is let go.

`Look.push(ex, ey, least)` turns this round: the deflections and the time
that turn the view by so much on both axes at once, no quicker than `least`
(three ticks in a fight, `aim_least`, so that a frame more or less is no
large part of it).

**In a fight** each sample makes the push again (`Driver.aim`): what is left
to turn to where the target and the unit will be as it ends (`lead`, from
their last places), less what the push before still turns. Three things had
to be right before that held in the running game:

- *When a push turns the view.* From the line written to the first turn is
  0.2 to 0.3 s at 10 to 20 ticks a second, not the 0.06 s of the script's
  reading: the runtime's log says when each line was made
  (`Driver.steps_made`), and the wait to the next one is learned from that.
- *The aim help.* The game slows the view near a target; by how much is read
  at the start (`Look.near`), then learned from the pushes made there
  (`f["slow"]`). It holds within 8 degrees (`aim_cone`), and the part of a
  turn inside them takes so much more. The part of the last push still to
  come has to be counted the same way (`still_turns`): counted at full
  speed, the aim swung from side to side over the target.
- *A stop of the game.* It stands for up to 10 seconds as a new group comes
  in, and turns the view by the stick over all of that time in its next
  frame: pushes sent again meanwhile turned it 135 degrees. While the tick
  stands nothing is sent (`stood`).

The trigger is held for as long as the view is on the target (0.25 to the
side and 0.3 up or down of its middle, and 1.5 degrees), and from the push's
end on when that is near; it is let go for one sample every 45 ticks. A
weapon that fires once a pull is told by its rounds (`trigger`: twice 4 at most
gone in a hold of 30 ticks, the others use 10 and more) and pulled every 12
ticks: held, it let 3 rounds go in 50 ticks, for 40 of 96 stretches of run
s's fights, each round worth two or three of the other weapon's. The steps
away and up to a target keep their way in the world as the view turns.

**On the move** (`Driver.moving`, `moving=0` for none): outside a fight, with
a push of the walk or of a retreat under way, the same aim and trigger at
the nearest enemy within 9.0 that sees the unit, the move stick turned
against the view so that the feet go on where they went. Not in a jump or a
push at half a stick, not under the two squads that cannot die, on a run or
while a weapon is fetched.

In a made-up fight (a target walking round the unit, a made-up curve, the aim
help and the delays as above) the view was on the target 0.74 of the time at
11 frames a second, 0.78 at 16 and 0.72 at 27 while the unit stepped from side
to side, and 0.81 and 0.85 (at 11 and 27) while it stood; the learned pushes
gave 0.11 at best. `test.py`'s `driver_look_rule` keeps a short form of it.

In the game (sums over whole runs, in body and shield of an enemy per 100
ticks of a fight): 0.22 to 0.45 in six runs, 0.44 in run g. Round 408's
five long runs took 0.22 to 0.27. The view was on the target in 0.47 of a
fight's samples, 0.13 before.

**What else a fight needed** (round 409, from run a's lost lives):

- *Marks of a later game time.* After a set back the ticks are lower than
  the marks kept (`swapped`, `threw` and others), and a rule that waits 60
  ticks from one waited until the clock had caught up: a dry weapon was fired
  for 400 ticks with 144 rounds in the other. `forget_later` drops them all.
- *The way back.* Firing on the move is off on a retreat: the feet follow
  the view as it turns, so the unit went back at half its pace.
- *Side steps.* In a fight under fire the unit stood on one spot. It now
  steps from side to side (`dodge`, 16 ticks each way about the place the
  fight began at), and the aim counts the steps told (`drift`).
  What it is worth is not shown: fights with side steps took 0.28 to 0.65 of
  the enemy and lost 0.05 to 0.15 of the unit's own per 100 ticks, those
  without 0.11 to 0.42 and 0 to 0.04; but only a fight under fire has them.
- *Bursts that harm* are no reason to go up to an enemy for a blow, nor to
  change the weapon: both counts begin again when its body or shield falls.
  With rounds left the unit goes up only to one that has 0.7 or less; with
  none it stays at one within 2.2 and closes to 0.9, where a blow reaches (it
  had stepped away from it 22 times in 450 ticks).
- *Who cannot die.* Past volume 2 only squads 61 and 62 (script 346, until
  its door is 0.3 open); squad 60's two can, and are fought.
- *A way back that passes an enemy* is no way back: loops are cut out of the
  trail (`joins`), and where every way is closed the fight goes on.
- *Volume 17's doorway.* While one of 61 or 62 stands by it the unit waits at
  the stair's head (`head_of_stair`, 2,500 ticks at most). The 11 or 12 the
  volume then sets down come one after the other to a unit that stays in the
  doorway and fires first (`AMBUSH`); one that walks in meets them all. Only
  up to 7.3 off: rounds at ones that did not see the unit took 0.002 of body
  and shield each from 7 on and 0.006 from 5 to 7, and those from 2 to 5 at
  ones that did 0.03 to 0.05.
- *A fight that takes of its target* is not broken off by time (run b left one
  at 0.36, its own shield whole, and met it with 1.18 again, eight times).
- *The platform before volume 21* stands some 400 ticks at its lower end and
  goes up again with whoever is on it. Run s fought there for 393, was taken
  back up with three of them, and lost its first two lives so. After 150
  ticks there the unit now runs off it (`PLATFORM`).
- *A walk blocked beside its way* goes back to a nearer place of any of the
  way's lines (`rejoin`), and only then on to a later one.
- *A way given up as blocked* is taken up again from a later place of it within
  3.0, twice a goal, once the walk straight at the volume has ended too, and
  only then is there a search (round 410's run a: a friend stood in the way
  before volume 4, and the search 1.1 from the way's next place went off the
  floor's edge, 3,900 ticks lost).

## Rounds for the lift (round 408)

Round 407's run k came to the third level's last group with both weapons
dry, and each of its seven lives there began so. The level keeps weapons on
the way: two in volume 21's room, where the game writes the checkpoint
before the hall, at (-7.87, -67.30) and (-7.23, -66.29), and others beside
the lift's lower end, at (-41.95, -53.42), (-37.39, -48.49) and (-42.10,
-48.81), all of the two types runs took with 180 or 240 rounds. `ARMS` has
ways to them, and to those near volumes 45, 16, 46, 2, 17, 39, 19, 32 and 4,
each planned with `ways.py` (`ways.py --weapons` lists what a level keeps).
`ARMS_UNDER` says before which goals the unit goes there with more rounds
left than `arms_under` (200; 100 until round 409): 300 before volume 46's
waves, 250 before volume 31 and before the last group. Those at 16, where the
game writes the checkpoint before the waves, and on the lower floor behind
volume 2's door are round 409's, and a second one there, at (28.95, -45.70, -6.5), round
410's (108 rounds to both runs that went): with the new aim a fight uses its rounds
three times as fast, and run a went into the waves with 138 and through the
door with none, where one enemy's blow killed it, 8,000 ticks lost. The run
from volume 21 to 31 waits for a weapon that is wanted and
near, unless the unit is under fire.

Volume 17's two rows hold eleven racks, and `ARMS_17` has six places on them
and, since round 410, one of the two weapons at the room's west end:
a full one gives up to 240 rounds as the unit walks over it, and is empty
after that; the unit goes back by the places it came by (`way_back`). The
fight in the doorway takes more than one hand holds, and nothing else is kept
before volume 39, so the unit goes back there from as far as volume 40 with
nothing left, from 9.0 off with 60 and from 3.5 with 120. Two trips in a row
from volume 40's side left round 410's run a in the room, pushing at its wall
for 8,000 ticks: the way on to 40 has lines out of it now, from both rows and
from the west end (`_OUT_17`). Which rack is nearest is told by the walk and not by the straight line
(a wall is between the rows), and with none left it goes before its shield
is up.

What it gave: run b came to the last group with nothing in either weapon,
after 14,000 ticks with one or none of them loaded. Run c began from run b's
own save there, took 240 rounds at the first rack 170 ticks later and beat
the group at its first try, in 4,346 ticks. Run d came to volume 39's floor
with 33 rounds, took 240 beside it, and was on the lift with 114.

**A weapon that fired on by itself (round 410).** Round 409's run g came to
volume 17 with both weapons dry, and that was no fight's doing: its
`watch.tsv` shows 239 rounds going out between ticks 21,223 and 21,874 while
it walked, at the steady pace of a held trigger. The fault was this driver's.
The runtime reads the followed script every 50 ms, and of the lines it reads
together **only the first one's `+TIME` counts from that moment; the others
count from the line before**. Where one sample sent two batches, a walk
(`+0 stick left ...`, `+66t stick left 0 0`) and then the aim (`+0 drop`, ...
`+0 down right-trigger`, ... `+0.4 up right-trigger`), the second waited for
the first one's last hold: 66 ticks late the trigger was pulled at nothing,
and when the next batch began with a drop in that time, the release still to
come was dropped with it, and the trigger stayed down. In the last lines of
run g's log 2 of 8 drops came late so, by 0.46 s, both with the trigger. A
program around the runtime's own file, given two such batches at once, showed
the second made 2.2 s late. Now every batch begins with a mark at a time long
past (`Driver.from_now`: `0t mark`, or `0 mark` before a line in ticks),
which is made at once, and what follows counts from it; the same program then
made the second batch in the same moment. `Driver.fires_on` stays as a guard:
rounds going down in four samples in a row, 60 ticks and more after the last
line for the trigger, give one pull and a line in the log.

## The fourth level, from its scripts (round 408)

It has 132 trigger volumes and three structures; the unit starts at
(-592.15, -629.95, 1.57) in the world, and the places below are from there
with the world's axes (`START4`; `ways.py --volumes 132`). In `drive.py` its
goals are the volumes' numbers + 1000 (`FOURTH`), so that no rule of the
third level's volumes is taken for one of its own.

**The yard's waves.** The level begins with fights in the yard before the
start's own gate, and no place to go to: scripts 404, 405, 406, 409, 402,
403 and 399 place squads as groups fall to 0 to 3. What they ask of the
player: script 400 one inside volume 79 (a strip across the yard's south
end), 402 nobody in volume 11 (the start), 405 nobody in volume 126 (outside
the yard's gate). The driver stands at (10.45, 15.2) between fights, inside
79 and 67, and goes for an enemy within 40 that has not come for 400 ticks
(`Driver.waves4`). Some never come: they stand higher, in a side room at
(25.25, 30.45), on the west walkway or on the start's floor, or wait behind
the wall in the north, at (24.45, 37.85), and script 404 waits for them.
`HUNTS4` has the ways there, the room's by the ramp from (20.45, 28.65),
and since round 409 one out of the nook under the west walkway, (12.05,
30.05): before it had them, runs pushed 800 to 4,300 ticks at the walls
between. From the start's own floor, above the yard, it goes down by the way to
79 first (round 411: run c, set back to the start, pushed 7,900 ticks at that
floor's wall toward enemies in the yard below). The nook under the west walkway
is shut to the east at x 12.3: from there, and down from that walkway, `LEADS`
has the ways round by the south to the gate, which run c looked for for 1,300
ticks. **The way round the north wall is walked** (round 409's run s: from
(20.8, 38.2) it fought the group there, and the wave fell). The waves took
run c 26,300 ticks and run s 19,200 (to tick 24,262), with no life lost.

**The yard keeps four weapons** (round 409, `ARMS4_YARD`): one on its floor
at (6.85, 24.05), and up the ramp at (9.05, 27.05) two on the west walkway,
(7.85, 33.85), and one on the middle platform, (15.85, 24.45). Runs c and s
lived on what dead enemies let fall, and stood before the gate with none.
**Round 410's run d walked to all of them**: it came to the first with no
round left and took 180 there, took 240 at the west walkway, and went to the
gate with both weapons loaded; the first gave nothing the second time.

**The gate.** Once the waves are over script 377 waits for the player in
volume 67 (the yard) and not every player in 68, sets global 43 and wakes
374, which waits until **the player has the gate in view**: cutscene flag 3,
at (21.08, 17.96, -0.79), within 30 degrees. Then the gate (device 101) is
broken open from outside in two steps and global 44 set. The driver turns
the view there (`Driver.look_at`). Two strong enemies (squad 31) come out of
it, whom bullets and blows from the front take next to nothing from; no
script waits for them. Run c and the three beside it wore them down in 4,400
ticks; run s, dry, went up to one for blows and lost its life to it. So they
are not fought (`ARMOURED`): with 0.7 of the shield and neither within 1.1 of
the way ahead the unit runs past them, which took run h one blow (0.14) and
440 ticks to volume 16.

**From there each section has a script of its own**, woken by the one
before; it waits for the unit in one of its volumes and sets a global, which
`TOLD4` counts as well as the box:

| Script | Volume | Sets global | Where (a place in it) |
| --- | --- | --- | --- |
| 362 | 15 or 16 | 37 | (32.65, 17.45), outside the gate |
| 342 | 18 | 36 | (53.85, 7.65) |
| 330 | 22, 23 or 130 | 32 | (68.65, 9.45) |
| 312 | 28, 29 or 30 | 29 | (75.85, 25.05) |
| 297 | 37 | 28 | (83.65, 44.85) |
| 287 | 41 | 24 | (106.05, 45.05), past the structure switch 0 to 1 (volume 0) |
| 266 | 47 | 23 | a box over most of the second structure |
| 245 | 50 | 20 | (64.65, 175.65) |
| 230 | 51 | 14 | (83.05, 236.25); a slab 517 long and 17 deep across the way |
| 201 | 53 | 13 | (-10.35, 299.85) |
| 196 | 56, 57, 96, 58, 97, 61, 98 in turn | | from (-19.35, 378.65) to (32.45, 556.05), past the switch 1 to 2 (volume 2) |
| 178 | 63, 69, 62, 64 in turn | | (18.05, 666.05) |

The other goals between them (`GOALS4`) are volumes smaller scripts wait
for. The ways (`HINTS`) are planned with `ways.py` over the three
structures, before any run had been there. Run c walked them all from the
gate to volume 89 (goal 1089), and two needed mending: loose containers
stand before volume 50 that the level's mesh does not have, and on the short
stair to volume 88 the unit slid off the side at (58.3, 242.6), 900 ticks to
come up again by itself: since round 409 the way goes up it by its middle.
Round 409's run h walked them on to 96 in the third structure; from 58 on they
are pieces of the vehicles' road since round 410 (below). The way from the
gate's two to volume 16 is still run past them, but the run **ends at volume
41** (`FIGHT_FOR`): squad 66's five stand in the doorway at (103, 45) before
it, and round 410's run d, still running, lost its life to them, as round 409's
run g had; fought from the doorway they fell in 270 ticks, its shield never
under 0.79. To 52 the unit runs, both weapons dry (`RUSH_DRY`),
and before 58 it was killed, five enemies 2 to 5 above it. `ARMS` has this
level's weapons in the yard, as far as volume 37, and the only three of the
second structure: two on the stair's platform at volume 88, (57.9, 240.7) and
(55.85, 241.45), and one at 52, (23.45, 264.05); the third has none by the
way. When a planned way is held at one place, suspect a loose thing there (at
(72.4, 158.4) before 49 too): look at a kept frame and at where other units
have stood (`watch.tsv`), and plan round it.

## A vehicle, and the road to the fourth level's end (round 410)

The level's own script (412) ends it when the unit is in volume 65, x 95.7 to
143.0 and y 949.7 to 961.5, and waits for nothing else before that: some
1,000 units past volume 58, where round 409's driver stopped, with no weapon
kept by the way. On foot that is 15,000 ticks at a walk. The level leaves
vehicles for it. They come from its squads: a squad's place may name a
vehicle type (the entry's +0x28) and a seat (+0x2a), and seat mode 6 makes
**an empty vehicle and no one with it**.

| Squad | Made by | Where | What |
| --- | --- | --- | --- |
| 98 | script 224, once volume 51 is passed | (10.5, 273.0) and (-4.2, 304.9), beside the way from 52 to 53 | two small ones, empty |
| 71 | script 282 | (128.9, 73.0), near volume 70 | a small one, empty |
| 91 | script 241, after volume 50 | (69.5, 208.2) | a small one |
| 68, then 77 | scripts 285 and 265, after volume 41 | from (99.7, -10.0) | one with four wheels, a friend at its gun and the driver's seat left free |
| 102, 103 | script 200; after volume 80 | (-8.2, 304.6) and (0.1, 649.3) | one with four wheels, driven by a friend |

**What the driver does** (`Driver.vehicles`, `board`, `ride`; `--drive-opt
ride=0` leaves it on foot). From volume 43 on it looks every 30 ticks through
the pool of objects (12 bytes a head, read from the running game's memory,
since no list the watches read has a vehicle in it) for one of the kinds in
`RIDES` whose driver's seat nobody has, that stands upright and still within
`ride_near` (16) and 1.8 of the unit's height. It walks up to it, turns the
view to its driver's seat and holds the action button for 35 ticks, from up to
six sides. Four
walks that bring it no nearer end the try, and one it could not get into, or
that was held too long, is left alone for 6,000 ticks. Whether it sits is read
from the unit's parent (+0x14) and seat (+0x1fc).

Seated, the unit's own place is one inside the vehicle, so the vehicle's is
taken for it everywhere. The vehicle turns to where the view looks and the
move stick drives it: each sample turns the view to a place 3.5 to 9 ahead on
the road, the farther the faster it goes, and what the last push turned sets
how strong the next one is, since a seat has look speeds of its own. An
enemy within 22 and 6 degrees of the view is fired at with its gun. One that
has stood for 45 ticks is backed out for 30 to 60, and what held it, 1.0 before
its middle, is kept: from then on it is steered 2.2 beside that place, on the
road's side, and on the other from the third time there (`round_bumps`,
`Driver.bump`). After seven times with less than 10 of road gained, or on its
side for 60 ticks, the unit gets out and walks on.
Every goal up to the last one whose volume it is in counts as passed.

Other vehicles in its way, driven or not, are looked up in the same pool every
10 ticks and passed on the road's side of them, 1.1 and 0.55 of
their kind's radius from their middle (`Driver.others`, `RIDE_SIZE`). A thing
that is no vehicle is not seen by that. At volume 52 a machine 2.1 in radius
stands at (20.7, 263.1), which the level's mesh does not have: run d drove
into it twice and turned over there, and the road goes
round it by the north now. What stands at such a place is best found by listing
the pool's objects round it, by sort, place and radius.

**One left behind is fetched** (`Driver.fetch`). With no vehicle within 16,
nobody near and the shield up, the unit walks back along the road, `RIDE_BACK`
(75) of it at most, to one that stands within 4 of it, and only from the road's
nearest place straight up to it (a crate stood on the straight line): first one
that has carried it before, never one that would not take it from six sides,
each once in 6,000 ticks. The ground between volumes 51 and 53 is where that
pays: on foot run d went from a full shield to nothing there within 12 ticks.

**A seat nobody asked for** (`Driver.unwanted`). The action button that takes
a fallen enemy's weapon also takes a seat, if one is nearer: round 410's run a
sat down at a mounted gun beside (26.0, -61.2) in the third level, before
volume 18, and stayed there for the rest of its time, since its own place
then read as one 0.2 from the level's start. Any seat but the fourth level's
vehicles' drivers' is now left at once by the same button, and no fallen
weapon within 2.0 of it is gone to again.

**The road** (`ROAD4`) is planned with the way planner's code over the second
and third structures' meshes, 1.2 to 1.6 free on both sides and round the
crates the level places: 181 places, 1,660 long, from the low ground beside
volume 43 to volume 65. The goals past 63 (`HINTS` for 1084, 1063, 1069,
1062, 1064 and 1065) are pieces of it, so that they can be walked too. The
planner knows the mesh and has the crates as thin things only. Wherever a run
was held on this road, placed scenery, a machine, a parked vehicle or a big
crate stood there: list all four against the road before the first run over
new ground (their places from the level's lists, their radius from their
definition's float at +0x4).

**What the first runs over it showed** (round 410's runs d and e; both **played
the level to its end**, and the next one loaded):

| Where | What held it | What the road or the driver does now |
| --- | --- | --- |
| (101.2, 138.3), before volume 48 | a crate as high as a knee, 1.4 in radius: held seven times, and the unit got out | the road goes 3.1 beside it |
| (66.5, 159.1) and (66.5, 160.3), before volume 50 | two pieces of scenery side by side, each 1.4 in radius, with loose containers on them: run e held six times in 40 s (d twice, for one or two each) | the road goes south of both, at y 156.6, after passing north of the scenery at (72.5, 156.6) |
| (64.2, 166.2), (64.3, 171.6) and (57.9, 172.4), behind those | three pieces of scenery, 2.41 in radius each, with small crates at (62, 171): the pocket between the first two, open only at y 169, held run i for 9,000 ticks, in its vehicle three times and on foot | the road goes between them, at x 60.9; run i then came through once, in 13 s from the first group, and was thrown out at y 174 |
| (20.7, 263.1), volume 52 | a machine, on a slope: three times, and the unit was out of its seat each time, twice because the vehicle turned over | the road goes round it by the north |
| (15.5, 268.2), the ramp to 53 | the ramp's wall: the look ahead cut the corner | four places on the corner where two were |
| (28.3, 555.7), volume 98 | scenery 2.4 in radius on the middle of the tunnel: six times | the road goes by its right |
| (-26.6, 412.2), after volume 57 | a crate 2.0 in radius: run e once | the road goes by its right, at x -23.6 |
| (-42.7, 463.8), volume 58 | a crate 1.25 in radius, with the wall 1.7 beside it: run e seven times and run d twice, both on foot after it | the road goes between it and the crate at (-45.7, 461.3) |
| (37.5 to 38.5, 588.5 to 590.7), past volume 98 | five small crates and one 1.25 in radius, which the road ran over: every one of five passes was slowed there (run d twice, e, h and i once), and three put the unit out of its seat | the road goes east of them, at x 40.4; by the driver's look ahead the vehicle's middle then keeps 0.97 or more from them and 1.4 from the floor's edge. **Driven by round 411's run a** at its full 0.17 a tick, 0.0 to 0.5 off the road's line, with no touch |
| (13.5, 661.5), past volume 84 | nothing: a lip in the floor, taken at full speed. It threw the vehicle over in round 410, and round 411's run a, on that round's driver, twice | half a stick before it, one of `SLOW4`'s five places |
| (12.5, 720.2) and (18.5, 923.3) | scenery on the road, found on the list beforehand | round both; passed at the first try |
| (25.6, 937.7), the last tunnel's end | a big enemy vehicle that always stands there, 2.35 in radius, then two crates and a pillar as far as x 30.8: run d's vehicle twice, one life lost; run e's once, which then stood in its own way | the vehicle is stopped at y 926 and left, and the unit walks by the free lane along the other wall, x 22.9 to 25.2 (`LAST_GAP`) |

The unit that is on foot before that end runs, without a fight or a rest
(`RUSH` reaches 110 there, where the others' 60 fell short), with rounds left as
well since round 411: its run a was thrown out at (18.4, 917.7) with 205 rounds
and 0.19 of the shield, went 1.9 back in the sight of two enemies, and was dead
900 ticks later without having got past them.
Run h's first walk from there traded blows with one of squad 123 and then
rested in that one's sight: it was dead 1,200 ticks after the seat. Its second,
with the run, was through the gap 420 ticks after the seat, with 0.13 of the
shield, and in volume 65 after 3,230.

**The vehicle turns over.** Fourteen times in runs d, h and i the unit was out
of its seat with no press for it. The trace has the vehicle's upward axis (the
ridden object's +0x7c): ten times its height fell from 0.9 through 0 to as low
as -0.77 within a few samples, and the game puts the unit out then. Each was
where something held it or the ground is steep: at the containers before volume
50 and behind them, at volume 52 twice, after 55 and on the ramp before 58, at
the crates past 98 twice, and twice at the last tunnel's end. The other four
times it was upright, the nearest enemy 2.1 to 4.3 away; one of them may have
thrown the unit out, which is not proven. In those runs a turned one was not
boarded again; run h found another within 40 each time. The same action button
beside it **turns it back up**, from any side and before anything else in reach
(the second half of `function_151430`: its up under a set angle, the unit nearer
than both radii and 0.2). Since round 411 the driver does that with its own one
when it lies within 3.0, and boards it again; checked on a made-up vehicle.

**Since round 411 the driver lets go of the stick as it tips** (`Driver.tips`).
Of the 92 dips of that height under 0.7 in those runs 65 stopped at 0.4 or
above, and the unit was out of its seat after one of them; 27 went lower, and
it was out after 12. From 0.7 to 0 takes some 10 ticks, so the samples come at
a fight's pace while the height is under 0.9. The stick is let go when it is
under 0.7 and falling, when it is under 0.4, or when at its present rate it
will be under 0.4 in 6 ticks; for 45 ticks at most, since a slope that the road
goes along holds a sound vehicle at 0.45 to 0.65 for 200. A vehicle that tipped
at under 1.5 a second was riding up on what held it, so it then goes the other
way for 30 ticks. The other cause is a lip or an edge taken at full speed: at
(-34.6, 802.4) one threw it up in four of five passes. Before five such places
(`SLOW4`) the stick is pushed half way.

Another way out for a unit that is shut in is the pause screen's second item,
back to the last checkpoint, with no question asked (`src/pause_game.cpp`):
`+1 tap start-button`, `+4 tap dpad-down`, `+3 tap a-button`. It took run i out
of the pocket behind the containers, by hand. Since round 411 the driver does
it (`Driver.shut_in`): after 4,500 ticks before one goal within a square of 14,
with no fight and no wait on, if the checkpoint is older than that; twice a
goal at most.

**Which presses take the unit in** (`RIDES`, round 411). Over round 410's runs
14 of 33 presses from 0.4 to 0.8 of a small one's middle did and 4 of 36 from
farther off, and three that did not cost run h a life before 58. Nearer was not
the answer: round 411's run a pressed 13 times for nothing at two of them, from
0.29 to 0.98. The game does not ask about the vehicle's middle at all
(`function_c9040`, `src/unit_object_type.cpp`). It takes the seat's marker, a
place and a way on the vehicle's model, and asks that the unit's middle is
within 1.25 of it, that the unit **looks at the marker** within one angle, and
that it stands within another of the way the marker points:

| Kind | The driver's marker, ahead and left of the vehicle's place | Points | The unit's look, within | Its side, within |
| --- | --- | --- | --- | --- |
| 2 (small) | 0.18, 0.00 | backward | 60 degrees | 110 |
| 0 (four wheels) | 0.07, 0.26 | left and up | 70 | 70 |

So nobody gets into the small one from ahead of it, and from close by a look at
its middle can miss the marker by more than 60 degrees. The driver now stands
0.7 (0.85 for the other) from the marker, on a side it is taken from, the
nearest first, and looks at the marker; the log's line for a press has the
distance, the side and the look. With that run c was in at its first press at
one, but pressed six times for nothing at another, at (87.5, 152.6), each time
well inside all three limits: something else barred that one. The game offers no
seat of a wreck (bit 2 of the object's flags at +0x10a, `function_151430`), of a
vehicle closed to the player (bit 12 of those at +0x134) or of one with a thing
between it and the unit (`function_c92c0`). The driver leaves out the first two
since then and names them in its log ("not to be entered"); which of the three
it was is not known, since that one was gone from the pool before the first
look with the new rule. At volume 54 a crate 2.0 in radius at
(-20.2, 504.2) still slows the vehicle: the road is as three runs drove it,
with one touch each at most.

A vehicle covers 0.17 a tick (a walk 0.066). The game writes checkpoints with
the unit in its seat (twice between volumes 51 and 88, behind 53 and at 98),
and a set back to one of those is back in it. The place on the road is then
looked up anew (round 411: its run a, 600 ticks back, still steered by the
place it had been at, 26 off the road, against a wall).

## The level after the fourth (rounds 410 to 412)

It loads 2 s after volume 65 of the fourth. It has 117 trigger volumes, and
its world is the fourth level's own, so `START4`'s frame holds for it
(`ways.py --volumes 117`). In `drive.py` its goals are its volumes' numbers +
2000 (`GOALS5`), and `--drive-opt resume=2003` takes a kept save up there. Its
opening takes 2,019 ticks; then the ticks begin again at 3, with the unit at
(167.4, 951.2, -5.4), two friends beside it and an empty vehicle at (169.2,
952.2). That is this level's kind 0, not the fourth's: the kinds are numbers in
each level's own list, and this one is 2.2 in radius, with a driver's door on
either side, taken from within 1.75.

**On foot the long road is a bad one**: run b of round 411 lost its life on it
before volume 9, to two squads that stand at x 355 to 365, and the game had
written no checkpoint since the level's first tick. So the driver takes that
vehicle now (`RIDES5`) and drives it over `ROAD5`: 111 places from the start to
the steps past volume 114, 660 long, planned over the level's floors with 1.6
free on both sides and clear of the scenery and crates the level places. It
fires its gun by single pulls, 40 ticks apart. Past x 806 (`RIDE_TO5`) no
vehicle is gone to, and the rest is walked. **Run f drove all of it**: 672 of
road in 8,694 ticks at 0.08 to 0.09 a tick, past both squads and the hole, never
held and never set back; run b on foot had needed 19,700 ticks for the first
440 of it. The level's opening moves the vehicle away and puts another in its
place, so a try from before its ticks begin again counts for nothing.

- **The long road**: straight along x at y 942 to 956, up from -5.4 to 13.4 at
  x 410 to 450 and down to -5 at x 600. Volumes 3 to 9, 11, 10, 12, 63, 16,
  87, 14 and 15 lie along it in that order. Script 417 waits for the first
  ones in turn (evaluator f33, a player in a volume).
- **It has a hole** at x 404 to 408, y 946 to 950. Round 410's run e, walking
  down its middle, fell through it and was set back three times. A wall stands
  before it at x 385, y 944 to 949.5, and two crates at (394, 953.7) and (395,
  952.1). The way goes by the wall's north end, south of the crates, and over
  the lane at y 952.7.
- Then down a slope through 78, 79, 80 and 17, along 113 to 114 and 73, and
  over two steps between streets: the first, at (836.1, 892.3), has a ramp that
  goes up from the west only, from (832.3, 894.0), beside a face 0.5 high (run f
  pushed 1,300 ticks at that); the second, 1.0 high, is jumped up at (845.4,
  862.1). Round 410's run e had searched 3,000 and 16,000 ticks at them. Behind them 65, 67, 71, 68, 69, 70,
  72, 19, 18 and 74; the structure switches from 0 to 1 at (828.7, 854.4,
  -14.0) (volume 0), and 20 is 6 behind that.
- From 20 a passage goes south to a platform over a yard, with a weapon on it
  at (820.4, 835.5); down 3.2 into the yard, through a passage at (862, 770),
  south along x 898, and east at y 707 into a building (volumes 108, 22 to 25,
  39, 40, 34, 38, 41). Its stair goes by 29, 32, 30, 31 and 36 to the deck on
  top, 33.
- **The yard before volume 24** is held by squad 49, from (857, 771) on, and
  the unit comes to it from volume 23 with 15 to 51 rounds. Runs f and g lost
  three and four lives there. A weapon of another type (6, six rounds that
  burst) lies under the ledge the unit comes along, at (811.0, 785.2); the
  driver takes it now (`ARMS`), by the ledge's end and not straight down from
  over it, and each run got past on a try with it, one to five shots to an
  enemy. Run g
  had failed three times with it before, **twice by its own shot**: the driver
  fires as its view comes round to an enemy, and with the view 20 degrees off
  at (849.8, 775.4) that shot met the corner beside it: from 0.72 of the shield
  to dead within 14 ticks. Such a weapon is fired only with the view on one that
  sees the unit now, and not within 2 (`blast` in `aim_and_fire`). With nothing
  left it runs on (`RUSH_DRY`).
- **The hall before volume 29** has squad 71's three on its galleries, 2.4 over
  the floor, 17 to 40 off and never nearer, and **a door that opens late**:
  device 105, behind 29. Script 299 opens it once 301 has set global 26; 324
  wakes that when the hall's two groups of squads are dead, or after 316's 3,600
  ticks for the first, 2,370 for those a flyer brings and 1,270 of its own. Run
  g stood 6,200 ticks before it, run f lost five lives in the hall. The driver
  now runs through the hall and waits in the niche's north end, behind its wall's
  edge and a crate, for global 26 (`SHELTER`, `Driver.shelter`), 9,000 ticks at
  most. **There is no way back in it** (`NO_BACK`): run i, its shield down, went
  26 back through the open and lost its life there. On its next try, with that
  rule, it was in the niche after one run and waited 6,600 ticks with its shield
  never under 0.74.
- **The deck's doors**, devices 106 and 107, are locked until global 33 is set
  (script 298), which script 287 does some time after the unit was in 31 and 33.
  The driver waits before volume 61 for that, 6,000 ticks at most.
- Behind them 61, 105, 76, 89 and 66 lie on one floor at z -7.2: a passage 3
  wide along x 1023 and a bridge along y 642 to x 1080, over a street 16 below.
  Weapons of a kind the unit knows lie in them. **The passage's sides are not
  all walls**: at y 675 its west wall comes 0.4 nearer, and its east side is open
  between the posts. Run g, on one long line, pushed at that corner and went off
  the open side with a step round it; the way has a place every 3 there now.
  **The bridge is open too**, on its south side, at y 641.1: run i, on a line 12
  long at y 641.8, went off it at x 1033 twice. Its way is at y 642.3 with a
  place every 3.5, and the unit crossed it on both tries after that.

| Script | Waits for the unit in volume | Then sets global |
| --- | --- | --- |
| 373 | 17 | 45 |
| 354 | 20 | 41 |
| 338 | 21 or 90 | 40 |
| 330 | 24 | 39 |
| 325 | 25 | 36 |
| 270 | 61 | 20 |

**Its end is on board of something that walks.** Script object 102, the level's
first machine and 25 across, comes to the building once the unit was in 31 and
33 (script 291), goes on along the street once it was in 61, waits for it in 89
and stands at its last place as global 18 is set (script 257). The trigger
volumes 84, 85, 86 and 116 **hang on it**: a volume's entry names the script
object it is a part of at +4, and its box is then a place of that object's own
frame (`ways.py --boxes` says so since round 411; the levels before have none).
Script 263 waits for the unit in 85 on it, and global 3, which ends the level,
is set once the last group on it (39) is dead. Its floors at rest, over its own
foot: the lower deck 12.5, the upper 14.3 to 16.2, so with its foot in the street
the upper one is about as high as the bridge. A slope in its middle leads down
from the upper deck to the lower one's back end, where 85 is.

**Boarding it** (`Driver.platform`, `deck`, `aboard`; the places on board are in
the frame of the thing's body, its model's first node, whose place in the world
is read from the running game at the object's +0x116). After volume 66 the unit
goes back to the passage (`WAIT5`), out of the thing's sight, until global 18 is
set: run i saw that at 3,099.8 s, 110 s after volume 66, with the thing's body at
(1076.6, 631.9, -11.8), where it stays, moving up and down by 0.2. Then along the
bridge to the ledge at its far end. What runs i, l and n found there:
- **The jump** has to begin at the ledge's rim, y 637.0: the deck's side is 2.4
  away and 1.4 below. Run i jumped 1.9 before it, twice, and fell into the street
  0.5 to 1.3 short. A gun on a stand and three crates are along the rim; the lane
  between the last of them and the curb, x 1076.8 to 1077.6, is free (`LEDGE5`).
  From there run l came down on the deck each of six times.
- **Six are on board**, squads 84 and 85, on the lower deck and with their eyes
  elsewhere: with the unit on the ledge or on the upper deck over them none saw it
  for 900 ticks and more. Run l went down among them at once and beat two before
  a blow from 0.4 away took it, its shield at 0.74.
- **A weapon that bursts kills its owner in there**: the one that lies in the
  passage before the bridge has eight rounds, and run l's own shot with it
  ended three tries by all signs (its shield full, no enemy seeing it, dead 30
  to 45 ticks after the trigger): twice at an enemy under the deck it stood on,
  once as its view came round between the slope's walls. On board the driver
  takes the other weapon in hand, does not change back, throws no grenade
  nearer than 4.5, and fights only those on its own floor.
- **The stand at the upper deck's front** (`FRONT5`): the slope's head opens
  into a passage 0.8 wide, straight to it, so whoever comes up comes one at a
  time. Run l beat five of the six from there with its shield nearly full, and
  then stepped back off the platform's front. The steps of a fight go by the
  deck's own floor since (`footing`). Run n went into 85 before the six were
  beaten and had nine to fight, three of squad 89 with them. On its second try
  six came after it to the front, more than it could hold, and its rounds were
  gone with eight left. It had come down on the roof over the slope meanwhile,
  1.4 over the upper deck, where its shield and body filled up again under fire.

**Round 412 beat it, and with it the level, twice.** What is new in the driver:
- **They are met before the unit goes into 85.** Those on the lower deck are
  called up (`call_up`): from the slope's head a grenade or a shot down to its
  foot, then back to the front stand before they come up between the walls. A
  hurt unit goes to the roof over the slope and waits there until it is whole
  (`refuge`, `ROOF5`).
- **When they are awake the ledge is the stand.** Friends (squad 78, 9 to 12 of
  them) come to the ledge too and are seen; then the six stand on the upper deck,
  and squads 87 and 88 fill up their number. The driver fires from the ledge at
  those that do not see it as well (`AMBUSH["aboard5"]`), first at those with 0.8
  or less of body and shield, and crosses with one left, its own shield full.
  The friends do not beat them: in 900 ticks in cover, with only friends firing,
  the crew's body and shield together went from 8.42 to 8.39. A rule to stand in
  cover while they fight was tried and taken out again.
- **The ledge kills by its edges**, three times in eight passes: a side step over
  the rim with the shield at 0.91; a slide along a friend off the east curb at x
  1078, where there is no floor behind it; and a jump across that a fight cut short
  after 13 ticks, so that the unit came down on the deck's outer rim and slid off.
  So side steps end at y 637.9 or more, the unit goes back to the lane first when it
  is past x 1077.5, and the jump is let end before a fight may begin.
- **On board it takes a fallen enemy's weapon** for the bursting one.

Run b came from the level's start: volume 66 at 2,028.2 s, two passes lost, the
third across at 2,700.1 s, **global 3 at 2,947.4 s** (tick 49,490). Run d began
from run b's save on the bridge: four passes lost (two of them by those edges), the
fifth across at 784.6 s, **global 3 at 1,030.1 s**. A run from a kept save up at
2003 does not begin in the opening scene any more (`SCENE5`): its end had been
taken for a set back.

## The sixth level (round 412)

The level after the fifth has 123 trigger volumes and is a tower gone down from
its top floor (z 75) to its lowest (z 26.5). Round 412's runs b and d came to it
by themselves, from the end of the level before, and `GOALS6` (its volumes'
numbers + 3000) goes on to the level's end. `--drive-opt resume=3003` begins it from
the level list, once a profile has come to it. What a run needs to know:

- **Two opening scenes** with the unit 160 away from its start; the A button
  skips each (`opening6`, one press in 150 ticks). The play begins with the
  ticks at 7.
- **Other friends.** The unit plays for the other side here: team 3 are its
  friends and teams 5 and 6 its enemies (`FRIENDS6`). A driver without that fired
  at nine of the fifteen friends at the start.
- **A blade in hand** and an energy weapon of 100 in the second place: the blade
  is found out by four pulls that spend nothing, and the other is taken. Where
  the level keeps weapons that come with a whole charge is in `ARMS`; the type
  that has 18 rounds is left alone.
- **The lock** (volume 5): its first door (228) stays open for whoever is near
  it, so the unit stands at the far end (`LOCK6`), not in the middle, where a
  block is, nor 1.7 from the door, where run b kept it open for 3,000 ticks.
- **Narrow floors with nothing beside them**: the stair (1.0 wide, with a curb),
  the long ramp (1.2), the lane at its foot (1.0) and the two sides of a hole.
  The ways go down their middles, and a fight's side steps stay on them
  (`NARROW6`). Four of the five set backs before the lift were falls there.
- **The lift** (222) is an open plate, flush with the floor, with a rail on its
  east side: it is gone round to the west and stood on, and goes down by the
  action button. Its position reads 0 when it is **up** and 1 when it is down.
- **The room at its foot** has a control to be used before its later waves come:
  script 313 waits until the great machine at the east end (242) has left its
  place 0. Either of two controls beside it does that, and only for a unit that
  **looks at it** (round 395's rule): run b waited 9,000 ticks without knowing,
  and pressed eight times beside it before it turned to it.

- **The lower halls** (volumes 51 to 71): a hall of pillars, a ramp hall, two
  stairs down round a shaft, and the lowest floor's three rooms. The ways were
  planned with `ways.py` before a run had been there, and run b walked them at
  its first try, 424 s from volume 47 to 71 with no life lost.
- **The last room's gallery** has two doors, 221 on the north side and 215 on the
  south. Script 345 opens one of them, at random, and nothing that is read says
  which, so each is stood before for 1,200 ticks in its turn.
- **The flight.** The last room keeps vehicles that fly (the level's type 0, its
  seat taken from behind); the scripts wait for the unit in the first or the
  third of the three, 3.0 to either side of the middle. `FLY6` leads round the
  east side of the lake to a landing on its north side, clear of the level's
  walls by 1.3 and under the boxes that kill (volumes 83 to 86).
- **The end.** From volume 80 on, over the landing, script 383 waits at most
  4,000, 3,600 and 1,800 ticks and then sets global 27. After that the unit ends
  the level by standing in volume 121, on foot, before the landing's door. The
  script asks only once whether the unit is in volume 80, so the flight dips into
  it and goes back (`PEEK6`), the wait is spent in the last room where nobody
  shoots, and the unit lands once global 27 is set. One that has landed already
  waits on the landing's sloped rim (`HIDE6`), 1.8 under its floor and out of
  sight of those who stand on it: run b stood there for 8,200 ticks with up to
  nineteen enemies about, and its shield was never under 0.71.

A script's operator numbers, read off these waits: 13 is equal, 14 not equal, 15
greater, 16 less, 17 at least and 18 at most. (Taken for "equal", 15 had the
great machine's wait the wrong way round for a while.)

## The seventh level (round 412)

130 trigger volumes, the same tower, in the world's own frame too. Its play
begins behind the landing's door at (1.08, 136.01, 53.91), after an opening
scene of some 730 ticks that ends by itself and in which the unit is 7.3 away
(`opening7`). `GOALS7` (its volumes' numbers + 4000) goes on as far as volume 32;
`--drive-opt resume=4013` begins it from the level list, once a profile has come
to it. To the driver it is the sixth level with other places
(`s["seventh"]` beside `s["sixth"]`): the friends are of teams 3 and 7, and the
sixth's vehicles, narrow floors and ways round its ring are left out.

- **The corridor** (to volume 13) has two walls across it, each open at one end
  only, 0.8 wide: the first on the east side, the second on the west.
- **The first room** (volume 14) is 1.9 lower. Script 171 holds its far door
  (370) shut until thirty of a group have been there and none is left, or for
  8,000 ticks. A script that has not been woken yet is among the game's threads
  too, with nothing to evaluate: run g took that for its running at first.
- **The passage** to the shaft (volume 16) has three aisles, y 92.4 to 94.8. The
  middle one is closed half way; the others are open, 0.4 wide, at x 2.0 and
  -2.0. Run g pushed at the middle one for 1,500 ticks.
- **The shaft** (volume 17) has a lift (385), 11 by 9.5, that goes down by itself
  in six steps, from z 52 to 22; before each, script 200 waits for the unit to
  stand on it, 300 ticks at most but for the first. So it goes without the unit
  once that has been on it: run g went back into the passage for its shield and
  then stepped after it into the shaft. Now the passage's end is held until
  nobody is seen on the lift for 240 ticks (`mouth7`), and the way the unit came
  by is no way back once it is on it (`Driver.plate`). The plate has no rail: a
  fight that takes the unit 2.5 from its middle ends there, and the unit goes
  back to it. In its middle, at (0.0, 82.2), stands a control, which the ways
  go round.
- **The bridge** from the lift's foot to the west side hall is 2.0 wide with
  nothing beside it. On it and on the plate a fight's step has to end on the
  floor (`NARROW7`), and a way that is blocked is tried again by a short step to
  the side, not by a straight walk (`Driver.in_shaft`): run g lost a life to each.
- **Nothing left to fire.** The unit begins with a blade and one gun of 100, and
  the first room and the lift use that up. On the lift and at its foot
  (`RUN_DRY`) a unit with nothing to fire goes past everybody but one within 1.2
  of it, to the weapons in the west side hall: run g went after one for a blow
  over the plate's edge, and fought five at the foot for 900 ticks with a blade.
- **From its foot** the way goes round by the west side (volumes 18 to 20) onto a
  ledge 2.0 over the floor of a hall 24 long (volume 21), whose south door (367)
  script 224 frees after its waves. The unit jumps down, and there is no way
  back up, so the trail before the jump is dropped. Its stand and its cover are
  an alcove behind the wall at the hall's north end (`YARD7`, `COVER_YARD7`),
  seen from 14 in a hundred places of the floor; the first stand, in the middle,
  was seen from 50, and run g lost two lives there. A room between two doors, a
  passage and the west ramp round the tower's core follow, to the core's south
  door (volume 32).
- **The hall under the ledge** (volume 21) is as far as a run has been. Script
  224 sends its waves (each part has a limit, 300 to 3,600 ticks), then frees the
  south door (367) and wakes script 221. The unit may go then: script 224 waits
  only for it to be behind that door. The door read as opening for those who come
  in by it; `yard7` ends at either sign, with the shield full. Run h waited for
  the next script (208) and fought on for 5,600 ticks. With nothing to fire, the
  unit takes a weapon that an enemy dropped or one of the hall's own
  (`_ARMS7_YARD`). Run h tried one of kind 3 and one of kind 2 and its rounds
  read the same after it; what the others hold is not known yet.
- **Weapons.** Type 1 comes with a whole charge of 100. There are eight in the
  first room and two in the west side hall, each a few steps from the way, and a
  gun with more than 60 left is kept.
- **Not walked yet:** leaving the hall when its door is free (`yard7`'s last
  rule has only its check behind it), and all from volume 22 on: the room
  between the doors, the passage, the west ramp and the core's south door. Those
  ways are planned with `ways.py` only.
- **Kept files hold no checkpoint of this level.** Run i, begun with `resume`
  from what run h had left, came up in the fifth level, at run b's save on the
  bridge. So begin this level with `level-list` and `resume=4013`; it takes
  1,300 to 1,800 s to the hall.

## How far a run gets (round 412, 2026-12-23)

On easy, one frame drawn in ten seconds, at a load of 60 to 134, with one shader
cache kept from run to run (but for c1 and c2). "Set back" leaves out the
driver's own saves and the levels' openings.

| Run | Driver | From | Furthest point | Set back by an enemy or a fall |
| --- | --- | --- | --- | --- |
| a | the round's first, **unchanged** | start-up | the third level's volume 31 at 5,286.9 s; its limit of 7,500 s, before that volume again | 187 times, 165 of them before volume 31 and 14 before 29: see below |
| **b** | this round's, changed on the way | the fifth level's start | **the fifth level's end at 2,947.4 s, the sixth level's end at 6,349.8 s**, and the level after it loaded; ended by hand at 6,421 s | nine times: four in the fifth level (before 24, before 66, twice at the platform) and five in the sixth (off the long ramp, down the hole, twice in the room under the lift, out of a side opening of it). None in its last 1,260 s |
| c1 to c3 | this round's, unchanged | the fifth level's start | 780 s each, for the table of stands below | none (c2 took the opening scene for a set back) |
| **d** | this round's, changed on the way | run b's save on the bridge | **the fifth level's end at 1,030.1 s**, then the sixth level to its lift (1,797.1 s); its limit of 1,800 s | six times: four at the platform, two falls in the sixth level |
| **e** | this round's of 07:05, **unchanged** | start-up | **the third level's last group at 3,584.9 s**, the fourth's gate at 4,137.8 s and its volume 69 at 4,732.7 s; its limit of 4,800 s, in its vehicle | four times: twice before volume 26 of the third level, once in the yard of the fourth, once in the vehicle before its volume 50 |
| **f** | this round's of 07:33, **unchanged** | the sixth level's start, by the level list | **the whole sixth level, from its start at 64.8 s to its end at 1,712.6 s**; then in the next level's first corridor to its limit of 2,760 s | **none** |
| g | this round's, changed on the way | the seventh level's start, by the level list | the first room won at 278.4 s, the west side hall at 1,781.2 s, **the hall under the ledge at 1,823.9 s**; its limit of 2,700 s, in that hall's waves | twelve times: five times beside the lift (into the shaft, off the plate twice, off the bridge, and once in a fight at the plate's edge), once at the lift's foot with nothing to fire, six times in the hall |
| h | this round's, changed on the way | the same | the first room won at 438.4 s, the west side hall at 1,202.2 s, **the hall under the ledge at 1,270.4 s**, its south door free at 1,573 s (tick 27,543); its limit of 1,800 s, still in the hall | twice: thrown off the plate by a blast, and at the lift's foot. None in the hall, whose cover it had from the start |
| i | this round's last, unchanged | run h's kept files, by `resume` | came up in the fifth level, at an old save; ended by hand after two minutes | - |

**Fifty-four lives on one save.** Run a's game saved itself at tick 44,222 in the
view of two that shoot from 11 off. After each set back the unit stood there for
its shield, as the rules said, was hit, and walked on toward them with half of
it: 54 lives in a row, 12 to 14 s each, and later 111 more on another save of the
same place. `Driver.early` is the cure: after two lives lost within 400 ticks on
one save the unit neither stands nor waits for the first hit, but fights from 14
off. The check plays it; no real run has needed it yet. Run e, on the driver
with it, came by a better save and passed volume 31 at its first try.

**The sixth level's timers.** Run f flew into volume 80, went back to the last
room, stood there for 8,050 ticks without a shot at it, and landed once global 27
was set: 26 s later the level was over. Run b had landed at once and waited on
the rim; that works too, but with nineteen enemies near.

**What a kept shader cache saves** is under "Where a run's time goes": runs c1 to
c3 stood 118, 113 and 15 s. Runs d and f, with that cache, had no stand of 6 s in
1,800 and 2,760 s, and run e one, of 18 s, in 4,800. So give a long run a kept
`MESA_SHADER_CACHE_DIR`.

## How far a run gets (round 411, 2026-12-22 and 23)

On easy, one frame drawn in ten seconds, each run with an empty shader cache of
its own (Mesa's `MESA_SHADER_CACHE_DIR`), at a load of 36 to 120. "Set back"
leaves out the driver's own saves and the levels' openings.

| Run | Driver | From | Furthest point | Set back by an enemy |
| --- | --- | --- | --- | --- |
| a | round 410's, unchanged | start-up | **the third level's last group at 2,814.5 s with no life lost**; then the fourth level as far as its last tunnel (6,302 s); ended by hand at 6,482 s | seven times, all in the fourth: on foot before volume 50 and before 56, on foot between 62 and 64 twice, on foot in the last tunnel three times |
| **b** | this round's, changed on the way from 3,030 s on | start-up | the last group at 4,110.0 s, **the fourth level's end at 5,937.6 s with no life lost in it**, then the next level on foot, past its hole, as far as volume 16 (7,151.2 s) at its limit | three times: twice before 41 of the third level, once before 21. Once in the next level, before its volume 9 (6,434.0 s). Five falls off the ledge before 35 besides, mended on the way |
| c | this round's, changed on the way | the fourth level's start, by the level list | volume 50 at 2,761.8 s; ended by hand at 3,150 s before 51, to give its place to run e | three times: twice in the yard, once before volume 21 |
| d | e's, unchanged | the next level's start, by the level list | volume 8 on foot at 446.7 s; ended by hand at 530 s for run f | none |
| e | this round's, **unchanged** | start-up | the third level's last group at 3,575.6 s, the fourth's gate at 4,546.3 s and **its volume 51 at 5,042.0 s with no life lost in it**; its limit of 5,100 s, in its vehicle | twice, both before volume 21 of the third level |
| **f** | this round's, changed on the way | the next level's start, by the level list | the whole road driven by 791.7 s, **volume 29 at 2,278.4 s**; its limit of 3,500 s at the door before 32 | eight times: three times in the yard before 24, five times in the hall before 32 |
| **g** | this round's, changed on the way | the same | the whole road driven by 803.8 s, 29 at 2,339.9 s, through its door at 2,593.8, the deck at 2,676.6 and **volume 76, the 52nd of 54, at 2,763.9 s**; its limit of 2,800 s | four times, all in the yard before 24 |
| h | this round's, changed on the way | the same | volume 68 at 1,545.5 s; ended by hand at 1,643 s, at a load of 106 | none |
| **i** | this round's, changed on the way | the same | the road driven by 817.5 s, 29 at 2,459.2 s, 32 at 2,698.5, 61 at 2,848.4, **66, the last of the 54 volumes, at 2,989.8 s**; the big platform at its last place at 3,099.8 s; saved on the bridge at 3,289.6 s; its limit of 3,400 s | three times: before 19, in the yard, in the hall. Two falls off the bridge and two jumps short besides |
| j | **unchanged for 4,044 s**, then this round's last ones | start-up | the third level's last group from 3,312.1 s on, where it stood from 3,590 s with both weapons empty; with the driver mended the group was beaten at 4,105.3 s; then the fourth level's yard, its gate and the vehicle as far as volume 48 (5,492.8 s) with no life lost there; ended by hand at 5,600 s | twice in the third level: before 18 and before 26 |
| **l** | this round's, changed on the way | run i's save on the bridge | **on board** six times, inside at 328.0 s, five of the six there beaten by 843 s; its limit of 900 s | once by an enemy inside, once on the upper deck; three times by its own shot, once off the platform's front |
| n | this round's, changed on the way | the same save | **on board** twice, inside at 316.6 s; its rounds gone at 757 s with eight left on board; ended by hand at 850 s | once inside |

**What the vehicle rules did.** Run a, without them, was out of its seat unasked
seven times, pressed 41 times at vehicles and got into one seven times. Run b, with
them, got into the first one at its first press and drove it from volume 77 to
the last tunnel's end, 1,531 of road in 11,916 ticks, 565 s; its stick was let go
as it tipped 14 times on the way, and it never turned over; nor did run j's on
its 1,000 ticks. The rule does not save every tilt: run c's went over once with
it, and run e's twice, coming upright by itself the first time. Run e turned it
up, got in again, and then stood for its last 520 ticks: its nose was 164 degrees
off the road, the driver let go of the stick to turn on the spot, and one on
wheels does not turn while it stands. It is driven round now. Runs a and b drove
the lane past volume 98 at full speed with no touch.

**What an empty shader cache costs.** Stands of the game, its tick not going
on, by the runs' own traces:

| Run | Seconds played | Stands of 6 s and more | Of 2 s and more |
| --- | --- | --- | --- |
| a | 6,482 | 4, 30 s in all | 7, 39 s |
| b | 7,200 | 13, 200 s | 23, 230 s |
| c | 3,150 | 13, 215 s | 17, 228 s |
| d | 530 | none | |
| e | 5,100 | 5, 45 s | 23, 99 s |
| f | 3,500 | 6, 69 s | 16, 100 s |
| g | 2,800 | 14, 166 s | 25, 205 s |
| h | 1,643 | 29, 484 s | 35, 502 s |
| i | 3,400 | 23, 292 s | 31, 324 s |
| j | 5,600 | 7, 104 s | 17, 132 s |
| l | 900 | 3, 45 s | 3, 45 s |
| n | 850 | 5, 98 s | 7, 106 s |

The load beside a run counts as much as the empty cache: b's and c's fell in one
part of the fourth level at a load of 44 to 94, where run a had three of 6 to 8 s
at 38 to 55. Run h, at 44 to 106, stood most of all, up to 44.8 s; in one such
stand its threads ran 3.9 s of 20 and waited 17.8 s for a processor.

**A stand that never ends.** An enemy that loses nothing to four full bursts is
left alone for as long as it stays where it is. Run j stood 3.2 from the third
level's last one so, both weapons empty, for 14,000 ticks. Where a script waits
for a group to fall and there is nobody to go to, those left alone are enemies
again after 300 ticks (`forget_spent`), and with nothing left to fire the unit
walks up to them for its blows. Run j, given that rule, beat it 1,750 ticks later.

## How far a run gets (round 410, 2026-12-22)

On easy, one frame drawn in ten seconds, at a load of 20 to 134. The computer
was restarted 51 minutes in, which cut runs off; those are marked so. "Set
back" leaves out the driver's own saves and the levels' openings.

| Run | Driver | From | Furthest point | Set back by an enemy |
| --- | --- | --- | --- | --- |
| a | round 409's, unchanged | start-up | cut off past volume 21 of the third level (2,912 s); begun again: 39 at 1,647.6 s with no life lost, then **2,400 s in the seat of a mounted gun before 18**, the last group at 5,687.9 s, and on in the fourth level to volume 50 on foot at its limit (7,200 s) | five times: in that seat, before 41, before 31, by the last group, in the fourth level's yard; the first time two falls off a ledge before 35 |
| b | this round's first | start-up | the third level's last group beaten at 2,441.2 s with no life lost; cut off in the fourth level's yard | none |
| d | changed on the way | the fourth level's start, by the level list | **the fourth level to its end: volume 65 at 3,547.6 s, the next level loaded at 3,549.8 s** | five times: before volume 41; past 52; one shot between 88 and 89; at 52 again; in the last tunnel |
| **e** | changed on the way | start-up | **the third level's last group at 2,497.2 s, the fourth level's end at 4,600.7 s**, then the next level, as far as its volume 20 at 6,948.9 s | once: before 21 of the third level (2,015.0 s); in the fourth none. Three falls through the next level's road |
| h | changed on the way, four times | the fourth level's start, by the level list | **the fourth level's end at 2,359.7 s** | three times: running into a crowd at volume 29; on foot at 58; on foot at the last tunnel's end |
| i | h's last, unchanged for 1,700 s; then the road mended once and sent back once by hand to its last checkpoint | the fourth level's start, by the level list | past volume 98, on foot, at its limit (2,500 s) | twice: at the containers before volume 50 (1,523.1 s), then shut in behind them for 9,200 ticks; after 55 (2,362.5 s) |

The runs that finished the level drove from volume 43 to its end in 884 s (e),
1,102 s (h, two lives) and 2,340 s (d, four lives). With a filled shapes file
(`HALO2_PORT_SHAPES`, lane 4's branch) the game stood still for 2 s or more 4
times in run d (4.1 s at most), once in h, 4 times in i (9.8 s) and twice in e
as far as that level's end (10.3 s); run a, without one, stood once, for 2.1 s:
all runs here share Mesa's own shader cache, so this does not show what the
file does. Run i also stood for 96 s while the level opened, waiting for a
drawn frame to be finished; d and h did not. In the level after it, new to
both, e stood 18 times for 6 to 20 s, each time at a drawn frame.

## How far a run gets (round 409, 2026-12-22)

On easy, one frame drawn in ten seconds, at a load of 34 to 147. Runs a, b, s
and h had the driver changed under them as they went; f and g had one version
each from the third level's first tick on.

| Run | From | Furthest point | Set back by an enemy |
| --- | --- | --- | --- |
| a | start-up | 46 at 2,760.8 s, 2 at 3,937.2, 17 at 4,363.1; its limit of 5,400 s before 41 | nine times: before 0, three in 46's waves, five between 2 and 41 |
| b | a's save before volume 2 | 18 not reached: 17 at 923.4 s, 41 at 2,481.1, 39 at 2,719.3; ended by hand at 3,334 s | ten times: four at squad 60's two past volume 2, five in 17's doorway, one before 18 (37,093 ticks: the game writes no checkpoint between 17 and there) |
| s | start-up | the last group beaten at the first try (4,104.5 s), the fourth level's waves beaten (5,151.9 s) and its gate opened; its limit of 5,400 s | twice on the platform before 21, once by one of the fourth level's gate's two |
| f | start-up, one version | **the third level to its end** (its last group beaten at 3,788.9 s), then the fourth's waves (4,644.1 s), its gate and volume 19 (4,831.5 s); its limit of 4,860 s | twice, both by one enemy at arm's length: past volume 2 and in 17's doorway |
| g | start-up, one later version | **the third level to its end in 2,895.8 s with no life lost**; then the fourth level as far as volume 77 (4,427.6 s); its limit of 4,500 s | twice, in the fourth level: by the gate's two, and before volume 41 by squad 66's five, met on the way |
| h | s's save before the fourth level's gate | 16 by the run past its two (167.9 s), 88 at 1,246.4, 52 at 1,800.6 and again at 2,371.4, and **96, in the third structure, at 2,698.7 s**; its limit of 3,000 s | twice: past 52 the first time, and before 58 |

**Runs f and g are the first from start-up through the third level on one
version of the driver**, and s the first of all. No run stopped at a fault of the game.
The driver kept here is g's and three rules more: the run past the gate's two and the run
to 52, tried by h only, and the yard's weapons, tried by none. Still left to luck: 17's doorway with dry weapons (g
came through on blows) and 88 to 52: 108 and 72 rounds, four enemies on the next weapon.

## How far a run gets (round 408, 2026-12-22)

Long runs draw one frame every ten seconds (`--env
HALO2_PORT_DRAW_FRAMES=10s`, port/graphics' setting): the game then goes at
25 to 35 ticks a second in play on a machine at a load of about 100, where
round 407's runs needed a scratch copy of the draw file for it. A push
counted in the game's reads lasts half as long at that pace, so the kept
script's two on the first level are counted in ticks (`+8t`, `+12t`).

Runs a and b had round 407's driver, unchanged from start-up to their limit
of 5,400 s, both on easy, at a load of 67 to 124:

| Run | Volume (seconds) | Set back by an enemy | Ended |
| --- | --- | --- | --- |
| a | 0 (1,343.5), 2 (2,171.5), 17 (2,430.0), 39 (3,368.7), 18 (5,074.6), 35 (5,349.7) | once, in 17's doorway | before 4; 43,869 ticks lost to a fall off 39's platform |
| b | 0 (1,283.8), 2 (2,512.6), 17 (2,738.6), 39 (3,808.2), 35 (4,510.7), 21 (4,997.9), 26, the lift (5,115.4), 22 (5,209.9) | none | at the last group, both weapons dry |

Run e, from start-up with the look pushes in ticks, passed the second
level's four look tests with one push each; a and b had needed seven.

The later runs had this round's driver, on easy, one frame drawn in ten
seconds:

| Run | From | Furthest point | Set back by an enemy |
| --- | --- | --- | --- |
| c | b's save at the last group | the group beaten in 197.6 s; the fourth level's play from 571.2 s, its waves over at 1,724.7, the gate open at 1,733.6, volumes 1018 (1,993.7), 1029 (2,178.3), 1041 (2,371.5), 1077 (2,691.3), 1048 (3,137.1), 1050 (3,558.1) and 1089 (4,079.9) | twice: before volume 41 (1,064 ticks), and before 52 with both weapons dry (9,264 ticks, back to before 50) |
| d | a's save before volume 2, one version | 17 at 971.0 s, 39 at 1,889.0, 21 at 2,840.4, the lift at 2,928.6, **the last group beaten at 3,423.9**, the fourth level's play from 3,690.1; held in its yard to the end at 4,327 | once, past volume 42 |
| f | start-up, one version | 46 at 1,643.2 s, 17 at 1,960.6 and, after a set back, 2,273.9; 41 at 2,556.8, and no farther by 3,926 | seven times: in 17's doorway, then six times between 17 and 41 from one checkpoint |

An own save now costs 210 and 365 ticks (f, d), where it had cost run b
7,448. Run c's driver was mended four times on the way: the ways to
enemies that stand off (twice), and the way round the containers before
volume 1050, and once for the run past volume 21.

What kept frames of the fourth level showed, in words: a yard of brown
plastered walls under a roof of beams, a street with palms and planters
before a wide terraced building, a lane between concrete walls with a
parked truck, and, before volume 1050, corrugated containers.

## How far a run gets (rounds 403 to 407, 2026-12-20 to 22)

All with `--xbe`, main's Vulkan device, `--port-opt 3`, no file trace, the
kept tutorial script (or `resume` from a kept save) and the driver as
link.py's sample module. No run stopped in a fault. Ticks are the third
level's play's; "set back" is a restored state, not counting the driver's
own saves. The machine's load was 44 to 265, most of it other lanes' runs,
and rounds 406 and 407 left most of the drawing out, so seconds compare
only within a round. Until round 407 the difficulty was not always the one
asked for; the table has the one played.

| Round, run | Difficulty | Furthest point, from start-up unless said |
| --- | --- | --- |
| 403 a to e | easy | all five into volume 0 (ticks 7,390 to 17,181), the first runs to; e into volume 2 at 18,906 (5,486.6 s); 2 to 9 set backs each |
| 403 f, g | normal | at the second level's look tests until stopped; h and i, short normal runs, passed them. f's cause was not found |
| 404 a to f | easy | four into volume 2, the first at 6,399.2 s (tick 28,383); 11 of its 13 entries were killed there within 106 to 1,122 ticks; with the fight on 1, 2 and 0 set backs up to volume 2, without it 9, 5 and 2 |
| 405 a to d | easy | script 344's waves over at 15,949 and 16,303 (a, b); no set back in 11,700 to 18,100 ticks |
| 405 n | normal | in script 341's waves at its limit, set back twice |
| 405 e, f, g | easy, from a save at volume 2's door | four entries into volume 2, none killed; 42 in 437 to 1,835 ticks more; g on volume 17's floor at 23,845 |
| 406 k | easy, one driver, unchanged | 17 at 25,610 (2,111.0 s) with no set back from start-up; 41 at 38,085, 40 at 41,355 (3,187.7 s), its limit 3,300 s |
| 406 b | easy | 17 at 34,147, 39 at 82,139, 34 at 90,855, **volume 4 at 111,678 (8,022.3 s)**, 21 at 115,736; 8 set backs past volume 2 |
| 406 c, i | legendary | c set back six times about volume 7 |
| 406 d | normal | 16 at 16,212; set back five times |
| 406 j | heroic | 10 at 10,831; set back 20 times to one save just past it |
| 406 e, f | easy, from b's save at volume 2's door | 17 at 34,750 and 35,663 |
| 407 c | easy, one driver | 40 at 44,447 (2,615.9 s) with no set back by an enemy; then 14 to volume 17's floor |
| 407 e, g | heroic | e killed six times at volume 13's door; g, from that save with a later driver, past it with none, then nine times to script 341's waves |
| 407 j | easy, from c's save | the lift at 72,228, the last group from 4,217.4 s of the run, three of eight left at its limit |
| 407 k | easy | the last group from 64,578 (3,931.7 s); set back seven times by it, both weapons dry each time |
| 407 l | easy, its driver changed some forty times | 2 at 1,840.2 s, 17 at 1,878.2, 39 at 2,240.0, 21 at 2,872.6 with no set back by an enemy; three before volume 31; the last group beaten at 59,098 (3,278.1 s); **the next level loaded at 3,461.4 s, its play begun at 3,541.5 s** |

Rounds on the lift decided the last fight: l came with 111 and beat the
group at the first try, j with 105 and 180, k with none. Fights of round
407's c, a, g, j, k and l: 91 to 172 each from start-up, 307 to 1,373
bursts, 0.032 of body and shield a burst with that round's first driver
(c) and 0.068 with its last (k and l).

What kept frames showed, in words: inside volume 2, a dark corridor with a
row of orange panels; on the stair to 17, a high hall with round yellow
frames under its ceiling; past the lock, a wide grey hall under a low
concrete floor; at volume 4, a red door with a yellow warning sign between
white riveted walls.

## How far a run gets (rounds 394 to 402, 2026-12-16 to 19)

The tutorial file grew into the kept one over these rounds, and the driver
came out of the last two. All with main's Vulkan device and no file trace
(`--port-opt 3` from round 396 on), at loads of 1 to 210. No run stopped at a
fault: each went to its limit or was stopped by hand. In short:

| Round | Furthest point | What it settled |
| --- | --- | --- |
| 394 | the device test, from 780 to 812 s to the limit | one look push a test, at 660, 675 and 690 s, passes the look tests; one before they are up, or running on into the next, turns the look round or takes the other branch |
| 395 | the device test, 17 to 29 looks at the control refused | the control is used from its front, and has no power until script 57 has run |
| 396 | **the device test passed** (d6 at 845.9 s, g7 and h7) | script 57 runs with the player inside volume 5 and gives the control its power |
| 397 | **volume 0** (e7 at 1,310.2 s), **the lift and volume 3** (j7 at 1,600.4 s) | the way through the doorway to the second character |
| 398 | volume 3 again (s8 at 1,485 s) | look pushes counted in the game's reads pass at 5.7 to 12 ticks a second; seconds do not |
| 399 | **the next level** (i9) | steps in the game's ticks; two runs of one file still end a route 0.66 apart |
| 400 | volumes 27 and 28 and the device of the third level (c0, d0) | the next level's first steps, keyed to its own ticks |
| 401 | **volumes 12, 13, 7 and 8** (b, ticks 2,224 to 10,865) | a driver beside the run that searches the floor; the lift missed by 6 of 15 runs of the kept steps |
| 402 | volumes 12, 13, 7 and 8 in 6,319 ticks (m) | the driver's own walk into volumes 5, 0 and 3: the device test passed in all fifteen runs, and the car went in the three that searched volume 3 out |

## How far a run gets (rounds 388 to 393, 2026-12-15)

Each round stopped where the one before had found the next missing part;
every stop of them is passed on main since. In short (`campaign.txt` or
`campaign-slow.txt`, main's Vulkan device unless said):

| Round | Furthest point | First stop |
| --- | --- | --- |
| 388 | the first level's load to its end and its first game tick, 173 to 187 s | stop A, passed with `--define`; stop 8, passed with `--stand-in g_484b38`; stop 9 |
| 389 | the same tick at 194.8 s; two players on one machine the multiplayer level's first tick at 1,686.4 s, after the lobby's wait for the map copies (stop S1) | stop 9 |
| 390 | the same tick at 312.7 s with `campaign-slow.txt`; two copies by system link to the join | stop 9; stop J1 |
| 391 | the same tick at 248.8 s; two copies in the shared game at 420.0 and 423.3 s | stop 9 |
| 392 | two copies on main's device, the whole way through the menus, the join and the lobby's wait, to the first tick at 3,106.3 and 3,118.3 s; with warm caches at 624.9 and 611.6 s | stop 9 |
| 393 | the first level's opening to its end (about 396 s) and the second level from 437 s: its look tests (492 s), walk test (604 s) and the test of the place (612 s) | none: each run went to its limit, at the tutorial's device group test |

The stops, as other sections name them:

- **Stop A**: the port's headers did not declare the console's `min` and
  `max` of two values, so one file (`src/unknown_01cf50.cpp`) was refused
  and the run image stopped before the game's main.
- **Stop 8**: the physics solver's scratch block `g_484b38`
  (`src/unknown_31c100.cpp`), which nothing in the source writes: a write
  at address 0x10 in the level's first game tick (`function_31c100+0x80`).
- **Stop 9**: the physics library's start-up values, in the same tick;
  `port/library/` loads them from the player's own executable (`--xbe`).
