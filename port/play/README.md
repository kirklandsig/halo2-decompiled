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
| `run.py` | the run harness: builds the port with port/link.py (or reuses its objects), runs it on the user's own copy of the game's data with a gamepad script, keeps the frames asked for, and writes a short run report under `build/play/NAME/` |
| `scripts/campaign.txt` | the scripted gamepad that presses through the menus to the first campaign level (Vulkan, `--port-opt 3`, no file trace) |
| `scripts/campaign-slow.txt` | the same presses farther apart, for the software pixel stage or a run under the file trace |
| `scripts/title.txt` | start-up to the title screen and the profile choice only (a short run that checks the data and the first press) |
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
    python3 port/play/run.py --no-data --seconds 20     # start-up and the frame loop only
    python3 port/play/run.py --script campaign --dry-run # the command and settings, no run
    python3 port/play/run.py --clean                     # delete every kept frame and scratch root
    python3 port/play/test.py                            # the checks (no data needed)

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
two tags.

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
- the kept frames;
- every file the game opened, by its game path (`d:\maps\[map A]`), with
  its result (opened, failed and why, opened for writing).

link.py's own files of the run (`run.txt`, `progress.tsv`, `files.tsv`,
`run.log`, and with `--sample` `samples.tsv`, `scripts.tsv` and
`watch.tsv`) are copied beside the report, so a later run of the same tag
does not overwrite them. The map letters' key is
`build/play/map-letters.tsv`; letters are given in the order runs first
open the maps and stay the same from run to run.

## The scripts

The format is the port runtime's scripted gamepad
(port/runtime/README.md, "A scripted gamepad"): one step per line, times
in seconds after the game's input start-up (a fraction of a second after
the run's start), `+SECONDS` after the step before, `#` starts a comment.
Each line of port/play's scripts ends with a comment naming the screen the
step is meant for; the report prints it beside the second the step
reached the game.

| Script | For | Presses |
| --- | --- | --- |
| `campaign.txt` | the Vulkan backend, `--port-opt 3`, no file trace | start, A, start, A, A, A, A at 8, 33, 58, 83, 108, 133 and 158 s (25 s apart), then two spare A presses |
| `campaign-slow.txt` | the software pixel stage, or a run under the file trace | the same seven, 45 s apart, from 10 s, then three spare A presses |
| `title.txt` | a short run: the title screen and the profile choice | start at 8 s |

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
  every other frame the game samples black (lane 4's to change).
- **The menus draw at one or two frames a second** with either backend
  (frames 148 to 237 in 72 s). With link.py's sampler every 2 s through
  the menus (72 samples), 81% of the main thread's samples were in the
  Vulkan backend's flush (`port_vk_flush`), and 40% of all of them a flush
  under a text widget's draw (`c_text_widget_45a5e0::v4`, from
  `c_window_channel::render`); the level's loading screen draws at 16 to
  23 frames a second.

## Tests

`python3 port/play/test.py` (Python 3, standard library; clang for one
check). It needs no game data and clears every `HALO2_PORT_DRIVE_*`
setting first:

- every script reads with no problem, in time order, with the game's
  button names, a first comment line and a comment on every step;
- the campaign script's presses: start first, then only start and A
  (nothing that goes back), the keyboard's start right after the profile's
  A, at least 20 s apart;
- the runtime's own reader (`port/runtime/gamepad_script.c`, built for the
  32-bit host with the gamepad calls it never makes left empty) makes as
  many steps of each script as run.py counts, and refuses the same lines
  of a bad script (skipped when clang or the runtime's file is missing);
- run.py's reader on a script with every action and five bad lines;
- the dry run's command and environment (no `d:` unless asked, the scratch
  root under the run's folder, the script, stand-ins and defines passed on);
- a whole harness run against a stand-in for port/link.py that writes the
  files a run writes: frames kept at the numbers and second asked, the
  stop's function, offset, source file and chain, the gamepad steps with
  their screens, files by game path with map files by letter (no map
  name anywhere in the report), the scratch root deleted, the report
  written again from the kept files, and `--clean`;
- run.py stopped from outside (SIGTERM) while a stand-in link and its
  child run: both are gone and the scratch root with them;
- the frame counts and the PNG copy (top row first), and the map letters
  (stable from run to run, past Z).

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
  `src/unknown_01cf50.cpp:8934` and `:8936` (the function at 0x1f5c0)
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

