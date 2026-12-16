<!-- port/menus: gamepad scripts for every menu path of the native port
     (settings, game variants, split screen, system link, the online entry,
     profiles, B back out), a runner that plays them through port/play's harness
     and tables the screens each press reached, and its test. -->

# Every menu path (`port/menus/`)

port/play takes the port from start-up through the profile screens and the
main menu to the first campaign level. This folder takes every other path a
player opens from the main menu: the settings and their pages (making and
deleting a game variant), split screen to its lobby, system link to its lobby, the online entry (which must
fail politely with no network service), making, picking and deleting
profiles, and B back out of each screen. It drives the port from outside,
through port/play/run.py (lane 3's harness, called and never copied) and
the runtime's scripted gamepad; it adds no code to the port's image and
changes no game file.

| File | What it is for |
| --- | --- |
| `scripts/*.txt` | one scripted gamepad per path, in the runtime's format (port/runtime/README.md, "A scripted gamepad"); each starts with port/play's three presses to the main menu |
| `run.py` | the runner: plays each script through port/play/run.py, reads the game's screens and its reads of each press while the run goes, stops a run that reaches a campaign screen (the guard), makes each d-pad press move once (the gate), and writes a table per path under `build/menus/` |
| `test.py` | checks the scripts and the runner with no game data present |

## Running it

From the worktree root, with Python 3 and the port's compilers (clang; no
Wine), the user's data folder in `HALO2_PORT_DRIVE_D` (or `--data`), and
no display (`DISPLAY` and `WAYLAND_DISPLAY` unset; the graphics device is
headless anyway):

    python3 port/menus/run.py                    # every path, one after another
    python3 port/menus/run.py settings online    # some paths
    python3 port/menus/run.py settings --look    # keep each run's frames (PNG) to look at
    python3 port/menus/run.py --dpad-hold auto   # d-pad holds scaled from the newest runs' frame time
    python3 port/menus/run.py --no-gate --dpad-hold 3.5   # no gate: d-pad held 3.5 s (2 to 3.5 s a frame)
    python3 port/menus/run.py --parallel         # one thread per link tag
    python3 port/menus/run.py --parallel --spread menus,menus-b   # the untagged scripts on two tags, 3 threads
    python3 port/menus/run.py --check            # the scripts' format only
    python3 port/menus/run.py --dry-run          # each run's command
    python3 port/menus/run.py --table-only       # the tables again from the last runs
    python3 port/menus/run.py --clean            # port/play/run.py --clean: frames, scratch roots
    python3 port/menus/test.py                   # the checks (no data needed)

Each path runs as port/play's run `menus-NAME` (`build/play/menus-NAME/`,
with port/play's own report), with port/play's defaults (Vulkan, the
port's C files at -O3) and no file trace. Two runs at once need two link
tags: the scripts that turn the native network on use the tag
`menus-online`, the others `menus`. `--parallel` plays each tag's scripts
in a thread of its own; `--spread TAG,TAG` (with `--parallel`) shares the
scripts that give no tag of their own among the tags listed, in turn, so
the pass takes a third thread (each new tag links its own image first).

A script can carry its own run settings on a comment line starting with
`# menus:` (port/play/run.py's `--seconds`, `--tag`, `--env`, `--link-arg`,
`--graphics`, `--port-opt`, `--sample`, `--every`); the runtime's reader
skips it as a comment.

## How the runner reads the game

While a run goes, run.py reads the running game itself (an ancestor may
read a process's memory), from the image's own addresses (`nm`):

- every tenth of a second, the window manager (`g_54d598`,
  include/unknown_234c64.h): the current screen of each of its windows
  (channels 0 to 5 and the default one, as function_148262 maps them) and
  that screen's id (`c_class_1473c9::screen_id`, +0x70), and for the two
  dialog windows the dialog's id (`c_dialog_screen::dialog_id`, +0x610);
- every hundredth of a second, the input globals (`g_4e61b8`,
  include/unknown_1248b0.h): for each of the four gamepads, the frames
  each button the scripts press has been down (function_124c00 adds one a
  read and clears it when the button is up). The first frame a count
  shows is the game's read of a press: the runner keeps its second, the
  screen on top then and the most frames the game counted it;
- every second, the saves on the run's writable drives: the folders of
  port/play's scratch root (`build/play/menus-NAME/root/`, one folder a
  drive) that hold port/runtime's save name file (port/runtime/console.c
  keeps each profile or game variant in a folder of its own). Only the
  count is kept: making a profile or a variant adds one, deleting one
  takes one away, so the table shows whether a delete reached the host.

