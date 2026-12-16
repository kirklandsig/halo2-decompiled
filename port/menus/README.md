<!-- port/menus: gamepad scripts for every menu path of the native port
     (settings, game variants and every game type's options, split screen
     and system link to their lobbies and the lobbies' own settings, game
     options and squad privacy, two copies joining one system link game,
     a second player signing in on a second gamepad, the online entry, profiles and each of their edit pages, B back out),
     a runner that plays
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
privacy, a second copy that finds a system link game in its games list,
joins its lobby and leaves it (and the host leaving with the member still
in), a second player on a second gamepad (split screen, and a system link
lobby of three copies, with its squad leader screen),
the online entry (which must fail politely with no network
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
| `run.py` | the runner: plays each script through port/play/run.py, reads the game's screens and its reads of each press while the run goes, stops a run that reaches a campaign screen or asks a lobby for a game start (the guard), gives the game each line port/play's reader cannot read (a tap while it knows none, round 245; a second gamepad's step, round 246) through the runtime's followed script, and writes a table per path under `build/menus/` |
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
    python3 port/menus/run.py join-host join-guest --parallel   # two copies: one hosts, the other joins
    python3 port/menus/run.py join-host-squad join-guest-two join-guest-third --parallel  # three copies (a second pad: below)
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
tags: the single-copy scripts that turn the native network on use the
tag `menus-online`, the others `menus`. The native network comes through
port/play's own `--online-loopback BASE` (the loopback address, and a
refusal when another process holds the base's game ports), on base 51300
(lane 3's two-copy runs take 47300 to 47600 in its files, and its round
394 runs held 48300 and 48400, port/menus's base until round 243); the
single-copy native scripts share the tag, so they run one after another and one base
serves them all. The join pairs (`join-host.txt` with `join-guest.txt`,
`join-host-leaves.txt` with `join-guest-stays.txt`) are two copies at once:
each copy has a link tag and a base of its own (menus-c on 51500, menus-d
on 51600) and names the other's (`--online-loopback 51500,51600` and
`51600,51500`, port/play's two-copy form), and `--parallel` starts the two
in threads of their own, so both games start within a second or two when
both images are built (build them first: a copy whose image is still
linking starts late, and the joining copy's move waits for the host's
lobby). Two pairs share the tags and bases, so run them one after another.
The three-copy lobby (`join-host-squad.txt`, `join-guest-two.txt`,
`join-guest-third.txt`; round 246) adds a third tag and base (menus-e on
51700), and each copy names the other two (`--online-loopback
51500,51600,51700` and so on; port/play takes a list): run the three with
`--parallel` once each tag has an image (a first build of a tag takes
about 6 minutes and every run relinks for about 2, so a tag that has never
been built starts minutes behind the others; a 5 s run of port/play on the
tag with `--no-data` builds it).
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
  flag (+0x49a8), for the guard (below), and since round 245 its
  membership counts, the machines (`member_count`, +0x54) and the players
  (`player_count`, +0x1118; `network_session_get_membership`), so a
  host's table shows a member come and go;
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

## Taps: one d-pad press, one move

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

Since round 245 every d-pad move in the scripts is a **tap**, the
runtime's `TIME tap BUTTON` (port/runtime/README.md, "A scripted gamepad",
lane 12's round 280): the button is down for exactly one of the game's
reads (the gamepad state call for the first port, once per main loop pass in
`function_124950`, which the menus' update follows in the same pass), so
the game counts it down one frame and moves once, at any frame rate; a tap
waits while an earlier tap's release has not been read, so two taps never
merge. port/play/run.py's script reader on main (lane 3's, up to its
round 394) knows no tap and refuses a script with one; lane 3's round 395
taught it taps (on its branch, not yet on main). So the runner first asks
port/play's reader which forms it knows (`reader_knows`: it reads a
one-line sample of each). A line of a form it knows goes to it as it is;
the runner reads the others itself (`split_held`: the line's time is
seconds after the script's start, a tap's one word a button the game
names) and gives port/play a copy of the script
(`build/menus/run-scripts/NAME.txt`) with each of those lines turned into
a comment, line for line, and the runtime's follow setting
(`HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1`, through port/play's `--env`). Once
the game process runs, the runner appends the held-back lines as the
script has them to that copy; the runtime reads them within 50 ms, each
at its own time, which is well ahead of the first (the first move comes
200 s or more after the input start-up). The run report names an appended
line by its line in the copy; the table maps it back to the script's line
(`pad_presses`) and names the step `BUTTON tap`. With lane 3's round 395
the scripts that only tap go to port/play as they are (no copy, no follow
setting); round 246 ran one that way (below).

A tap of A is allowed right after a d-pad tap, under 4 s after it (test.py):
the runtime makes it once the move's release has been read, two reads
after the move, so on a list whose entries come and go (the system link
games list, join-guest.txt) the A follows the move as closely as the
game's frames allow. An analog button's count follows its state one read
late (`function_124c00` compares the value it read before), so a tapped A
is counted down one frame, the read after the tap: one action.

**The gate** is left for a held d-pad press (a script from elsewhere, or
`--dpad-hold`): when the game has counted a held d-pad press down twice,
the runner stops the game process (SIGSTOP) and lets it go on (SIGCONT)
once the script has surely let the button go. Rounds 240 to 244 played
every d-pad move that way (8 s holds, 14 to 92 s of stops a run). No
script here holds the d-pad any more, so no run stops the game; the
tables still give, for each d-pad step, the most frames the game counted
(1 for a tap) and any stop. link.py's sampler stops and resumes the game
itself every 2 s, which would end a gate's stop early, so a gated run (the
default) leaves it off and the runner's own readings make the table.
`--no-gate` turns the gate off (and needs `--dpad-hold` for held d-pad
presses); `--dpad-hold auto` scales the holds of held d-pad presses from
the newest three menu runs' frame time.

## A second player

Lane 12's round 283 gave the runtime's scripted gamepad the pad word
(port/runtime/README.md, "A scripted gamepad"): `TIME pad N ACTION ...`
gives the step to the gamepad in port N (1 to 4); a line without it is the
first pad's. A pad other than the first is out until its first step, which
plugs it in (the game sees an insertion at its next device check), so each
script here plugs the second pad in (`190 pad 2 plug`) well before its
first press. The runtime logs such a step as `pad N: WHAT`; the tables
take the pad from that prefix (`split_pad`), name the step
`pad 2: BUTTON down` and claim for it the game's read of that pad's
button only (the input counts the runner reads hold four pads,
`INPUT_STATE_SIZE` apart, `claim_reads`).

No port/play reader knows the pad word yet, so the runner holds pad lines
back and appends them once the game runs (as the taps above). A tree whose
runtime has no pad word (main up to 192cb4391) would report each such line
and leave it out, so the runner refuses to run a script with pad steps
there (`runtime_knows_pad` looks for the pad word in
`port/runtime/gamepad_script.c`); `--check` and `--dry-run` still work.
Until lane 12's round 283 reaches main, run the second-player scripts from
a scratch tree that has it: this tree's `port`, `src`, `include` and
`config` (`git archive HEAD`), with the files of lane 12's round 283
commit (port/README.md and six port/runtime files) and, for taps without
the followed copy, lane 3's round 395 (port/play) laid over them, then
this folder copied in, and `python3 port/menus/run.py NAME ...` from that
tree's root (round 246's tree is `build/menus/preview/`; its tables are
under its own `build/menus/`).

The scripts:

| Script | Path |
| --- | --- |
| `split-screen-two.txt` | split screen with two players: the second pad's A on the sign-in screen (0x1e) opens its own profile choice (0xa, `function_1905bf`), a new profile and its name keyboard (0xa7), after which the game opens the new profile's edit menu (0x26) in the main window (`finish_profile_create`: the profile is signed in, then `function_237713`); the second pad's B closes it (the first pad's presses do nothing there: the menu is the second player's), and the first pad's A goes on to the lobby (0xe) with two players; the second player's B there signs it out (two signed in: `function_251242`), the first player's B leaves |
| `join-host-squad.txt`, `join-guest-two.txt`, `join-guest-third.txt` | three copies (bases 51500, 51600 and 51700; each names the other two; never at the same time as the join pairs, which take the first two): `join-guest-two` signs a second player in the same way (its edit menu too) and both guests join the host's game, so its session has three members; with one player of its own, the host's B opens the squad leader screen (0xb1, `function_2511b6` and `function_2512f8`), its B closes it, its B opens it again and A on its first entry makes that player's copy the lobby's leader (`function_19a179`; `function_19a7e9` after it only stops a running countdown, `function_19a902`), and the host stays as a member: its B then gives the choice dialog 0x8b and up, A leave; then the guest's second player signs out, the third copy leaves through the choice dialog (two copies in) and the last guest's B leaves with no dialog |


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
- in the `.json`, the runner's readings (`seen`, `reads`, `saves`,
  `sessions`, `taps`), so `--table-only` can write the table again;
