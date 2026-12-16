<!-- port/menus: gamepad scripts for every menu path of the native port
     (settings, game variants and every game type's options, split screen
     and system link to their lobbies and the lobbies' own settings, game
     options and squad privacy, the online entry, profiles and each of
     their edit pages, B back out), a runner that plays
     them through port/play's harness and tables the screens each press
     reached (and, on request, every frame's pixel counts), and its test. -->

# Every menu path (`port/menus/`)

port/play takes the port from start-up through the profile screens and the
main menu to the first campaign level. This folder takes every other path
a player opens from the main menu: the settings and their pages (making,
editing and deleting a game variant, and every game type's own options),
split screen to its lobby and the lobby's own settings (map, game type,
game options; never its start), system link to its lobby and that
lobby's settings, game options (also after a game type change) and squad
privacy, the online entry (which must fail politely with no network
service), making, picking and deleting profiles (and the delete the game
refuses, the signed-in profile's), each page of a profile's edit menu
(also each page of its controller and multiplayer settings), and B back
out of each screen. It drives the port from
outside, through port/play/run.py (lane 3's harness, called and never
copied) and the runtime's scripted gamepad; it adds no code to the port's
image and changes no game file.

| File | What it is for |
| --- | --- |
| `scripts/*.txt` | one scripted gamepad per path, in the runtime's format (port/runtime/README.md, "A scripted gamepad"); each starts with port/play's three presses to the main menu |
| `run.py` | the runner: plays each script through port/play/run.py, reads the game's screens and its reads of each press while the run goes, stops a run that reaches a campaign screen or asks a lobby for a game start (the guard), makes each d-pad press move once (the gate), and writes a table per path under `build/menus/` |
| `test.py` | checks the scripts and the runner with no game data present |

## Running it

From the worktree root, with Python 3 and the port's compilers (clang; no
Wine), the user's data folder in `HALO2_PORT_DRIVE_D` (or `--data`), and
no display (`DISPLAY` and `WAYLAND_DISPLAY` unset; the graphics device is
headless anyway):

    python3 port/menus/run.py                    # every path, one after another
    python3 port/menus/run.py settings online    # some paths
    python3 port/menus/run.py settings --look    # keep each run's frames (PNG) to look at
    python3 port/menus/run.py settings --every-frame   # every frame's pixel counts (no picture kept)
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
`menus-online`, the others `menus`. The native network comes through
port/play's own `--online-loopback BASE` (the loopback address, and a
refusal when another process holds the base's game ports), on base 51300
(lane 3's two-copy runs take 47300 to 47600 in its files, and its round
394 runs held 48300 and 48400, port/menus's base until round 243); the
native scripts share the tag, so they run one after another and one base
serves them all.
SIGTERM to the runner ends it the way the guard ends a run: each run in
progress lets its game go on (a gate's stop ends) and stops its port/play
run through port/play/run.py's own SIGTERM path, the tables it has are
written, and no further run starts; so a runner stopped from outside
leaves no game stopped and no run going.
`--parallel` plays each tag's scripts in a thread of its own; `--spread
TAG,TAG` (with `--parallel`) shares the scripts that give no tag of their
own among the tags listed, in turn, so the pass takes a third thread (each
new tag links its own image first).

A script can carry its own run settings on a comment line starting with
`# menus:` (port/play/run.py's `--seconds`, `--tag`, `--env`, `--link-arg`,
`--graphics`, `--port-opt`, `--sample`, `--every`, `--online-loopback`);
the runtime's reader skips it as a comment.

## How the runner reads the game

While a run goes, run.py reads the running game itself (an ancestor may
read a process's memory), from the image's own addresses (`nm`):

- every tenth of a second, the window manager (`g_54d598`,
  include/unknown_234c64.h): the current screen of each of its windows
  (channels 0 to 5 and the default one, as function_148262 maps them) and
  that screen's id (`c_class_1473c9::screen_id`, +0x70), and for the two
  dialog windows the dialog's id (`c_dialog_screen::dialog_id`, +0x610);
  for the variant settings screens, which share one id per kind, the
  category (0xdd and 0xde, +0xc9c, written by `function_2c83e6`) or the
  setting (0xdf, +0x9b4, `function_2c8474`) the screen shows;
- every tenth of a second, the session manager (`g_527330`,
  `s_session_states` in include/unknown_058ee0.h): its state (0 none, 1
  pre-game, 2 start game, 3 in game, ...; `function_0592d0`), and its
  current session's state (`c_class_58d20::state`, +0x741c) and countdown
  flag (+0x49a8), for the guard (below);
- every hundredth of a second, the input globals (`g_4e61b8`,
  include/unknown_1248b0.h): for each of the four gamepads, the frames
  each button the scripts press has been down (function_124c00 adds one a
  read and clears it when the button is up). The first frame a count
  shows is the game's read of a press: the runner keeps its second, the
  screen on top then and the most frames the game counted it;
- with `--every-frame`, every frame: the run asks the graphics device to
  write each presented frame to the frame file on its presenting thread
  (`HALO2_PORT_FRAME_FILE_THREAD=0`, `HALO2_PORT_FRAME_FILE_SECONDS=0`;
  port/graphics/graphics_target.c), and every 0.03 s the runner looks at
  the file's note: a new frame number is read (the picture is renamed
  into place before its note, so a picture not newer than the note that
  names it is that frame's) for its pixels not black and a checksum, and
  the picture is never kept. The table gives the frames read, the numbers
  between the first and the last not read, and from 12 s on the frames
  with the 3D backdrop (over 290000 of 640 x 480 pixels lit), without it,
  and near black (under 1000), by the frame number's parity, with each
  frame without it (number, second, pixels lit). Writing on the
  presenting thread waits for the frame's pixels, so these runs' frames
  are slower;
- every second, the saves on the run's writable drives: the folders of
  port/play's scratch root (`build/play/menus-NAME/root/`, one folder a
  drive) that hold port/runtime's save name file (port/runtime/console.c
  keeps each profile or game variant in a folder of its own). Only the
  count is kept: making a profile or a variant adds one, deleting one
  takes one away, so the table shows whether a delete reached the host.

The ids are the game source's own: each screen class passes its id to the
screen base in its constructor, and the runner names each id by that
class (75 ids in the source). A class whose own constructor takes the id
first and passes it on is a screen base too (the profile settings
screens' `c_screen_45d2b8`: the model 0x34 and the colours 0x32); the
emblem screens pass `emblem_screen_id(mode)`, whose cases give 0x31 and
0xe9; the custom game profile screen's load procedures pass the id first,
the maps and game types screens' after the parameters (their
constructors take the screen id fourth; the playlist and emblem screens
take a mode there, which names no screen: rounds 241 to 243 named the
ids 0 to 2 after them by mistake), and the variant settings screen's set
it on the screen they made. So a table says which screen was on top,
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
  buttons and times since lane 3's round 391 (start, A, start at 60, 105
  and 150 s: the title, a new profile, its name keyboard's offered name; a
  press that comes before the title screen is up is lost, and round 241's
  titles came at 5 to 12 s). test.py takes campaign.txt's times too (30,
  55 and 80 s), the first no earlier than lane 3's and 25 s before the
  second.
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
  lands on the campaign entry never reaches the level select. It also
  stops the run the moment a lobby is asked to start a game: the current
  session's countdown flag set while the session is live (A on the lobby's
  first entry sets it at once on the host: `handle_lobby_choice`,
  `function_25106c`, `network_session_set_countdown`; a countdown of 10 s
  or more, and the map copies, come before any level), or the session
  manager past its pre-game state (2, 3, 7 or 8). Its table then says so,
  lists the screens it read and the session manager's readings.
  `--no-guard` turns it off.