The ids are the game source's own: each screen class passes its id to the
screen base in its constructor, and the runner names each id by that
class (72 ids in the source; the custom game profile screen's load
procedures pass the id first). So a table says which screen was on top,
and which screen took each press, without a picture. The offsets are those
of the console's layout; test.py checks them with clang.

With `--no-gate`, link.py's sampler (`--sample`, `--watch`) also reads
the windows every 2 s into port/play's `watch.tsv`, as in round 239.

Each script step's comment names the screen the step is meant for and, in
brackets, the id of the screen that should be on top when it comes
(`[any]` for a spare press). The table marks each press `yes` when the
game read it on that screen (the last reading before the game's read: a
reading at the read itself often shows the screen the press opened, in
the same frame), or, with no read, when that screen was on top as it came;
`no` when another was; `not read` when the game never counted it down.

## The gate: one d-pad press, one move

The game moves a list's focus on the first frame that reads the d-pad down
(`function_1907bf`: frames down 1), not on the second (frames down 2 and
under 250 ms of input time: `function_124950` adds at most 100 ms an
update), and again on every frame from the third (250 ms or more; the
menu clock's 250 ms throttle in `function_190a3d` is always met at the
port's frame times). So a press the game reads once or twice moves once,
and one it reads n times from three on moves n - 1 times. A fixed hold H
moves exactly once only while a frame takes between H/2 and H, and the
port's menu frames swing by a factor of 2 to 6 within one run (round 239:
0.3 to 7 s), so no fixed hold works every time.

The gate makes it exact from outside the game. The scripts hold the d-pad
8 s (longer than the slowest menu frame measured, so the game reads the
press at least once). When the game has counted a d-pad press down twice,
the runner stops the game process (SIGSTOP) and lets it go on (SIGCONT)
once the script has surely let the button go: the hold after the first
read was seen, which cannot be before the press came. The script's own
thread is stopped with the game, so it lets the button go the moment the
game goes on, well before the game's next read (a frame takes 0.3 s or
more). The table gives, for each d-pad press, the most frames the game
counted (1 or 2 is one move) and the seconds the gate held the game.