- when the game asked for the dashboard (main's runtime writes its reason
  and page on the standard error, which port/play keeps in `run.log`),
  the page and reason in the stop (`dashboard_ask`): the port has no
  dashboard, so the program then ends with status 0.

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
- **A d-pad move is a tap** (`TIME tap dpad-...`; test.py refuses a held
  d-pad press or `down`): one read, one move. Its time is seconds after
  the script's start (no `+` and no reads: the runner appends it once the
  game runs), and the next press comes 4 s after it at least (a tap waits
  for the read before it, a held button does not); the only exception is a
  tap of A right after a d-pad tap (above). Rounds 240 to 244 held the
  d-pad 8 s behind the gate, with the same button 25 s apart at least;
  the scripts keep those times. Where a list wraps, one move the other way
  does the same as two (the actions list's delete is one up from its first
  entry).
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
- **Never X on a lobby.** X on the lobby, whatever its focus, sets the
  session's countdown (`c_session_lobby_screen::v10`, `function_19a7e9`,
  `network_session_interface_start_countdown`): for the host with its
  start word false (`network_session_set_countdown`, so it stops one that
  runs; round 244 read this as a start, which round 245's reading of
  `function_19a7e9` corrects), for a member only while a countdown runs
  (session state 10), as a message to the host with start true. Leaving a
  lobby makes the same call first (`function_25122f`). No script needs
  it, so test.py still refuses it. X on the squad settings (0x17) opens the squad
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