- **A lobby (0xe) opens with its start entry focused.** Its two entries
  (`c_session_lobby_screen::handle_lobby_choice`): the first starts the
  countdown, the second opens the squad settings (0x17). They are buttons
  side by side (`c_class_19b8b1::v10` moves the focus with up and down only
  when the definition allows it): round 242's first lobby run pressed down,
  the focus stayed on the start entry, and its A started the countdown,
  which the guard stopped at once. So A there comes only right after one
  d-pad right on the freshly opened lobby, with no other d-pad move there,
  or right after a map picked on the maps screen (0xce): that closes the
  maps and the squad settings back to the lobby, which keeps its second
  entry focused (round 242: A there opened the squad settings again). A
  game type's variant picked (0xd0) closes them back to the lobby too, and
  the lobby keeps its second entry focused there as well (round 243's
  probe: A opened the squad settings, the session stayed at 5 with no
  countdown), so A may follow it. B on the squad settings closes them
  too; the lobby's focus after that was not read, so no A follows it (B
  there leaves the lobby). The squad
  settings open afresh each time, focus on their first entry. The squad
  settings of a custom game list the
  map (0xce), the game type (0xcf), the game options (0xde) and, fourth,
  the switch to a campaign lobby (`c_squad_setting_list`, items 0, 1, 4
  and 6), so A there comes after fewer than three downs (B on the game
  options opens them afresh: `c_screen_45d140::v10`) and never after
  another d-pad move. test.py checks both rules on every script.