link.py's sampler stops and resumes the game itself every 2 s, which
would end a gate's stop early, so a gated run (the default) leaves it off
and the runner's own readings make the table. `--no-gate` turns the gate
off (and needs `--dpad-hold`, as an 8 s hold would move many times).
`--dpad-hold auto` scales the holds from the newest three menu runs'
frame time (port/play's `progress.tsv`, frames presented every 0.1 s, from
100 s of each run on; the time the gate held the game stopped is taken
out, from the stops each path's table keeps): with the gate a second
longer than the slowest frame (6 to 8 s), without it one and a half
median frames.

## The tables

`build/menus/NAME.txt` (and `.tsv`, `.json`):

- the run's settings, the frames presented and the second of the last
  one, the menus' frame time (median, slowest tenth, slowest; without the
  gate's stops), the seconds the gate held the game, and where the run
  stopped (port/play's report);
- each press: the second it reached the game, the screen on top then, the
  game's read of it (second, frame number from port/play's
  `progress.tsv`, the screen on top, the frames counted, the moves of a
  d-pad press, the gate's stop), whether the screen it was read on is the
  one the script names, the screens on top just before the next press,
  and the newest kept frame then as numbers only (frame number, second,
  pixels not black, colours, checksum), and the save folders counted
  then;
- the save folders counted over the run, with their seconds;
- the screens in the order they came, with their seconds;
- in the `.json`, the runner's readings (`seen`, `reads`, `saves`), so
  `--table-only` can write the table again.

`build/menus/summary.txt` has one line per path: presses on the screen
named, the top screens in order, the frames, the stop, and the d-pad
presses that moved once, were not read or moved more than once, and the
save folders' counts over the run. Frames are
the user's data: without `--look` each run's frame folder is deleted once
its table is written; with it, look at them, describe them in words, and
delete them (`--clean`).

A run the guard stopped leaves no port/play report: its table takes the
screens and reads from the runner's own readings and each press's second
from the script, marked `(script time)`.

## Script rules

- Start with port/play's presses to the main menu, campaign-slow.txt's
  buttons and times (start, A, start at 10, 55 and 100 s: the title, a new
  profile, its name keyboard's offered name), except that **the first
  press comes at 20 s**: a press that comes before the title screen is up
  is lost (round 239 saw the title at 6 to 12 s, and one run whose title
  came at 12.2 s, after its 10.4 s press, stayed a screen behind). test.py
  takes campaign.txt's times too, the first no earlier than lane 3's and
  25 s before the second.
- **A, B and start are held 8 s.** The game acts on them only on the
  first frame that reads them down (src/unknown_190001.cpp: frames down
  1; an analog button's count follows its state one read late), so a long
  hold never repeats; but a busy machine draws a menu frame every 3 to 7 s,
  and round 239 lost a 3 s start press that fell between two frames.
  test.py asks for 6 s at least and 4 s up before the next press.
- **A d-pad press is held 8 s** (test.py: 6 s at least, GATED_DPAD_HOLD)
  **and the gate makes it one move**; the next press comes 4 s after its
  release at least (12 s after it), and **the same d-pad button comes down
  again 17 s after a release at least** (25 s after the press): the gate's
  stop can end up to a frame after the release is due, and the game must
  then read the button up once, or it counts the two presses as one long
  hold. Round 240's profiles run had two downs 12 s apart on the actions
  list with an 8 s frame after the gate: one hold of 5 reads, 4 moves.
  Where a list wraps, one move the other way does the same as two (the
  actions list's delete is one up from its first entry).
- On the main menu the campaign entry has the focus: never A or start
  there before a d-pad move (lane 3 owns the campaign; never open the level
  select or start a level). The main menu's five entries, in the order
  `c_main_menu_list::handle_item` (src/main_menu.cpp) takes them: the
  campaign, the online entry, split screen, system link, the settings.
  Lists wrap, so the settings are one move up and system link two.
- **The guard.** Every tenth of a second the runner checks the game's windows
  and stops the run the moment a campaign screen opens (campaign options
  0xda or 0xd1, the level select 0xb, the difficulty 0xc), so a move that
  lands on the campaign entry never reaches the level select. Its table
  then says so and lists the screens it read. `--no-guard` turns it off.
- An OK dialog (`c_dialog_ok_screen`, 8) closes only with A:
  `c_dialog_screen::v10` swallows B, Y and back. A choice dialog
  (`c_dialog_choice_screen`, 7) takes B or back as its second choice, and
  opens with the second choice focused (up then A takes the first). The
  sign-out dialog (0x30, B on the main menu) is one.
- A profile's third action is delete (`c_actions_list::handle_item`,
  `function_2ba953`): a built-in profile gives OK dialog 0x53, a profile
  signed in OK dialog 0x57, any other the choice dialog 0x70, whose first
  choice deletes it (`function_2ba949`). The settings' profile list
  (`c_screen_45b0b8`) focuses the signed-in profile each time it comes on
  top (`function_249fcc`), and lists the new-profile entry first; round
  240 found the signed-in profile last after a second was saved, so one up
  from there reaches the second profile.
- The game variants: the settings' second entry opens the game types
  (0x3c, `c_variant_game_engine_type_screen`, editing), whose first entry
  opens that type's variants (0xf, `c_custom_game_profile_screen`). Its
  first entry makes a new variant: A saves one at once with the offered
  name (`function_212380`) and opens the name keyboard, whose start opens
  the variant editing screen (0xb2, `finish_variant_name`). The list puts
  saved variants before the built-in ones (`function_2163d0` sorts the
  built-in ones last). A on a built-in variant there opens the name
  keyboard for a copy (`c_class_2c9e69::handle_item`); A on a saved one
  opens its actions, whose delete opens the choice dialog 0xb
  (`function_2baa60`), whose first choice deletes it (`function_2ba6a4`).
- A screen change gets 25 s before the next press.
- The native network (`--link-arg=--online-native`) stays on the loopback
  address with a port base of its own (test.py checks it).

## What round 241 reached

All twelve paths ran in one pass (`--parallel --spread menus,menus-b`,
gated, three threads, 56 minutes) on the user's data, with no fault and no
crash, and the guard never had to stop a run. All 174 presses were read on
the screen their comment names, and each of the 46 d-pad presses moved the
focus exactly once.

| Path | Screens reached, in order | Presses on their screen | Save folders |
| --- | --- | --- | --- |
| settings | main menu, settings (0x13), profiles (0xc1), B, settings, game variants (0x3c), B, settings, B, main menu | 12 of 12 | 0 > 1 |
| variants | main menu, settings, game types (0x3c), the first type's variants (0xf), a new variant: name keyboard (0xa7), variant editing (0xb2), B (a progress screen 0xee), variants, the new variant's actions (0xc2), delete: choice dialog 0xb, up, A, variants, B, game types, B, settings, B, main menu | 21 of 21 | 0 > 1 > 2 > 1 |
| split screen | main menu, sign-in (0x1e), lobby (0xe), B: leaving task (0xb6), sign-in, main menu, sign-out choice (0x30), B, main menu | 12 of 12 | 0 > 1 |
| system link, no network | main menu, OK dialog 0x3b (no network), A, main menu, sign-out choice, B, main menu | 10 of 10 | 0 > 1 |
| system link, native network on loopback | account choice (0x14), title, main menu, sign-in, games list (0xd), lobby, B: leaving task, games list, sign-in, main menu, sign-out choice, B, main menu | 15 of 15 | 0 > 1 |
| online, no network | main menu, choice dialog 0x23 (no network), B, main menu, the dialog again, B, main menu | 10 of 10 | 0 > 1 |
| online, the dialog's other choice | main menu, choice dialog 0x23, its network settings choice: the program ends with exit 0 at 217 s (the port's dashboard answer) | 7 of 7 | 0 > 1 |
| online, native network on loopback | account choice, title, main menu, account choice again, main menu, sign-out choice, B, main menu | 10 of 10 | 0 > 1 |
| profiles: make one, then delete it | main menu, settings, profiles, name keyboard, edit menu (0x26), B: profiles, up to the second profile, actions, delete: choice dialog 0x70, up, A, profiles, settings, main menu, sign-out choice, B, main menu | 21 of 21 | 0 > 1 > 2 > 1 |
| profiles: sign out and pick | main menu, sign-out choice, title, profile choice (0xa), the saved profile: title, main menu | 11 of 11 | 0 > 1 |
| profiles: edit, first three pages | main menu, settings, profiles, actions, edit menu, controller settings (0x27), B, multiplayer settings (0x2f), B, voice through the TV (0x37), B, B: profiles, settings, main menu, sign-out choice, B, main menu | 22 of 22 | 0 > 1 |
| profiles: edit, last three pages | main menu, settings, profiles, actions, edit menu, three downs, voice mask (0x36), B, appear offline (0x3a), B, subtitles (0xf2), B, B: profiles, settings, main menu | 23 of 23 | 0 > 1 |

The save folders show each delete reaching the host: making the first
profile adds one at about 100 s, the second profile or the new variant a
second, and the confirmed delete takes one away. The menus' frames ran
from 0.3 to 7.2 s (medians 0.9 to 2.8 s, the gate's stops left out; load
about 110 to 155 on 32 cores). Every odd frame still lacks the 3D backdrop (port/graphics' Swap,
round 240): 795 of 802 kept even frames have it, 788 of 802 odd frames do
not; the near-black frames are the start-up frames before the title and two
odd frames while the leaving task (0xb6) closes.

Round 240 ran ten of these paths (121 of 125 presses on their screen): its
profiles script picked the signed-in profile, which the game will not
delete (OK dialog 0x57). Round 239 ran each path without the gate: d-pad
moves were lost or doubled with the frame time.

## Tests

`python3 port/menus/test.py` (Python 3, standard library; clang for three
checks). It clears every `HALO2_PORT_DRIVE_*` setting first and needs no
game data. 17 checks:

- every script reads with lane 3's reader (the runtime's format) with no
  problem, has a first comment line, names a screen id in brackets on every
  step, keeps time order, and starts with port/play's three presses (the
  first no earlier than lane 3's);
- no script chooses the campaign; d-pad holds, A/B/start holds and their
  spacing as above;
- the `# menus:` settings line: what is passed on and what is refused;
- a native-network script stays on the loopback address with a tag of its
  own;
- the source's screen names for the ids the scripts use;
- the window and input offsets the runner reads, under the console's
  layout (clang, skipped without it), and the buttons' order in the input
  counts from the source's own mask tables (`g_440c38`, `g_440c40`);
- the dry run's commands: gated runs without link.py's sampler, ungated
  ones with it (and refused without `--dpad-hold`), no data unless asked;
  `--spread` gives the untagged scripts the listed tags in turn and leaves
  the native-network scripts on theirs (and is refused without
  `--parallel`);
- `--dpad-hold`'s script copies, and `--dpad-hold auto` scaled from a
  stand-in progress table;
- a whole runner pass against a stand-in for port/play/run.py: the press
  table's screens, verdicts and frame numbers, the screens in order, the
  stop, the summary, and the frame folder deleted; and the same for two
  scripts with two tags under `--parallel`;
- the guard: a stand-in game (a 32-bit program built with clang, skipped
  without it) whose window shows the main menu and then the campaign
  options; the runner stops the stand-in run and its table says so, and
  `--table-only` writes the stopped run's table again from the readings
  the table keeps;
- the gate: a stand-in game whose input globals count a 3 s d-pad hold one
  read every 0.3 s; ungated it counts 8 or more reads (7 or more moves),
  gated 2 (one move), and the table gives the read, its screen and the
  gate's stop; its stand-in harness also makes a save folder on the
  scratch root and deletes it, and the table and summary count it as it
  came and went.