## What round 246 reached

Every run of this round was made from the preview tree (`build/menus/preview/`:
this tree with lane 12's round 283 and lane 3's round 395 laid over it, as
"A second player" says), on the user's data, with no fault, no crash and no
stop by the guard.

- **Taps straight through port/play.** With lane 3's round 395 reader the
  scripts that only tap went to port/play as they are: `split-screen.txt`
  ran with no copy and no follow setting, 12 of 12 presses on the screen
  their comments name, each of its three taps read once (one frame down,
  one move). Only the pad lines are held back now.
- **A second player on split screen** (`split-screen-two.txt`): 17 of 17
  presses on the screens named. The second pad's A on the sign-in screen
  (0x1e) opened its own profile choice (0xa) over it, A a name keyboard
  (0xa7), start made a second profile (the save folders went 1 > 2) and the
  game opened the new profile's edit menu (0x26) in the main window
  (`finish_profile_create`: the profile is signed in and its edit menu
  opens). The first pad's A there did nothing (the menu is the second
  player's: in the first runs, without the second pad's B on it, it stayed
  up until that pad's next B, 49 s later on split screen and 355 s later on
  the system link guest); the second pad's B closed it, back to 0x1e with
  two signed in. A: the lobby (0xe) with one member and two players; the
  second player's B: one player (`function_251242` signed it out, the
  lobby stayed); the first player's B: online task (0xb6), sign-in, and B
  straight to the main menu (one signed in).
- **Two copies with three players** (the first try at 0xb1): the guest
  signed its second player in the same way and joined the host's game
  (0xcc, then the lobby; the host's session: two members, three players).
  The host's B gave the choice dialog 0x8b, not 0xb1: `function_199f34`,
  which `function_2511b6` names `players`, returns the session's member
  count (`network_session_get_membership`'s sixth result), so the squad
  leader screen needs three copies whatever their players.
- **Three copies, the squad leader screen** (`join-host-squad.txt`,
  `join-guest-two.txt`, `join-guest-third.txt`, run together; 20 of 20, 20
  of 20 and 17 of 17 presses on the screens named). The third copy joined
  first, then the two-player guest: the host's session had three members
  and four players. The host's B opened 0xb1 (new: 47 of the 75 ids the
  source names now reached), its B closed it, its B opened it again and A
  on its first entry closed it with the host still in the lobby: the A
  makes the chosen player's copy the lobby's leader (`function_19a179`,
  through `network_session_interface_kick_player`, whose name does not fit
  what the run shows: no member or player left), and `function_19a7e9`
  after it only stops a running countdown (`function_19a902`). A first run
  showed the leader moved: the third copy's B then opened 0xb1 itself, and
  the host's B gave the member's choice dialog 0x8b. With the final
  scripts the host's B gave 0x8b, up and A left (its session 0 / 7, 0 / 4,
  0 / 0); the two-player guest's session went to state 8 and under a
  second later to 5, the hosting state, with two members (the session
  moved to it), and the third copy stayed a member. Its B then gave 0x8b
  (two copies in), up and A left; the last guest, alone (one member, one
  player), left on B with no dialog. Each copy then went B out to the
  main menu and its sign-out choice. The first run also lost its host at
  its time limit with two guests in: one guest's session went through
  states 9, 8 and 7 to 5 (hosting, two members), the other back to 3 (a
  member): the game moves the session to a guest when its host is gone.