- **Never X on a lobby.** For the host, X on the lobby asks for the
  countdown (`c_session_lobby_screen::v10`, `function_19a7e9`:
  `network_session_interface_start_countdown`), whatever its focus;
  test.py refuses it. X on the squad settings (0x17) opens the squad
  privacy (0x19, `c_squad_settings_screen::v10`), in a system link or
  online lobby only (`function_1999b3` is false there; split screen's
  ignores it); its list has two entries offline (three online,
  `c_squad_privacy_setting_list`), focused on the squad's privacy, and A
  sets the focused one and closes the screen (`function_19a148`,
  `function_14800c`).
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
- A profile's edit menu (0x26) lists the controller settings (0x27), the
  multiplayer settings (0x2f), the voice output (0x37), the voice mask
  (0x36), appear offline (0x3a) and the subtitles (0xf2). The controller
  settings list six pages (`c_controller_settings_edit_list::handle_item`):
  the thumbsticks 0x29, the buttons 0x28, the look sensitivity 0x2a, the
  look inversion 0x2b, the auto level 0x2c and the vibration 0xb7; the
  multiplayer settings seven (`c_multiplayer_settings_edit_list::handle_item`):
  the model 0x34, four colours 0x32 (one screen class, an index each) and
  the two emblem screens 0x31 and 0xe9. On those B puts the profile's
  settings back as they were (`c_screen_45d2b8::v10`); on a settings page
  A sets the focused value and closes the page. The handicap (0x2d) opens
  only from the game's pause menu.
- The game types (0x3c in the settings, 0xcf in a lobby;
  `c_game_engine_variant_category_list`) list seven entries (five when
  the window manager's `value08` is set, which no run has shown), and the
  first is the game engine 2 (`variant_category_is_game_engine`: entries
  0, 1, 3, 4, 6, 7, 8 stand for the engines 2, 4, 3, 7, 1, 9, 8). A
  variant's editing screen (0xb2) has six entries; the second, fifth and
  sixth open the same categories for every engine (0x9, 0xb, 0xc), the
  first, third and fourth one per engine
  (`c_variant_editing_options_list::handle_item`: the engine's own
  settings 0x0 to 0x8, then 0x1f to 0x27 and 0xd to 0x15, in the engine's
  order), so the runner's category reading names the engine a list
  position opened. A lobby's game options (0xde) take their category from
  the session variant's engine (`function_2bb978`: 0x16 to 0x1e).
- The native network goes through port/play's `--online-loopback` (the
  loopback address) with a port base no other lane uses, 51300 (test.py
  checks it against port/play's files; round 243 found lane 3's running
  copies on 48300 and 48400, which no port/play file names).

## What round 244 reached

Four new paths and ten older ones ran on the user's data (gated, the guard
on; up to four runs at once, load about 110 on 32 cores); no fault, no
crash, and the guard never had to stop a run. In the final runs every
press was read on the screen its comment names (295 of 295 over the 14
paths below) and every d-pad press moved the focus once (81 of 81).

