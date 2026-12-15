<!-- port/menus: gamepad scripts for every menu path of the native port
     (settings, split screen, system link, the online entry, profiles,
     B back out), a runner that plays them through port/play's harness
     and tables the screens each press reached, and its test. -->

# Every menu path (`port/menus/`)

port/play takes the port from start-up through the profile screens and the
main menu to the first campaign level. This folder takes every other path a
player opens from the main menu: the settings and their pages, split
screen to its lobby, system link to its lobby, the online entry (which must
fail politely with no network service), making, picking and deleting
profiles, and B back out of each screen. It drives the port from outside,
through port/play/run.py (lane 3's harness, called and never copied) and
the runtime's scripted gamepad; it adds no code to the port's image and
changes no game file.

| File | What it is for |
| --- | --- |
| `scripts/*.txt` | one scripted gamepad per path, in the runtime's format (port/runtime/README.md, "A scripted gamepad"); each starts with port/play's three presses to the main menu |
| `run.py` | the runner: plays each script through port/play/run.py with link.py's sampler reading the window manager's screens, and writes a table per path under `build/menus/` |
| `test.py` | checks the scripts and the runner with no game data present |

## Running it

From the worktree root, with Python 3 and the port's compilers (clang; no
Wine), the user's data folder in `HALO2_PORT_DRIVE_D` (or `--data`), and
no display (`DISPLAY` and `WAYLAND_DISPLAY` unset; the graphics device is
headless anyway):

    python3 port/menus/run.py                    # every path, one after another
    python3 port/menus/run.py settings online    # some paths
    python3 port/menus/run.py settings --look    # keep each run's frames (PNG) to look at
    python3 port/menus/run.py --dpad-hold 3.5    # d-pad held 3.5 s (a machine at 2 to 3.5 s a frame)
    python3 port/menus/run.py --check            # the scripts' format only
    python3 port/menus/run.py --dry-run          # each run's command
    python3 port/menus/run.py --table-only       # the tables again from the last runs
    python3 port/menus/run.py --clean            # port/play/run.py --clean: frames, scratch roots
    python3 port/menus/test.py                   # the checks (no data needed)