The screens reached over rounds 239 to 246: 47 of the 75 ids the source
names (0xb1 new). The other 28 need Xbox Live (14), a game start (9), the
campaign (lane 3's: 3), the start-up legal notice (0xcb), or a menu entry
this build does not have (0x11).

## What round 245 reached

Every path ran on the user's data with its d-pad moves as taps and no gate
stop (rounds 240 to 244: 14 to 92 s of stops a run), up to five runs at
once at a load of 120 to 210 on 32 cores; no fault, no crash, and the
guard never had to stop a run. In the final tables every press was read on
the screen its comment names and every tap moved the focus once (the
counts per path are in build/menus/summary.txt; round 245's report lists
them). The runner's 10 ms poll missed the one frame's count of some taps
on the game types (0x3c), variant editing (0xb2) and controller settings
screens, where two of the game's reads can come under 10 ms apart; the
runtime's release of each of those taps was read by the game, and the
screens after show the move (the variant paths reached the same nine
categories each as in round 243), so the table takes the release as the
read and says so.

The join pair (new; two copies at once, bases 51500 and 51600):

| Copy | Screens reached, in order | Session (manager / session state) |
| --- | --- | --- |
| host (`join-host.txt`) | title, profile, name keyboard, account choice (0x14), main menu, two up, sign-in (0x1e), games list (0xd), A: a new game's lobby (0xe), where it waits while the other copy joins and leaves; B: online task (0xb6), games list, sign-in, main menu, sign-out choice, B, main menu | 1 / 5 from the lobby's opening to B, no countdown; 0 / 0 after |
| member (`join-guest.txt`) | as the host to the games list; one down to the host's game and A two reads later: the joining screen 0xcc (`c_screen_45a250`, which shows the join's progress or error and closes once the session no longer joins) over the games list, then the host's lobby as a member (0xe, 3 s after the A); B there: the choice dialog 0x8b (stay focused); up, A: online task (0xb6), games list; B out to the main menu, sign-out choice, B, main menu | 5 / 0 at the A, 1 / 3 two seconds later (a member of a live session), 0 / 4 at the leave, 0 / 0 |

So the native network on the loopback address carries a system link game
from one copy to another, the games list shows the host's game, and a
member joins and leaves a lobby the way the game's code describes; the
host's lobby held through both with no countdown asked for.

The second pair (new; the same bases, run after the first) has the host
leave instead:

| Copy | Screens reached, in order | Session (manager / session state / members / players) |
| --- | --- | --- |
| host (`join-host-leaves.txt`) | as `join-host.txt` to its lobby (0xe); with the member in it, B: the choice dialog 0x8b; up, A (leave): online task (0xb6) and the games list (0xd) at once; B out to the main menu, sign-out choice, B, main menu | 1 / 5 / 1 / 1 at the lobby, 1 / 5 / 2 / 2 once the member is in, 0 / 7 / 2 / 2 at the leave, 0 / 4, then 0 / 0 a second later |
| member (`join-guest-stays.txt`) | as `join-guest.txt` to the host's lobby as a member (0xe), where it stays: the host's leaving does not close it; B (spare) 50 s later: online task (0xb6) over the lobby and the games list straight after, with no choice dialog; B out to the main menu and its sign-out choice | 1 / 3 / 2 / 2 as a member, 1 / 8 / 2 / 2 one second after the host's A, then 1 / 5 / 1 / 1 under a second later (the hosting state the host had on its own lobby, now with one member and one player), 0 / 0 at its B |

So when the host leaves, the session carries on with the member as its
host: the member's session goes through state 8 for under a second to
the host's state 5 with itself as the only member and player, its lobby
stays up, and its B then leaves the way a host's B does with one player
in the lobby (no choice dialog; the first pair's host at 630 s did the
same).