| Path | Screens reached, in order | Presses on their screen | Save folders |
| --- | --- | --- | --- |
| controller settings' pages (new) | main menu, settings, profiles, actions, edit menu (0x26), controller settings (0x27); A on each entry: the thumbsticks (0x29) and the buttons (0x28) in the controller settings' own window, the look sensitivity (0x2a), the look inversion (0x2b), the auto level (0x2c) and the vibration (0xb7) on top of it; B back from each, one down to the next; A on the vibration's current value closes it; B out to the main menu | 31 of 31 | 0 > 1 |
| multiplayer settings' pages (new) | as above to the edit menu, one down, the multiplayer settings (0x2f); A on each entry, on top of it: the model (0x34), four colours (0x32), the two emblem screens (0x31, 0xe9); B back from each, one down to the next; B out to the main menu | 35 of 35 | 0 > 1 |
| system link lobby after a game type change, and its squad privacy, native network on base 51300 (new) | account choice, title, main menu, sign-in, games list, lobby, right, squad settings, game types (0xcf), two downs, variants (0xd0), one picked: lobby, A: squad settings, two downs, game options (category 0x18, the third type's engine 3), setting 0x3's values, A: game options, B: squad settings, X: squad privacy (0x19) in the squad settings' window, A: the lobby, B: leaving task, games list, sign-in, main menu, sign-out choice, B, main menu | 33 of 33 (the first run 27 of 34: below) | 0 > 1 |
| the gamepad unplugged and put back (new) | main menu, one up; unplugged: OK dialog 0x1c (the first controller's reconnect dialog) in channel 0 at once over the main menu; plugged in 50 s later; A closes it; A: settings; unplugged: the same dialog over the settings; plugged; A closes it; B, main menu, sign-out choice, B, main menu | 11 of 11 | 0 > 1 |
| profiles: edit, first three pages | as round 242 | 22 of 22 | 0 > 1 |
| profiles: edit, last three pages | as round 242 | 23 of 23 | 0 > 1 |
| profiles: make one, then delete it | as round 242 | 21 of 21 | 0 > 1 > 2 > 1 |
| profiles: sign out and pick | as round 242 | 11 of 11 | 0 > 1 |
| lobby settings | as round 242 | 30 of 30 | 0 > 1 |
| variant options | as round 242 | 41 of 41 | 0 > 1 > 2 > 1 |
| system link, no network | as round 242 | 10 of 10 | 0 > 1 |
| online, no network | as round 242 | 10 of 10 | 0 > 1 |
| online, native network on base 51300 | as round 242 | 10 of 10 | 0 > 1 |
| online, the dialog's other choice | as round 242: the program ends with exit 0 at 260 s, 1 s after the A on the network settings choice (the port's dashboard answer; main's runtime says nothing on why) | 7 of 7 | 0 > 1 |

The squad privacy opens in the squad settings' own window (3.4), so its A
(`function_19a148`, then `function_14800c` closes the window) leaves the
lobby on top, not the squad settings: the first system link run pressed B
for the squad settings there, left the lobby, and every press after fell
one screen back (27 of 34; it ended on the sign-out choice with a d-pad
up and no A, so nothing was chosen). The script has one B fewer now, and
test.py's lobby rule takes the privacy's A as landing on the lobby with
its focus not read. The session manager read 1 with the session at 5 and
no countdown from the lobby's opening, through the privacy's change, to B,
and 0 once the lobby was left. The menus' frames took a median of 0.31 to
0.72 s a path and 2.4 s at the slowest (the gate's stops left out).

The screens reached over rounds 239 to 244: 45 of the 75 ids the source
names. The other 30 need what a menu path cannot give: Xbox Live (0x15,
0x1b, 0x1f, 0x22, 0x24, 0xba, 0xc0, 0xd2, 0xd3, 0xd7, 0xd8, 0xd9, 0xe6,
0xec), a second running copy to join (0xb1, 0xe7), a game in progress
(0x10, 0x12, 0x2d, 0xb9, 0xc3, 0xc4, 0xc6, 0xc8, 0xcc), the campaign
(lane 3's: 0xb, 0xc, 0xd1), or the window manager's `value08` (0xcb, the
legal notice at start-up); 0x11 (the maps screen's second id) opens from
a variant list in a mode where a picked variant asks for a map
(`c_class_2c9e69::handle_item`), not yet found from a menu.

## What round 243 reached

Five new paths and six of round 242's ran on the user's data (gated, the
guard on; up to four runs at once, load 80 to 140 on 32 cores); no fault,
no crash, and the guard never had to stop a run. In the final runs all
283 presses were read on the screen their comment names and all 80 d-pad
presses moved the focus once (the signed-in profile's delete needed a
second run: below).

| Path | Screens reached, in order | Presses on their screen | Save folders |
| --- | --- | --- | --- |
| variant types, second to fourth (new) | main menu, settings, game types (0x3c); for each type: its variants (0xf), name keyboard, variant editing (0xb2), its first, third and fourth entries (0xdd, categories 0x3, 0x22, 0x10; then 0x2, 0x21, 0xf; then 0x6, 0x25, 0x13), B saves (0xee), variants, B: game types, one down; B, settings, B, main menu | 55 of 55 | 0 > 1 > 2 > 3 > 4 |
| variant types, fifth to seventh (new) | as above, four downs first; categories 0x0, 0x1f, 0xd; then 0x8, 0x27, 0x15; then 0x7, 0x26, 0x14 | 58 of 58 | 0 > 1 > 2 > 3 > 4 |
| system link game options, native network (new) | account choice, title, main menu, sign-in, games list (0xd), lobby, right, squad settings, two downs, game options (0xde, category 0x17), setting 0x2's values (0xdf), one down, A: game options, one down, setting 0xa's values, one down, A, B: squad settings, game types (0xcf), two downs, the type's variants (0xd0), one picked: lobby, B: leaving task (0xb6), games list, sign-in, main menu, sign-out choice, B, main menu | 34 of 34 | 0 > 1 |
| split screen lobby after a game type change (new) | main menu, sign-in, lobby, right, squad settings, game types, one down, variants, one picked: lobby, A (the second entry still focused): squad settings, two downs, game options (category 0x19), setting 0x4's values, A: game options, B: squad settings, B: lobby, B: leaving task, sign-in, main menu, sign-out choice, B, main menu | 27 of 27 | 0 > 1 |
| deleting the signed-in profile (new) | main menu, settings, profiles (0xc1), A on the signed-in profile: actions (0xc2), up, A on delete: OK dialog 0x57 in place of the actions, A: profiles, B, settings, B, main menu | 13 of 13 (the first run 10 of 14: the actions had closed, so its B after the dialog left the profiles and the rest fell one screen back, ending on the sign-out choice with no A) | 0 > 1 (nothing deleted) |
| settings, every frame | as round 242 | 12 of 12 | 0 > 1 |
| split screen, every frame | as round 242 | 12 of 12 | 0 > 1 |
| variants, every frame | as round 242 | 21 of 21 | 0 > 1 > 2 > 1 |
| system link, native network on base 51300, every frame | as round 242 | 15 of 15 | 0 > 1 |
| system link lobby settings, base 51300 | as round 242 | 26 of 26 | 0 > 1 |
| online, native network on base 51300 | as round 242 | 10 of 10 | 0 > 1 |

The game types list held seven entries in every run, and the categories
the variant editing screen opened, in list order, are those of the
engines 2 (round 242), 4, 3, 7, 1, 9 and 8, as
`variant_category_is_game_engine` maps them; the list kept its focus on
the type after B from its variants. The lobby's game options read
category 0x17 for the lobby's first game type (engine 2) and 0x19 after
the second type's variant was picked (engine 4: `function_2bb978`). The
session manager read 1 with the lobby's session at 5 and no countdown
while each lobby was open, and 0 once it was left.

**Every frame (lane 4's request).** With `--every-frame` (the frame file
written on the presenting thread for every frame) on four paths
(settings, split screen, variants, system link on the native network)
the runner read 3770 frames; the 128 numbers not read all fall in the
first 5.2 s (start-up frames presented faster than the runner's 0.03 s
look), and from 12 s on each run's frames were read without a gap
(numbers 139 to 1446 at most; 3432 frames, 1716 odd and 1716 even). Every
one of them has the 3D backdrop: none without it and none near black.
The build: this branch with main 5ada79565 merged (port/ outside
port/menus the same as main's ddad2a6e8).

## What round 242 reached

The twelve paths of round 241, re-timed to lane 3's slow presses, ran in
one pass (`--parallel --spread menus,menus-b`, gated, three threads, 61
minutes) on the user's data, and the three new paths ran outside it; no
fault, no crash, and the guard never had to stop them. All 271 presses
were read on the screen their comment names, and each of the 75 d-pad
presses moved the focus exactly once.

| Path | Screens reached, in order | Presses on their screen | Save folders |
| --- | --- | --- | --- |
| settings | main menu, settings (0x13), profiles (0xc1), B, settings, game variants (0x3c), B, settings, B, main menu | 12 of 12 | 0 > 1 |
| variants | main menu, settings, game types (0x3c), the first type's variants (0xf), a new variant: name keyboard (0xa7), variant editing (0xb2), B (a progress screen 0xee), variants, the new variant's actions (0xc2), delete: choice dialog 0xb, up, A, variants, B, game types, B, settings, B, main menu | 21 of 21 | 0 > 1 > 2 > 1 |
| variant options (new) | as variants to the variant editing (0xb2), then each of its six entries: options (0xdd, six categories), and on the first a setting's values (0xdf): one down, A sets it; B saves the variant, which is then deleted as in variants | 41 of 41 | 0 > 1 > 2 > 1 |
| split screen | main menu, sign-in (0x1e), lobby (0xe), B: leaving task (0xb6), sign-in, main menu, sign-out choice (0x30), B, main menu | 12 of 12 | 0 > 1 |
| lobby settings (new) | main menu, sign-in, lobby, right, squad settings (0x17), maps (0xce), a map picked: lobby, squad settings, game options (0xde), a setting's values (0xdf), A: game options, B: squad settings, game types (0xcf), the type's variants (0xd0), one picked: lobby, B: leaving task, sign-in, main menu, sign-out choice, B, main menu | 30 of 30 | 0 > 1 |
| system link, no network | main menu, OK dialog 0x3b (no network), A, main menu, sign-out choice, B, main menu | 10 of 10 | 0 > 1 |
| system link, native network on loopback | account choice (0x14), title, main menu, sign-in, games list (0xd), lobby, B: leaving task, games list, sign-in, main menu, sign-out choice, B, main menu | 15 of 15 | 0 > 1 |
| system link lobby settings, native network (new) | account choice, title, main menu, sign-in, games list, lobby, right, squad settings, maps, a map picked: lobby, squad settings, game types, the type's variants, one picked: lobby, B: leaving task, games list, sign-in, main menu, sign-out choice, B, main menu | 26 of 26 | 0 > 1 |
| online, no network | main menu, choice dialog 0x23 (no network), B, main menu, the dialog again, B, main menu | 10 of 10 | 0 > 1 |
| online, the dialog's other choice | main menu, choice dialog 0x23, its network settings choice: the program ends with exit 0 at 262 s, 3 s after the A (the port's dashboard answer) | 7 of 7 | 0 > 1 |
| online, native network on loopback | account choice, title, main menu, account choice again, main menu, sign-out choice, B, main menu | 10 of 10 | 0 > 1 |
| profiles: make one, then delete it | main menu, settings, profiles, name keyboard, edit menu (0x26), B: profiles, up to the second profile, actions, delete: choice dialog 0x70, up, A, profiles, settings, main menu, sign-out choice, B, main menu | 21 of 21 | 0 > 1 > 2 > 1 |
| profiles: sign out and pick | main menu, sign-out choice, title, profile choice (0xa), the saved profile: title, main menu | 11 of 11 | 0 > 1 |
| profiles: edit, first three pages | main menu, settings, profiles, actions, edit menu, controller settings (0x27), B, multiplayer settings (0x2f), B, voice through the TV (0x37), B, B: profiles, settings, main menu, sign-out choice, B, main menu | 22 of 22 | 0 > 1 |
| profiles: edit, last three pages | main menu, settings, profiles, actions, edit menu, three downs, voice mask (0x36), B, appear offline (0x3a), B, subtitles (0xf2), B, B: profiles, settings, main menu | 23 of 23 | 0 > 1 |

The session manager read 1 (pre game) with the lobby's session at 5 and no
countdown from the lobby's opening to B, in split screen and in system link
alike, and 0 once the lobby was left. Two of round 242's first lobby runs
pressed A on the lobby's start entry (a down that did not move, then a
fresh lobby after B): the countdown flag was set at once and the guard
stopped each run within a second of the A press, with the lobby still on
top. Every kept frame from 12 s on now has the 3D backdrop, odd and even
alike (port/graphics' round 349 Swap): 1471 even and 1284 odd frames over
the fifteen runs, none without it and none near black. The menus' frames
took a median of 0.21 to 0.85 s a path and 2.2 s at the slowest (the gate's
stops left out; load about 100 to 120 on 32 cores), against round 241's
medians of 0.9 to 2.8 s and slowest 7.2 s at a like load.

Round 241 ran the twelve older paths (174 of 174 presses on their screen)
with every odd frame lacking the backdrop; round 240 ran ten (121 of 125);
round 239 ran each path without the gate, and d-pad moves were lost or
doubled with the frame time.

## Tests

`python3 port/menus/test.py` (Python 3, standard library; clang for six
checks). It clears every `HALO2_PORT_DRIVE_*` setting first and needs no
game data. 23 checks:

- every script reads with lane 3's reader (the runtime's format) with no
  problem, has a first comment line, names a screen id in brackets on every
  step, keeps time order, and starts with port/play's three presses (the
  first no earlier than lane 3's);
- no script chooses the campaign; no script can start a lobby's game (the
  lobby and squad settings rules above, also tried on eleven refused
  sequences, X on a lobby among them, and on four allowed ones, X on the
  squad settings among them); d-pad holds, A/B/X/Y/start holds and their
  spacing as above;
- the `# menus:` settings line: what is passed on and what is refused;
- a native-network script goes through port/play's `--online-loopback` on
  a base none of lane 3's files uses, with a tag of its own;
- the source's screen names for the ids the scripts use, the ids named
  through a screen base that passes the id on (0x32, 0x34) or an inline
  function of a mode (0x31, 0xe9), and no screen named after a mode (0 to
  2);
- the window and input offsets the runner reads, and the session manager's
  and session's (`s_session_states`, `c_class_58d20`), under the console's
  layout (clang, skipped without it), and the buttons' order in the input
  counts from the source's own mask tables (`g_440c38`, `g_440c40`);
- the session rule's words: a countdown flag on a live session or the
  manager past its pre-game state is a start, a lobby at rest is not;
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
  the table keeps; and a stand-in lobby whose session sets its countdown
  flag after 2 s: the runner stops it then, and the table keeps the
  session manager's readings;
- nothing left behind: the guard checks' stand-in harness ends with its
  game, and ends its game and itself when its parent (the runner) is gone
  or after 90 s (round 242 left four stand-in harnesses asleep, each
  waiting on a stopped game after its runner had gone: the old harness
  fails this check). With the runner killed outright while the stand-in
  game is stopped (as the gate stops it), no stand-in process is left
  within 6 s; with SIGTERM to the runner, the runner stops the run through
  the harness's SIGTERM path and ends with status 0; and the harness alone
  ends as soon as its game is killed. The stand-in games themselves end
  when their parent is gone;
- every frame: a stand-in frame file written as the graphics device
  writes it (the picture renamed into place, then its note, every 0.04
  s): each frame is read once and only as its own (its pixel count says
  which), the fourth byte of a pixel is not counted; the table's frames
  read, numbers not read and frames without the backdrop by parity, the
  summary's line, `--table-only`'s readings, and `--every-frame`'s two
  run settings in the dry run's command (and neither without it);
- the gate: a stand-in game whose input globals count a 3 s d-pad hold one
  read every 0.3 s; ungated it counts 8 or more reads (7 or more moves),
  gated 2 (one move), and the table gives the read, its screen and the
  gate's stop; its stand-in harness also makes a save folder on the
  scratch root and deletes it, and the table and summary count it as it
  came and went.