Each path runs as port/play's run `menus-NAME` (`build/play/menus-NAME/`,
with port/play's own report), with port/play's defaults (Vulkan, the
port's C files at -O3) and no file trace. Two runs at once need two link
tags: the scripts that turn the native network on use the tag
`menus-online`, the others `menus`.

A script can carry its own run settings on a comment line starting with
`# menus:` (port/play/run.py's `--seconds`, `--tag`, `--env`, `--link-arg`,
`--graphics`, `--port-opt`, `--sample`, `--every`); the runtime's reader
skips it as a comment.

## How a screen is told

link.py's sampler stops the run every 2 s for a moment and, with
`--watch`, reads the window manager (`g_54d598`, include/unknown_234c64.h)
there: the current screen of each of its windows (channels 0 to 5 and the
default one, as function_148262 maps them) and that screen's id
(`c_class_1473c9::screen_id`, +0x70), and for the two dialog windows the
dialog's id (`c_dialog_screen::dialog_id`, +0x610). The ids are the game
source's own: each screen class passes its id to the screen base in its
constructor, and the runner names each id by that class (68 ids in the
source). So a table says which screen was on top without a picture. The
offsets are those of the console's layout; test.py checks them with clang
for every window watched.

Each script step's comment names the screen the step is meant for and, in
brackets, the id of the screen that should be on top when it comes
(`[any]` for a spare press). The table marks each press `yes` when that
screen was on top, `no` when another was.

## The tables

`build/menus/NAME.txt` (and `.tsv`, `.json`):

- the run's settings, the frames presented and the second of the last
  one, and where the run stopped (port/play's report);
- each press: the second it reached the game, the screen on top then
  (every window from the top down, with ids and class names), whether it
  is the one the script names, the screens on top just before the next
  press, and the newest kept frame then as numbers only (frame number,
  second, pixels not black, colours, checksum);
- the screens in the order they came, with their seconds.

`build/menus/summary.txt` has one line per path: presses on the screen
named, the top screens in order, the frames, and the stop. Frames are the
user's data: without `--look` each run's frame folder is deleted once its
table is written; with it, look at them, describe them in words, and
delete them (`--clean`).

A run the guard stopped leaves no port/play report: its table takes the
screens from the guard's own readings (kept in the table's `.json`, so
`--table-only` can write it again) and each press's second from the
script, marked `(script time)`.

## Script rules

- Start with port/play's presses to the main menu, campaign.txt's (start
  at 8 s, A at 33 s, start at 58 s) or, for a busy machine,
  campaign-slow.txt's (10 s, 55 s, 100 s): the title, a new profile, its
  name keyboard's offered name. Same times and buttons; the holds may be
  longer (next rule).
- **A, B and start are held 8 s.** The game acts on them only on the
  first frame that reads them down (src/unknown_190001.cpp: frames down
  1), so a long hold never repeats; but a busy machine draws a menu frame
  every 3 to 5 s, and round 239 lost a 3 s start press that fell between
  two frames (split screen's first run stayed on the name keyboard).
  test.py asks for 6 s at least and 4 s up before the next press.
- On the main menu the campaign entry has the focus: never A or start
  there before a d-pad move (lane 3 owns the campaign; never open the level
  select or start a level). The main menu's five entries, in the order
  `c_main_menu_list::handle_item` (src/main_menu.cpp) takes them: the
  campaign, the online entry, split screen, system link, the settings.
  Lists wrap, so the settings are one move up and system link two.
- **A d-pad move is not exact at the port's menu speed.** The game moves
  the focus on the first frame that reads the d-pad down
  (`function_1907bf`: frames down 1) and again on every later frame once
  the button has been down 250 ms of input time (`function_190a3d`
  throttles to one move in 250 ms; `function_124950` adds at most 100 ms
  an update). A hold read on one or two frames moves once, a hold read on
  three or more moves again, and a hold shorter than a frame can fall
  between two reads and be lost: a hold of H seconds moves exactly once
  only while a frame takes between H/2 and H seconds. Round 239's menus
  took 0.9 to 6 s a frame (the machine's load): 1 s holds lost moves, 2 s
  holds doubled them, and 1.5 s holds, right at about a frame a second,
  were lost about half the time at 3 s frames. The scripts hold 1.5 s, use
  the fewest moves (one up for the settings), space them 12 s apart, and
  the tables show where each A landed; an exact press needs the runtime
  to release a button once the game has read it. Till then
  `--dpad-hold SECONDS` plays a copy of each script (under
  `build/menus/scripts/`, line for line) with every d-pad hold set to
  SECONDS: pick it from the machine's menu speed (port/play's
  `progress.tsv` gives the frames presented each second). Round 239 at 2.6
  to 3.2 s a frame: system link with 3.5 s holds put every press on its
  screen where 1.5 s holds had lost one move.
- **The guard.** While a run goes, run.py reads the game's windows itself
  (an ancestor may read the game's memory) every half second and stops
  the run the moment a campaign screen opens (campaign options 0xda or
  0xd1, the level select 0xb, the difficulty 0xc), so a move that lands on
  the campaign entry never reaches the level select. Its table then says
  so and lists the screens the guard read. `--no-guard` turns it off.
- An OK dialog (`c_dialog_ok_screen`, 8) closes only with A:
  `c_dialog_screen::v10` swallows B, Y and back. A choice dialog
  (`c_dialog_choice_screen`, 7) takes B or back as its second choice. The
  sign-out dialog (0x30, B on the main menu) opens with its second choice
  (the one that keeps the profile) focused.
- A screen change gets 25 s before the next press.
- The native network (`--link-arg=--online-native`) stays on the loopback
  address with a port base of its own (test.py checks it).

## What round 239 reached

Every path ran on the user's data with no fault and no crash in any
run; each ran to its time limit, except the online settings
choice, which ends the program (the port's answer to the dashboard), and
three runs the guard stopped. Screen ids are the source's (above).

| Path | Screens reached, in order | Where it stopped |
| --- | --- | --- |
| settings | main menu, settings (0x13), profiles (0xc1), B, settings, game variants (0x3c), B, settings, B, main menu | time limit; every press on its screen |
| split screen | main menu, sign-in (0x1e), lobby (0xe), B: leaving task (0xb6), sign-in, main menu, sign-out choice (0x30), main menu | time limit; every press on its screen |
| system link, no network | main menu, OK dialog 0x3b (no network), A, main menu, B: sign-out choice, B, main menu | time limit; every press on its screen with `--dpad-hold 3.5`; B does not close an OK dialog (the game's rule) |
| system link, native network on loopback | account choice (0x14), main menu, sign-in (0x1e), games list (0xd), lobby (0xe), B: leaving task (0xb6), games list, sign-in, main menu | time limit |
| online, no network | main menu, choice dialog 0x23 (no network); B: main menu | time limit; polite |
| online, the dialog's other choice | main menu, choice dialog 0x23, the network settings choice | the program ends with exit 0 at 213 s (port/runtime's dashboard answer) |
| online, native network on loopback | account choice (0x14), main menu, account choice again, A: main menu | time limit; polite |
| profiles: make one in the settings | main menu, settings, profiles, name keyboard (0xa7), edit menu (0x26), controller settings (0x27), look sensitivity (0x2a), B out, saving (0xee), profiles, settings, main menu | time limit |
| profiles: edit an existing one | main menu, settings, profiles, actions (0xc2), edit menu (0x26), controller settings (0x27), B, appearance (0x2f), B, voice output (0x37), B, B: profiles, settings, main menu | time limit; every press on its screen |
| profiles: sign out and pick | main menu, sign-out choice (0x30), title (9), profile choice (0xa), the saved profile, main menu | time limit; every press on its screen |

What is not reached yet: a profile's delete, the actions list's third
entry. With 1.5 s holds one of its two d-pad moves was lost (at 2.5 to 3 s
a frame) and the rename keyboard opened (an unchanged name there gives OK
dialog 0x46, which only A closes); with 3.5 s holds both moves doubled (at
1.3 to 1.9 s a frame) and the edit menu opened. Nor the same runs on a
quiet machine. A run's frame time swings by two or three times within the
run, so no fixed hold moves exactly once every time; lost moves and late
first presses are what sent three runs to the campaign entry, where the
guard stopped them before the level select. port/runtime's scripted
gamepad has no press that lasts exactly one game read; until it has, a
path's d-pad moves depend on the machine's load.

## Tests

`python3 port/menus/test.py` (Python 3, standard library; clang for one
check). It clears every `HALO2_PORT_DRIVE_*` setting first and needs no
game data:

- every script reads with lane 3's reader (the runtime's format) with no
  problem, has a first comment line, names a screen id in brackets on every
  step, keeps time order, and starts with port/play's three presses;
- no script chooses the campaign; d-pad holds, A/B/start holds and their
  spacing as above;
- the `# menus:` settings line: what is passed on and what is refused;
- a native-network script stays on the loopback address with a tag of its
  own;
- the source's screen names for the ids the scripts use;
- the watched offsets under the console's layout (clang, skipped without
  it);
- the dry run's commands (port/play/run.py, no trace, the watches, no data
  unless asked);
- a whole runner pass against a stand-in for port/play/run.py: the press
  table's screens, verdicts and frame numbers, the screens in order, the
  stop, the summary, and the frame folder deleted;
- the guard: a stand-in game (a 32-bit program built with clang, skipped
  without it) whose window shows the main menu and then the campaign
  options; the runner stops the stand-in run and its table says so, and
  `--table-only` writes the stopped run's table again from the readings
  the table keeps.