0x11 (the maps screen with `alternate`, a co-op map list: `list.coop`) is
not reachable in this build: it opens only from a variant list in the
mode `flag_b` (`function_2ca580` and its siblings), which only the game
types screen with `edit_alternate` (`function_2b1bc9`) opens, which only
the settings list's third entry would open, and `c_class_232671` has
three entries only when its `extended` is set, which nothing in the
source does (its constructor clears it; `handle_item` has no case for a
third entry). 0xe7 (`c_session_joining_screen`) opens when a game is
starting (`function_19b1c9`, menu 4), not on a join; 0xb1 (the squad
leader screen) opens on the host's B with three or more members in the
session (`function_2512f8`; round 246 found that `function_199f34`, which
`function_2511b6` names `players`, gives the session's member count, the
copies, not its players: two copies with three players give the choice
dialog 0x8b), two copies give two.

The screens reached over rounds 239 to 245: 46 of the 75 ids the source
names (0xcc new). The other 29 need what a menu path cannot give: Xbox
Live (0x15, 0x1b, 0x1f, 0x22, 0x24, 0xba, 0xc0, 0xd2, 0xd3, 0xd7, 0xd8,
0xd9, 0xe6, 0xec), a game start (0xe7, and in a game 0x10, 0x12, 0x2d,
0xb9, 0xc3, 0xc4, 0xc6, 0xc8), three copies in a lobby (0xb1), the
campaign (lane 3's: 0xb, 0xc, 0xd1), the window manager's `value08`
(0xcb, the legal notice at start-up), or a menu entry this build does not
have (0x11).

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

`python3 port/menus/test.py` (Python 3, standard library; clang for seven
checks). It clears every `HALO2_PORT_DRIVE_*` setting first and needs no
game data. 26 checks, which pass with this tree's port/play reader and
with lane 3's round 395 reader (round 246 ran them in both):

- every script reads with no problem (the lines port/play's reader cannot
  read with the runner's reader, the rest with lane 3's, the runtime's
  format), has a first comment line,
  names a screen id in brackets on every step, keeps time order, and starts
  with port/play's three presses (the first no earlier than lane 3's);
- every d-pad move is a tap (no held d-pad press or `down`), with a time
  in seconds, and the next press comes 4 s after it at least; a tap of A
  only right after a d-pad tap; the runner's reader refuses a tap with a
  `+` time, a time in reads, no button or a button the game does not name;
- no script chooses the campaign; no script can start a lobby's game (the
  lobby and squad settings rules above, also tried on eleven refused
  sequences, X on a lobby among them, and on four allowed ones, X on the
  squad settings among them); A/B/X/Y/start holds and their spacing as
  above;
- the `# menus:` settings line: what is passed on and what is refused;
- a native-network script goes through port/play's `--online-loopback` on
  a base none of lane 3's files uses, with a tag of its own, one base per
  tag (scripts on two tags may run at once), and a copy that names another
  copy's base (the join pair) names one a script here runs on;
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
- the dry run's commands: a script with a line port/play's reader cannot
  read names its run copy and the follow setting, one it reads whole goes
  as it is, and a dry run writes no run copy (a run in progress may
  be following the copy of that name: round 245's first test pass, made
  while runs went, rewrote them; no run lost a tap, as each table shows);
  gated runs without link.py's sampler, ungated ones with it (refused
  without `--dpad-hold` only for a script that holds the d-pad), no data
  unless asked; `--spread` gives the untagged scripts the listed tags in
  turn and leaves the scripts with tags of their own on theirs (and is
  refused without `--parallel`);
- `--dpad-hold`'s script copies (on a script of held d-pad presses: only
  their holds change, a tap stays), and `--dpad-hold auto` scaled from a
  stand-in progress table;
- the taps and a second pad's steps: a stand-in harness and game, and a
  stand-in reader that knows neither; port/play gets a copy whose tap and
  pad lines are comments (the reader reads it with no problem) and the
  follow setting; once the game runs the runner appends those lines as the
  script has them, and the table maps the report's lines in the copy back
  to the script's, names each step `BUTTON tap` or `pad 2: BUTTON ...` and
  gives each press its pad;
- the second player: the runner's reader of pad lines (seconds only, a
  pad from 1 to 4, the runtime's actions and their words; six refused
  lines), each step's pad, and with a reader that knows taps only the pad
  lines held back (the copy differs from the script on those lines only);
  every script with a second pad plugs it in first, after the first pad's
  first press; the runner refuses a pad script when the tree's runtime has
  no pad word (and still makes the dry run, writing nothing); the
  runtime's `pad N: ` prefix gives a logged step its pad, and a pad-2
  press claims pad 2's read of its button, never the first pad's;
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
