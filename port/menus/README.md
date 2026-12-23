<!-- port/menus: gamepad scripts for every menu path of the native port
     (settings, game variants and every game type's options, split screen
     and system link to their lobbies and the lobbies' own settings, game
     options and squad privacy, two copies joining one system link game,
     a second player signing in on a second gamepad (and four players,
     a second player's saved profile, its edit pages, a sign-in in the
     lobby itself), a game started from the split screen and system link
     lobbies with its pause menu, a player's leave and the end of the game,
     a team game's change teams page and the handicap's values, a guest
     joining a system link game already going, a four-player team game
     ended by one team's leave, the session's player records, a variant
     edited in the settings and a game of it, a three-copy system link
     team game and the host's quit with the session taken over, the
     session's lead handed to a guest (one that starts the game, a host
     or a leader that then quits, a leader with two players) and a
     two-player guest taking a session over, a leading guest handing the
     lead on from its own lobby, a leader or a host with two players
     quitting one player after the other, a second game from one lobby
     (also one hosted by a copy that took the session over, one a guest
     joined after the first, and one of another game type),
     the online entry,
     profiles and each of their edit pages, B back out), a runner that
     plays them through port/play's harness and tables the screens each press
     reached (and, on request, every frame's pixel counts), and its test. -->

# Every menu path (`port/menus/`)

port/play takes the port from start-up through the profile screens and the
main menu to the first campaign level. This folder takes every other path
a player opens from the main menu: the settings and their pages (making,
editing and deleting a game variant, and every game type's own options),
split screen to its lobby and the lobby's own settings (map, game type,
game options; its start only for a script that asks for it), system link to its lobby and that
lobby's settings, game options (also after a game type change) and squad
privacy, a second copy that finds a system link game in its games list,
joins its lobby and leaves it (and the host leaving with the member still
in), a second player on a second gamepad (split screen, and a system link
lobby of three copies, with its squad leader screen; since round 247 four
players on four gamepads, a second player signing out and picking the
profile it made, its own edit pages, and a second player signing in from
the lobby itself; since round 248 four players and a saved profile on a
system link guest, and since round 249 the first player leaving a lobby
the second stays in), since round 251 a game started from the split
screen lobby and from a system link host's lobby with a guest (its pause
menu and each of its pages, a player leaving or joining during the game,
the end of the game and the way back to the lobby), since round 252 a
team game (its change teams page, a team picked, the handicap's values)
and a guest joining a system link game already going, with the game's
own rule that ends a game a player's leave leaves to one player, since
round 253 a team game of four players on two teams (ended by one team's
leave, not one player's), a game variant edited in the settings and a
game of it, every game script on the runtime's own level mark, and each
copy's table showing the other copies' players (the session's player
records), since round 254 a team game across three system link copies
(a team whose players are on the two other machines leaving) and a
system link game whose host quits with one or two guests in (a guest
takes the session over), since round 255 the session's lead handed to a
guest on the squad leader screen (the guest starts the game; the host
quits without the lead, or the leader quits; a leader with two players)
and a guest with two players taking a session over, since round 256 a
guest that leads without hosting handing the lead on from its own squad
leader screen (back to the host, and on to the other guest, which starts
the game and takes everyone back to the lobby after it), a leader and a
host with two players quitting a game one player after the other, and a
second game started from the lobby a first one came back to, since round
257 a second game started by the copy that took the first one's session
over (with the first host back in it as a guest), one a guest joined
after the host came back to its lobby, and one of another game type,
picked in the lobby between the two,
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
| `run.py` | the runner: plays each script through port/play/run.py, reads the game's screens and its reads of each press while the run goes, stops a run that reaches a campaign screen or asks a lobby for a game start (the guard; a game-start script lets the lobby's start go on, and its in-game steps count from the game's level: the runtime's own level mark, round 253; the runner's own level reading and append of rounds 251 and 252 went in round 255), gives the game each line port/play's reader cannot read (a tap while it knows none, round 245; a second gamepad's step, round 246) through the runtime's followed script, and writes a table per path under `build/menus/` |
| `set.py` | the whole set of paths in one command, group by group, on the Linux or the Windows program ("The whole set", below) |
| `windows.py` | what `run.py --windows` needs beside lane 6's harness: a path played on the port's Windows program through port/winplay/run.py ("On the Windows program", below) |
| `pictures.py` | compares the pictures two runs kept of the same screens ("A picture of each screen", below) |
| `settings.py` | the measurements in a level: what each setting of a profile and of a variant does ("A player's settings", below) |
| `saves.py` | what a run leaves of the player's saves: which are whole, which step of a save loses one; copies and damages saves for a test ("The player's saves", below) |
| `disk_test_library.c` | goes into a run of the Linux program and notes, keeps or stops each step on the saves' drive; `saves.py library` builds it |
| `test.py` | checks the scripts and the runner with no game data present |

## Running it

From the worktree root, with Python 3 and the port's compilers (clang; no
Wine), the user's data folder in `HALO2_PORT_DRIVE_D` (or `--data`), and
no display (`DISPLAY` and `WAYLAND_DISPLAY` unset; the graphics device is
headless anyway):

    python3 port/menus/set.py                    # every path, group by group, three copies at a time: the one to run after a change
    python3 port/menus/set.py --windows          # the same on the Windows program, under Wine
    python3 port/menus/run.py                    # every path, one after another
    python3 port/menus/run.py settings online    # some paths
    python3 port/menus/run.py settings --look    # keep each run's frames (PNG) to look at
    python3 port/menus/run.py settings --every-frame   # every frame's pixel counts (no picture kept)
    python3 port/menus/run.py join-host join-guest --parallel   # two copies: one hosts, the other joins
    python3 port/menus/run.py join-host-squad join-guest-two join-guest-third --parallel  # three copies (a second pad: below)
    python3 port/menus/run.py join-host-waits join-guest-join-in --parallel   # a second player signs in on the guest's lobby
    python3 port/menus/run.py join-host-waits join-guest-four --parallel   # a guest with four players of its own
    python3 port/menus/run.py join-host-waits join-guest-pick-saved --parallel   # a guest's second player picks its saved profile
    python3 port/menus/run.py game-link-three-host game-link-three-guest game-link-three-third --parallel   # a three-copy team game
    python3 port/menus/run.py game-link-host-quits game-link-guest-takes-over --parallel   # the host quits; the guest takes over (menus-f, menus-g)
    python3 port/menus/run.py game-link-lead-host game-link-lead-guest game-link-lead-third --parallel   # the lead handed to a guest, then the host quits
    python3 port/menus/run.py game-link-leader-quits-host game-link-leader-quits-guest game-link-leader-quits-third --parallel   # the same hand-over, then the leader quits
    python3 port/menus/run.py game-link-lead-two-host game-link-lead-two-guest game-link-lead-two-third --parallel   # the lead handed to a guest with two players
    python3 port/menus/run.py game-link-two-player-host game-link-two-player-guest --parallel --preferences frozen   # a two-player guest; the kept caches' map copies stay
    python3 port/menus/run.py game-link-lead-on-host game-link-lead-on-guest game-link-lead-on-third --parallel   # a leading guest hands the lead on, twice
    python3 port/menus/run.py game-link-leader-two-quits-host game-link-leader-two-quits-guest game-link-leader-two-quits-third --parallel   # a leader with two players quits, one after the other
    python3 port/menus/run.py game-link-host-two-quits game-link-host-two-guest --parallel   # a host with two players quits, one after the other (menus-f, menus-g)
    python3 port/menus/run.py game-split-screen-again   # two games from one split screen lobby
    python3 port/menus/run.py game-link-rehost-host game-link-rehost-guest game-link-rehost-third --parallel   # the host quits, the new host starts a second game, the first host joins it
    python3 port/menus/run.py game-link-back-host game-link-back-guest --parallel   # a guest joins the lobby after the host's first game (menus-f, menus-g)
    python3 port/menus/run.py game-link-type-host game-link-type-guest --parallel   # the game type changed between two games (menus-f, menus-g)
    python3 port/menus/run.py game-split-screen-type   # the same on split screen
    python3 port/menus/run.py game-split-screen-statistics   # the last game's statistics opened again from the lobby (round 271)
    python3 port/menus/run.py game-split-screen-again --slack 80   # a loaded machine: 80 s more after each game's start and for its end (round 257)
    python3 port/menus/run.py settings --draw-frames 1s --pace 0.4   # one frame a second drawn, every wait of the script times 0.4 (round 273)
    python3 port/menus/run.py game-link-host game-link-guest --parallel --draw-frames 1s --pace 0.25 --ready 90   # each press once its screen and row are up (round 273)
    python3 port/menus/run.py --dpad-hold auto   # d-pad holds scaled from the newest runs' frame time
    python3 port/menus/run.py --no-gate --dpad-hold 3.5   # no gate: d-pad held 3.5 s (2 to 3.5 s a frame)
    python3 port/menus/run.py --parallel         # one thread per link tag
    python3 port/menus/run.py --parallel --spread menus,menus-b   # the untagged scripts on two tags, 3 threads
    python3 port/menus/set.py 'settings-*' 'variant-*'   # what each setting does in a level, and that it is kept (round 276)
    python3 port/menus/run.py --check            # the scripts' format only
    python3 port/menus/run.py --dry-run          # each run's command
    python3 port/menus/run.py --table-only       # the tables again from the last runs
    python3 port/menus/run.py --clean            # port/play/run.py --clean: frames, scratch roots
    python3 port/menus/test.py                   # the checks (no data needed)

The runner ends with status 0 only when every path it was given went as its
script is written (round 271; before, it ended with 0 whatever happened). A
path's table has a line "as the script is written: yes", or NO with every
reason, and the summary repeats the reasons as WRONG lines:

- the run left no report (its table then takes the place of an older run's,
  which the summary used to go on showing), ended before its time limit (a
  fault, a missing function, the dashboard asked for), or was stopped by the
  guard;
- a press of the script never came (the run ended before it);
- a press was not read by the game, or was read on another screen than the
  one its comment names; or the runner could read no button counts at all;
- a d-pad press moved the focus more than once;
- the newest picture before the next press is black (less than one pixel in
  300 lit), whatever screen the game's memory names (an A right after a d-pad
  tap comes before the next picture is kept, so the tap is judged by the one
  before it; the table's "pictures:" line counts the presses that have one
  of their own, since round 273);
- a press came with the focus on another row than the one its comment
  names, or in a list with more or fewer rows (round 272);
- the run ended on another screen than the main menu, or than the one the
  script's `--ends SCREEN` gives: the last press's own result, which no later
  press names. Three scripts whose last presses go wherever the game left
  them give `--ends any`, and one that leaves the game for the console's
  dashboard gives `--ends dashboard:REASON` (`online-settings`, round 272).

What it still does not judge: what a screen shows beyond its list's length
and the row in focus (a wrong text or picture that is not black passes;
`--look` keeps the frames to look at, and since round 274 `--pictures` one
picture for each press, which `pictures.py` compares between two runs).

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
leaves no game stopped and no run going. An error of the runner's own ends
its run the same way, and stops no other path; a run that does not end 120 s
after SIGTERM is killed with everything it started (round 271).
`--parallel` plays each tag's scripts in a thread of its own; `--spread
TAG,TAG` (with `--parallel`) shares the scripts that give no tag of their
own among the tags listed, in turn, so the pass takes a third thread (each
new tag links its own image first).

A script can carry its own run settings on a comment line starting with
`# menus:` (port/play/run.py's `--seconds`, `--tag`, `--env`, `--link-arg`,
`--graphics`, `--port-opt`, `--sample`, `--every`, `--online-loopback`,
`--cache`, and the runner's own `--game-start`, `--preferences`,
`--saves`, `--saves-new`, `--saves-harm` and `--ends`); the runtime's reader skips it as a comment.

## The whole set (`set.py`, round 274)

After a change to the port or to the game's source, one command plays every
path:

    python3 port/menus/set.py                       # all 112 paths on the Linux program
    python3 port/menus/set.py --windows             # all of them on the Windows program
    python3 port/menus/set.py --part menus --part lobbies   # parts: menus, lobbies, games, link-games
    python3 port/menus/set.py settings 'game-team-*'   # paths by name or pattern, each with its partners
    python3 port/menus/set.py --resume              # go on where the last set was stopped
    python3 port/menus/set.py --table               # the last set's table as far as it went
    python3 port/menus/set.py --list                # the groups, in the order they are tried

It needs what a run needs: the data folder in `HALO2_PORT_DRIVE_D` (or
`--data`), and for the paths that start a game the player's own executable in
`HALO2_PORT_XBE` (without it the parts `menus` and `lobbies` still play).

- **Groups.** The copies of one system-link game play together, and the groups
  one after another, never more than three copies of the game at a time
  (`--copies`). The largest groups go first; smaller ones fill the places left.
- **How a path is played.** By run.py with `--draw-frames 1s`, `--ready 90`,
  `--preferences frozen` and a short pace: 0.1 for a path of one copy with no
  game, whose presses wait for nothing but its own screens, and 0.15 for the
  others, where one copy waits for another. `--pace`, `--ready` and
  `--draw-frames` change them. LP_NUM_THREADS is 4 unless it is set.
- **One filled map cache.** The first path that starts a game
  (`game-split-screen-statistics`) fills a cache; its preferences are saved for
  every run after it, and the cache is copied for the other two places
  (about 690 MB each). They are deleted at the end unless `--keep-cache` is
  given, and kept when the set is stopped.
- **A path that goes wrong** is played once more with its partners, after all
  the others and at the longer pace of 0.25: on a machine full of other work a
  run can go wrong through no fault of the port's. A path that is good only
  then says so in the table, and the tables of the run that went wrong stay in
  `build/menus/set/wrong/`.
- **Stopped** with Ctrl+C or a termination request, it ends the runs that are
  going, prints the table so far and ends with status 130. `--resume` plays what
  is left, with the same paths and options; a group that was stopped half way is
  played again. The Linux and the Windows set each keep a state of their own
  under `build/menus/set/`, with a log for each group.
- **At the end** comes one table, the paths that went wrong first: the path,
  `good`, `good, run 2` or `WRONG`, the seconds its last run took, and the first
  step that went wrong in the script's own words. The status is 0 when every
  path went as written, 1 when one did not, and 2 when nothing could be played
  (three runs one after another that leave no table end the set).

**How long it takes:** two and a half hours. Round 275's 98 paths took 124 minutes at
three copies, on a machine with 32 processor threads whose load was 19 to 125 with
other work on it; 14 of those minutes were the second runs of three groups. The
parts by themselves: `menus` about 20 minutes (32 paths), `lobbies` 15 (11
paths), `games` 15 (11), `link-games` 65 (44). One group takes 44 s to 7
minutes. The seven settings and variant paths of round 276 are the longest, 4 to 19
minutes each. The Windows program takes as long, and half a minute to link its two
images.

A new script is in the set by being in `scripts/`; one that plays with other
copies needs its line in `GROUPS` in `set.py`, and test.py fails until it has it.

## On the Windows program (round 274)

Most players will use the port's Windows folder. `run.py --windows` (and
`set.py --windows`) plays the same scripts on the Windows program and judges
them by the same rules: the screens, the rows, the game's own reads of each
press, the pictures.

    python3 port/menus/run.py settings --windows --draw-frames 1s --pace 0.1 --ready 90
    python3 port/menus/run.py game-link-host game-link-guest --windows --parallel \
        --draw-frames 1s --pace 0.25 --ready 90 --preferences frozen
    python3 port/menus/run.py settings --windows --ready 90 --relink   # link the image again after a change, and end

- Lane 6's harness, `port/winplay/run.py`, starts the run: its image, its own
  Wine prefix outside the checkout, no display, its report. `windows.py` calls
  it and takes from it the search for the game's process, the addresses in the
  image's map and the reading of the start-up's lines. Nothing of it is copied.
- There are two images, one for the paths on the online stand-in and one linked
  for the native network (the link tags `menus-win` and `menus-win-native`).
  They are linked when they are missing; `set.py --windows` links them again at
  its start, since a run cannot tell that a source file changed.
- A kept cache is the Linux runs' own folder: the two programs read each other's
  map copies. port/play's functions hold its lock and put its preferences back.
- `--ready` is needed: the runner makes the steps by the game's own screens. The
  harness's waits for a title screen are not used.
- A run ends as a player's would at Ctrl+C: the program gets the interrupt, and
  its own handler ends it. Nothing of Wine's is stopped, and a program that did
  not answer would end at its own time limit.
- The tables are under `build/menus/windows/`, beside the Linux ones.
- The harness's report gives a press the second at which it read the runtime's
  line, up to 0.4 s late. The tables take the runtime's own second instead, set
  to the runner's clock by the presses it saw the game read (`own_times`), so a
  press is held to the screen and the row it came to and not to the ones it led
  to.
- A run ends a tenth of its length later than its last step says: the harness
  reads the frames it kept once the program has ended.
- `HALO2_PORT_WINPLAY_PREFIX` names another prefix than lane 6's runs use
  (port/winplay/README.md), so that neither waits for the other.

## A picture of each screen (`--pictures`, round 274)

A path is judged by the game's screens and rows, not by what is drawn.
`--pictures FOLDER` (run.py and set.py, with `--ready`) keeps one picture for
each press: the newest one before the game read it, so the screen the press was
for, with its row in the focus. Each press then also waits for a picture drawn
1.2 s after its screen came, since screens and lists slide and fade in, so a
path takes one to three seconds more for each press. The
names are `PATH-LINE-SCREEN.bmp`, the same whichever program played the path:

    python3 port/menus/set.py --pictures build/menus/pictures/linux settings
    python3 port/menus/set.py --windows --pictures build/menus/pictures/windows settings
    python3 port/menus/pictures.py build/menus/pictures/linux build/menus/pictures/windows --sheets build/menus/pictures/sheets

`pictures.py` compares the writing on each pair, line by line, because the
backdrop behind the menus moves: a line of text or a list row that is missing,
cut off or moved in one of the two shows as a high number, and the screen is
called DIFFERENT. Up to three pairs of each screen are compared, from
different paths, and the last lines say in how many of them it differs. What is
really missing is missing in all of them. A line that blinks (the title
screen's), a picture the game turns, and a new player's name, colours and
emblem, which the game draws by lot, differ in some. `--sheets` puts the pairs
side by side to look at. The pictures show the player's own game: they stay under `build/` and are deleted
once they have been looked at.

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
- every tenth of a second since round 247, the four local player slots
  (`g_54e8e0`, `s_player_slot_view` in include/player_slots.h, 0xc70
  bytes apart): for each pad whose slot is signed in (bit 4 of the flags
  at +0), the profile's saved game file handle (+0x1f8;
  `function_215900` builds a saved profile's from the cache's generation,
  the file's number, its memory unit and its type, and sets bit 21 for a
  built-in one), the controller its sign-in profile object names (+0x208,
  `s_player_slot_profile::player`, which `sign_out` signs out) and its
  network session user (+0x4, NONE for none). A profile choice lists the
  profiles whose handle no signed-in slot holds
  (`player_slot_profile_in_use`), so the table says which profile each
  pad took and which pads hold one handle;
- every second, the saves on the run's writable drives: the folders of
  port/play's scratch root (`build/play/menus-NAME/root/`, one folder a
  drive) that hold port/runtime's save name file (port/runtime/console.c
  keeps each profile or game variant in a folder of its own). Only the
  count is kept: making a profile or a variant adds one, deleting one
  takes one away, so the table shows whether a delete reached the host.

- every tenth of a second and at each press since round 272, the row that
  has the focus on the screen on top (`read_focus`). Each window keeps the
  widget its input goes to (`c_window_channel::focus`), and a widget is in
  the focus when that widget or one of its parents is it
  (`c_class_1a2c81::is_in_window`). A list item holds the datum it shows
  (`c_class_14750b::value70`) and the list its data
  (`c_class_1474e8::data`, a record pool), so the row is the datum's place
  among the pool's entries in use and the rows are how many there are: right
  also for a list longer than its screen, where the items stay and the data
  move under them. Buttons (the lobby's two) count among their siblings. A
  screen with no list and no button (the sign-in screen) has no row. A
  reading caught while the list is being built again (the pool no longer
  holds the item's datum) is dropped and the next one, a tenth of a second
  later, taken; a row that cannot be read for a second is no row.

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

Since round 272 the bracket can also name the row that should have the focus
as the press comes, counted from 1, and the rows of its list: `[0x6 4/5]` is
the main menu with its fourth entry in focus out of five. `?` stands for a
number the script cannot know (the length of the system link games list when
B leaves it hangs on the search's last answer), and `0/?` for a screen with
no row in focus where a row would be wrong: the lobby of a member, whose
start is the host's alone. A new profile's colours and emblems are picked at
random (`src/player_profile_storage.cpp`), so the lists of those pages open
on another row each time and a script gives only their lengths (`[0x32
?/18]`). The row is held to the same reading in time as the screen, and the
table's `focus:` line gives what the game had. A step that names only its
screen has its row in the table too, but is not held to it.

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
merge. port/play/run.py's script reader (lane 3's) knew no tap up to its
round 394 and refused a script with one; its round 395 taught it taps
(on main since pull request #2174, 2026-12-16), but it still knows no pad
word (below). So the runner first asks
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

## Most frames undrawn, and a shorter pace (round 273)

Until round 272 a path took as long as the machine drew its frames, and on
a machine full of other work a menu frame took 0.3 to 7 s: presses were lost to
frames of 9 to 18 s, a guest lost the game it wanted to join, and a game start
waited 20 minutes for its map copies. Two options of the runner end that:

- **`--draw-frames 1s`** (a number of seconds up to 5s, or `3` for one frame
  in three) passes port/graphics' own setting for it on
  (port/graphics/README.md, "One frame in N drawn"): the game plays every
  frame as it always does, at its own pace, and the device draws one a second,
  whole. What the runner judges stays as it is: the screens, rows and button
  counts come from the game's memory, and the picture check looks at the drawn
  frames (the table's "pictures:" line says how many presses got one of their
  own). What such a run cannot show is a fault that is only in the frames left
  out: a flicker, or a wrong frame while a screen opens.
- **`--pace FACTOR`** (0.05 to 1; from 0.25 before round 274) then plays copies of the scripts (under
  `build/menus/scripts/`) with every wait times the factor: every step's
  second, every step's seconds after the level mark, and every hold, which
  stays 2 s at least. All scripts of a group get the same factor, so the
  copies keep their order; the presses, screens and rows are the scripts' own,
  and a path is judged by the same rules. The time limit goes by the factor too and
  keeps 45 s for the waits that are the game's own (a countdown, a level's
  load, the finish countdown), which no factor shortens. A pace under 1 needs
  a game at 20 frames a second or so: give it with `--draw-frames`.

The table's lines "pace:" and "frames drawn:" say which a run had. `--slack`
is the other way round, for a run that draws every frame on a slow machine; the
two can be given together (the slack first, then the pace).

## Presses that wait for their screen and row (round 273)

A script's step comes at its time, whatever the game shows. On a machine at a
load of 80 to 110 the game stands still for 2 to 12 s now and then even with
most frames undrawn, and a press that falls into such a gap comes before its
screen has opened or before its row has the focus, or is let go before the game
has read it; the path is wrong from there on. **`--ready SECONDS`** (5 to 600)
plays the same scripts with the steps made by the runner, one by one, through
the followed script (the way it added the taps before):

- a press is made at its time, but no earlier than when the screen its comment
  names has been on top for 0.7 s, and for 20 changes of the game's tick count
  (a dialog takes no press while it opens, and a game that stands still opens
  nothing), and the row it names has had the focus for 0.15 s: the same readings
  the path is judged by. It waits up to SECONDS; then it is made anyway, named
  in the table, and judged as ever. Two such presses in a group end the run,
  since nothing after them can go right;
- every press is a tap: the runtime holds the button until the game has read it
  once, however long the frame is;
- a step also waits until the tick count has changed ten times since the step
  before (once a frame at most, however long the frame), so a game that stands
  still gets no second press;
- the copies of one game share one clock, which stands still while a step of any
  of them waits: the others' later steps wait with it. The clock is the scripts'
  own (the one `--slack` puts a group's steps on), so the steps of all copies
  keep their order. The copies of a group therefore have to play at the same
  time (`--parallel`);
- the level mark goes to the runtime with the step before it; the runner sees
  the level begin by the game's tick count going back. The first step after any
  level begins waits until 5 s after its 60th frame, and every step until 5 s
  after the newest picture stopped being black (a level's first pictures are,
  and a player's who comes back after a change of team; port/play keeps one
  every 3 s, and the path is judged by those);
- a start in the game names no screen it could wait for. In a second game of the
  same lobby the game's countdown (10 s, whatever the pace) and the load come
  before it, so since round 274 such a press waits until a level has begun since
  a menu screen was last on top: at the pace of 0.15 it came in the last tenth
  of a second of the load, and the game had nothing to pause. It also waits until
  the joining screen (0xe7) is gone, which was up for 1 to 23 s here, and since
  round 276 until no screen is left at all: a second player's start 0.8 s after
  the B on the first player's dialog went to the dialog, which was still closing,
  and opened no pause screen;
- the main menu opens on the choice made last. With lane 5's round 350 the game
  keeps that choice in its preferences, as retail does, so it lasts from one start
  to the next, and a run on a kept cache's preferences (`--preferences frozen` or
  `kept`) finds the last run's. The scripts are written for a first start, so since
  round 275 the runner brings the focus to the row the script's first step there
  names, the shorter way, with taps of its own. The table's line on the steps made
  by the runner names the row the menu opened on and the number of taps. Only the
  first step on that menu gets this help: a wrong row there later on, or in a run
  on fresh preferences, is called wrong as before;
- the run ends 12 s after the last step of its group, once the screen the path
  ends on is up (60 s after it on any other): the runner interrupts port/link's
  tool, which ends the run as its time limit does, with the same report. The
  table then says "still going when the runner ended it", which counts as the
  time limit does only when every copy had made its last step.

It goes with `--pace` (the clock runs at that pace) and `--draw-frames`. The
table's line "steps made by the runner" says how many steps waited, for how long
in all, and the longest. What such a run cannot show is a press that comes too
early for a player: for that a script plays without `--ready`.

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

No port/play reader on main knows the pad word yet, so the runner holds pad lines
back and appends them once the game runs (as the taps above). Lane 3's
round 397 (not on main at round 250) teaches port/play's reader the pad
word; with that reader the runner hands each script to port/play as it is
(`reader_knows`: no copy, no follow setting), and port/play's report then
gives each step its pad as a field of its own, with the `pad N: ` prefix
taken off the step's text. The runner takes the pad from either form
(`report_pad`); round 250 found that it took only the prefix, so a run
through lane 3's reader gave every second pad's press to the first pad's
reads (the game itself took them all). A tree whose
runtime has no pad word (main up to 192cb4391) would report each such line
and leave it out, so the runner refuses to run a script with pad steps
there (`runtime_knows_pad` looks for the pad word in
`port/runtime/gamepad_script.c`); `--check` and `--dry-run` still work.
Lane 12's round 283 (the pad word) and lane 3's round 395 (taps in
port/play's reader) are on main since pull request #2174 (2026-12-16), so
every script here runs from this tree itself; rounds 246 to 248 ran the
second-player scripts from a scratch tree with those two laid over it,
which round 249 no longer needs.

The scripts:

| Script | Path |
| --- | --- |
| `split-screen-two.txt` | split screen with two players: the second pad's A on the sign-in screen (0x1e) opens its own profile choice (0xa, `function_1905bf`), a new profile and its name keyboard (0xa7), after which the game opens the new profile's edit menu (0x26) in the main window (`finish_profile_create`: the profile is signed in, then `function_237713`); the second pad's B closes it (the first pad's presses do nothing there: the menu is the second player's), and the first pad's A goes on to the lobby (0xe) with two players; the second player's B there signs it out (two signed in: `function_251242`), the first player's B leaves |
| `split-screen-four.txt` (round 247) | four players: gamepads 2, 3 and 4 plugged in, and on the sign-in each signs in with a new profile in turn (its own profile choice, name keyboard and edit menu, which its own B closes); the first pad's A: the lobby with four players; the fourth, third and second players' B each sign that player out (`function_2511b6`: more than one signed in, `function_251242`), the first player's B leaves |
| `split-screen-pick.txt` (round 247) | a second player signs out and picks the profile it made: as `split-screen-two` to the sign-in with two signed in; the second pad's B there opens the sign-out dialog for its controller alone (`function_25286d`: dialog 0x30), up and A sign it out; its A opens its profile choice again, which lists the new-profile entry and then the profiles no player is using (`function_24a190`; here three entries: the new-profile entry, the profile it made and one built-in profile), opens with the focus on the profile that controller used last (`function_249fcc`) and wraps at both ends, so three downs come back round to the profile it made and A signs it in with it (`function_24a30e`; round 247's first runs took one down: the built-in profile); then the lobby with two players, its B, the first player's B |
| `player-two-pages.txt` (round 247) | the second player's edit pages: as `split-screen-two` to the second profile's edit menu (0x26), then the second pad opens each of its six entries (the controller settings 0x27 and in them the thumbsticks 0x29, the multiplayer settings 0x2f and in them the model 0x34, the voice output 0x37, the voice mask 0x36, appear offline 0x3a, the subtitles 0xf2), B back from each and one down to the next; its B closes the menu, its B on the sign-in and the dialog's sign-out sign it out, and the first pad's B goes back to the main menu |
| `lobby-join-in.txt` (round 247; round 249 takes the lobby's A again after the B) | a second player signs in from the split screen lobby itself: the first pad's A on the sign-in with one player opens the lobby; there the A of a controller not signed in opens its own profile choice (`c_session_lobby_screen::v10`, while the session is before its game: `function_19a279` gives 3), which has no new-profile entry with a session there (`function_24a190`), so A on the entry the list opens on signs the second pad in with a profile no player uses; its B signs it out (round 247 saw it sign the first player out instead: the stop below, fixed on main), its A opens its profile choice again, its A signs it in again and its B out again; then the first player's B leaves the lobby, and B on the sign-in, B on the main menu and B on the sign-out dialog follow |
| `join-guest-join-in.txt` (round 247; since round 249 with `join-host-waits.txt`, bases 51500 and 51600) | the same on a system link guest: the guest joins the host's game, its second pad's A on the member's lobby opens its profile choice and A signs it in (the host's session: two members, three players); its B signs it out, its A and A sign it in again and its B out again; then the first player's B, with the host's copy still in, gives the leave choice (0x8b): up and A leave |
| `join-host-squad.txt`, `join-guest-two.txt`, `join-guest-third.txt` | three copies (bases 51500, 51600 and 51700; each names the other two; never at the same time as the join pairs, which take the first two): `join-guest-two` signs a second player in the same way (its edit menu too) and both guests join the host's game, so its session has three members; with one player of its own, the host's B opens the squad leader screen (0xb1, `function_2511b6` and `function_2512f8`), its B closes it, its B opens it again and A on its first entry makes that player's copy the lobby's leader (`function_19a179`; `function_19a7e9` after it only stops a running countdown, `function_19a902`), and the host stays as a member: its B then gives the choice dialog 0x8b and up, A leave; then the guest's second player signs out, the third copy leaves through the choice dialog (two copies in) and the last guest's B leaves with no dialog |
| `lobby-pick-saved.txt` (round 248) | a second player picks its saved profile from the split screen lobby: on the sign-in the second pad signs in with a new profile and out again (B, up and A on the sign-out dialog, as `split-screen-pick`), the first pad's A opens the lobby with one player; there the second pad's A opens its profile choice, which with a session lists only the saved profiles no player is using (`function_24a190`) and opens on the profile that controller used last (`function_249fcc`, through the name the game keeps for each controller, `function_120e20`): the one it made, so A at once signs it in with it (`function_24a30e`); its B on the lobby, then the first player's B leaves |
| `join-host-waits.txt`, `join-guest-four.txt` (round 248; bases 51500 and 51600) | a system link guest with four players: gamepads 2, 3 and 4 plugged in, and on the guest's sign-in each signs in with a new profile in turn (as `split-screen-four`); the first pad's A goes on to the games list, one down and A join the host's game; in the member's lobby the fourth, third and second players' B each sign that player out, and the first player's B, with the host still in, gives the leave choice (0x8b): up and A leave. The host is `join-host.txt` with its B at 840 s, after the guest has left (it also hosts `join-guest-pick-saved` and, since round 249, `join-guest-join-in`) |
| `join-guest-pick-saved.txt` (round 248; with `join-host-waits.txt`) | the saved-profile pick on a system link guest: the guest's second pad signs in with a new profile and out again on its sign-in, the guest joins the host's game, and in the member's lobby the second pad's A opens its profile choice, which opens on the profile it made; A signs it in (the host's session: two members, three players); its B on the lobby, then the first player's B gives the leave choice: up and A leave |
| `lobby-hand-over.txt` (round 249) | the first player leaves a split screen lobby while the second stays: the second pad signs in from the lobby (as `lobby-join-in`); with two signed in, the first pad's B signs only that player out (`function_2511b6`: no other controller with the same online user, `function_1900ff`, so `function_251242`), and the second player, alone, leaves with its B, goes back to the main menu with its B, and its B there opens the sign-out dialog (0x30) for its own controller, which its B closes; the main menu then answers the second pad's taps |


## A game start (round 251)

Six scripts (two of them pairs) start a game from a lobby and read the
screens a game brings: the pause screen and its pages, a player leaving, the end of the
game and the post-game statistics back to the lobby. A game here is a
split screen or system link game, never the campaign (lane 3's path), so
each says `--game-start` on its `# menus:` line (the runner's own
setting, not passed to port/play): the guard then stops the run only at
a campaign screen and lets the lobby's countdown and the session
manager's start and in-game states go on. test.py lets only such a script
take a lobby's start entry (a guest's game starts from its host), and
holds every other script to the lobby rules above.

- **The steps in the game count from the level's start.** The countdown,
  the map copies and the level's load take no fixed time, so after the
  lobby's A each script has the runtime's `level mark` (the next level's
  tick 0) and every step after it is `+SECONDS` from the step before
  (test.py: every one, and 4 s apart but for an A right after a d-pad
  move). In the game every press is a tap: one read, so one press at any
  frame rate, and no held button acts in the game after its screen closes
  (B and A are the melee and the jump there).
- **The level mark is the runtime's own (round 253).** Lane 12's round
  292 (on main) has the runtime count a level whose end and next start
  both fall between two of its looks: the tick count gone back to no more
  than the game can have run since the last look. That is every game
  start from a lobby: the game stops the old level's clock and sets the
  new one up within one call (`function_18e8b0`: `function_18eb80`,
  `game_time_stop`, then `function_18f000`,
  `game_time_globals_initialize`), far inside the runtime's 50 ms look.
  So a game-start script goes to port/play whole, with no followed copy,
  and the runtime makes the mark and the `+SECONDS` steps after it. The
  table gives the runtime's level lines as port/play's report keeps them
  (the run second, the level's number and how the runtime counted it:
  the time globals seen set up, or the tick count gone back with the last
  level's end not seen) and the mark's making (its line, second, level
  and tick). A level that has an opening counts twice (the opening, then
  the play: lane 12's round 294); the lobbies' games here have none.
- **The runner's own level reading went in round 255.** Rounds 251 and
  252 had no such count in the runtime (round 251's first game run: no
  press after the mark reached the game in 530 s of play), so the runner
  read the time globals itself, held the steps after the mark back in a
  followed copy and appended them at the level start it read
  (`--level-mark runner`, kept as a fallback through round 254). Every
  game run of rounds 253 to 255 had the runtime's mark made, so the
  fallback, its option and the table's own level readings are gone (lane
  12's round 294 says they can go). The runner still looks for the
  count's log phrase in `port/runtime/gamepad_script.c` and refuses to
  run a game-start script on a runtime without it, since its mark would
  never be made; it reads the time globals only for the tick beside the
  finish countdown.
- **The map copies are kept.** port/play's `--cache NAME` (on the
  settings line, one name per link tag: test.py) keeps the game's two
  cache drives under `build/play/cache/NAME` from run to run ("The
  lobby's wait for the map copies" in port/play/README.md); they hold
  copies of the user's maps, so `--clean` deletes them at the end of a
  round. Whether a later run finds the copies depends on the kept
  preferences file (`--preferences`, "The kept cache's preferences"
  below): with the default, `reset`, the game's start-up makes all six
  copies again; `--preferences frozen` keeps them.
- **The physics library's start-up values** need the player's own
  executable: port/play takes it from `HALO2_PORT_XBE` (`--xbe`), and the
  runner passes its environment on, so set that variable for these runs
  (the table's settings say whether it was set, never what it names).
  Without it the level stops at its first game tick (port/play's stop 9).
- **The pause screen opens in the player's own window.** Start in the
  game reaches the window manager's multiplayer handler
  (`window_manager_handle_multiplayer_event`, event 12), which loads the
  pause screen (0xc3, `c_mp_pause_game_screen`) in channel 5, in the
  window of the player whose controller pressed it (index 0 to 3); its
  dialogs and pages open in the same window
  (`dialog_choice_show_default(screen->v20(), screen->v21(), ...)`). So
  the runner reads channel 5's windows 1 to 3 too (and their dialogs).
- **The pause screen's list** (`c_mp_pause_game_list`): quit, the
  player's settings, the handicap (0x2d), change teams (a team game
  only), squad privacy (a host off split screen) and end game (the
  session's host; `function_592f0`, outside matchmaking); B, back and
  start close it. Round 251's split screen frame drew four entries
  (quit, settings, handicap, end game: a one-player game of a type with
  no teams). The settings entry opens the
  controller settings (0xc8, `c_mp_controller_settings_screen`) on split
  screen and the player settings (0xc4, `c_mp_player_settings_screen`)
  on system link (`mp_pause_game_controller_settings_only` picks); B on
  that page and on the handicap goes back to the pause screen. One up from its first entry (the list wraps) is end
  game for the leader. End game's dialog (0xaf) and quit's dialog open on
  their second choice, so up and A take the first. Quit's dialog offline
  (`mp_pause_game_list_choose_quit`) is 0xb0 when the session has one
  player, else 0xa1 on the session's leader's copy and 0x37 on another
  copy (round 254: the function's `host` local is the player count being
  one, `function_199ebc`, and its `live` local the leader's test,
  `function_592f0`; round 251 read 0xb0 as the host's, but every quit
  the runs made with another player in gave 0xa1 or 0x37; rounds 251 to
  254 called 0xa1 the host's, the same copy until round 255 handed the
  lead to a guest: a host that does not lead reads 0x37).
- **The post-game statistics** (0x10, `c_postgame_statistics_screen`):
  B or back takes the session's leader back to its lobby
  (`handle_back`: `function_19a942`); a copy that does not lead gets
  the leave choice dialog 0x98 instead (the leader is the host unless
  the lead was handed on or the host's part moved: rounds 254 and 255).
  The leader's B takes every copy still in the session back to the
  lobby with it, and A on that lobby's start entry starts another game
  (round 256).

| Script | Path |
| --- | --- |
| `game-split-screen.txt` | split screen with one player: the lobby's start, then in the game the pause screen opened and closed, its settings page and B back, its handicap and B back, end game and its dialog, the post-game statistics' B back to the lobby, and B out to the main menu |
| `game-split-screen-two.txt` | split screen with two players (the second signs in with a new profile on the sign-in): in the game each player's start opens its own pause screen (the second's in channel 5's window 1), and the second player quits through its pause screen's first entry and dialog (0xa1), which signs it out; the game then ends by itself (round 251: 18 s later, one player left) and the post-game statistics' B takes the host back to the lobby |
| `game-split-screen-unplug.txt` | split screen with one player: in the game its gamepad comes out (the reconnect dialog) and goes back in, A closes the dialog, and a third gamepad with no player goes in and presses start and A; then end game back to the lobby |
| `game-split-screen-statistics.txt` | split screen with one player, one game as in `game-split-screen-again.txt` and B back to the lobby; there white, which a lobby offers once a game was played, opens that game's statistics again as a screen of its own (0xb9), B closes it over the lobby, and B out to the main menu (round 271) |
| `game-link-host.txt`, `game-link-guest.txt` | a system link pair (bases 51500 and 51600, tags menus-c and menus-d, never with the join pairs): the guest joins the host's lobby and the host starts the game; in the game both open their pause screens and its settings page (0xc4 on system link), the guest quits through its pause screen (dialog 0x37), which takes it to the main menu, and the host's game then ends by itself (round 251: 21 s after the guest left); B on the post-game statistics takes the host back to its lobby |
| `game-link-host-ends.txt`, `game-link-guest-stays.txt` | the same pair, but the host ends the game through its pause screen with the guest still in: both copies get the post-game statistics; the guest's B there gives the leave choice (0x98), whose first choice takes it out of the session to the games list (round 251), and the host's B takes it back to its lobby, alone |

## Teams, the handicap and the end of a game (round 252)

Since round 252 the runner also reads, with the screens, what the game
holds about a game's teams, and keeps each change (`read_facts`; the
table's "teams and the finish countdown" line, the `.json`'s `facts`):

- **The session's game variant** (`c_class_58d20::data4db0`, the
  `s_game_variant` the menus get from
  `network_session_interface_get_data_4db0`): its game engine (+0x44)
  and three bits of its flags (+0x48): bit 0 teams on, bit 5 the "no
  team" entry of the change teams list, bit 6 team changes allowed. The
  pause list offers change teams (0xc6) only when bit 0 or bit 5 is set
  and bit 6 is set, while the session manager's state is 1, 3 or 5
  (`mp_pause_game_can_change_teams`; `c_mp_change_teams_list` lists the
  teams `function_157a40` gives when bit 0 is set, and the "no team"
  entry when bit 5 is). Every engine's default variant clears bits 5 and
  6 (`variant_defaults_initialize`: `& 0xffff8f9b`), the engines 1 and 9
  always have teams on and 7 never (`function_19d650`); a variant's
  settings write bit 6 as setting 0x16 and bit 5 as setting 0xd
  (`g_470828`'s descriptors `function_236d0c` and `function_236b9d`).
  A new variant made in the settings takes the type's default settings
  from the data over the engine's defaults
  (`ui_game_variant_build_default`): round 253 read the fifth type's
  new variant with bit 6 set, and found setting 0xd a row of no
  category ("What round 253 reached").
- **Each signed-in player's team and handicap**: the player slot's
  +0x1fc and +0x200. The handicap page (0x2d) lists four values (0 to 3)
  and opens on the player's own (`c_handicap_settings_screen::v19`); A
  writes the slot's handicap, sends the player's properties to the
  session (`function_18fe9e`: the handicap goes into the player record's
  byte at +0x7d, the team into its team byte) and closes the page. A team
  picked on the change teams page goes the same way
  (`c_mp_change_teams_list::handle_item`).
- **The finish countdown** (`g_4e6948`: the flag at +0x1128, the ticks
  left at +0x112c). `game_finish_countdown_start` sets it to 7 s of game
  ticks (`k_game_finish_countdown_seconds` times the time globals' tick
  rate) when a round ends and the variant's round limit is met (at once
  for a one-round game: `function_15b3a0`), and the game ends once it
  has run out. This is the rule behind round 251's
  games that ended by themselves 18 to 21 s after a player's leave: each
  engine update (`function_15c150`, not in a campaign) calls
  `function_15ba20`, which asks `function_158d20` whether too few are
  left: when more than one player has been in the game
  (`function_158ab0`), fewer than two still active (`function_158c00`)
  ends the round, the one left wins it, and `function_15b3a0` starts the
  finish countdown. The table gives the second and tick it came on and
  ran out.
- **A game options screen's rows** (0xde, a lobby's; 0xdd, a variant's
  category): the setting index of each row (`c_list_45d078::v17` builds
  the rows from its category's option list; the runner follows the list
  at +0xca0 of the screen to each row's setting descriptor, whose first
  long is its index), so a script can find the row of a setting such as
  0x16. Only numbers are kept, never a name.
- **The built-in variants** (the saved game cache `g_51ea14`, every 5 s
  until it changes no more): each one's file type, engine and the three
  bits, written in the table as counts per engine and the places (in the
  cache's order within an engine) of those with each bit.

| Script | Path |
| --- | --- |
| `game-team-split.txt` | split screen with one player: in the lobby the fifth game type (engine 1) and its first variant, the game options (the runner reads their rows), the map picked again to put the focus back on the lobby's second entry, left and A; in the game the pause list's fourth entry (change teams, 0xc6) and B, the handicap set to 1 and then to 3, end game, the post-game statistics and B out |
| `game-team-two.txt` | split screen with two players (the second signs in with a new profile), the fifth game type: the first player picks the next team on change teams, the second opens its own change teams page in its window and B, then quits: one player left, the game ends by itself |
| `game-link-late-host.txt`, `game-link-late-guest.txt` | system link: the host starts its game alone; the guest finds it in the games list while it goes and joins it (bases 51500 and 51600, tags menus-c and menus-d); the host ends the game with the guest in |
| `game-link-team-host.txt`, `game-link-team-guest.txt` | system link: the host starts a game of the fifth type alone and opens change teams; the guest joins while it goes, picks the next team and quits: the host's game ends by itself |

## The session's player records and a team game's end (round 253)

Since round 253 the runner also reads the session's own record of each
player, so a copy's table shows the players of the other copies too
(`read_session_players`; in the table's "teams and the finish
countdown" line as `session players`, in the `.json`'s `facts`):

- **The records** (`c_class_58d20::players`, sixteen of 0x13c bytes
  from +0x1120, a bit each in `player_mask` at +0x111c;
  `s_network_session_player` in include/unknown_059ad0.h): the member
  (machine) a player is on (+0xc), its slot there (+0x10), and two
  blocks of 0x90 bytes of properties (`s_player_properties`: the team a
  signed byte at +0x7c, NONE for no team; the handicap the byte at
  +0x7d). The block at +0x18 is what the player's own copy asked for:
  `function_18fe9e` builds the record from the slot (the handicap from
  the slot's +0x200, the team from its +0x1fc, NONE kept, else held to
  0 to 16: `function_18fd94`) and `network_session_player_set_properties`
  writes it (through a message to the host from another copy). The
  block at +0xa8 is what the host set
  (`network_session_host_set_player_properties`, from
  `network_session_interface_update_player_properties`): in a custom
  game the team asked for, held to 0 to 7, when the variant has teams
  (NONE kept), the record's own index when it has none, and the
  handicap as asked. Every copy gets the records with the membership,
  and the game's voice reads its teams from the second block.
- **Whose they are**: this copy's own member
  (`c_class_58d20::current_member`, +0x72d8: a copy adds its own
  players on it) and the host's (`::member_index`, +0x40: a leaving
  copy sends its leave to it, and `function_061570` keeps it as the
  previous host when a copy takes the session over), so the table marks
  a record `*` (this copy's player) and `h` (the host's). The two field
  names read the other way round, and the round's first runs took them
  so: a guest's table marked the host's record as its own, though its
  own pad's team change landed on the other one. The source lines above
  and that run settle it; the tables of the guests run before the fix
  are written again with the two put right ("What round 253 reached").
- **In the table** a record reads `RECORD MEMBER.SLOT TEAM/HANDICAP`,
  with `ASKED>SET` where the host set another value than the copy asked
  for and `none` for no team: `0 0.0 1/3 *h | 1 1.0 0/0` is the host's
  own player on team 1 with handicap 3 and a guest's player on team 0.
- **The host sets nothing while a game's start runs**: both writers
  leave the second block alone in the session's states 6, 7 and 8, so
  a change made then shows as `ASKED>SET` until the session is back in
  state 5.

**A team game ends by teams, not players.** The rule round 252 traced
(`function_15ba20` > `function_158d20`) counts with `function_158c00`,
which walks the game's players and counts each team once: the teams a
player is on (`team_count`) and the teams with an active player
(`active_count`); a player with no team (NONE) is in neither. With
teams on, the number it is held against (`function_158ab0`) is the
count of the engine's active teams, not of the players: the teams that
have had a player since the game began (`function_158140` only adds to
that mask). So once two teams have had players the round ends when
fewer than two teams have an active player, however many players are
left, and a game whose players have all been on one team throughout is
not ended by a leave (one team: the round ends only when no team has an
active player). Without teams each player is a team of its own (the
host sets the record's index as its team), which gives round 252's
"one player left".

| Script | Path |
| --- | --- |
| `game-team-four.txt` | split screen with four players (the other three sign in with new profiles), the fifth game type: the second and fourth players pick the next team, the third opens its change teams page and goes back; the fourth player quits (three players on two teams: the game goes on), then the second (two players on one team: the game ends by itself) |
| `game-team-same-side.txt` | split screen with two players, the fifth game type, and no team change: the second player quits with both on one team, the game goes on (only one team has ever had a player), and ninety seconds later the first player ends it through its pause screen |
| `game-variant-edited.txt` | a variant edited in the settings and played: the settings' game variants, the fifth game type, a new variant, its editing screen's third entry (category 0x1f) and that category's first row (setting 0x16, team changes), one down and A on its values (team changes off); B saves it; back on the main menu (its focus kept on the settings) two ups to split screen, the lobby's squad settings, the fifth game type and its first variant (the saved one), the start; in the game the pause list's fourth entry, which is end game now (no change teams), its dialog and B, then end game |

**The variant under edit.** The settings' variant list copies the
variant picked, or a new one's defaults, into the window manager's own
variant (`c_window_manager::edited_variant`, +0xf08 of `g_54d598`;
`c_class_2c9e69::handle_item`), and the editing screens' settings read
and write it there (`variant_settings_get_variant`; a lobby's game
options take the session's variant instead). The runner reads its
engine and the three bits while a variant editing screen (0xb2), one of
its categories (0xdd) or a setting's values (0xdf) is on top and no
session is live (the facts line's `variant under edit`), so a table
shows the bit a setting's A changed.

**The lobby's list of a type's variants** (0xd0) is sorted
(`function_215900`, `function_2163d0`): the saved variants first, the
built-in ones after them, each kind in the order of its file index; it
opens on the variant the preferences name as the last one played
(`c_class_2c9e69::select_last_variant`), else on its first entry. Only a
variant made the session's is kept as the last one (`function_19a728` >
`function_120e40`); saving one in the settings changes no preference.
The settings' list (0xf) has "new variant" first and then the same
order.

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
  `sessions`, `taps`), so `--table-only` can write the table again
  (since round 252 it keeps the run's own `game start` and
  `preferences` settings, which only the run knew; since round 253 the
  run's `level mark` setting, the runtime's level lines and the mark's
  making too; a table kept from rounds 251 and 252, whose runner appended
  the steps itself, says so);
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

## Three copies, team balance and the host's quit (round 254)

Since round 254 the scripts take a system link game across three copies
(a third link tag and base, menus-e on 51700, as the three-copy lobby of
round 246) and a game whose host quits while guests are still in it.
The take-over pair runs on two tags and bases of its own (menus-f on
51800, menus-g on 51900), so it can run beside the three copies: five
copies at once ran at 7.8 to 11.8 frames a second in the game.

- **No copy balances the teams in a custom game.** Each copy's lobby
  screen gives its signed-in players their slot's team held to the
  variant's team count when the variant takes teams
  (`c_session_lobby_screen::function_250f3a`: `player_slot_get_team`
  modulo the count, 8 when the variant names none) and sends it as the
  team asked (`function_18fe9e`); the host keeps the team asked, held
  to 0 to 7, in a custom game (`network_session_interface_update_player_properties`:
  the record's index only when the variant has no teams). A new
  profile's slot is on team 0, so every player of a system link or split
  screen team game starts on team 0, however many there are and from
  however many copies, until a player picks another (the pause screen's
  change teams). The game's balancing (`src/team_balancing.cpp`:
  parties dealt to the team with the fewest players, then swapped while
  that evens the teams) is called only from the matchmaking session's
  state (`function_71730`, a session of type 11, Xbox Live), which a
  port with no network service never reaches. The three-copy run read
  the three records on team 0 in every copy's table from the third
  copy's join to the first team pick.
- **A team of players on two other machines** ends the game when its last
  player leaves, as round 253's split screen rule: the second copy's
  quit left the host's player (team 0) and the third copy's (team 1), and
  the game went on; the third copy's quit left one team, and the host's
  finish countdown came on in the same reading. The rule counts the
  game's players by team (`function_158c00`), whatever copy they are on.
- **The host's quit** (the pause screen's first entry and its dialog's
  first choice) leaves the session with the guests in it
  (`mp_pause_game_quit_confirmed` > `function_199e3c` > the session's
  leave, not its close, while more than one machine is in it). The
  host's session goes to its host leaving state (7: `network_session_host_leave`,
  every other member a peer to hand over to), then 4 and closed within
  0.6 s; the host's copy shows the leave task (0xb6) and its main menu.
  The guest takes the session over (`function_061570`: state 8, its own
  member made the host's, the membership reset, a message to the other
  members; then 5, hosting): the guest's table reads its own record as
  the host's (`*h`) in the reading where the state is 8, the old host's
  record gone and its own renumbered member 0 in the next, 0.2 s later.
  The guest's screens: the joining screen (0xe7) for about 2 s over the
  game, then the game again. With one guest its player is the game's
  last, so the finish countdown comes on in the reading of the take-over
  and the game ends by itself; the post-game statistics' B then takes the
  guest straight back to its lobby (the session's host's way; a copy
  that is not the host gets the leave choice 0x98 there), and its B on
  the lobby leaves with no dialog (alone).
- **The session's leader is not always its host.** Besides the host's
  member (+0x40) and its own (+0x72d8) a session keeps a leader
  (`c_class_58d20::value50`, +0x50): the pause list offers end game, the
  post-game statistics' B goes back to the lobby and a player may be
  booted only on the leader's copy (`function_592f0`:
  `current_member == value50`; `network_session_interface_kick_player`),
  and removing the leader's member makes member 0 the leader. Since round
  254 the runner reads it with the records and marks the leader's `l`
  beside `*` and `h` (a reading kept before then has no `l`). With two
  guests in, the guest that joined first took the session over both
  times (state 8, its own member the host's), and with it the lead (the
  old host's member gone, member 0 is the leader); then it offers the
  host's part on (state 7, the transition's migrate flag:
  `network_session_host_leave` from `function_61e00`). In round 254's
  second run the other guest took it (state 5 there 0.5 s later, the
  first guest a member again); in the third the first guest kept it
  (state 7 for 0.1 s, then 5). Either way the leader's pause list
  offered end game and the other's ended at the handicap, the leader's
  B on the post-game statistics went back to its lobby and the other's
  opened the leave choice (0x98), and the game went on with the two
  guests' players (two left: no finish countdown).
- **What a guest's screens do in a take-over**: the joining screen
  (0xe7) shows for 1.4 to 2 s over the game on each guest. The new
  host's game goes on with its tick count, and a pause screen open on
  it stays; the other guest, now the new host's client, starts its game
  again at tick 0 (a level start the runtime counts) behind a second
  joining screen, and a pause screen open on it closes.
- **A host that vanishes** (its process ended with the session still
  live, as a copy's time limit does) is found by the copy left 22 s
  later: an election (state 9), the take-over (8) 6 s after it and
  hosting alone (5) 12 s after that.

| Script | Path |
| --- | --- |
| `game-link-three-host.txt`, `game-link-three-guest.txt`, `game-link-three-third.txt` | a three-copy system link team game (tags menus-c, menus-d, menus-e; bases 51500, 51600, 51700): the host picks the fifth game type's first variant (engine 1); the third copy joins at 520 s and the second at 545 s; the host starts at 640 s; both guests pick the next team (team 1: two players on two other machines); the second copy quits (the game goes on), then the third (one team left: the game ends by itself); the host's B on the post-game statistics back to its lobby and out to the main menu |
| `game-link-host-quits.txt`, `game-link-guest-takes-over.txt` | a two-copy system link game (tags menus-f, menus-g; bases 51800, 51900) the host quits with the guest in: the host's quit dialog (0xa1), its first choice, the leave task and the main menu; the guest takes the session over, the game ends by itself (one player left), and its B on the post-game statistics takes it to its own lobby, then out to the main menu |
| `game-link-three-quit-host.txt`, `game-link-three-quit-guest.txt`, `game-link-three-quit-third.txt` | a three-copy system link game (tags menus-c, menus-d, menus-e) the host quits with both guests in: the third copy joins at 420 s and the second at 445 s, the host starts at 540 s and quits (0xa1, its first choice); the third copy takes the session over and the lead (the host's part going on to the second copy or staying); the second copy's pause list ends at the handicap (set to 3), the third's at end game, whose first choice ends the game; on the post-game statistics the second copy's B gives the leave choice (0x98), whose first choice leaves the session, and the third's B goes back to its lobby, which it leaves alone; both out to the main menu |

## The lead handed on, a host that does not lead and two players on a guest (round 255)

Since round 255 the scripts hand the session's lead to a guest on the
squad leader screen and let that guest start the game; then the host
quits without the lead, or the leader quits, or the leader is a copy
with two players; and a guest with two players takes a session over.
The three-copy groups run on menus-c, menus-d and menus-e and the pair
on menus-f and menus-g, as round 254's, so a group and the pair run
side by side.

- **The squad leader screen lists the last record first.** The leader's
  B on a lobby of three copies opens the squad leader screen (0xb1,
  round 246; `function_2511b6`: a copy with one player that leads).
  Its list (`c_potential_squad_leader_player_list::fill`) gathers the
  other copies' players by record, 0 to 15, and adds them from the last
  one down, so its first entry is the last player of the last copy to
  join. A on an entry (`handle_item` > `function_19a179` >
  `network_session_interface_kick_player`, which hands the lead on
  whatever its name says: `network_session_delegate_leader`) makes that
  player's copy the leader: a leader that hosts sets the session's
  leader member itself, and one that does not asks the host, which takes
  the request from the leader only
  (`network_session_handle_delegate_leader`). Every copy's table shows
  the `l` at the new leader's record from its next reading on (the
  host's own within 0.4 s of its press), the `h` staying at the host's. The
  round's first run had the two guests' parts the other way round (the
  first joiner pressing A on its lobby): nothing came of the press,
  since the lobby's entries are the leader's alone.
- **A leader that does not host starts the game.** The lobby shows its
  two entries to the leader and enables them for the leader of a custom
  game's session (`c_session_lobby_screen::function_250dae`); the guest
  made the leader finds the first of them (the start) focused, and its
  A asks the host for the countdown (`function_25106c` >
  `function_19a78e` > `network_session_interface_start_countdown`). The
  countdown's flag came on in all three tables and the three levels
  started within 4 s of each other on the copies' own clocks. The host
  never touches its lobby after the hand-over.
- **The quit dialog follows the lead, not the host's part.**
  `mp_pause_game_list_choose_quit` gives 0xb0 to a session of one
  player, 0xa1 to the copy that leads and 0x37 to every other copy: the
  host that had handed the lead on read 0x37, the guest that led 0xa1
  (before the host's quit and after it), the other guest 0x37; and when
  the leader had quit, the host read 0xa1 again. The same holds for the
  pause list's end game (the leader's last entry; the other copies' list
  ends at the handicap) and the post-game statistics' B (the leader's
  goes back to its lobby, another copy's opens the leave choice 0x98).
- **The host's quit while a guest leads.** The lead stays where it is,
  and the host's part goes to the copy the host picks
  (`function_61ac0`, the host leaving state's update): every other
  member that has acknowledged the newest membership is a candidate,
  and one candidate comes before another when it reaches more of the
  members, then when its machine has fewer players, then when a score of
  two measured figures puts it ahead by more than 0.3; otherwise the
  member with the lower number keeps its place (`function_619b0`).
  Neither the join order nor the lead is asked. With one player on each
  guest the host's part went to the leader (the last copy to join) in
  round 255's run, where round 254's two runs gave it to the first
  joiner: the measured score decides between equals. The leader's copy
  then shows the joining screen (0xe7) for 1.5 s over its game, which
  goes on at its own tick; its session goes through the take-over (state
  8), one more check of the choice with itself as the first candidate
  (state 7 for 0.1 s; `function_61e00`) and hosting (5), with the old
  host's record gone and its own marked `*hl`. The other guest starts
  its game again at tick 0 behind a second joining screen, as round 254.
  The game went on with two players; the leader's pause list kept end
  game, and its dialog's first choice ended the game for both.
- **The leader's quit hands the lead back in the game.** The first
  choice of the leader's quit dialog (0xa1) leaves the session
  (`mp_pause_game_quit_confirmed`, as any copy's with one player): the
  leader's session goes to its leaving state (4) and closes 0.8 s later,
  and its copy shows the leave task (0xb6) and the main menu. The host
  removes the member, and a session whose leader's member goes gives
  the lead to member 0 (`network_session_remove_member`): the host
  here, whose record reads `*hl` again in its next record reading and
  `hl` in the other guest's. No copy that stays shows a
  joining screen, and their game goes on at its tick. From then the
  host's quit dialog is 0xa1 (0x37 before), its pause list ends at end
  game, and its B on the post-game statistics goes back to its lobby.
  This is the only way the lead moves during a game without the online service:
  the squad leader screen opens from the lobby's B alone, and the
  in-game player list's entry that would hand the lead on
  (`function_2b5f2e`, the selected player's seventh item) is filled only
  while the friends list task runs and for a player with a user id.
- **A leader with two players, and a host's part that goes elsewhere.**
  The squad leader screen's first entry is then the second copy's
  second player (the last record), and A on it marks both of that
  copy's records `l`: the lead is a machine's, not a player's. The
  copy's first gamepad takes the lobby's start entry as before. When
  the host quits, its part goes to the one-player guest and not to the
  leader's two-player copy (fewer players come first, above): the third
  copy reads state 8 with its record `*h`, then 7 and 5 within 0.4 s,
  and its game goes on at its tick behind a joining screen of 1.3 s. The
  leader's copy stays a member (state 3) and the leader (`*l` on both
  its records, the `h` on the third copy's): it shows the joining screen
  twice, 3 s in all, and starts its game again at tick 0 as the new
  host's client, both players' halves with it. After that each of its
  players' quit dialogs reads 0xa1 (the second player's in its own
  window, 5.1), the new host's reads 0x37 and its pause list still ends
  at the handicap, and the leader's end game ends the game for all
  three players. When the third copy, the host, leaves through the
  post-game statistics' leave choice, the leader's copy takes the
  host's part as well (hosting alone, both records `*hl`), and its B
  goes back to its lobby. There a B signs its own player out while two
  are signed in (round 249), so the second player's B comes before the
  first's, which leaves the lobby alone.
- **A guest with two players in a take-over** (two copies). Both of the
  guest's players are records of the one member (`1.0` and `1.1`: member
  and slot). When the host quits, the guest's session reads state 8 with
  both records marked the host's (`*h`) and the old host's record still
  the leader's, and 0.4 to 0.5 s later state 5 with one member, two players and
  both records renumbered member 0 and marked `*hl`. Two players are
  left, so no finish countdown comes on: the game goes on at its tick
  behind a joining screen of 2 s, on both players' halves of the screen.
  The second player's start opens its own pause screen (window 5.1) and
  its quit dialog reads 0xa1 (the copy leads). Its first choice takes
  only that player out: `mp_pause_game_quit_confirmed` leaves the
  session only when the copy has one player of its own or one
  signed-in controller, and otherwise signs the asking player's profile
  out. The slot's sign-in was gone and the session's players were one in
  the same reading, the finish countdown came on at once (the first
  player is the game's last) and ran out 22 to 25 s later; the
  post-game statistics' B took the copy, the leader, back to its lobby,
  with one player signed in.
- **A host that vanishes from a lobby a guest leads** (the first run's
  three copies sat in the lobby, the lead on the second copy, when the
  host's run reached its time limit): the first joiner held the
  election (state 9) 24 s after the host's end, took the session over
  (8) 6 s later, and 12 s after that checked the choice (7, for 0.8 s)
  and hosted (5); the
  second copy went through the election (9) back to a member's state
  (3) and kept the lead (`*l`), so the two lobby entries stayed its own.
- **The kept cache's preferences** (`--preferences reset`, `frozen` or
  `kept`, on the command line or a script's settings line; only with
  `--cache`). The game keeps its preferences file on the first cache
  drive beside the map copies, and a lobby opens on the game type the
  last game left there. `reset` (the default) has port/play forget the
  file before the run (its `--forget-preferences`), so every run's lobby
  opens the same; the game's start-up then finds no stored language and
  version and makes all six map copies again (round 255's three-copy
  runs on kept caches: the copies' files written from 67 s to 8.7
  minutes into the run, as on a new cache). `frozen` has port/play give
  every run the same saved file (its `--freeze-preferences`: the first
  such run saves the file it finds, each later one puts it back), which
  keeps the copies: two later runs on the two caches a pair's first run
  made (the pair again, then round 254's pair) left all six copies'
  files with the first run's write times, and the pair's second tables
  read the same screens and session states as its first. `kept`
  leaves the file as the last run left it (the lobby then opens on the
  last game's type). The table's settings say which was used and
  port/play's own words for what it did (deleted before the run; saved
  for later runs to begin from; put back as an earlier run saved it). On
  a port/play without the two options the runner deletes the file itself
  for `reset`, as round 252 did, and refuses `frozen`.
- **The runner's own level reading is gone.** Rounds 251 and 252 read
  the game's time globals to find a level's start and appended the
  in-game steps themselves; round 253 moved the scripts to the runtime's
  own level mark and kept the old way as a fallback. The runtime counts
  a level whose start it never sees clear when the tick count goes back
  to 0 (port/runtime/README.md), and round 255's runs show that rule
  making the mark (on several of the round's game copies, where the
  level's start was never seen clear, and for most returns to the
  menus), so the fallback, its option and its table lines went. A
  game-start script on a runtime that does not
  count levels is refused before any run; a table kept from rounds 251
  to 253 still words its mark as it was made.

| Script | Path |
| --- | --- |
| `game-link-lead-host.txt`, `game-link-lead-guest.txt`, `game-link-lead-third.txt` | a three-copy system link game (tags menus-c, menus-d, menus-e): the third copy joins at 420 s and the second at 445 s; the host's B (480 s) and A on the squad leader screen's first entry (505 s) hand the lead to the second copy, whose A on the lobby's start entry (540 s) starts the game; each copy opens its quit dialog once and closes it (0x37 on the host and the third copy, 0xa1 on the second); the host quits; the second copy's dialog again (0xa1), the third's handicap (its list has no end game), the second's end game; on the post-game statistics the third copy's B gives the leave choice (0x98), whose first choice leaves, and the second's B goes back to its lobby, which it leaves alone |
| `game-link-leader-quits-host.txt`, `game-link-leader-quits-guest.txt`, `game-link-leader-quits-third.txt` | the same lobby and hand-over; in the game the second copy, the leader, quits (0xa1, its first choice): the lead goes back to the host, whose quit dialog is 0x37 before and 0xa1 after; the third copy's handicap, the host's end game, the third's leave choice and the host's B back to its lobby and out |
| `game-link-lead-two-host.txt`, `game-link-lead-two-guest.txt`, `game-link-lead-two-third.txt` | the first group with two players on the second copy (a second gamepad signs in before the join): the squad leader screen's first entry is that copy's second player; the second copy starts the game, the host quits, and the host's part goes to the one-player guest before the leader's two-player copy; each of the leader's players opens the quit dialog (0xa1) and closes it, the third copy's reads 0x37 though it hosts, and the leader ends the game |
| `game-link-two-player-host.txt`, `game-link-two-player-guest.txt` | a two-copy system link game (tags menus-f, menus-g) whose guest has two players: the host starts at 505 s and quits (0xa1); the guest takes the session over with both players and the game goes on; the second player's quit (0xa1 in its own window, the first choice) takes only that player out, the game ends by itself, and the first player's B on the post-game statistics goes back to the lobby and out |

## A guest hands the lead on, two players quit one after the other, and a second game (round 256)

Since round 256 the scripts let a guest that leads without hosting hand
the lead on from its own squad leader screen (back to the host, and on
to the other guest, which starts the game), let a copy with two players
that leads quit a game one player after the other (a guest, and a
host), and start a second game from the lobby a first one came back to
(split screen, and a system link pair). The three-copy groups run on
menus-c, menus-d and menus-e and the pairs on menus-f and menus-g, as
round 255's.

- **A leader that does not host hands the lead on.** B on the lobby of
  a copy that leads with one player of its own opens the squad leader
  screen (0xb1) whenever the session has more than two players, whether
  the copy hosts or not (`function_2511b6`; with two players in the
  session the leader's B is the leave choice 0x8b instead,
  `function_2512f8`). Its list holds the other copies' players, the
  last record first, so for the second copy (the last to join) the
  first entry is the third copy's player and the second the host's. A
  on an entry goes the host's own way (`handle_item` > `function_19a179`
  > `network_session_interface_kick_player` >
  `network_session_delegate_leader`), which for a leader that does not
  host sends the host a message with the session's id and the new
  leader's machine; the host takes it only from the member that leads,
  never from itself, and only for a machine that is a member
  (`network_session_handle_delegate_leader`), sets the leader and counts
  the membership on, so the other copies learn it with the next
  membership update. Round 256's run handed the lead on four times in
  one lobby: the host to the second copy (its own set, round 255's
  way); the second copy, by one down and A on its list's second entry,
  back to the host (a request that names the host's own machine); the
  host to the second copy again; and the second copy, by A on its first
  entry, to the third copy. Each time the `l` was at the new leader's
  record in all three copies' tables within 0.3 s of the game's read of
  the A, on each copy's own clock, and the squad leader screen closed
  back to the lobby. A copy that has given the lead away opens the
  screen again once the lead is its own again (the host's second B, the
  second copy's second B).
- **A leader made by a request starts the game.** The third copy had
  led nothing before the second request; it found the lobby's start
  entry focused, its A set the countdown's flag in all three tables
  within 0.2 s, and the three levels began within 0.2 s of each other.
  In the game the quit dialog read 0x37 on the host and on the second
  copy and 0xa1 on the third, whose pause list ended at end game.
- **The leader's B on the post-game statistics takes every copy back to
  the lobby.** B there is the way back only on the copy that leads
  (`c_postgame_statistics_screen::handle_back` > `function_19a942`,
  which asks the session manager for the lobby's mode again); every
  other copy's B opens the leave choice (0x98). When the third copy,
  the leader, pressed it with the host and the second copy still on
  their own post-game statistics, all three session managers went from
  the post-game state (4) to the pre-game one (1) and all three copies
  showed the lobby (0xe) within 0.3 s, with no press on the other two.
  Rounds 251 to 255 always had the other copies leave before that B, so
  the leader came back alone.
- **The lobby after a game.** The two entries stay the leader's. B on a
  copy that does not lead, with more players in the session than its
  own, is the leave choice (0x8b), for the host as for a guest: the
  second copy left first (its session's leaving state 4, closed 0.2 s
  later, the leave task and the games list); then the host, which did
  not lead (its host leaving state 7, then 4, closed 0.8 s after the
  A; its last record reading has the `h` on the third copy's record
  already). The third copy took the host's part in its lobby: state 8
  with its record `*hl`, hosting alone (5) 0.3 s later, no joining
  screen over the lobby; its B then left with no dialog.
- **A quit on a copy with two players takes one player out, and the
  lead stays with the copy.** The quit dialog's first choice leaves the
  session only when the copy has one player of its own in it or one
  controller signed in; otherwise it signs the asking player's profile
  out and the copy plays on (`mp_pause_game_quit_confirmed`; round 255
  saw it for the second player of a copy that hosted after a
  take-over). Round 256 took the first player out first, on a guest
  that leads and on a host. On the leading guest (three copies, four
  players) the first player's dialog read 0xa1; its first choice signed
  that slot out in the same reading (the second gamepad's slot kept its
  profile and its session user), the session's players went from four
  to three in every copy's table within 0.4 s, and the copy's other
  record kept the `l`: the lead is the machine's. No copy showed a
  joining screen and the game's ticks went on. After it the second
  player's dialog, in its own window (5.1), still read 0xa1 and the
  host's still 0x37. The second player's first choice then left the
  session (the copy had one player: its state 4, closed 0.4 s later,
  the leave task and the main menu), and the lead went to member 0 as
  round 255's leader's quit: the host's record read `*hl` in the reading
  that showed two members, and `hl` in the third copy's table at the
  same moment. From then the host's dialog read 0xa1, its pause list
  ended at end game and its B on the post-game statistics went back to
  its lobby; the third copy's list still ended at the handicap.
- **A host with two players quits the same way.** Its first player's
  first choice (0xa1) signed that slot out; the session's players went
  from three to two in the same reading, the copy hosting and leading
  on with its second player's record (`*hl`) and the game going on
  with two players (no finish countdown). The second player's dialog
  read 0xa1 in window 5.1 and the guest's 0x37 as before. The second
  player's first choice took the host's copy out (its host leaving
  state 7, then 4, closed 0.8 s after the A); the guest took the
  session over (state 8 with its record `*h`, hosting alone with `*hl`
  0.1 s later, a joining screen of 1.8 s), its player was the game's
  last, and the finish countdown came on in that reading (209 ticks,
  18.9 s to the post-game statistics).
- **After the last quit the main menu answers the second gamepad.**
  The only controller signed in is the second: its B on the main menu
  opened the sign-out dialog (0x30) for it and its B closed it, twice,
  on both copies that quit that way.
- **A second game from one lobby.** The lobby the post-game statistics'
  B opens is a fresh one, its start entry focused, with the session,
  its players, map and game type as they were: A there starts another
  game. Split screen: the first level began 11.1 s after the lobby's A
  and the second 11.4 s after the second A (the map copies were there
  both times); each game's pause screen, end game and post-game
  statistics read as the first's, and the runtime counted five levels
  in the run (the menus, a game, the menus, a game, the menus), the
  level mark made at the first game's.
  On a system link pair the host's B on the first post-game statistics
  brought both copies back to the lobby in the same moment (both
  session managers from 4 to 1, the guest with no press), its A on the
  start entry set the countdown's flag on both, and the second level
  began 11.3 s later on both copies (behind the joining screen of 2 to
  3 s that every system link level begins with). The second game's
  quit dialogs read 0xa1 on the host and 0x37 on the guest as the
  first's, the session kept its two records throughout, and the
  runtime counted five levels on each copy.

| Script | Path |
| --- | --- |
| `game-link-lead-on-host.txt`, `game-link-lead-on-guest.txt`, `game-link-lead-on-third.txt` | a three-copy system link game (tags menus-c, menus-d, menus-e): the third copy joins at 420 s and the second at 445 s; the host's B and A on the squad leader screen's first entry (480 and 505 s) hand the lead to the second copy; the second copy's B (540 s), one down and A on its own squad leader screen's second entry (565 and 566 s) ask the host to lead again; the host's B and A (600 and 625 s) hand the lead to the second copy once more; the second copy's B and A on the first entry (660 and 685 s) ask the host to make the third copy the leader, whose A on the lobby's start entry (720 s) starts the game; each copy opens its quit dialog once and closes it (0x37 on the host and the second copy, 0xa1 on the third); the third copy ends the game and its B on the post-game statistics takes all three back to the lobby; there the second copy's B gives the leave choice (0x8b), whose first choice leaves, then the host's the same, and the third copy, hosting alone then, leaves with its B |
| `game-link-leader-two-quits-host.txt`, `game-link-leader-two-quits-guest.txt`, `game-link-leader-two-quits-third.txt` | round 255's lobby with two players on the second copy, the lead handed to it and its start; in the game the second copy's first player takes the first choice of its quit dialog (0xa1), then its second player opens the dialog in its own window and closes it, opens it again and takes the first choice; the host opens and closes its dialog before the first quit, between the two and after the second; then the third copy's handicap, the host's end game, the third copy's leave choice and the host's B back to its lobby and out |
| `game-link-host-two-quits.txt`, `game-link-host-two-guest.txt` | a two-copy system link game (tags menus-f, menus-g) whose host has two players (its second gamepad signs in on the sign-in screen before the new game): the guest joins at 530 s and the host starts at 595 s; the host's first player takes the first choice of its quit dialog (0xa1), its second player opens the dialog in its own window and closes it, opens it again and takes the first choice; the guest opens and closes its dialog (0x37) before the first quit and between the two, takes the session over at the second, and its B on the post-game statistics takes it back to its lobby and out |
| `game-split-screen-again.txt` | two split screen games from one lobby: the first as `game-split-screen.txt` with only the pause screen and end game; B on the post-game statistics, A on the start entry of the lobby that opens, and in the second game the pause screen, end game, the post-game statistics' B and B out |
| `game-link-again-host.txt`, `game-link-again-guest.txt` | the same on a system link pair (tags menus-f, menus-g): the guest joins at 440 s and the host starts at 505 s; the host ends the first game and its B on the post-game statistics brings both copies back to the lobby, where its A on the start entry starts a second game with the guest still in; the guest opens and closes its quit dialog (0x37) in each game and presses nothing between them; the host ends the second game, the guest leaves through the post-game statistics' leave choice (0x98), and the host's B goes back to its lobby and out |

## A second game after a take-over, a guest who joins between two games, and a new game type (round 257)

Since round 257 the scripts start a second game in the three ways round
256 left: from the lobby of a copy that took the first game's session
over, with a guest that joined the lobby after the first game, and with
another game type picked in the lobby between the two. The three-copy
group runs on menus-c, menus-d and menus-e, the pairs on menus-f and
menus-g, as round 256's.

- **A copy that took a session over hosts the next game as any host.**
  When the host quits a three-copy game, the copy that takes its part is
  chosen by how many members it reaches, then by the fewest players on
  the copy, then by the measured score (`function_619b0`), so a third
  copy with one player goes before a second copy with two. It then hosts
  and leads (`*hl`): its pause list ends at end game, its B on the
  post-game statistics takes the copies still in back to the lobby, and
  A on that lobby's start entry starts the next game. In round 257's run
  the host quit at 915 s, the third copy hosted 2.8 s later, ended the
  first game, took the second copy back to the lobby with it, and its
  second A began the second level on all three copies in the same
  moment, 11.4 s later.
- **The first host comes back as a guest.** After its quit it is at its
  main menu, whose focus is still on system link; A there, A on the
  sign-in, and the games list shows the third copy's lobby as its second
  entry (the first is always a new game). One down and A join it. The
  session gives it the first free record (its old place, but a new
  member after the others) with no `h` and no `l`: its quit dialog in
  the second game is 0x37, and its way out of the post-game statistics
  is the leave choice (0x98).
- **A copy that keeps its place gets the level again at a take-over.**
  The second copy, neither the old host nor the new, shows the joining
  screen (0xe7) as the session passes to the third copy and its level is
  set up again from the new host's: the runtime counts one level more on
  it than on the other two. Its level mark is the first level's all the
  same, so the steps after the mark keep their count.
- **A lobby that came back from a game takes a guest.** The host's B on
  the post-game statistics opens its session again as a lobby (the
  manager's state back from 4 to 1), and it is listed and joined like a
  new game's: the guest, in the games list all through the first game,
  finds it as the second entry, and one down and A join it. In round
  257's run the guest's A came 122 s after the host's B; the host's
  table had the guest's record 2.5 s later, and the host's second A
  began the second level on both copies within 1.2 s of each other. It
  is the guest's first game of the run, so its script has one level mark
  where the host's steps cross two games; the runtime may count one
  level more on the guest just after its start (its tick count goes back
  as it takes the host's), which moves no step.
- **A guest that joins in the finish countdown is taken too.** In one
  run of the pair the guest's A came 19 s into the first game's finish
  countdown (a slow machine): it joined the game for the countdown's
  last ticks, then showed the post-game statistics with the host, and
  the host's B brought both to the lobby, where the second game started
  for both. The pair's guest waits until the host's lobby is up, so that
  it joins a lobby.
- **The game type can change between two games.** The lobby a game comes
  back to is its leader's like any other
  (`c_session_lobby_screen::handle_lobby_choice`): right and A open the
  squad settings (0x17), their second entry the game types (0xcf), a
  type its variants (0xd0), and A on a variant closes all three back to
  the lobby with the second entry focused. Left and A on the start entry
  then start a game of the new type. The new type is the session's: in
  the pair's run the host's A on the variant changed the session's
  variant from engine 2 with no teams to engine 1 with teams and team
  changes, and the guest's copy read the same in the same moment, with
  no press there; the guest's record then had the team its own copy
  asked for (without teams the host gives each player its own), and both
  copies' pause lists had change teams.
- **Change teams comes and goes with the type.** The pause list is built
  when the pause screen opens (`c_mp_pause_game_list`), with change
  teams (0xc6) as its fourth entry only when the session's variant has
  teams its players may change (`mp_pause_game_can_change_teams`). In
  the first game (engine 2, no teams) the list has five entries; after
  the change (engine 1, teams and team changes) it has six, and three
  downs and A open change teams.
- **A guest closes its pause screen before the host quits.** The
  take-over's joining screen takes down a pause screen that is open on a
  guest. The third copy of the three-quit group (round 254) closed its
  first pause screen 95 s after the level's start, 4 s after the host's
  quit at 91 s: in two runs of round 257 its B found the screen gone
  (nothing else moved). Since round 257 it opens the screen at 55 s and
  closes it at 70 s, with its later steps where they were, and test.py
  wants every guest's close 5 s before the quit at least.
- **A loaded machine: kept maps and `--slack SECONDS`.** Three things in
  a game's path take as long as the machine makes them. The first run of
  a kept cache, and every run with `--preferences reset`, copies six
  maps at the start, and the first level waits for them: 240 to 1000 s
  of the run's clock in round 257, against less than 300 s before.
  `--preferences frozen` on a cache an earlier run filled has no such
  wait; a script that times one copy's press by another copy's game (the
  guests that join late, `game-link-back-guest.txt` among them) needs it
  there. And the finish countdown is 209 game ticks at the game's own
  frame rate: 15 to 20 s of the run's clock at 6 to 12 frames a second
  (rounds 251 to 256), 37 to 60 s at 2 to 3, up to 108 s at 1 to 2
  (round 257). The earlier scripts press B on the post-game statistics
  60 to 110 s after the game's end; when that comes too early, every
  later press lands one screen off. And a system link level begins
  behind the joining screen (0xe7), 2 to 3 s before, up to 65 s at half
  a frame a second: a start pressed on it opens nothing. With `--slack
  80` the runner plays copies of the game-start scripts (under
  `build/menus/scripts/`) in which every step after a game's start comes
  80 s later, and every step at or after its first B on the post-game
  statistics 80 s more, in every copy of a group by the same amount on
  one clock (`slack_moments`: a copy that joined late counts from its
  own level), and the time limit grows by 80 s for each such moment and
  once more. The scripts themselves, their screens and their order stay
  as they are, and the table says which slack a run had.
- **Kept preferences keep the last game's type.** `--preferences frozen`
  begins every run from the file the cache's last run left, and the
  lobby opens on the game type played last there. After a script that
  changes the type, the next frozen run on that cache starts on the new
  one: in round 257 `game-split-screen-two.txt`, run on the cache
  `game-split-screen-type.txt` had left, opened on engine 1, where two
  players on one team are a team game, so the second player's leave did
  not end it. Give a frozen run a cache whose last game was of the
  default type, or reset it once.

| Script | Path |
| --- | --- |
| `game-link-rehost-host.txt`, `game-link-rehost-guest.txt`, `game-link-rehost-third.txt` | a three-copy system link game (tags menus-c, menus-d, menus-e): the third copy joins at 420 s and the second, with two players, at 445 s; the host starts at 540 s and quits (0xa1, its first choice); the third copy takes the session over, ends the game, and its B on the post-game statistics takes the second copy back to the lobby with it; the first host goes from its main menu through system link and the sign-in to the games list, and one down and A join that lobby; the third copy's A on the start entry starts a second game for all three; each copy opens its quit dialog and closes it (0xa1 on the third copy, 0x37 on the others), the second copy's second player its pause screen in its own window; the third copy ends the game; the first host leaves through the post-game statistics' leave choice (0x98), the third copy's B takes the second copy back to the lobby once more, where that copy's second player signs out and its first leaves (0x8b), and the third copy leaves alone |
| `game-link-back-host.txt`, `game-link-back-guest.txt` | a system link pair (tags menus-f, menus-g): the host starts a game alone at 640 s, ends it and goes back to its lobby; the guest, in the games list since 319 s, joins that lobby at 961 s; the host's A on the start entry starts the second game, the guest's first; the host's quit dialog (0xa1) and the guest's (0x37) are opened and closed; the guest then quits, and the game ends by itself (one player left); the host's B goes back to its lobby and out |
| `game-link-type-host.txt`, `game-link-type-guest.txt` | the same tags: a pair plays a first game of the lobby's default type; the host's B takes both copies back to the lobby, where the host alone opens the squad settings, picks the fifth game type and its first variant, and starts a second game of it; in it each copy's pause list has change teams (its fourth entry), which opens the change teams page (0xc6); the host ends the game, the guest leaves through the leave choice (0x98) and the host out of its lobby |
| `game-split-screen-type.txt` | the same on one split screen copy: a first game, the game type changed in the lobby that opens after it, a second game with change teams in its pause list |

## A player's settings, measured in a level (round 276)

Two pages of the main menu's settings hold everything a player can set: the
profiles and the game variants. (The menus have no page for the display, its
brightness or the sound's volume; the only settings about sound are the two
voice ones.) Eight paths change them, start a level, and start the program again:

| script | what it plays |
| --- | --- |
| `settings-default.txt` | a new profile as it is made, measured in a split screen game; then the third stick layout, the second button layout and the slowest look speed, set from the pause screen and measured |
| `settings-changed.txt` | every setting of a new profile given another value (the controller settings' six pages, the model, four colours and two emblems, the voice output and mask, appearing offline, the subtitles), a game, the measurement; then the fourth stick layout, the fourth button layout and the fastest look speed from the pause screen, measured again |
| `settings-kept.txt` | the program started again on the saves of the one above: the profile picked, every page opened on the value it was left with, a game, the measurement |
| `variant-every-a.txt`, `-b.txt` | a new variant of each of the seven game types and the next value for every setting its pages offer: 92 settings, the pages all types share on the first type |
| `variant-kept-a.txt`, `-b.txt` | the program started again on those saves, and a split screen game on each kept variant |
| `variant-vehicles.txt` | the seven settings of a variant that need a map with vehicles (round 277): two new variants, two games with each of them on two maps that have all seven kinds of place between them |

    python3 port/menus/set.py 'settings-*' 'variant-*'      # these and the older variant paths, in their order
    python3 port/menus/run.py settings-changed settings-kept --ready 90 --draw-frames 1s --pace 0.15

**Kept saves.** `--saves-new NAME` on a script's settings line gives its run the
two drives the game saves on in `saves/NAME` beside the tables, empty at first;
`--saves NAME` starts the program on what is there. The Windows program has its
own (`NAME-windows`). `set.py` plays the path that makes the saves first, brings
it when only the other is asked for, and deletes the saves at the end.

**A measurement** (`settings.py`) is asked for in a step's comment: before the
step that carries `{probe NAME}` the runner plays the gamepad by itself for some
twenty seconds of the game and reads what came of it. Each line of the table says
what the profile asks, what the level showed, and yes or WRONG; a WRONG makes the
path go wrong. What a setting should do is taken from the game's own code:

| setting | read by | what is measured |
| --- | --- | --- |
| look speed | `function_190c34`, two tables of ten speeds; `function_185be0` | the speeds kept for the gamepad, and the view's fastest turn across and up, between the table's speed on the map's stick curve and that at the end of its run-up |
| look inversion | `function_217c40` | the way the view goes as the stick goes up |
| stick layout | `function_217c40` | what each stick axis alone moves: ahead, aside, turn, look |
| button layout | `function_190c34` | the actions each button alone starts, of the game's sixteen |
| auto level | `function_186ab0` | whether the pitch goes back to level during a walk |
| vibration | `function_124a40` | the two motors' speeds while the weapon fires |
| model, colours, emblem | the player's record | the player's own in the level |
| voice output | `function_54fc0` | what the voice keeps for the gamepad, once it is started |
| subtitles | `function_13cbf0` | its three answers worked out again (always, by language, never); the game asks it in the campaign's scenes only |
| voice mask | `function_53810` | kept only: it is handed to the voice engine, and changes what a microphone sends |
| appearing offline | `function_190f9b` | kept only: it is read when friends are told that the player is online |

**A variant** is read three times and no gamepad is needed: `{variant begins
NAME}` as its editing screen opens, `{variant kept NAME}` as it is saved (every
setting of the pages that were played must have another value), and `{variant
plays NAME}` in the game, where the running game's variant must be the kept one,
value for value. The third also counts the vehicles, weapons and equipment in the
level and what the player carries. Where each setting is kept comes from
`function_2373be`'s table, which `test.py` holds `settings.py` to.

**The places for vehicles** are watched by `{variant places NAME}` in the game. A map
says of each place what stands there and how many seconds an empty one waits; settings
0x4c to 0x52 of a variant choose instead of it for the places of kinds 1 to 7
(`function_15a4d0` and the choosers it calls), and setting 0x4b changes the wait
(`function_15ae70`: never, half as long, twice as long). The line of each kind says what
the setting asks for and whether that is what stands there; the line `respawn` holds
every empty place's wait to the setting. The game sets a wait and takes the first second
off it at once, so a wait of 100 s is never seen above 99. A place that another game
type uses is empty and keeps the wait of 1 s the level begins with (`function_15ad30`);
it is counted and not judged.

## Four players on one sofa (round 277)

Three paths play a split screen game with a profile and a gamepad for each player:

| script | what it plays |
| --- | --- |
| `game-four-settings.txt` | four new profiles; in the game each player sets something else from its own pause screen (a look speed; a stick layout and a look speed; a button layout and the inversion; all three), and the four are measured one after another. The third gamepad comes out in the game and goes back in; the second comes out while its own pause screen is open; the third and fourth come out together; the fourth player quits and the others go on, the third measured again; after the game the fourth signs in again in the lobby with the profile it made |
| `game-four-kept.txt` | the program started again on those saves: each player picks its own profile, and the four are measured again |
| `game-three-guest.txt` | the third player is a guest, with the game's built-in profile, and has a look speed of its own; a gamepad out and in in the lobby; the guest leaves and joins again; the first player, who leads, quits, the others go on, and the second ends the game; the first comes back as a second guest |

A gamepad's list opens on the profile that gamepad used last, which the game keeps
among its preferences. The last two paths go by the rows of a list that opens on its
first one, so they begin without preferences (`--preferences reset` on their settings
line).

`{probe NAME}` measures the player whose gamepad makes the step (`pad 3 tap
start-button ... {probe own-3}`). While it plays that gamepad, no other player's view,
walk or buttons may stir: the line `the others` says so, and one that does makes the
path go wrong. What the game's code does in each case, and what both programs did:

- **Each player has settings of its own.** `function_190c34` fills one of four
  records of gamepad preferences from the profile of the player at that gamepad.
- **A gamepad that comes out** opens a dialog for its port (0x1c to 0x1f,
  `function_18f9be`), in the game, in the lobby and over that player's own pause screen, which is
  still open afterwards. A cannot close it while the gamepad of a signed-in player is out. With two out, it
  asks for the second once the first is back. The game goes on meanwhile, as in every
  multiplayer game.
- **A player who quits** leaves the others in the game, the first player too, and may
  sign in again in the lobby.
- **Two players never have one saved profile.** Each list leaves out the profiles
  others play with (`player_slot_profile_in_use`), and a gamepad's list opens on the
  one it used last. The built-in profile is not left out: any number of guests can play.

## The player's saves (round 277)

The port keeps each profile and each variant in a folder of its own on the saves' drive
(`u/XXXXXXXX/`): a file with the save's name, which makes the folder a save, the
game's file, which ends in a signature over the rest, and for a variant a picture. The
game lists every save that has a name, and takes only one whose signature is right.

| script | what it plays |
| --- | --- |
| `saves-profiles.txt` | all that is done with a profile: made with the offered name, with a name of 17 letters (a name takes 16), with a name that is taken (refused); renamed, first to no letters (refused); a setting changed; deleted; and the same with the profile the player is signed in with, which cannot be deleted |
| `saves-variants.txt` | the same with the variants of a game type |
| `saves-damaged.txt` | the program started on the saves of the first with the newest one cut in half: the game asks whether to delete it, B leaves it, the first choice deletes it, and a whole one signs in |

    python3 port/menus/set.py 'saves-*'

`--saves-harm KIND` beside `--saves NAME` gives a run a copy of the saves with the newest
one damaged (`cut`, `empty`, `zero`, `bit`, `gone`, `unnamed`), in `saves/NAME-KIND`; the
saves themselves stay as they are.

**A program that ends in the middle of a save.** `disk_test_library.c` goes into a run of
the Linux program and notes every step the program makes on the saves' drive; it can keep
the state before each step, end the program at one, or make the disk full from one on.
`saves.py` judges the states: which saves are whole, and which steps lose one.

    python3 port/menus/saves.py library             # builds the library and says how to use it
    python3 port/menus/saves.py steps KEEP LOG      # every step, and what a program ended before it leaves
    python3 port/menus/saves.py steps KEEP LOG --start PROGRAM   # and what is there once PROGRAM has begun on that
    python3 port/menus/saves.py judge build/menus/saves/files    # the saves of a folder

On the Windows program, which the library cannot go into, `saves.py watch FOLDER PID`
looks at the folder all the time and catches the states that last long enough. `saves.py`
prints a letter for each save, never its name.

What round 277 found, on both programs. The three paths go as written on each.

| the program ended at a step of | steps | that lose a save | with the fix |
| --- | --- | --- | --- |
| `saves-profiles` | 83 | 12: 5 of 17 in each of two renames, 1 of 4 in each of two edits | 0 of 105 |
| `saves-variants` | 145 | 20: 6 of 23 in each of three renames, 1 of 4 in each of two edits | 0 of 180 |

The game renames a save by making a new one, deleting the old one and only then writing
the new one's file; it edits one by writing over its file, the signature last. Making a
save and deleting one put no other at risk. The fix is port/runtime's (lane 12) and was
asked for in round 277: a save's file is written beside the old one and put in its place
when it is whole, the old save goes last, and the next program's first save call puts
right what an ended one left. Until it is in, a crash in those few milliseconds (1 to 6
seen on Windows) costs the player the save.

| case | what the player sees | the saves |
| --- | --- | --- |
| 4,096 saves, profiles and variants together, the most the game allows | the list has them all; one more opens dialog 0x4a (a profile) or 0x4b (a variant), and B goes back | whole |
| a name of 17 letters | 16 are taken | whole |
| names in letters outside English, put there by us | listed, sign in, edited, renamed; the English game shows Japanese and Cyrillic letters as boxes, and its keyboard offers none of them | whole |
| made in one language, read in another | listed and opened | whole |
| the folder is read-only | a new profile ends in dialog 0xc; a rename and an edit change nothing and say nothing (`profile_edit_end` looks at no result) | whole |
| the disk is full at the start | start opens dialog 0x20; its first choice asks for the console's dashboard, which the port has not, so the program ends; the second signs in without room | whole |
| the disk fills up between a rename's delete and its write | nothing, until the save is picked: dialog 0x77 | **the renamed one is lost** (with the fix it is back at the next start) |
| a file cut in half, emptied, all zeros, or with one wrong bit | listed; picking it opens dialog 0x77 (a profile) or 0x79 (a variant): B leaves it, the first choice deletes it | the others whole |
| the file gone, the name left | not in the sign-in list | the others whole |

A profile made in the settings, or edited there, becomes that gamepad's own: the menu is
made anew by the function a new profile uses (`get_load_proc`). The game then refuses to
delete it (dialog 0x57). A rename alone does not do that. The menus have no copy.

## The screens no path opens

The source gives 77 screen ids a name; the scripts name 51 of them (test.py
holds the list below to that). Of the rest:

- 0x5 is the empty screen behind every menu, open the whole time; 0xb6, 0xcc
  and 0xe7 come and go by themselves (a task, the games list's search, the
  joining screen) and are in the tables' screens in order;
- the campaign's, which are lane 3's: 0xb, 0xc, 0x12, 0xd1, 0xda, and 0xee, a
  saved campaign game being read;
- the ones that need a user signed in to the online service, which the port
  answers as unreachable: 0x15, 0x1b, 0x1f, 0x22, 0x24, 0xba, 0xc0, 0xd2, 0xd3,
  0xd7, 0xd8, 0xd9, 0xe6, 0xec;
- two that nothing in this build opens: 0xcb, the legal notice (its flag,
  `g_54d598.value08`, is only ever cleared), and 0x11, the maps from the
  second kind of variant list (`function_2b1bc9` has no caller).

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
  test.py asks for 6 s at least and 4 s up before the next press. 8 s is
  not enough for every frame: round 272, with about 100 programs waiting
  for 32 processors, had a menu frame of 11.3 s, and a start held 8 s was
  never read. The runner says so (`not read`), and the path is played
  again.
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
  lists the screens it read and the session manager's readings. A game whose
  screens it cannot read for 20 s is stopped too (round 271): it would run
  with nothing guarding it. `--no-guard` turns it off.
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

## What round 277 reached

- **All 98 older paths have now gone on the joined Windows program**: the ten split
  screen paths round 276 left went as written on their first run.
- **Four players on one sofa** ("Four players on one sofa" has the paths and what the
  game's code does): two, three and four players with a profile and a gamepad each, on
  both programs. Each player's settings held for that player only, before and after a
  restart; gamepads came out and went back in in the lobby, in a game and over a pause
  screen; players quit, the leader too, and the others played on.
- **The seven vehicle settings.** Each was given two other values and played on two
  maps that have places of all seven kinds between them, on both programs: what stands
  at every place was what the setting names, or nothing where it asks for that, and an
  empty place waited twice as long or for ever as setting 0x4b asks. Half as long was
  not played. A place that another game type uses stays empty whatever is asked.
- **The player's saves** ("The player's saves" has the table): of all that was tried, one
  thing loses a save that was there before, a program that ends in the middle of a
  rename or an edit. The game makes a new save, deletes the old one and only then writes
  the new one's file, and it writes an edited file over the old one. On Linux
  a disk that fills up just then has the same effect. A fix for port/runtime is ready
  and was handed to lane 12; with it none of 285 steps loses one.
- **From a press to its picture**, the same three paths as in round 276, each run alone:
  84 presses on each program, median 1.44 s on Linux and 0.85 s on Windows, the longest
  7.24 and 6.62 s (a dialog that closes to the main menu, and B from the settings to
  it). The machine's load was 53 to 100, so these too are a busy machine's times.
- **The runner's own additions:** any gamepad's player measured, the places for vehicles,
  a damaged copy of kept saves, the disk library and `saves.py`.

## What round 276 reached

- **A player's settings do what they say, on both programs.** Every setting a
  profile has and every one of the 92 a game variant's pages offer was given
  another value, looked at in a level, and looked at again after the program was
  closed and started again ("A player's settings, measured in a level" has the
  paths, the measurements and the game's own functions).
  All seven paths go as written on both programs, with no setting that does nothing:
  - the view's fastest turn was 2.46 to 2.54 times the look speed's own step, and the
    map lets it grow to 2.5 times; all four stick and all four button layouts, the
    inversion, the auto level and the vibration did what they say;
  - a level played on a variant whose shared pages were all changed had 1 weapon and
    1 piece of equipment in place of 21 and 20, and the player began with no
    grenades and no shield in place of 2 and a full one;
  - three settings are kept and show nothing in a split screen level, by the game's
    own design: the voice mask (a microphone's), appearing offline (what friends are
    told) and the subtitles (asked for in the campaign's scenes).
- **Variants with one name.** A variant saved without a name of its own gets the
  default one, the same for every type. The game remembers the last variant by its
  name and takes the first that has it (`function_212c20`), so with several of them
  the game types' list opens on the first one's type, whichever was played last. The
  variant that is picked is the one that plays.
- **The view goes by real seconds, the game by its ticks.** In a split screen game a
  slow frame runs two ticks at most (`function_146660`), but the view turns by the
  frame's whole time (`function_12b450`'s loop), so a turn measured by ticks on a busy
  machine looks up to 1.8 times too fast. The measurement counts seconds.
- **The other 42 system-link paths on the joined Windows program**, with every port
  lane's newest work in one tree: all 42 went as written, and nothing was found that
  breaks only there. With round 275's, 88 of the 98 older paths have now gone on it;
  the ten left are split screen games of one copy, which went on Windows before the
  lanes were joined. One path needed its second run, by the runner's own fault: the
  second player's start came while the first player's dialog was still closing, and
  the dialog took it. A start in a game now waits until no screen is left.
- **The runner's own additions:** saves kept from one path to the next, a
  measurement asked for in a step's comment, the ids a screen gives itself in
  another window (the pause screen's stick and button layouts, 0xeb and 0xea,
  which no path had opened), and, on a run that draws every frame, each press's
  time to the first picture that shows its answer.
- **From a press to its picture**, with every frame drawn by the software driver at
  the start file's size (640 x 480), each run alone:

  | path | Linux: presses, median, longest | load | Windows: the same | load |
  | --- | --- | --- | --- | --- |
  | `controller-pages` | 31, 1.26 s, 2.47 s | 95 to 113 | 31, 0.89 s, 1.80 s | 113 to 88 |
  | `profile-pages` | 23, 1.28 s, 2.66 s | 88 to 89 | 23, 0.93 s, 1.62 s | 89 to 83 |
  | `lobby-settings` | 30, 0.98 s, 3.11 s | 83 to 70 | 30, 0.66 s, 3.39 s | 70 to 90 |

  The slowest on Linux: a dialog that closes to the main menu (3.11 s), the voice
  mask's page (2.66 s) and the saved variants' list back to the lobby (2.64 s). On
  Windows: the same dialog (3.39 s), the title screen's start (1.80 s) and the look
  inversion's page (1.72 s). All wait for drawing: the picture in the making has to
  end, and a whole new one is drawn. A page that closes also plays its closing
  animation first. With one picture drawn a second (922 presses on each program) the
  game reads a press after 0.02 to 0.03 s and answers at once, or after 0.5 s for a
  page that closes. Frames right after a change were no slower than others on Linux,
  so nothing is being loaded. The machine had 32 processor threads and was never
  idle: these are times of a busy machine.

## What round 275 reached

- **On Windows, the other 45 paths:** 39 of system-link games and six of games
  on one copy. All 45 went as written, 43 of them on their first run, in 78
  minutes at three copies. With round 274's 53, every one of the 98 paths has now
  gone as written on the port's Windows program too. The table of round 274 below
  has their seconds.
- **The group that needed a second run** is `game-link-host-ends` with
  `game-link-guest-stays`. The guest's program drew five frames in 26 seconds
  while its level began, so the host's session counted it as gone and both games
  ended before the scripts' last press. At the longer pace both were good. Most
  likely that is the busy machine: in the next group the Windows copies' main
  threads waited for a processor for up to three quarters of the time around the
  level's start. A Windows run stands still for longer than a Linux one (its
  longest time without a new frame was 3.5 s in the median of 89 runs, against
  0.5 s in 99 Linux ones, counted by two harnesses), so on a full machine a
  system-link game is the first to suffer.
- **A fault of the runner's, put right:** a tap that the runner knows only by the
  runtime's release was held to the reading of the moment it was noted at, which
  can already show the row the tap led to. It is held to the row from before the
  runner made it now (no more than half a second before the runtime's own second
  for it). Of the 7,843 presses in the round's tables 42 are known only that way,
  and two of them had been called wrong for it: `player-pages`, line 39, on Linux
  and `join-guest-four`, line 63, on Windows. The game had taken both as written.
- **The port lanes' work together:** the newest rounds of eleven port lanes were
  joined in a scratch copy, and the set was played on that copy's programs.
  All 98 paths went as written on Linux. Four runs were wrong the first time, all
  through this folder: `player-pages`, by the fault above, and the three copies of
  `game-link-rehost`, by the menu's row below.
  On Windows its menus and lobbies were played, 43 paths, and all went as written;
  one pair needed its second run (`join-guest-four`, by the fault above).
- **The main menu remembers.** On the joined tree the first group of games went
  wrong: the main menu opened on its third row where the scripts say the first.
  Lane 5's round 350 has the game keep the choice made last with its preferences,
  as retail does, and the set gives every other game the preferences of the path
  that filled the cache, whose choice was the split screen. The runner now brings
  the focus to the script's row first ("Presses that wait for their screen and
  row"); it did so in all 54 of those paths.

## What round 274 reached

Round 273 left a set of 98 good paths, and playing it took a list of groups, tags
and options that only that round's notes held. It is one command now
("The whole set"), and the same command plays it on the port's Windows program
("On the Windows program").

- **On Linux:** all 98 paths went as written, 92 of them on their first run,
  in 124 minutes at three copies. The six others are two system-link groups and
  `game-team-four`, each good on its second run. All three had met the runner's
  own faults at the new, shorter paces: a start in the game that came before a
  second game's level or behind the joining screen ("Presses that wait for their
  screen and row"), and the read of one of two presses 0.7 s apart taken for the
  other's. All are put right.
- **On Windows:** 53 of the 98 paths were played, and all 53 went as written, 52
  of them on their first run: every path of the parts `menus` and `lobbies`, five
  games on one copy and two system-link games, `game-link-host` and the three
  copies of `game-link-rehost`. The other 45, 39 of them system-link games, have
  not been played there yet.
- **No path went as written on Linux and not on Windows.** One step did not on
  its first run there: `variant-types-b`, line 73, the tap down on the variant
  editing screen (0xb2) from its third entry to its fourth. The game had taken it
  as written. The runner's poll had missed the one frame's count of the tap, and
  the harness's report gave the tap the second at which it read the runtime's
  line, 0.16 s late; the row had moved by then, so the press was held to the row
  it led to. The tables take the runtime's own seconds since then. That changed no
  other verdict in the first 15 tables, and the screen shown as "before" a press
  is the right one for all but one of their 433 presses (it was the wrong one for
  168).
- **Pictures:** 49 screens, all that the scripts name, in 442 pairs of the
  same press on both programs. No text, list row or button line is missing or cut
  off on either program, and the two draw every screen alike. What differs is what the game draws by lot or
  moves: a new player's name, colours and emblem (0xe, 0x1e, 0x2f, 0x31, 0x32,
  0x34, 0xc1, 0xe9), the title screen's blinking line (0x9), prompts that dim and
  brighten (0x1e), and the backdrop where it crosses a row (0xd, 0xdd). One
  picture (0x6) had been kept while its screen was still sliding in; a press with
  `--pictures` waits for one more picture now.
- **The machine's part:** its load was 19 to 125, and it was restarted in the
  middle of the round. Its termination request ended the Windows set that was
  going as Ctrl+C does, and `--resume` went on with it.

A path that plays in several groups (`join-host-waits`) has a figure for each.
The seconds are the whole run's, with its link on Linux and the reading of its
frames at the end; the copies of one game share them.

| Path | Linux: as written | Seconds | Windows: as written | Seconds |
| --- | --- | --- | --- | --- |
| `controller-pages` | yes | 126 | yes | 124 |
| `game-link-again-guest` | yes | 273 | yes | 243 |
| `game-link-again-host` | yes | 273 | yes | 243 |
| `game-link-back-guest` | yes | 281 | yes | 314 |
| `game-link-back-host` | yes | 281 | yes | 314 |
| `game-link-guest` | yes | 210 | yes | 208 |
| `game-link-guest-stays` | yes | 236 | yes, run 2 | 271 |
| `game-link-guest-takes-over` | yes | 186 | yes | 181 |
| `game-link-host` | yes | 210 | yes | 208 |
| `game-link-host-ends` | yes | 236 | yes, run 2 | 271 |
| `game-link-host-quits` | yes | 186 | yes | 181 |
| `game-link-host-two-guest` | yes, run 2 | 325 | yes | 238 |
| `game-link-host-two-quits` | yes, run 2 | 325 | yes | 238 |
| `game-link-late-guest` | yes | 253 | yes | 238 |
| `game-link-late-host` | yes | 253 | yes | 238 |
| `game-link-lead-guest` | yes | 237 | yes | 239 |
| `game-link-lead-host` | yes | 237 | yes | 239 |
| `game-link-lead-on-guest` | yes | 232 | yes | 236 |
| `game-link-lead-on-host` | yes | 232 | yes | 236 |
| `game-link-lead-on-third` | yes | 232 | yes | 236 |
| `game-link-lead-third` | yes | 237 | yes | 239 |
| `game-link-lead-two-guest` | yes | 232 | yes | 241 |
| `game-link-lead-two-host` | yes | 232 | yes | 241 |
| `game-link-lead-two-third` | yes | 232 | yes | 241 |
| `game-link-leader-quits-guest` | yes | 232 | yes | 224 |
| `game-link-leader-quits-host` | yes | 232 | yes | 224 |
| `game-link-leader-quits-third` | yes | 232 | yes | 224 |
| `game-link-leader-two-quits-guest` | yes | 238 | yes | 275 |
| `game-link-leader-two-quits-host` | yes | 238 | yes | 275 |
| `game-link-leader-two-quits-third` | yes | 238 | yes | 275 |
| `game-link-rehost-guest` | yes, run 2 | 436 | yes | 300 |
| `game-link-rehost-host` | yes, run 2 | 436 | yes | 300 |
| `game-link-rehost-third` | yes, run 2 | 436 | yes | 300 |
| `game-link-team-guest` | yes | 240 | yes | 336 |
| `game-link-team-host` | yes | 240 | yes | 336 |
| `game-link-three-guest` | yes | 231 | yes | 254 |
| `game-link-three-host` | yes | 231 | yes | 254 |
| `game-link-three-quit-guest` | yes | 243 | yes | 273 |
| `game-link-three-quit-host` | yes | 243 | yes | 273 |
| `game-link-three-quit-third` | yes | 243 | yes | 273 |
| `game-link-three-third` | yes | 231 | yes | 254 |
| `game-link-two-player-guest` | yes | 266 | yes | 220 |
| `game-link-two-player-host` | yes | 266 | yes | 220 |
| `game-link-type-guest` | yes | 279 | yes | 281 |
| `game-link-type-host` | yes | 279 | yes | 281 |
| `game-split-screen` | yes | 187 | yes | 182 |
| `game-split-screen-again` | yes | 263 | yes | 183 |
| `game-split-screen-statistics` | yes | 168 | yes | 175 |
| `game-split-screen-two` | yes | 193 | yes | 165 |
| `game-split-screen-type` | yes | 230 | yes | 229 |
| `game-split-screen-unplug` | yes | 195 | yes | 250 |
| `game-team-four` | yes, run 2 | 419 | yes | 266 |
| `game-team-same-side` | yes | 233 | yes | 254 |
| `game-team-split` | yes | 264 | yes | 265 |
| `game-team-two` | yes | 229 | yes | 216 |
| `game-variant-edited` | yes | 258 | yes | 238 |
| `gamepad-unplug` | yes | 92 | yes | 78 |
| `join-guest` | yes | 166 | yes | 134 |
| `join-guest-four` | yes | 172 | yes | 171 |
| `join-guest-join-in` | yes | 199 | yes | 168 |
| `join-guest-pick-saved` | yes | 200 | yes | 169 |
| `join-guest-stays` | yes | 136 | yes | 123 |
| `join-guest-third` | yes | 237 | yes | 197 |
| `join-guest-two` | yes | 237 | yes | 197 |
| `join-host` | yes | 166 | yes | 134 |
| `join-host-leaves` | yes | 136 | yes | 123 |
| `join-host-squad` | yes | 237 | yes | 197 |
| `join-host-waits` | yes / yes / yes | 172 / 199 / 200 | yes / yes / yes | 171 / 168 / 169 |
| `lobby-hand-over` | yes | 89 | yes | 74 |
| `lobby-join-in` | yes | 92 | yes | 79 |
| `lobby-pick-saved` | yes | 98 | yes | 87 |
| `lobby-settings` | yes | 126 | yes | 103 |
| `lobby-type-options` | yes | 124 | yes | 98 |
| `online` | yes | 68 | yes | 62 |
| `online-native` | yes | 70 | yes | 61 |
| `online-settings` | yes | 45 | yes | 36 |
| `player-pages` | yes | 139 | yes | 136 |
| `player-two-pages` | yes | 141 | yes | 139 |
| `profile-delete-signed-in` | yes | 76 | yes | 64 |
| `profile-edit` | yes | 105 | yes | 98 |
| `profile-pages` | yes | 110 | yes | 89 |
| `profile-pick` | yes | 70 | yes | 59 |
| `profiles` | yes | 95 | yes | 82 |
| `settings` | yes | 72 | yes | 62 |
| `split-screen` | yes | 74 | yes | 64 |
| `split-screen-four` | yes | 121 | yes | 106 |
| `split-screen-pick` | yes | 101 | yes | 91 |
| `split-screen-two` | yes | 92 | yes | 75 |
| `split-screen-unplug-two` | yes | 96 | yes | 93 |
| `system-link` | yes | 66 | yes | 60 |
| `system-link-lobby` | yes | 120 | yes | 96 |
| `system-link-native` | yes | 85 | yes | 73 |
| `system-link-options` | yes | 127 | yes | 110 |
| `system-link-type-options` | yes | 132 | yes | 135 |
| `variant-options` | yes | 146 | yes | 126 |
| `variant-types-a` | yes | 186 | yes | 164 |
| `variant-types-b` | yes | 206 | yes, run 2 | 408 |
| `variants` | yes | 96 | yes | 81 |

## What round 273 reached

Round 272 left 55 paths that had not been played since the runner began to judge
a whole path, and one, `join-guest-four`, that had failed twice. This round
played all 56, and nine more that were their partners or had rows to confirm,
and all 65 went as written in their last run: 52 on the first run, 11 on the
second and two on the third. Nine of those 13 had a run go wrong (below); the
other four are the partners that had to play again with them. With the 42 that
round 272 saw go right, all 98 scripts have now been judged as whole paths and
went as written. To get there the runner got three things that let a path keep
its own pace on a machine full of other work: most frames undrawn, a shorter
pace, and presses that wait for their screen and row (the two sections of those
names). At most three copies ran at a time; the machine's load was 29 to 165.

| Path | Pace | Seconds | On the screen named | On the row named | Taps moved once | As written | Frames a second | Slowest frame | Steps that waited | Load |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `game-link-again-guest` | 0.25 | 309 | 21 of 21 | 19 of 19 | 4 of 4 | yes, run 2 | 39 | 3.0 s | 4, 8 s, longest 7 s | 48 to 57 |
| `game-link-again-host` | 0.25 | 309 | 28 of 28 | 12 of 12 | 6 of 6 | yes, run 2 | 40 | 4.1 s | 6, 9 s, longest 7 s | 48 to 57 |
| `game-link-back-guest` | 0.25 | 393 | 19 of 19 | 12 of 12 | 4 of 4 | yes | 44 | 2.9 s | 3, 8 s, longest 7 s | 44 to 50 |
| `game-link-back-host` | 0.25 | 393 | 24 of 24 | 10 of 10 | 4 of 4 | yes | 44 | 3.3 s | 3, 8 s, longest 7 s | 44 to 50 |
| `game-link-guest-stays` | 0.3 | 389 | 14 of 14 | 7 of 7 | 4 of 4 | yes | 22 | 9.9 s | - | 77 to 80 |
| `game-link-guest-takes-over` | 0.25 | 229 | 17 of 17 | 8 of 8 | 3 of 3 | yes, run 2 | 40 | 3.4 s | 2, 8 s, longest 8 s | 38 to 57 |
| `game-link-guest` | 0.4 | 725 | 17 of 17 | 7 of 7 | 5 of 5 | yes | 27 | 6.3 s | - | 29 to 81 |
| `game-link-host-ends` | 0.3 | 389 | 21 of 21 | 9 of 9 | 4 of 4 | yes | 26 | 12.4 s | - | 77 to 80 |
| `game-link-host-quits` | 0.25 | 229 | 17 of 17 | 16 of 16 | 3 of 3 | yes, run 2 | 35 | 2.1 s | 2, 8 s, longest 8 s | 38 to 57 |
| `game-link-host-two-guest` | 0.25 | 302 | 20 of 20 | 10 of 10 | 3 of 3 | yes | 37 | 4.7 s | 2, 8 s, longest 7 s | 58 to 93 |
| `game-link-host-two-quits` | 0.25 | 301 | 26 of 26 | 14 of 14 | 4 of 4 | yes | 37 | 3.6 s | 3, 8 s, longest 7 s | 58 to 93 |
| `game-link-host` | 0.4 | 725 | 21 of 21 | 7 of 7 | 3 of 3 | yes | 32 | 3.9 s | - | 29 to 81 |
| `game-link-late-guest` | 0.25 | 314 | 21 of 21 | 10 of 10 | 5 of 5 | yes, run 2 | 42 | 2.4 s | 3, 0 s, longest 0 s | 36 to 42 |
| `game-link-late-host` | 0.25 | 313 | 22 of 22 | 20 of 20 | 4 of 4 | yes, run 2 | 38 | 2.5 s | 3, 8 s, longest 7 s | 36 to 42 |
| `game-link-lead-guest` | 0.25 | 304 | 25 of 25 | 12 of 12 | 5 of 5 | yes | 40 | 2.3 s | 4, 8 s, longest 7 s | 46 to 87 |
| `game-link-lead-host` | 0.25 | 304 | 20 of 20 | 11 of 11 | 3 of 3 | yes | 36 | 2.3 s | 2, 7 s, longest 7 s | 46 to 87 |
| `game-link-lead-on-guest` | 0.25 | 350 | 24 of 24 | 11 of 11 | 5 of 5 | yes | 29 | 10.8 s | 7, 20 s, longest 8 s | 129 to 165 |
| `game-link-lead-on-host` | 0.25 | 351 | 22 of 22 | 10 of 10 | 3 of 3 | yes | 31 | 9.7 s | 4, 20 s, longest 9 s | 129 to 165 |
| `game-link-lead-on-third` | 0.25 | 350 | 23 of 23 | 11 of 11 | 5 of 5 | yes | 44 | 2.4 s | 4, 8 s, longest 8 s | 129 to 165 |
| `game-link-lead-third` | 0.25 | 304 | 24 of 24 | 11 of 11 | 6 of 6 | yes | 39 | 1.6 s | 6, 14 s, longest 7 s | 46 to 87 |
| `game-link-lead-two-guest` | 0.25 | 325 | 32 of 32 | 14 of 14 | 5 of 5 | yes | 37 | 3.7 s | 4, 8 s, longest 7 s | 42 to 129 |
| `game-link-lead-two-host` | 0.25 | 324 | 20 of 20 | 11 of 11 | 3 of 3 | yes | 33 | 2.8 s | 2, 8 s, longest 7 s | 42 to 129 |
| `game-link-lead-two-third` | 0.25 | 324 | 26 of 26 | 12 of 12 | 6 of 6 | yes | 35 | 4.0 s | 7, 11 s, longest 8 s | 42 to 129 |
| `game-link-leader-quits-guest` | 0.25 | 293 | 18 of 18 | 11 of 11 | 4 of 4 | yes | 35 | 2.3 s | 3, 8 s, longest 7 s | 42 to 87 |
| `game-link-leader-quits-host` | 0.25 | 294 | 25 of 25 | 11 of 11 | 4 of 4 | yes | 40 | 2.9 s | 3, 8 s, longest 7 s | 42 to 87 |
| `game-link-leader-quits-third` | 0.25 | 294 | 24 of 24 | 11 of 11 | 6 of 6 | yes | 38 | 1.5 s | 6, 14 s, longest 7 s | 42 to 87 |
| `game-link-leader-two-quits-guest` | 0.25 | 336 | 27 of 27 | 15 of 15 | 5 of 5 | yes | 34 | 2.9 s | 4, 8 s, longest 7 s | 40 to 165 |
| `game-link-leader-two-quits-host` | 0.25 | 336 | 27 of 27 | 12 of 12 | 4 of 4 | yes | 39 | 2.3 s | 3, 8 s, longest 7 s | 40 to 165 |
| `game-link-leader-two-quits-third` | 0.25 | 336 | 24 of 24 | 11 of 11 | 6 of 6 | yes | 37 | 1.3 s | 6, 10 s, longest 7 s | 40 to 165 |
| `game-link-rehost-guest` | 0.25 | 411 | 25 of 25 | 12 of 12 | 4 of 4 | yes | 42 | 5.4 s | 3, 8 s, longest 8 s | 40 to 48 |
| `game-link-rehost-host` | 0.25 | 411 | 26 of 26 | 15 of 15 | 5 of 5 | yes | 41 | 4.2 s | 5, 9 s, longest 7 s | 40 to 48 |
| `game-link-rehost-third` | 0.25 | 411 | 28 of 28 | 13 of 13 | 7 of 7 | yes | 43 | 2.2 s | 7, 9 s, longest 7 s | 40 to 48 |
| `game-link-team-guest` | 0.25 | 302 | 21 of 21 | 9 of 9 | 8 of 8 | yes, run 3 | 39 | 4.8 s | 4, 0 s, longest 0 s | 38 to 48 |
| `game-link-team-host` | 0.25 | 302 | 32 of 32 | 30 of 30 | 11 of 11 | yes, run 3 | 38 | 7.3 s | 3, 10 s, longest 8 s | 38 to 48 |
| `game-link-three-guest` | 0.25 | 324 | 21 of 21 | 9 of 9 | 8 of 8 | yes | 37 | 2.8 s | 4, 8 s, longest 7 s | 38 to 48 |
| `game-link-three-host` | 0.25 | 324 | 27 of 27 | 9 of 9 | 8 of 8 | yes | 41 | 3.0 s | 1, 7 s, longest 7 s | 38 to 48 |
| `game-link-three-quit-guest` | 0.25 | 306 | 23 of 23 | 10 of 10 | 6 of 6 | yes | 38 | 2.3 s | 6, 15 s, longest 7 s | 46 to 48 |
| `game-link-three-quit-host` | 0.25 | 306 | 17 of 17 | 10 of 10 | 3 of 3 | yes | 34 | 2.2 s | 2, 8 s, longest 7 s | 46 to 48 |
| `game-link-three-quit-third` | 0.25 | 306 | 21 of 21 | 10 of 10 | 5 of 5 | yes | 41 | 1.2 s | 4, 8 s, longest 7 s | 46 to 48 |
| `game-link-three-third` | 0.25 | 323 | 21 of 21 | 9 of 9 | 8 of 8 | yes | 37 | 3.4 s | 5, 8 s, longest 7 s | 38 to 48 |
| `game-link-two-player-guest` | 0.3 | 318 | 24 of 24 | 11 of 11 | 4 of 4 | yes | 42 | 3.4 s | 1, 7 s, longest 7 s | 72 to 86 |
| `game-link-two-player-host` | 0.3 | 318 | 17 of 17 | 10 of 10 | 3 of 3 | yes | 28 | 4.4 s | 1, 7 s, longest 7 s | 72 to 86 |
| `game-link-type-guest` | 0.25 | 375 | 23 of 23 | 10 of 10 | 7 of 7 | yes | 43 | 2.7 s | 4, 8 s, longest 8 s | 42 to 44 |
| `game-link-type-host` | 0.25 | 375 | 42 of 42 | 13 of 13 | 15 of 15 | yes | 44 | 2.3 s | 6, 8 s, longest 7 s | 42 to 44 |
| `game-split-screen-again` | 1 | 1010 | 25 of 25 | 9 of 9 | 6 of 6 | yes | 37 | 7.5 s | - | 29 to 60 |
| `game-split-screen-statistics` | 0.25 | 187 | 21 of 21 | 7 of 7 | 5 of 5 | yes | 37 | 0.6 s | 3, 8 s, longest 7 s | 47 to 55 |
| `game-split-screen-type` | 0.25 | 292 | 39 of 39 | 11 of 11 | 15 of 15 | yes | 40 | 2.5 s | 6, 8 s, longest 7 s | 44 to 56 |
| `game-split-screen-unplug` | 0.3 | 345 | 19 of 19 | 7 of 7 | 4 of 4 | yes | 30 | 2.5 s | - | 29 to 49 |
| `game-split-screen` | 0.25 | 212 | 28 of 28 | 8 of 8 | 8 of 8 | yes | 34 | 0.6 s | 5, 8 s, longest 7 s | 44 to 55 |
| `game-team-four` | 0.25 | 435 | 60 of 60 | 14 of 14 | 21 of 21 | yes, run 2 | 24 | 16.4 s | 9, 59 s, longest 48 s | 57 to 96 |
| `game-team-same-side` | 0.25 | 263 | 34 of 34 | 31 of 31 | 11 of 11 | yes, run 2 | 39 | 4.1 s | 4, 8 s, longest 7 s | 44 to 57 |
| `game-team-split` | 0.25 | 303 | 50 of 50 | 13 of 13 | 22 of 22 | yes, run 2 | 41 | 2.8 s | 8, 8 s, longest 7 s | 43 to 44 |
| `game-team-two` | 0.3 | 350 | 42 of 42 | 10 of 10 | 16 of 16 | yes, run 2 | 31 | 6.9 s | 3, 7 s, longest 7 s | 73 to 84 |
| `game-variant-edited` | 0.25 | 328 | 53 of 53 | 17 of 17 | 21 of 21 | yes | 44 | 4.4 s | 4, 8 s, longest 7 s | 56 to 78 |
| `join-guest-four` | 1 | 940 | 33 of 33 | 14 of 14 | 5 of 5 | yes | 45 | 1.4 s | - | 32 to 60 |
| `join-guest-stays` | 0.25 | 178 | 10 of 10 | 5 of 5 | 3 of 3 | yes | 45 | 0.2 s | 1, 0 s, longest 0 s | 36 to 38 |
| `join-guest-third` | 0.25 | 267 | 17 of 17 | 10 of 10 | 4 of 4 | yes | 42 | 1.8 s | 1, 0 s, longest 0 s | 57 to 96 |
| `join-guest-two` | 0.25 | 273 | 20 of 20 | 9 of 9 | 3 of 3 | yes | 41 | 2.0 s | 1, 0 s, longest 0 s | 57 to 96 |
| `join-host-leaves` | 0.25 | 178 | 16 of 16 | 9 of 9 | 3 of 3 | yes | 42 | 0.2 s | 0, 0 s, longest 0 s | 36 to 38 |
| `join-host-squad` | 0.25 | 273 | 20 of 20 | 9 of 9 | 3 of 3 | yes | 38 | 0.8 s | 0, 0 s, longest 0 s | 57 to 96 |
| `join-host-waits` | 1 | 980 | 14 of 14 | 12 of 12 | 2 of 2 | yes | 47 | 0.7 s | - | 32 to 60 |
| `lobby-settings` | 0.25 | 204 | 30 of 30 | 14 of 14 | 10 of 10 | yes | 45 | 0.2 s | 0, 0 s, longest 0 s | 43 to 43 |
| `online` | 0.25 | 92 | 10 of 10 | 7 of 7 | 3 of 3 | yes | 29 | 0.0 s | 0, 0 s, longest 0 s | 47 to 47 |
| `profile-edit` | 0.25 | 167 | 22 of 22 | 12 of 12 | 4 of 4 | yes, run 2 | 41 | 0.9 s | 0, 0 s, longest 0 s | 57 to 57 |
| `settings` | 0.3 | 126 | 12 of 12 | 4 of 4 | 3 of 3 | yes | 31 | 1.4 s | 0, 0 s, longest 0 s | 73 to 77 |

The paths were played at `--draw-frames 1s --preferences frozen` and, where the
"Steps that waited" column has numbers, with `--ready 90`; one row is the path's
last run ("run 2": its second this round). The waits of about 7 s are the
level's start, which comes 10 s after the A whatever the pace.

- **A game at its own pace.** With one frame a second drawn a copy presented 22
  to 47 frames a second; round 272's copies presented about one. The map copies
  a new cache needs took 48 s of a run instead of most of an hour, and a level
  began 10.6 s after the lobby's A on that cache (1,300 s in round 272).
- **One cache filled, then copied.** The first game start filled one kept cache
  (`menus-game`); each other tag's cache was a copy of its folder, and every run
  began with `--preferences frozen`, so no other run copied a map.
- **What a loaded machine still does** is stand still: gaps of 2 to 16 s in 49
  of the 65 runs (load 29 to 165). Of the runs without `--ready` three went
  wrong by one. `game-link-guest-takes-over`'s A on the profile choice fell into
  a gap and was never read; every later press came one screen early and one of
  them opened a campaign screen, where the guard stopped the run.
  `game-team-two` and `game-team-split` left black pictures, because the first
  press in the level came before the level had shown anything. All three went as
  written with `--ready`: the machine's fault, not the port's.
- **A dialog takes no press while it opens.** In `game-link-team-guest`'s second
  run the quit dialog came up, the game stood still for 3 s, and the d-pad tap
  was read two frames after the dialog had come: the focus stayed, and the A
  after it chose "no". Of a screen that is up, the seconds say nothing on such a
  machine; `--ready` counts the game's own ticks since it came, and the third
  run went as written.
- **A fault of the runner: the row from before a move.** An A that the game
  reads a frame or two after a d-pad move was held to the row read up to 0.1 s
  earlier, so `game-team-two` and `game-team-same-side` were called wrong on a
  dialog that had taken the press as written. The row is now read with every
  look for a second after a d-pad press.
- **A fault of the runner: a picture not its own.** The picture rule judged an
  older picture, and did not say so, when the next press came before a new one
  was kept. The table's "pictures:" line counts those now.
- **Black pictures are the game's own, and short.** Every run has some: one to
  six kept pictures after a level begins (the main menu's level after a game
  too), and one after a change of team, about 2 s after the A, while the player
  comes back (`game-link-team-guest`). The picture 3 s later was lit each time.
  `game-team-four`, `game-link-late-guest`, `game-link-again-host` and
  `game-link-team-guest` were called wrong for one once, on the first form of
  `--ready`, which did not look at the picture. At the scripts' own pace the
  next press comes long after; at a shorter one it can come first, so a step
  waits for a lit one (`--ready`).
- **Two rows worked out wrong.** `profile-edit` named the first of the edit
  menu's six rows after B back from its second page, but the menu keeps its
  focus, so the move goes from the second to the third, which is the page the
  script names next. The presses were right and the comments were not; the
  game's rows are in them now.
- **No row is left unseen.** Round 272 left 657 rows that a script named and no
  run had read, and `join-guest-four` had 14 more in a path that failed. All 671
  have now been read as named in a run of their own path, two of them after the
  correction above. The rows the runs read at the other presses are written into
  the scripts' comments, so the scripts name 2,191 rows now (1,406 before).

## What round 272 reached

Round 271 left 90 paths that had not been played since the runner began to
judge a whole path. This round played 35 of them, and gave the runner
the row in focus and the rows of its list to judge ("How the runner reads
the game", the last reading; "[0x6 4/5]" in a step's bracket). At most three
copies ran at a time, on a machine busy with other work the whole round.

| Path | Seconds | On the screen named | On the row named | Taps moved once | As written | Median / slowest frame | Machine's load |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `controller-pages` | 840 | 31 of 31 | 31 read | 7 of 7 | yes | 0.41 / 5.1 s | 69 to 74 |
| `game-split-screen-two` | 2840 | 22 of 22 | 8 of 8 | 3 of 3 | yes, on its second run | 1.33 / 17.7 s | 87 to 119 |
| `gamepad-unplug` | 560 | 11 of 11 | 5 of 5 | 2 of 2 | yes | 1.14 / 9.0 s | 109 to 122 |
| `join-guest` | 690 | 17 of 17 | 14 read | 4 of 4 | yes | 0.93 / 5.5 s | 65 to 72 |
| `join-guest-four` | 940 | 25 of 33 | 8 of 11 | 5 of 5 | NO, twice | 2.04 / 9.7 s | 82 to 97 |
| `join-guest-join-in` | 790 | 24 of 24 | 17 read | 5 of 5 | yes | 0.32 / 2.2 s | 65 to 91 |
| `join-guest-pick-saved` | 820 | 28 of 28 | 14 of 14 | 6 of 6 | yes, on its second run | 0.30 / 6.8 s | 57 to 82 |
| `join-host` | 760 | 14 of 14 | 12 read | 2 of 2 | yes | 0.40 / 3.8 s | 65 to 72 |
| `join-host-waits` | 980 | 14 of 14 | 12 of 12 | 2 of 2 | yes, five times | 0.11 / 6.9 s | 57 to 82 |
| `lobby-hand-over` | 540 | 16 of 16 | 12 read | 4 of 4 | yes | 1.22 / 5.0 s | 70 to 74 |
| `lobby-join-in` | 600 | 18 of 18 | 16 read | 3 of 3 | yes | 0.51 / 3.8 s | 71 to 77 |
| `lobby-pick-saved` | 680 | 22 of 22 | 9 of 9 | 4 of 4 | yes, on its second run | 1.24 / 8.7 s | 122 to 127 |
| `lobby-type-options` | 738 | 27 of 27 | 25 read | 8 of 8 | yes | 0.61 / 4.3 s | 63 to 76 |
| `online-native` | 425 | 10 of 10 | 10 read | 2 of 2 | yes | 1.65 / 5.3 s | 70 to 77 |
| `online-settings` | 375 | 7 of 7 | 6 of 6 | 2 of 2 | yes, on its second run | 1.53 / 9.3 s | 105 to 118 |
| `player-pages` | 915 | 35 of 35 | 35 read | 9 of 9 | yes | 0.92 / 8.0 s | 85 to 121 |
| `player-two-pages` | 940 | 36 of 36 | 33 read | 9 of 9 | yes | 0.84 / 4.8 s | 84 to 92 |
| `profile-delete-signed-in` | 427 | 13 of 13 | 13 read | 3 of 3 | yes | 1.02 / 5.0 s | 75 to 84 |
| `profile-pages` | 730 | 23 of 23 | 23 read | 7 of 7 | yes | 0.91 / 5.2 s | 85 to 96 |
| `profile-pick` | 440 | 13 of 13 | 13 read | 6 of 6 | yes | 0.92 / 3.8 s | 71 to 78 |
| `profiles` | 660 | 21 of 21 | 21 read | 6 of 6 | yes | 0.20 / 0.9 s | 72 to 78 |
| `split-screen` | 463 | 12 of 12 | 9 read | 3 of 3 | yes | 0.81 / 5.7 s | 78 to 89 |
| `split-screen-four` | 800 | 27 of 27 | 22 read | 3 of 3 | yes | 0.92 / 4.2 s | 84 to 99 |
| `split-screen-pick` | 700 | 25 of 25 | 9 of 9 | 7 of 7 | yes | 1.23 / 6.5 s | 74 to 109 |
| `split-screen-two` | 555 | 17 of 17 | 14 read | 3 of 3 | yes | 1.42 / 6.4 s | 76 to 80 |
| `split-screen-unplug-two` | 600 | 16 of 16 | 7 of 7 | 4 of 4 | yes | 0.70 / 9.4 s | 79 to 99 |
| `system-link` | 413 | 10 of 10 | 9 of 9 | 3 of 3 | yes, twice | 2.15 / 9.4 s | 117 to 185 |
| `system-link-lobby` | 756 | 26 of 26 | 24 read | 7 of 7 | yes | 0.72 / 4.2 s | 82 to 84 |
| `system-link-native` | 533 | 15 of 15 | 13 read | 3 of 3 | yes | 0.81 / 4.5 s | 77 to 84 |
| `system-link-options` | 871 | 34 of 34 | 32 read | 12 of 12 | yes | 0.75 / 4.4 s | 63 to 82 |
| `system-link-type-options` | 887 | 33 of 33 | 31 read | 10 of 10 | yes | 0.62 / 5.5 s | 69 to 124 |
| `variant-options` | 1105 | 41 of 41 | 41 read | 12 of 12 | yes | 0.93 / 5.6 s | 76 to 121 |
| `variant-types-a` | 1360 | 55 of 55 | 55 read | 15 of 15 | yes | 0.72 / 7.8 s | 91 to 124 |
| `variant-types-b` | 1435 | 58 of 58 | 58 read | 18 of 18 | yes | 0.72 / 5.1 s | 91 to 92 |
| `variants` | 660 | 21 of 21 | 21 read | 6 of 6 | yes | 0.42 / 3.9 s | 75 to 78 |

- **One script was out of date.** `online-settings` still had two presses
  after its seventh, which leaves the game for the console's network
  settings: the program ends there (above), so the two never came, and the
  runner as round 271 left it calls that wrong. The two are gone and the
  script gives `--ends dashboard:6`; a run that ends any other way is wrong.
- **The rows column.** "12 of 12" is a run held to the rows its script
  named before it began. "12 read" is a run whose script named none yet: the
  rows in it now are the ones that run read, and no second run has been held
  to them.
- **The rows are the game's own.** They agree with what else is known of the
  same moment: the main menu's five wrap both ways; the profiles go from two
  rows to three and back as a profile is made and deleted, and a game type's
  variants from ten to eleven and back; a type's variants are as many as the
  built-in ones the runner counts for its engine (with the new-variant row
  before them in the settings), and a lobby's game options as many as the
  settings `read_option_rows` finds; a member's lobby has no row in focus
  where the host's has one of two. Three kept pictures were looked at beside
  their readings (the main menu, and one type's variants before and after
  one was made) and showed the same rows and the same one lit.
- **A wrong row is seen.** With one row, or one list's length, changed in a
  copy of a script, the same run's readings are called wrong with that line
  named; and in the test the whole path check fails with either the reading
  or the judging taken out of the runner.
- **One press was lost to the machine.** `lobby-pick-saved`'s first run had
  a menu frame of 11.3 s, and the second player's start, held 8 s, was never
  read; every later press then came one screen early, and the runner said so
  (12 presses, and the last screen). Its second run went as written.
- **A game start on a new cache ran out of time.** The game copies its maps
  1 MB every two frames ("The map copies are kept"), and at 1.1 s a frame
  `game-split-screen-two`'s first run (1,340 s) ended with its lobby still
  waiting for them. The second run, 2,840 s on the same cache, had them all
  and its level began at 1,330 s; every step after it went as written. The
  table gives the second. On a machine this busy a game start needs a cache
  that already holds the maps, or about that long.
- **A guest on slow frames loses the game it wants to join.** The games
  list asks for games every 1.5 s and drops one it has not heard from for
  2.0 s (`function_b2ea0`, src/unknown_0b3570.cpp; port/play/README.md has
  the same of its own pairs), so with frames of 1 to 3 s the host's game
  goes and comes back, and the focus goes with it. In
  `join-guest-pick-saved`'s first run the A was read with no row in focus
  in a list of one, which the screen alone called right; its second run, on
  a quieter machine (0.30 s a frame), went as written. `join-guest-four`,
  four players and among the slowest frames of all, failed twice: the host
  dropped its first join after 11 s, and the second time the game left the
  list as the A was read. It has gone as written in earlier rounds, waits
  for a quieter machine and is not called a fault.
- **Rows not yet seen.** The 63 scripts this round did not play name 657
  rows too, on the lists whose length never changes (and on the games list
  the row alone): worked out from the step before (a tap moves by one,
  round the ends) or from the same words in a script that was played. In
  the six scripts that had such rows before their first good run, all 52
  were right. Where the two ways disagreed, or the list's length can
  change, a step names only its screen until a run has read its row.
- **Not played**: the 44 `game-link-...` scripts, the three copies of
  `join-host-squad` with `join-guest-two` and `join-guest-third`, and eight
  game starts on one copy (`game-split-screen-again`, `-type`, `-unplug`,
  `game-team-two`, `-split`, `-four`, `-same-side`, `game-variant-edited`):
  55 of the 90.

## What round 271 reached

A review of the runner, its checks and which screens the paths open, with
no change to a path that was there (three scripts gained `--ends any`).

| Path | Seconds | Presses on the screen named | As written | Median / slowest frame | Machine's load |
| --- | --- | --- | --- | --- | --- |
| `game-split-screen` | 1000 | 28 of 28 | yes | 0.20 / 5.0 s | 54 to 72 |
| `game-split-screen-statistics` (new) | 860 | 21 of 21 | yes | 0.20 / 2.4 s | 66 to 78 |
| `settings` | 445 | 12 of 12 | yes | 0.11 / 2.6 s | about 66 |
| `online` | 385 | 10 of 10 | yes | 0.40 / 2.6 s | 66 to 78 |
| `profile-edit` | 695 | 22 of 22 | yes | 0.20 / 1.8 s | 66 to 78 |
| `lobby-settings` | 820 | 30 of 30 | yes | 0.30 / 2.3 s | 70 to 80 |
| `join-host-leaves` with | 680 | 16 of 16 | yes | 0.21 / 2.1 s | 75 to 95 |
| `join-guest-stays` | 700 | 10 of 10 | yes | 0.20 / 3.9 s | 75 to 95 |
| `settings`, cut at 130 s on purpose | 130 | 2 of 12 | NO: ten presses never came, and it ended on the name keyboard | | |

The runner as it was called the last one "2 of 2" and ended with status 0.
In these runs every press left a picture with over 305,000 of its 307,200
pixels lit, so the black picture rule (under 1,024) is far from any of them.

## What round 257 reached

Round 257 ran its eight new scripts and every script round 256 had not
run on its tree, and 23 of the 38 that round had (main's port/play as in
round 256; the Vulkan backend, `--port-opt 3`, no file trace, `--xbe`
for the games, the runtime's own level mark). 80 of the 97 scripts
passed whole on the current tree (1913 of 1913 presses on the screen
named, 458 of 458 d-pad taps moved once), and `game-link-rehost-third`
had every press right but was cut by its time limit two steps before its
end (a slow machine: its last level began late; every other step is in
the table). The other 15 last passed whole in round 256, on a tree with
older graphics, runtime and sound files: `game-link-again-guest`,
`game-link-again-host`, `game-link-host-two-guest`,
`game-link-host-two-quits`, `game-link-lead-two-guest`,
`game-link-lead-two-host`, `game-link-lead-two-third`,
`game-link-leader-two-quits-guest`, `game-link-leader-two-quits-host`,
`game-link-leader-two-quits-third`, `game-link-three-guest`,
`game-link-three-host`, `game-link-three-third`,
`game-split-screen-again`, `game-team-two`. `game-link-three-quit-third`
is in the table with its newest run: its first pause screen moved after
its second run of the round, that press landed in the third, but no run
has had all its presses right at once (the third began without the
second copy).

| Path | Screens in order (in the game in brackets) | Presses on the screen named | The game |
| --- | --- | --- | --- |
| `game-link-rehost-host` (menus-c), `game-link-rehost-guest` (menus-d), `game-link-rehost-third` (menus-e) | host: ... 0xd > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0xa1)] > 0xb6 > 0x6 > 0x1e > 0xd > 0xcc > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0x37)] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; second copy: ... 0x1e > 0xa > 0xa7 > 0x26 > 0x1e > 0xd > 0xcc > 0xe > [game > 0xe7] > 0x10 > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0x37) > 0xc3 (5.1)] > 0x10 > 0xe > 0x7 (0x8b) > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; third copy: ... 0xd > 0xcc > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0xa1) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 26 of 26, 25 of 25, 26 of 26 (the time limit came before the third copy's last two steps) | four players on three copies at 479.7 s; the first levels at 822.8, 796.9 and 823.2 s (each copy's clock: the second copy's runs 26.4 s behind); the host's quit at 915.1 s; the third copy state 8 at 917.2 s and hosting with `*hl` at 918.0 s (its clock); its end game at 1025.4 s (209 ticks, 22.7 s); its B on the post-game statistics at 1195.4 s: the second copy's lobby at the same moment; the first host's join at 1249.1 s: a record in the free first place with no `h` and no `l`, in all three tables within 3.6 s; the third copy's second A at 1325.3 s and the second levels 11.4 s later on all three; the dialogs 0xa1 (third copy, 1408.4 s) and 0x37 (the first host, 1479.2 s; the second copy, 1417.9 s of its clock); the end at 1545.6 s (209 ticks, 18.6 s); the first host's leave at 1709.5 s, the third copy's B at 1745.4 s with the second copy back in the lobby, its second player's sign-out at 1747.8 s of its clock and its leave at 1799.1 s, the third copy alone out of its lobby at 1880.4 s; five levels counted by the runtime on the host and the third copy, six on the second (the take-over's joining screen sets its level up again) |
| `game-link-back-host` (menus-f), `game-link-back-guest` (menus-g) | host: ... 0xd > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0xa1)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; guest: ... 0xd > 0xcc > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0x37) > 0xc3 > 0x7 (0x37)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 > 0x7 (0x30) > 0x6 | 24 of 24, 19 of 19 | the host's first level at 657.5 s, alone; its end at 829.9 s (208 ticks, 38.1 s); its B at 999.9 s and the lobby in the same moment; the guest's join at 1121.7 s, in the host's table at 1124.2 s; the host's second A at 1177.9 s and the second levels at 1194.2 and 1195.4 s; the dialogs 0xa1 and 0x37; the guest's quit at 1477.5 s, which ends the game (one player left; 208 ticks, 48.6 s); the host's B at 1646.5 s and its lobby left at 1687.4 s |
| `game-link-type-host` (menus-f), `game-link-type-guest` (menus-g) | host: ... 0xd > 0xe > [game > 0xe7 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > [game > 0xe7 > 0xc3 > 0xc6 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; guest: ... 0xd > 0xcc > 0xe > [game > 0xe7] > 0x10 > 0xe > [game > 0xe7 > 0xc3 > 0xc6 > 0xc3] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 42 of 42, 23 of 23 | the levels at 519.9 and 522.1 s (the guest's clock 2 s ahead); the first end at 613.1 s (208 ticks, 38.9 s); the host's B at 787.6 s: both lobbies in the same moment; the type picked at 937.0 s (the guest's copy at 939.0 s of its clock: the same moment); the second A at 987.5 s and the second levels 17.2 s later; change teams on both copies (until 1106.4 and 1166.1 s); the second end at 1211.4 s (208 ticks, 88.6 s); the guest's leave at 1416.0 s and the host's lobby at 1440.3 s; five levels counted on each copy |
| `game-split-screen-type` (menus) | 0x9 > 0xa > 0xa7 > 0x6 > 0x1e > 0xe > [game > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > [game > 0xc3 > 0xc6 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 39 of 39 | the first level at 627.3 s; its end at 720.3 s (208 ticks, 56.4 s); the lobby at 890.0 s; the type picked at 1039.6 s: the session's variant from engine 2 with no team bit to engine 1 with teams and team changes; the second A at 1090.4 s and its level 12.5 s later; change teams open until 1205.6 s; its end at 1283.6 s (208 ticks, 54.3 s); the lobby left at 1492.4 s |

**Every script's newest whole pass** (every step made, each press on the
screen its comment names, every d-pad tap moved once; steps whose comment
names no one screen, `[any]`, count as made only). The last column is the
round of that pass. `online-settings` ends itself after its seventh press:
the online dialog's network settings leave the game, as rounds 250 and
before saw.

| Script | Steps made | On the screen named | Taps | Frames, last second | Round |
| --- | --- | --- | --- | --- | --- |
| `controller-pages` | 31 of 31 | 31 of 31 | 7 | 2425, 839 | 257 |
| `game-link-again-guest` | 23 of 23 | 21 of 21 | 4 | 11224, 1140 | 256 |
| `game-link-again-host` | 31 of 31 | 28 of 28 | 6 | 11454, 1210 | 256 |
| `game-link-back-guest` | 21 of 21 | 19 of 19 | 4 | 3842, 1850 | 257 |
| `game-link-back-host` | 26 of 26 | 24 of 24 | 4 | 4225, 1959 | 257 |
| `game-link-guest` | 23 of 23 | 17 of 17 | 5 | 2369, 1940 | 257 |
| `game-link-guest-stays` | 18 of 18 | 14 of 14 | 4 | 2296, 1539 | 257 |
| `game-link-guest-takes-over` | 18 of 18 | 17 of 17 | 3 | 2167, 1189 | 257 |
| `game-link-host` | 23 of 23 | 21 of 21 | 3 | 2563, 1939 | 257 |
| `game-link-host-ends` | 23 of 23 | 21 of 21 | 4 | 2348, 1540 | 257 |
| `game-link-host-quits` | 18 of 18 | 17 of 17 | 3 | 1647, 1140 | 257 |
| `game-link-host-two-guest` | 22 of 22 | 20 of 20 | 3 | 10401, 1180 | 256 |
| `game-link-host-two-quits` | 29 of 29 | 26 of 26 | 3 | 8015, 1070 | 256 |
| `game-link-late-guest` | 22 of 22 | 21 of 21 | 5 | 2983, 1819 | 257 |
| `game-link-late-host` | 25 of 25 | 22 of 22 | 4 | 2444, 1819 | 257 |
| `game-link-lead-guest` | 28 of 28 | 25 of 25 | 5 | 2622, 1409 | 257 |
| `game-link-lead-host` | 22 of 22 | 20 of 20 | 3 | 1617, 1110 | 257 |
| `game-link-lead-on-guest` | 25 of 25 | 24 of 24 | 5 | 2615, 1448 | 257 |
| `game-link-lead-on-host` | 23 of 23 | 22 of 22 | 3 | 3439, 1500 | 257 |
| `game-link-lead-on-third` | 25 of 25 | 23 of 23 | 5 | 2827, 1538 | 257 |
| `game-link-lead-third` | 26 of 26 | 24 of 24 | 6 | 2297, 1309 | 257 |
| `game-link-lead-two-guest` | 36 of 36 | 32 of 32 | 5 | 15689, 1300 | 256 |
| `game-link-lead-two-host` | 22 of 22 | 20 of 20 | 3 | 8881, 950 | 256 |
| `game-link-lead-two-third` | 29 of 29 | 26 of 26 | 6 | 14167, 1200 | 256 |
| `game-link-leader-quits-guest` | 19 of 19 | 18 of 18 | 4 | 2245, 1140 | 257 |
| `game-link-leader-quits-host` | 28 of 28 | 25 of 25 | 4 | 2278, 1390 | 257 |
| `game-link-leader-quits-third` | 26 of 26 | 24 of 24 | 6 | 2278, 1339 | 257 |
| `game-link-leader-two-quits-guest` | 30 of 30 | 27 of 27 | 4 | 9072, 1040 | 256 |
| `game-link-leader-two-quits-host` | 31 of 31 | 27 of 27 | 4 | 12940, 1300 | 256 |
| `game-link-leader-two-quits-third` | 26 of 26 | 24 of 24 | 6 | 12135, 1230 | 256 |
| `game-link-rehost-guest` | 27 of 27 | 25 of 25 | 4 | 4169, 1900 | 257 |
| `game-link-rehost-host` | 28 of 28 | 26 of 26 | 5 | 4156, 1809 | 257 |
| `game-link-rehost-third` | 29 of 31 | 26 of 26 | 7 | 14963, 1940 | 257 |
| `game-link-team-guest` | 24 of 24 | 21 of 21 | 8 | 2459, 1618 | 257 |
| `game-link-team-host` | 33 of 33 | 32 of 32 | 11 | 2152, 1619 | 257 |
| `game-link-three-guest` | 24 of 24 | 21 of 21 | 8 | 10520, 1250 | 256 |
| `game-link-three-host` | 28 of 28 | 27 of 27 | 8 | 12203, 1500 | 256 |
| `game-link-three-quit-guest` | 25 of 25 | 23 of 23 | 6 | 2777, 1390 | 257 |
| `game-link-three-quit-host` | 18 of 18 | 17 of 17 | 3 | 1697, 1189 | 257 |
| `game-link-three-quit-third` | 23 of 23 | 17 of 21 | 5 | 2578, 1490 | 257 |
| `game-link-three-third` | 24 of 24 | 21 of 21 | 8 | 11189, 1300 | 256 |
| `game-link-two-player-guest` | 26 of 26 | 24 of 24 | 3 | 2015, 1320 | 257 |
| `game-link-two-player-host` | 18 of 18 | 17 of 17 | 3 | 2219, 1189 | 257 |
| `game-link-type-guest` | 24 of 24 | 23 of 23 | 7 | 3462, 1780 | 257 |
| `game-link-type-host` | 45 of 45 | 42 of 42 | 15 | 3554, 1860 | 257 |
| `game-split-screen` | 32 of 32 | 28 of 28 | 8 | 1362, 1160 | 257 |
| `game-split-screen-again` | 29 of 29 | 25 of 25 | 6 | 9361, 1010 | 256 |
| `game-split-screen-two` | 25 of 25 | 22 of 22 | 2 | 2486, 1340 | 257 |
| `game-split-screen-type` | 42 of 42 | 39 of 39 | 15 | 3774, 1648 | 257 |
| `game-split-screen-unplug` | 23 of 23 | 19 of 19 | 4 | 6994, 1240 | 257 |
| `game-team-four` | 65 of 65 | 60 of 60 | 8 | 2373, 1990 | 257 |
| `game-team-same-side` | 36 of 36 | 34 of 34 | 10 | 1463, 1340 | 257 |
| `game-team-split` | 57 of 57 | 50 of 50 | 22 | 3272, 1500 | 257 |
| `game-team-two` | 46 of 46 | 42 of 42 | 12 | 11393, 1300 | 256 |
| `game-variant-edited` | 56 of 56 | 53 of 53 | 21 | 2640, 1640 | 257 |
| `gamepad-unplug` | 11 of 11 | 11 of 11 | 2 | 845, 560 | 257 |
| `join-guest` | 17 of 17 | 17 of 17 | 4 | 1327, 689 | 257 |
| `join-guest-four` | 33 of 33 | 33 of 33 | 5 | 5366, 940 | 257 |
| `join-guest-join-in` | 24 of 24 | 24 of 24 | 5 | 1182, 789 | 257 |
| `join-guest-pick-saved` | 28 of 28 | 28 of 28 | 5 | 1395, 820 | 257 |
| `join-guest-stays` | 14 of 14 | 10 of 10 | 3 | 1782, 700 | 257 |
| `join-guest-third` | 17 of 17 | 17 of 17 | 4 | 2888, 980 | 257 |
| `join-guest-two` | 20 of 20 | 20 of 20 | 3 | 2811, 1044 | 257 |
| `join-host` | 14 of 14 | 14 of 14 | 2 | 1666, 759 | 257 |
| `join-host-leaves` | 16 of 16 | 16 of 16 | 3 | 1564, 679 | 257 |
| `join-host-squad` | 20 of 20 | 20 of 20 | 3 | 2118, 860 | 257 |
| `join-host-waits` | 14 of 14 | 14 of 14 | 2 | 2001, 980 | 257 |
| `lobby-hand-over` | 16 of 16 | 16 of 16 | 2 | 901, 540 | 257 |
| `lobby-join-in` | 18 of 18 | 18 of 18 | 3 | 1001, 600 | 257 |
| `lobby-pick-saved` | 22 of 22 | 22 of 22 | 3 | 1068, 680 | 257 |
| `lobby-settings` | 30 of 30 | 30 of 30 | 10 | 1565, 820 | 257 |
| `lobby-type-options` | 27 of 27 | 27 of 27 | 8 | 859, 737 | 257 |
| `online` | 10 of 10 | 10 of 10 | 3 | 649, 385 | 257 |
| `online-native` | 10 of 10 | 10 of 10 | 2 | 645, 425 | 257 |
| `online-settings` | 7 of 9 | 7 of 7 | 2 | 477, 261 | 257 |
| `player-pages` | 35 of 35 | 35 of 35 | 9 | 1272, 915 | 257 |
| `player-two-pages` | 36 of 36 | 36 of 36 | 3 | 1690, 939 | 257 |
| `profile-delete-signed-in` | 13 of 13 | 13 of 13 | 3 | 757, 427 | 257 |
| `profile-edit` | 22 of 22 | 22 of 22 | 4 | 1270, 695 | 257 |
| `profile-pages` | 23 of 23 | 23 of 23 | 7 | 1047, 728 | 257 |
| `profile-pick` | 13 of 13 | 13 of 13 | 6 | 510, 440 | 257 |
| `profiles` | 21 of 21 | 21 of 21 | 6 | 1096, 660 | 257 |
| `settings` | 12 of 12 | 12 of 12 | 3 | 2380, 445 | 257 |
| `split-screen` | 12 of 12 | 12 of 12 | 3 | 922, 463 | 257 |
| `split-screen-four` | 27 of 27 | 27 of 27 | 3 | 1055, 799 | 257 |
| `split-screen-pick` | 25 of 25 | 25 of 25 | 3 | 1042, 699 | 257 |
| `split-screen-two` | 17 of 17 | 17 of 17 | 3 | 693, 554 | 257 |
| `split-screen-unplug-two` | 16 of 16 | 16 of 16 | 3 | 1090, 600 | 257 |
| `system-link` | 10 of 10 | 10 of 10 | 3 | 691, 413 | 257 |
| `system-link-lobby` | 26 of 26 | 26 of 26 | 7 | 887, 755 | 257 |
| `system-link-native` | 15 of 15 | 15 of 15 | 3 | 761, 532 | 257 |
| `system-link-options` | 34 of 34 | 34 of 34 | 12 | 1522, 870 | 257 |
| `system-link-type-options` | 33 of 33 | 33 of 33 | 10 | 1946, 887 | 257 |
| `variant-options` | 41 of 41 | 41 of 41 | 12 | 1827, 1104 | 257 |
| `variant-types-a` | 55 of 55 | 55 of 55 | 15 | 3498, 1360 | 257 |
| `variant-types-b` | 58 of 58 | 58 of 58 | 18 | 2527, 1435 | 257 |
| `variants` | 21 of 21 | 21 of 21 | 6 | 1156, 660 | 257 |

## What round 256 reached

Round 256 ran its eleven new scripts in five runs (two three-copy
groups on menus-c, menus-d and menus-e, two pairs on menus-f and
menus-g beside them, one split screen copy on menus-b) and 27 earlier
scripts on the current tree. Main's port/play and port/runtime
(lane 3's round 404 and lane 12's round 296 among them), the Vulkan
backend, `--port-opt 3`, no file trace, `--xbe` for the games, the
runtime's own level mark. No run faulted or stalled; every run went to
its time limit. The games ran at 5.7 to 11.8 frames a second (up to
seven copies at once on a busy machine). All 839 presses came on the
screen named (267 of them the new scripts', each on its first run), and
all 190 d-pad taps moved once.

| Path | Screens in order (in the game in brackets) | Presses on the screen named | The game |
| --- | --- | --- | --- |
| `game-link-lead-on-host` (menus-c), `game-link-lead-on-guest` (menus-d), `game-link-lead-on-third` (menus-e) | host: ... 0xd > 0xe > 0xb1 > 0xe > 0xb1 > 0xe > [game > 0xc3 > 0x7 (0x37)] > 0x10 > 0xe > 0x7 (0x8b) > 0xb6 > 0x7 (0x8b, 0.1 s more as the task closes) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; second copy: ... 0xd > 0xcc > 0xe > 0xb1 > 0xe > 0xb1 > 0xe > [game > 0xc3 > 0x7 (0x37)] > 0x10 > 0xe > 0x7 (0x8b) > 0xb6 > 0x7 (0x8b, 0.1 s more as the task closes) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; third copy: ... 0xd > 0xcc > 0xe > [game > 0xc3 > 0x7 (0xa1) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 22 of 22, 24 of 24, 23 of 23 | the guests in at 420.7 s (third) and 445.2 s (second) on the host's clock; the host's A at 505.4 s: the `l` on the second copy's record; the second copy's down and A on its own screen's second entry at 565.2 and 566.3 s (its clock): the `l` back on the host's record in the host's reading 0.1 s later and in the two guests' within 0.3 s; the host's A at 625.3 s: the second copy's again; the second copy's A on its first entry at 685.6 s: the `l` on the third copy's record within 0.2 s in all three tables; the third copy's A on its start entry at 720.3 s, the countdown's flag in all three within 0.2 s, the levels at 731.1, 733.2 and 732.7 s (each copy's clock; within 0.2 s on one clock); the third copy's end game at 914.8 s (209 ticks; the post-game statistics 17.2 s later); its B on the post-game statistics at 984.9 s: all three session managers back at the pre-game state and all three lobbies up within 0.3 s; the second copy's leave at 1054.3 s (its clock); the host's at 1097.3 s (state 7, closed at 1098.1 s); the third copy state 8 with `*hl` at 1099.3 s and hosting alone at 1099.6 s (its clock), out of its lobby at 1135.0 s |
| `game-link-leader-two-quits-host` (menus-c), `game-link-leader-two-quits-guest` (menus-d), `game-link-leader-two-quits-third` (menus-e) | host: ... 0xe > 0xb1 > 0xe > [game > 0xc3 > 0x7 (0x37) > 0xc3 > 0x7 (0x37) > 0xc3 > 0x7 (0xa1) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; second copy: ... 0x1e > 0xa > 0xa7 > 0x26 > 0x1e > 0xd > 0xcc > 0xe > [game > 0xc3 > 0x7 (0xa1) > 0xc3 (5.1) > 0x7 (0xa1, 5.1) > 0xc3 (5.1) > 0x7 (0xa1, 5.1)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 > 0x7 (0x30) > 0x6; third copy: ... 0xe > [game > 0xc3 > 0x7 (0x37) > 0xc3 > 0x2d > 0xc3] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 27 of 27, 27 of 27, 24 of 24 | four players on three copies at 447.0 s; the `l` on both of the second copy's records at 505.3 s; the levels at 553.5, 553.4 and 552.5 s; the leader's first player's quit at 674.5 s: its slot signed out, the record gone and three players in every table within 0.4 s, the copy's other record still `*l`; the second player's dialog 0xa1 in window 5.1 at 739.7 s, the host's 0x37 at 738.8 s; the second player's quit at 855.8 s (state 4, closed at 856.2 s, the main menu): the host's record `*hl` and two members at 856.1 s, `hl` in the third copy's table at 855.1 s (its clock, 1.1 s behind); the host's dialog 0xa1 at 918.7 s; the third copy's handicap 3 at 934.9 s; the host's end game at 995.5 s (209 ticks, 20.2 s); the third copy's leave at 1075.6 s; the host's lobby at 1115.6 s |
| `game-link-host-two-quits` (menus-f), `game-link-host-two-guest` (menus-g) | host: ... 0x1e > 0xa > 0xa7 > 0x26 > 0x1e > 0xd > 0xe > [game > 0xc3 > 0x7 (0xa1) > 0xc3 (5.1) > 0x7 (0xa1, 5.1) > 0xc3 (5.1) > 0x7 (0xa1, 5.1)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 > 0x7 (0x30) > 0x6; guest: ... 0xd > 0xcc > 0xe > [game > 0xc3 > 0x7 (0x37) > 0xc3 > 0x7 (0x37) > 0xe7] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 26 of 26, 20 of 20 | the host's lobby with two players at 419.4 s, the guest in at 535.7 s; the levels at 606.1 and 602.8 s; the host's first player's quit at 697.4 s: its slot signed out and two players left in the same reading, the copy's other record `*hl`, no finish countdown; the second player's dialog 0xa1 in window 5.1 at 772.1 s; its quit at 878.2 s (state 7 at 878.4 s, closed at 879.2 s); the guest: state 8 with `*h` at 875.6 s (its clock), hosting alone with `*hl` and the finish countdown on (209 ticks) at 875.7 s, a joining screen of 1.8 s, the post-game statistics 18.9 s later, its lobby at 982.9 s |
| `game-split-screen-again` (menus-b) | 0x9 > 0xa > 0xa7 > 0x6 > 0x1e > 0xe > [game > 0xc3 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > [game > 0xc3 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 25 of 25 | the lobby's A at 297.3 s and the first level at 308.4 s; its end at 430.6 s (209 ticks), the post-game statistics at 448.9 s and the lobby again at 490.6 s; the second A at 530.6 s and the second level at 542.0 s; its end at 652.6 s (208 ticks), the post-game statistics at 668.0 s, the lobby at 712.6 s, left at 752.7 s; five levels counted by the runtime (the menus' at the start, each game's, and the menus' again after each game) |
| `game-link-again-host` (menus-f), `game-link-again-guest` (menus-g) | host: ... 0xd > 0xe > [game > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > [game > 0xc3 > 0x7 (0xa1) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; guest: ... 0xd > 0xcc > 0xe > [game > 0xc3 > 0x7 (0x37)] > 0x10 > 0xe > [game > 0xc3 > 0x7 (0x37)] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 28 of 28, 21 of 21 | the levels at 516.6 and 517.5 s; the post-game statistics at 626.7 s; the host's B at 678.8 s: its lobby in the same reading and the guest's at 679.6 s on the guest's clock (0.8 to 1.1 s ahead of the host's all run: the same moment); the host's second A at 718.7 s, the countdown's flag at 719.0 s, the second levels at 730.3 and 731.2 s; the second game's dialogs 0xa1 (host, 804.1 s) and 0x37 (guest, 822.8 s); its end at 890.8 s (208 ticks; the post-game statistics 17.3 s later); the guest's leave at 983.8 s; the host's lobby at 1010.9 s; five levels counted on each copy |
| earlier scripts on the current tree | `game-link-three-host`, `-guest`, `-third` (round 254's team game); `game-link-lead-two-host`, `-guest`, `-third` (round 255's two-player leader); `join-host-squad`, `join-guest-two`, `join-guest-third` (round 246's lobby); `game-link-host-quits` and `game-link-guest-takes-over`, then `game-link-two-player-host` and `-guest` (menus-f, menus-g; `--preferences frozen` on the caches the new pairs left); `game-team-two`, `settings`, `profile-pick`, `lobby-settings`, `split-screen-two`, `variants`, `gamepad-unplug`, `lobby-hand-over`, `profile-delete-signed-in` (tag menus); `system-link-native`, `online-native`, `system-link-lobby`, `system-link-options`, `system-link-type-options` (tag menus-online, the native loopback) | 27 of 27, 21 of 21, 21 of 21; 20 of 20, 32 of 32, 26 of 26; 20 of 20, 20 of 20, 17 of 17; 17 of 17, 17 of 17; 17 of 17, 24 of 24; 42 of 42, 12 of 12, 13 of 13, 30 of 30, 17 of 17, 21 of 21, 11 of 11, 16 of 16, 13 of 13; 15 of 15, 10 of 10, 26 of 26, 34 of 34, 33 of 33 | the team game's levels at 651.6, 652.3 and 652.2 s and its end as round 254; the two-player leader group as round 255's second run (the host's quit at 731.3 s, the third copy hosting at 734.1 s, the leader's end game at 944.8 s, the third's leave at 1025.5 s and the leader's copy hosting alone 0.2 s later); the lobby's host leaving at 737.4 s and both take-overs; the pairs' take-overs at 583.5 s and 608.2 s; `game-team-two`: the level at 579.9 s, two players to one at 829.2 s with the finish countdown in the same reading (209 ticks, 15.5 s) |

## What round 255 reached

Round 255 ran its eleven new scripts in seven runs (five of a three-copy
group on menus-c, menus-d and menus-e, two of a pair on menus-f and
menus-g beside them), one earlier pair on the changed runner, and five
earlier scripts on tag `menus`. Main's port/play and port/runtime, the Vulkan backend,
`--port-opt 3`, no file trace, `--xbe` for the games, the runtime's own
level mark, port/play's two preferences options. No run faulted or
stalled; every run went to its time limit. The games ran at 4.4 to 9.4
frames a second (up to six copies at once on a busy machine). 510 of
514 presses came on the screen named (the four misses are the first
two-player leader run's way out of its lobby), and all 99 d-pad taps
moved once.

| Path | Screens in order (in the game in brackets) | Presses on the screen named | The game |
| --- | --- | --- | --- |
| `game-link-lead-host` (menus-c), `game-link-lead-guest` (menus-d), `game-link-lead-third` (menus-e), first run (the guests' parts the other way round) | host: ... 0xd > 0xe > 0xb1 > 0xe; guests: ... 0xd > 0xcc > 0xe | 11 of 11, 10 of 10, 11 of 11 | no game: the host's A on the squad leader screen's first entry at 505.7 s gave the lead to the second copy (the last to join), while the scripts had the third copy press A on its lobby; the three sat in the lobby until the host's time limit, and the first joiner then took the session over (election 24 s after the host's end, hosting 19 s later) with the lead still the second copy's |
| the same three, again (the second copy the leader) | host: ... 0xd > 0xe > 0xb1 > 0xe > [game > 0xc3 > 0x7 (0x37) > 0xc3 > 0x7 (0x37)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 ...; second copy: ... 0xd > 0xcc > 0xe > [game > 0xc3 > 0x7 (0xa1) > 0xe7 > 0xc3 > 0x7 (0xa1) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; third copy: ... 0xe > [game > 0xc3 > 0x7 (0x37) > 0xe7 > 0xe7 > 0xc3 > 0x2d > 0xc3] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 20 of 20, 25 of 25, 24 of 24 | the guests in at 422.1 s (third) and 446.8 s (second); the host's B at 480.5 s (0xb1) and A at 505.3 s: the `l` on the second copy's record in every table by 505.3 s; the second copy's A on its start entry at 540 s, the countdown's flag in all three by 541.0 s, the levels at 553.9, 554.0 and 553.6 s (each copy's clock); the host's quit at 735.2 s (state 7, closed at 736.4 s); the second copy, the leader: state 8 with `*hl` at 735.4 s, 7 at 735.8 s, 5 at 735.9 s, the joining screen 1.5 s, its tick kept; the third copy a second joining screen and its game again at tick 0; the third's handicap 3 at 821 s; the leader's end game at 896.7 s (the finish countdown 207 ticks, 23 s); the third's leave choice (0x98) and leave at 962.3 s; the leader's lobby at 974.6 s |
| `game-link-leader-quits-host` (menus-c), `game-link-leader-quits-guest` (menus-d), `game-link-leader-quits-third` (menus-e) | host: ... 0xe > 0xb1 > 0xe > [game > 0xc3 > 0x7 (0x37) > 0xc3 > 0x7 (0xa1) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; second copy: ... 0xe > [game > 0xc3 > 0x7 (0xa1)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 ...; third copy: ... 0xe > [game > 0xc3 > 0x7 (0x37) > 0xc3 > 0x2d > 0xc3] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 25 of 25, 18 of 18, 24 of 24 | the lead to the second copy at 505.4 s; the levels at 556.7, 553.1 and 555.0 s; the leader's quit at 654.4 s (its state 4, closed at 655.2 s, its main menu then); the host's record `*hl` again and two members at 658.5 s, `hl` in the third copy's table at 656.6 s; no joining screen on either, their ticks kept; the host's quit dialog 0x37 at 632.2 s and 0xa1 at 741.9 s; the third's handicap 3 at 762.4 s; the host's end game at 839.4 s (24.8 s to the post-game statistics); the third's leave at 903.4 s; the host's lobby at 929.0 s |
| `game-link-lead-two-host` (menus-c), `game-link-lead-two-guest` (menus-d), `game-link-lead-two-third` (menus-e), first run | host: as the lead group's; second copy: ... 0x1e > 0xa > 0xa7 > 0x26 > 0x1e > 0xd > 0xcc > 0xe > [game > 0xc3 > 0x7 (0xa1) > 0xe7 > 0xe7 > 0xc3 > 0x7 (0xa1) > 0xc3 (5.1) > 0x7 (0xa1, 5.1) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe; third copy: ... 0xe > [game > 0xc3 > 0x7 (0x37) > 0xe7 > 0xc3 > 0x7 (0x37) > 0xc3 > 0x2d > 0xc3] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 20 of 20, 27 of 31, 26 of 26 | four players on three copies by 449.9 s; the `l` on both of the second copy's records at 505.7 s; the levels at 554.6, 552.4 and 551.7 s; the host's quit at 735.7 s: the third copy (one player) state 8 with `*h` at 733.1 s, 5 at 733.5 s, its tick kept; the second copy (two players) still a member and the leader, its game again at tick 0 at 734.5 s; the leader's end game at 944.8 s; the third's leave at 1024.8 s, the leader's copy hosting alone with both records `*hl` at 1025.5 s and in its lobby at 1039.6 s; its first player's B there (1079.4 s) signed that player out and left the second in the lobby, so the four steps written for the way out met the lobby |
| the same three, again (the leader's way out of its lobby put right) | host and third copy as the first run; second copy: as the first run to the lobby, then ... 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 20 of 20, 32 of 32, 26 of 26 | the same take-over: the third copy hosting (state 5) at 734.3 s with `*h`, the second copy a member with `*l` on both records and its game again at tick 0 at 734.5 s; its players' dialogs 0xa1 at 797.7 s (window 5.0) and 857.4 s (5.1), the third's 0x37 at 792.9 s; the leader's end game at 944.6 s (208 ticks, 20.9 s); the third's leave at 1025.7 s: the leader's copy state 8 with both records `*hl` at 1025.9 s and hosting alone at 1026.0 s; its lobby at 1039.6 s; the second player's B there at 1079.4 s signed it out (one player), and the first player's B at 1104.3 s left the lobby: the leave task, the games list, the sign-in and the main menu |
| `game-link-two-player-host` (menus-f), `game-link-two-player-guest` (menus-g) | host: ... 0xd > 0xe > [game > 0xc3 > 0x7 (0xa1)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 ...; guest: ... 0x1e > 0xa > 0xa7 > 0x26 > 0x1e > 0xd > 0xcc > 0xe > [game > 0xc3 > 0xe7 > 0xc3 (5.1) > 0x7 (0xa1, 5.1)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 17 of 17, 24 of 24 | three players on two copies at 442.9 s; the levels at 517.8 and 513.3 s; the host's quit at 609.5 s; the guest: state 8 with both records `*h` at 605.0 s (its clock), state 5 with one member, two players and both records `*hl` at 605.5 s, its tick going on (599 to 600), no finish countdown; the second player's dialog 0xa1 in window 5.1 at 679.2 s and its first choice at 695.1 s: that slot signed out, one player, the finish countdown on (208 ticks), out 24.7 s later; the post-game statistics' B to the lobby at 851.4 s |
| the same pair, again on its kept caches with `--preferences frozen` | as the first run | 17 of 17, 24 of 24 | port/play saved the preferences file (508 bytes) and the six map copies' files kept the first run's write times; the levels at 517.1 and 517.3 s; the take-over at 608.8 s (state 8), 609.2 s (state 5, both records `*hl`); the second player's quit at 698.7 s, the finish countdown 22.8 s |
| earlier scripts on the changed runner | `game-link-host-quits` and `game-link-guest-takes-over` (menus-f, menus-g; `--preferences frozen` on the same caches: port/play put the saved file back, the map copies' files still the first run's); `game-split-screen-two`, `profiles`, `system-link`, `split-screen`, `online` (tag menus) as before | 17 of 17, 17 of 17; 22 of 22, 21 of 21, 10 of 10, 12 of 12, 10 of 10 | the pair's levels at 491.6 and 490.2 s, the take-over and the game's own end as round 254; `game-split-screen-two`: the level at 408.1 s (counted by the runtime when the tick count went back to 0); `online`: the online entry's dialog and B back, the polite failure |

## What round 254 reached

Round 254 ran the five new scripts (a three-copy team game, a game whose
host quits with one guest in) together, five copies at once, then the
pair again with the guest's steps put right and a three-copy game whose
host quits with both guests in, twice; and, on tag `menus` beside them,
five earlier scripts on the current tree. Main's port/play and
port/runtime, the Vulkan backend, `--port-opt 3`, no file trace, `--xbe`
for the games, the runtime's own level mark. No run faulted or stalled;
every run went to its time limit.

| Path | Screens in order (in the game in brackets) | Presses on the screen named | The game |
| --- | --- | --- | --- |
| `game-link-three-host` (menus-c), `game-link-three-guest` (menus-d), `game-link-three-third` (menus-e) | host: 0x9 > 0xa > 0xa7 > 0x14 > 0x6 > 0x1e > 0xd > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > [game > 0xc3] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; guests: ... 0xd > 0xcc > 0xe > [game > 0xc3 > 0xc6 > 0xc3 > 0x7 (0x37)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 | 27 of 27, 21 of 21, 21 of 21 | the fifth type's first variant at 479.2 s (engine 1, teams and team changes); the third copy in at 520.9 s and the second at 548.0 s (3 members, 3 players), every record on team 0 in every copy's table (asked and set: no balancing); the levels at 651.0, 650.4 and 652.3 s (each copy's clock); the second copy's team 0 > 1 in its slot at 767.7 s and its record on its own copy at 768.1 s, on the host's at 768.8 s and on the third's at 770.0 s; the third copy's team 1 at 789.9 s (its slot); the second copy's quit: records 3 > 2 on the host at 909.7 s (team 0 and team 1 left), the game went on; the third copy's quit: records 2 > 1 and the finish countdown on in the same reading on the host at 1003.0 s (207 ticks left), out at 1017.2 s (14.2 s); the host's B back to its lobby, its B there left it with no dialog; 8.1, 8.6 and 9.6 frames a second in the game |
| `game-link-host-quits` (menus-f), `game-link-guest-takes-over` (menus-g), first run | host: ... 0xd > 0xe > [game > 0xc3 > 0x7 (0xa1)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 > 0x7 (0x30) > 0x6; guest: ... 0xd > 0xcc > 0xe > [game > 0xc3 > 0xe7] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 13 of 13, 17 of 21 | the levels at 491.4 and 490.5 s; the host's quit dialog was 0xa1 (the session's host with another player in), its first choice at 582.4 s: the host's session state 7 at 582.8 s, 4 at 583.3 s and closed at 583.4 s, its main menu at 583.2 s; on the guest the joining screen 0xe7 at 582.0 s, state 8 with its own member the host's (`*h`) at 582.2 s, state 5 alone (1 member, 1 player, its record renumbered member 0) and the finish countdown on (209 ticks left) at 582.4 s, out at 598.6 s (16.2 s); the post-game statistics at 599.3 s; its four steps written for a pause screen after the take-over (start, up, A, up, A) met the statistics, which took none of them; its B there went straight to its lobby (787.7 s), and its B there left with no dialog; 7.9 and 7.8 frames a second in the game |
| the same pair, again (the guest's steps put right) | as the first run, the guest's four steps gone | 17 of 17, 17 of 17 | the guest's take-over at 582.8 s (state 8, `*h`), state 5 alone and the finish countdown on at 583.3 s (208 ticks left), out at 597.0 s (13.7 s); the host's last record reading (583.0 s) already named the guest's member the host's; 10.9 and 9.1 frames a second |
| `game-link-three-quit-host` (menus-c), `game-link-three-quit-guest` (menus-d), `game-link-three-quit-third` (menus-e), first run | host: ... 0xd > 0xe > [game > 0xc3 > 0x7 (0xa1)] > 0xb6 > 0x6 > ...; second copy: ... 0xe > [game > 0xc3 > 0xe7 > 0xc3 > 0x2d > 0xc3] > 0x10 > 0x7 (0x98) > 0xe > 0x7 (0x8b) > 0xe ...; third copy: ... 0xe > [game > 0xc3 > 0xe7 (over its pause screen) > 0xe7 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0x7 (0x8b) > 0xe ... | 17 of 17, 13 of 15, 14 of 15 | the guests in at 421.9 s (third) and 447.1 s (second); the levels at 551.5, 550.8 and 550.6 s; the host's A on its quit dialog's first choice at 642.5 s (state 7 at 642.8 s, closed at 643.4 s; each copy's seconds are its own run's); the third copy: state 8 with `*h` at 642.3 s, state 7 (handing the host's part on) at 642.4 s, a member (state 3) with the second copy the host at 642.5 s, its pause screen closed by the joining screen, and its game again from tick 0 at 643.0 s; the second copy: state 5, its own member the host's, at 642.8 s, its game going on; two players left, no finish countdown; the second copy's pause list ended at the handicap (its steps were written for end game: the two 'no'), set to 3 at 818.1 s (its record on both copies in the same second); the third's B at +95 found its pause screen already closed by the take-over (the third 'no'); its end game at 892.6 s: the finish countdown on at 892.9 s, out at 905.5 s on the second copy (12.4 s); the third's B back to its lobby, the second's to the leave choice 0x98, whose B (its second choice) kept it in the lobby; when the second copy's run ended at 1150 s with it still in the session, the third copy held an election (state 9) at 1172.5 s, took over (8) at 1178.4 s and hosted alone (5) at 1190.6 s; 11.8, 10.7 and 9.5 frames a second in the game |
| the same three, again (the runner reading the leader; the guests' steps written for the roles the first run showed) | host: as the first run; second copy: ... 0xe > [game > 0xc3 > 0xe7 > 0xe7 > 0xc3 > 0x2d > 0xc3] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; third copy: ... 0xe > [game > 0xc3 > 0xe7 (over its pause screen, which stays) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 17 of 17, 23 of 23, 21 of 21 | the host's record `*hl` (its own, the host's, the leader's) until its quit; its session state 7 at 642.4 s and closed at 643.0 s; the third copy: state 8 with its record `*h` and the old host's `l` at 641.6 s, the old host's record gone and its own `*hl` (member 0) with state 7 at 641.7 s, hosting (state 5) at 641.8 s, its pause screen kept and its game going on; the second copy: the third's record `hl` at 641.7 s, still a member (state 3), its game again from tick 0 at 642.1 s behind two joining screens; its handicap 3 in its slot at 817.2 s and its record on both copies at 817.5 s; the third's end game: the finish countdown on at 892.0 s (209 ticks left), out at 908.8 s (16.8 s); the second copy's B: the leave choice 0x98, up and A: out of the session to the games list at 958.2 s; the third's B back to its lobby (970.2 s), alone, and its B left with no dialog; 10.1, 11.3 (to its restart) and 8.8 frames a second in the game |
| earlier scripts on the current tree (tag menus) | `game-split-screen`, `settings`, `online` as round 253 and before; `profile-delete-signed-in`, `split-screen-two` as before | 28 of 28, 12 of 12, 10 of 10, 13 of 13, 17 of 17 | `game-split-screen`: the level at 307.9 s, end game's finish countdown 567.1 s to 582.2 s (15.1 s), 8.7 frames a second in the game; `online`: the online entry's choice dialog 0x23 and B back to the main menu, as before |

## What round 253 reached

Round 253 ran every game script (sixteen: three new, thirteen of rounds
251 and 252) on the runtime's own level mark, and three menu-only runs
of the round's build folder that read every option category's rows, on
main's port/play and port/runtime (the Vulkan backend, `--port-opt 3`,
no file trace, `--xbe` for the games, the cache drives kept per tag),
with the readings of "The session's player records and a team game's
end". No run faulted or stalled.

| Path | Screens in order (in the game in brackets) | Presses on the screen named | The game |
| --- | --- | --- | --- |
| `game-team-four` (new) | 0x9 > 0xa > 0xa7 > 0x6 > 0x1e > (0xa > 0xa7 > 0x26 > 0x1e, three times) > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > [game > 0xc3 (5.1) > 0xc6 (5.1) > 0xc3 (5.3) > 0xc6 (5.3) > 0xc3 (5.2) > 0xc6 (5.2) > 0xc3 (5.2) > 0xc3 (5.3) > 0x7 (0xa1) > 0xc3 (5.1) > 0x7 (0xa1)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 60 of 60 | four players in the lobby at 572.5 s, their records' teams set to 0, 1, 2 and 3 (no teams: the record's index); all four set to team 0 at 732.6 s with the fifth type's first variant; the level at 780.6 s; pad 2's team 0 > 1 at 888.7 s and pad 4's at 956.7 s (slot and record in the same reading), pad 3's change teams page and B, B; pad 4's quit at 1082.2 s left three players on two teams and the game went on; pad 2's quit at 1160.2 s left two players on one team: the finish countdown on in the same reading (208 ticks left), out at 1187.0 s (26.8 s); 2.0 frames a second in the game (four views), 6.2 in the menus |
| `game-variant-edited` (new) | 0x9 > 0xa > 0xa7 > 0x6 > 0x13 > 0x3c > 0xf > 0xa7 > 0xb2 > 0xdd (category 0x1f) > 0xdf (setting 0x16) > 0xdd > 0xb2 > 0xee > 0xf > 0x3c > 0x13 > 0x6 > 0x1e > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > [game > 0xc3 > 0x7 (0xaf) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 52 of 54 as run, 53 of 53 with the notes put right (below) | the new variant under edit read engine 1 with teams and team changes (370.2 s); the A on setting 0x16's values, one down from the current one, cleared the team changes bit (481.6 s); saved; the main menu came back with its focus on the settings; the lobby's variant engine 2 with no team bit, then engine 1 with teams and no team changes once the fifth type's first variant was picked (840.8 s: the saved one); the level at 888.1 s; the pause list's fourth entry was end game (no change teams), its dialog's B left no screen; end game's A at 1056.1 s, the finish countdown 1056.4 s to 1077.0 s (20.6 s); 5.4 frames a second in the game |
| `game-team-two` (menus-b) | as round 252's second run | 42 of 42 | the level at 580.8 s; pad 1's team 0 > 1 at 687.9 s, in its record too; pad 2's quit at 830.0 s: one team left, the finish countdown on in the same reading (208 ticks left), out at 847.6 s (17.6 s); 4.4 frames a second in the game |
| `game-team-split` (menus-b) | as round 252 | 50 of 50 | the level at 630.8 s; the handicap 0 > 1 at 809.4 s and 1 > 3 at 891.1 s, in the session's record in the same reading as the slot; end game: the finish countdown 957.9 s to 972.6 s (14.7 s); 6.2 frames a second |
| `game-link-team-host` (menus-c), `game-link-team-guest` (menus-d) | as round 252 | 32 of 32, 21 of 21 | the host's level at 528.3 s; the guest in the host's records at 704.0 s (record 1, member 1) and its own level at 713.7 s; the guest's team 0 > 1: its slot at 820.9 s, its record on its own copy at 821.2 s and **on the host's copy at 822.2 s**; its quit: the host's records 2 > 1 and the finish countdown on at 888.2 s (208 ticks left), out at 908.9 s (20.6 s); 5.7 frames a second in the game on each |
| `game-link-late-host` (menus-c), `game-link-late-guest` (menus-d) | as round 252 | 22 of 22, 21 of 21 | the host's level at 370.9 s, the guest's record at 601.6 s (its team set to 1, the record's index: no teams) and level at 615.3 s; end game: the finish countdown on at 833.2 s on the host and 833.9 s on the guest, out at 854.6 s and 851.7 s; 8.1 and 7.0 frames a second |
| `game-link-host-ends` (menus-c), `game-link-guest-stays` (menus-d) | as round 251 | 21 of 21, 14 of 14 | the guest's record at 422.4 s (in the lobby); both levels at 492.5 s; end game with the guest in: the finish countdown on at 659.8 s and 660.0 s, out at 681.3 s and 678.5 s; the guest's record gone from the host's at 724.0 s; 7.1 and 6.7 frames a second |
| `game-team-same-side` (new) | 0x9 > 0xa > 0xa7 > 0x6 > 0x1e > 0xa > 0xa7 > 0x26 > 0x1e > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > [game > 0xc3 (5.1) > 0x7 (0xa1) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 34 of 34 | both players on team 0 from the team variant's pick (532.3 s); the level at 579.9 s; pad 2's quit at 671.1 s (players 2 > 1) started no finish countdown: the game went on, and 90 s later the first player's start opened its pause screen in it; end game's A at 792.9 s, the finish countdown 793.1 s to 804.1 s (11.0 s); 11.7 frames a second in the game |
| `game-split-screen` | as round 251 | 28 of 28 | the level at 308.1 s; end game: the finish countdown 567.3 s to 578.2 s (10.8 s); 12.6 frames a second in the game |
| `game-split-screen-two` (menus-b) | as round 251, without the four end-game steps taken out after that round's run | 22 of 22 | the second player's record set to team 1 (its index: no teams); the level at 408.3 s; its quit at 559.6 s: the finish countdown on in the same reading (208 ticks left), out at 572.3 s (12.6 s); 7.2 frames a second |
| `game-split-screen-unplug` (menus-b) | as round 251 | 19 of 19 | the level at 307.8 s; end game: the finish countdown 524.9 s to 534.7 s (9.7 s); 16.2 frames a second |
| `game-link-host` (menus-c), `game-link-guest` (menus-d) | as round 252's run of the pair | 21 of 21, 17 of 17 | the guest's record at 420.0 s (in the lobby); the levels at 491.0 s and 492.6 s; the guest's quit: the host's records 2 > 1 and the finish countdown on at 658.3 s (208 ticks left), out at 671.9 s (13.5 s); 10.5 and 12.7 frames a second |

- **The runtime's own level mark works for every game script.** With
  lane 12's round 292 on main the runtime counts a level whose start
  falls between two of its looks (the tick count gone back), so the
  scripts go whole to port/play (`--level-mark runtime`, the default
  now) and the runner appends nothing. In all sixteen copies the mark
  was made at the level's tick 0, within 0.1 s of the runner's own
  reading of the level start, and every step after it was read in the
  game (476 of 478 presses on the screen named as run, the two others
  the edited variant's notes, below; 131 of 131 d-pad taps moved once).
  The runtime counted the game's level by the tick gone back in ten
  copies and by the time globals seen set up again in six (three
  guests and three split screen copies: whichever its looks met), and
  the menus' level after every game by the tick gone back. Each run's
  table gives the runtime's level lines and the mark's second;
  `--level-mark runner` keeps the old way.
- **Each copy's table shows every copy's players.** The session's
  records gave the host's table the guest's team change one second
  after the guest's own (822.2 s against 821.2 s), which round 252's
  slot reading could not show. The host sets a record's team to the
  record's index while the variant has no teams (the table's `0>1`:
  asked 0, set 1) and to the team asked once it has (all 0 after the
  team variant's pick), as the source says; the handicap goes into the
  record in the same reading as the slot.
- **Whose record is whose.** The round's first runs marked the host's
  record as the guest's own on the guest's copy: the two member fields
  are named the other way round in the source's header ("The session's
  player records"). The runner is fixed, the guests' tables of the
  three pairs run before the fix are written again with `--table-only`
  from readings with the two swapped back (the fourth pair ran after
  the fix and marks them so by itself), and the test now holds the two
  against the source lines that use them.
- **A team game ends by teams.** Four players all on one team played
  108 s with no end; with two of them moved to the second team, one of
  those leaving changed nothing (three players, two teams), and the
  other leaving ended the round in the same reading: two players were
  left, both on one team. And with two players who never left team 0
  (`game-team-same-side`), the second's leave ended nothing: only one
  team had ever had a player, so the game went on with one player until
  its end game. So the rule round 252 read as "one player left" is "one
  team left of two or more that have played", with each player its own
  team when teams are off (the two-player game without teams ended in
  the reading of the leave, as before).
- **Every option category's rows are read** (three menu-only runs,
  34 of 34, 99 of 99 and 76 of 76 presses; numbers only). A game
  type's editing screen opens its own category (0x0 to 0x8 by engine),
  the shared 0x9, its third (0x1f on) and fourth (0xd on) and the
  shared 0xb and 0xc; a lobby's game options open 0x16 on. By engine
  (the types list's order is 2, 4, 3, 7, 1, 9, 8):

  | Engine | Own category: rows' settings | Third | Fourth | The lobby's |
  | --- | --- | --- | --- | --- |
  | 2 | 0x1: 0x0 0x2 0xa 0xb 0xc | 0x20: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0xe: 0x1c 0x1d 0x1e | 0x17: 0x2 0xa 0x59 0x53 0x14 0x1c 0x58 0x5e 0x5a 0x4c 0x4e |
  | 4 | 0x3: 0x0 0x4 0xa 0xb 0xc | 0x22: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0x10: 0x26 0x28 0x27 0x29 0x2a 0x65 | 0x19: 0x4 0x5b 0x26 0x28 0x53 0x27 0x2a 0x59 0x5e 0x6f 0x58 |
  | 3 | 0x2: 0x0 0x3 0xa 0xb 0xc | 0x21: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0xf: 0x2b 0x2c 0x2d 0x66 0x64 0x2e 0x2f | 0x18: 0x3 0x5b 0x2b 0x59 0x5e 0x53 0x14 0x2f 0x2d 0x66 0x69 |
  | 7 | 0x6: 0x0 0x7 0xa 0xb 0xc | 0x25: 0x18 0x19 0x1a | 0x13: 0x44 0x45 0x46 0x47 0x48 0x49 0x60 0x6c | 0x1c: 0x7 0x47 0x48 0x60 0x46 0x6c 0x45 0x49 0x59 0x5e 0x53 |
  | 1 | 0x0: 0x0 0x1 0xa 0xb 0xc | 0x1f: 0x16 0x18 0x19 0x1a 0x6f | 0xd: 0x32 0x33 0x35 0x34 0x36 0x37 0x38 0x6a 0x6b 0x39 0x3a | 0x16: 0x0 0xa 0x34 0x36 0x35 0x3a 0x39 0x54 0x55 0x6f 0x4e |
  | 9 | 0x8: 0x0 0x9 0xa 0xb 0xc | 0x27: 0x16 0x18 0x19 0x1a 0x6f | 0x15: 0x3b 0x43 0x3c 0x5c 0x3d 0x3f 0x61 0x40 0x41 0x6d 0x6e 0x42 | 0x1e: 0x0 0xa 0x3f 0x43 0x5c 0x61 0x42 0x54 0x55 0x6f 0x4e |
  | 8 | 0x7: 0x0 0x8 0xa 0xb 0xc | 0x26: 0x16 0x18 0x19 0x1a 0x6f | 0x14: 0x4a 0x62 0x63 | 0x1d: 0x0 0x8 0x4a 0x62 0x63 0x6f 0x59 0x5e 0x53 0x15 0x58 |

  The shared ones: 0x9: 0x5a 0x10 0x11 0x12 0x13 0x14 0x15 0x68 0x69;
  0xb: 0x4b 0x4c 0x4d 0x4e 0x4f 0x51 0x52; 0xc: 0x59 0x5e 0x58 0x53
  0x57 0x56 0x54 0x55. That is 31 categories and 92 settings of the
  112 the descriptor table has places for; ten places have no
  descriptor (0x1b, 0x1f to 0x25, 0x30, 0x31) and ten settings with
  one are in no category read (0x5, 0x6, 0xd, 0xe, 0xf, 0x3e, 0x50,
  0x5d, 0x5f, 0x67). The nine categories no list entry opens here
  (0x4, 0x5, 0xa, 0x11, 0x12, 0x1a, 0x1b, 0x23, 0x24) belong to the
  engines 5 and 6, which the types list does not offer, and 0xa.
- **The no-team entry cannot be set from the menus.** Setting 0xd (bit
  5, change teams' "no team" entry) is a row of no category any screen
  opens, and no built-in variant has the bit (round 252), so with this
  data the change teams list never shows that entry; only a variant
  file made elsewhere could carry it. Setting 0x16 (bit 6, team
  changes) is a row only of the editing screens' third category, for
  every type but engine 7's, and of no lobby's game options.
- **A variant edited in the settings changes the game.** A new variant
  of the fifth type starts with team changes on (the type's defaults in
  the data set the bit over the engine's own defaults, which clear it:
  `ui_game_variant_build_default`); one down and A on setting 0x16's
  values cleared it (the runner's reading of the variant under edit,
  in the reading of the A), B on the editing screen saved it (the
  progress screen 0xee; its save folder was made with the new variant,
  at 345.2 s, before the name keyboard), the lobby's list of the
  type's variants opened on it as its first entry (saved variants sort
  first), and in its game the pause list had four entries with end
  game the fourth: no change teams. B on end game's dialog (0xaf)
  leaves no screen: the pause screen does not come back. The script's
  notes for the fourth entry, its A and the two Bs after it were
  written for change teams and are put right (lines and times kept;
  the copy as run is in the round's build folder; the table written
  again with `--table-only`: 53 of 53, the B with no screen open not
  counted).
- **The main menu keeps its last choice.** B back from the settings
  showed the main menu with the settings focused, as
  `c_main_menu_screen::v19` says: two ups from there reached split
  screen. The scripts check now follows the focus through a script's
  main menu steps and refuses an A or start with it on the campaign.
- **Four views cost frames.** The four-player split screen game ran 2.0
  frames a second (two players 4.4 to 11.7, one 5.4 to 16.2, a system
  link copy 5.7 to 12.7: the higher rates late in the round, with fewer
  copies running at once), so its finish countdown took 26.8 s for its
  7 s of ticks. Every tap was still read on its screen at that rate.

## What round 252 reached

Round 252 ran six new game scripts (one of them twice) and round 251's
system link leave pair again, on main's port/play and port/runtime (the Vulkan backend,
`--port-opt 3`, no file trace, `--xbe`, the cache drives kept per tag),
with the readings of "Teams, the handicap and the end of a game". No
run faulted or stalled.

| Path | Screens in order (in the game in brackets) | Presses on the screen named | The game |
| --- | --- | --- | --- |
| `game-team-split` | ... 0x1e > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > 0x17 > 0xde (category 0x16) > 0x17 > 0xce > 0xe > [game > 0xc3 > 0xc6 > 0xc3 > 0x2d > 0xc3 > 0x2d > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 50 of 50 | the lobby's variant engine 2 with no team bit, then engine 1 with teams and team changes once the fifth type's first variant was picked (432.3 s); the game options' eleven rows hold settings 0x0, 0xa, 0x34, 0x36, 0x35, 0x3a, 0x39, 0x54, 0x55, 0x6f and 0x4e (no 0x16 among them); the level read at 629.2 s (the lobby's A at 618.1 s); change teams (0xc6) at 715.5 s as the pause list's fourth entry, B back to the pause screen; the handicap 0 > 1 at 807.6 s and 1 > 3 at 889.3 s, each A closing the page back to the pause screen, the second page opened on 1; end game's A at 956.3 s, the finish countdown on at 956.6 s (208 ticks left) and out at 976.9 s (20.4 s), the post-game statistics at 977.6 s; 6.4 frames a second in the game |
| `game-link-late-host` (menus-c) | ... 0xd > 0xe > 0xe7 > [game > 0xc3 > 0xc3 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 22 of 22 | alone in its lobby, A at 360.2 s started the game (the level read at 372.2 s); the session's members 1 > 2 at 609.9 s and players at 610.1 s as the guest joined; end game at 834.3 s: the finish countdown 834.5 s to 847.3 s (12.8 s), the post-game statistics at 847.8 s; its B there at 924.3 s took both copies back to its lobby; members 2 > 1 at 1007.7 s; 9.4 frames a second |
| `game-link-late-guest` (menus-d) | ... 0xd > 0xcc > 0xe > 0xe7 > [game > 0xc3 > 0xc4 > 0xc3] > 0x10 > 0xe > 0x7 (0x8b) > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 16 of 17 as run, 21 of 21 with the notes put right (below) | the host's game listed while going; A at 601.1 s: the joining screen 0xcc and the session manager's joining state (5) at once, a member of the host's session (2 members, 2 players) at 601.7 s, the host's lobby screen at 601.8 s, the joining screen 0xe7 and its own level at 612.0 s (11 s after its A); its pause screen and player settings page; the post-game statistics at 839.6 s with the host's; back in the host's lobby at 916.1 s with the host's B; its B there gave the leave choice 0x8b, whose first choice took it to the games list; 7.8 frames a second |
| `game-link-host`, `game-link-guest` (round 251's leave pair, again) | as round 251 | 21 of 21, 17 of 17 | the guest's quit at 658.3 s (host's clock): the session's members 2 > 1 and the finish countdown on in the same reading (209 ticks left), out at 671.1 s (12.8 s), the post-game statistics at 671.3 s: the rule above, read |
| `game-team-two`, first run | ... 0x1e > 0xa > 0xa7 > 0x26 > 0x1e > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > [game > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > [a second game > 0xc3 (pad 2's, 5.1) > 0x7 (0xa1)] > 0x10 > 0xe > ... > 0x6 | 34 of 42 | the lobby opened on the last run's variant (engine 1, teams: kept in the cache's preferences, below), and the game types list focused there, so three ups picked engine 4 (team changes only, no teams): no change teams in the pause list, and the fourth entry was end game, whose dialog's down and A ended the game (705.0 s); pad 2's start, written for the game, then landed on the lobby and started a second game (the scripts check refuses a signed-in pad's A or start written for a lobby for this reason; steps after the level mark are taken as the game's), in which pad 2's quit at 829.4 s signed it out and started the finish countdown in the same reading (208 ticks left), out at 843.3 s (13.6 s) |
| `game-team-two`, again (the kept preferences reset) | ... 0x1e > 0xa > 0xa7 > 0x26 > 0x1e > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > [game > 0xc3 > 0xc6 > 0xc3 (pad 2's, 5.1) > 0xc6 (5.1) > 0xc3 (5.1) > 0x7 (0xa1, 5.1)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 42 of 42 | the lobby opened on the default variant (engine 2, no teams), engine 1 with teams and team changes from the fifth type's first variant (532.4 s), the level read at 580.6 s; pad 1's change teams (the pause list's fourth entry), down and A: its slot's team 0 > 1 in the reading of the A (687.9 s), and the A closed the page and the pause screen at once; pad 2's change teams in window 5.1, its B back to its pause screen and B again closed it; pad 2's quit at 829.6 s: signed out, the finish countdown on in the same reading (209 ticks left), out at 844.3 s (14.5 s); 5.8 frames a second in the game, 8.4 in the menus |
| `game-link-team-host` (menus-c), `game-link-team-guest` (menus-d) | host: ... 0xd > 0xe > 0x17 > 0xcf > 0xd0 > 0xe > 0xe7 > [game > 0xc3 > 0xc6 > 0xc3] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6; guest: ... 0xd > 0xcc > 0xe > 0xe7 > [game > 0xc3 > 0xc6 > 0xc3 > 0x7 (0x37)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 | 32 of 32, 21 of 21 | the host alone picked the fifth type's first variant (engine 1, teams and team changes, 479.4 s) and started (the level at 527.0 s); its change teams page and B, B back; the guest's A on the going game at 701.2 s, the host's members 1 > 2 at 702.2 s, the guest's level at 715.7 s (14.5 s after its A) on the host's variant; the guest's change teams, down and A: its slot's team 0 > 1 (823.2 s), the page and pause screen closed; its quit at 888.7 s: out of the session at 889.0 s, the host's members 2 > 1 and the finish countdown on at 889.4 s (207 ticks left), out at 910.6 s (21.1 s), the host's post-game statistics; 6.9 frames a second in the game on each |

- **A kept cache keeps the console's preferences.** port/play's `--cache`
  keeps the game's z: drive, where the game writes its preferences
  (`z:\preferences.dat`, src/unknown_120d80.cpp: 508 bytes, rewritten as
  each game started); `function_19a728` keeps the name of the session's
  new variant there (`function_120e40`), so the next run's lobby opened on
  the last game's type. Since round 252 the runner deletes that one file
  from the kept cache before each run (`reset_preferences`; never a map
  copy, and never while another run holds the cache's lock), and the
  table's settings say `preferences: reset`, `none kept` or `in use`.
- **A game a guest joins while it goes.** The games list shows the
  host's game while it is going, and A on it goes the same way as a
  lobby's join (the joining screen 0xcc, the host's lobby), then at once
  through the session joining screen (0xe7) into the game, without the
  host doing anything. The guest's game clock starts from 0 (its time
  globals set up again: lane 14's port/online README says the same of
  its whole-game test's late client), and the runtime's own level count
  saw that one (level 2 at 611.9 s), where it saw no other level change
  of these runs (round 251's request 1).
- **The host's B on the post-game statistics takes both copies back to
  its lobby**, so the guest's B, timed for the statistics, met the lobby
  and opened its leave choice (0x8b) there; its notes from that step on
  are put right (the run's times and lines kept; the copy as run is in
  the round's build folder) and the table written again with
  `--table-only`.
  The two team scripts' notes for the change teams A and the B after it
  say now that the A closed the pause screen too (lines and times
  kept), and their tables are written again the same way.
- **Change teams.** Every built-in variant (39: engine 2 nine, 3 six, 4,
  7, 8 and 9 five each, 1 four) has team changes allowed (bit 6) and none
  the no-team entry (bit 5); teams are on in all of the engines 1, 8 and
  9's, none of 7's, and two of each of 2, 3 and 4's. So a team type's
  variant picked in the lobby brings change teams into the pause list.
- **A team picked.** On change teams, down and A moved the player to the
  next team (the slot's team 0 > 1 in the reading of the A; every
  player started on team 0), and the A closed both the page and the
  pause screen; B on the page goes back to the pause screen. A second
  split screen player's change teams opens in its own window (5.1), and
  a system link guest that joined the team game while it went has the
  page too. A copy reads only its own players' slots: the host's table
  does not show the guest's team.
- **The finish countdown** came on for each end game and each leave
  that left one player, in the same reading as the leave, with 207 to
  209 of its 210 ticks left, and ran out 12.8 to 21.1 s later: the game
  ran 10 to 16 ticks a second against its 30 (21.1 s on the system link
  team host), which is why round 251's games ended 18 to 21 s after a
  leave.

## What round 251 reached

Round 251 started games from the menus on main (the Vulkan backend,
`--port-opt 3`, no file trace, `--xbe`, the cache drives kept per tag),
on the lobby's own default map (on system link the map port/online's
README calls map J; the split screen lobby's was not compared with it), and
read the screens a game brings. Every in-game screen the pause list
offers opened and closed as the source says, and no run faulted or
stalled.

| Path | Screens in order (in the game in brackets) | Presses on the screen named | The game |
| --- | --- | --- | --- |
| `game-split-screen` | ... 0x1e > 0xe > [game > 0xc3 > 0xc8 > 0xc3 > 0x2d > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 28 of 28 | the countdown 11 s (lobby A at 297.3 s, in game at 308.4 s), the level read at 308.7 s; 6.7 frames a second in the game; end game's A at 568.2 s, the post-game statistics at 590 s, B there back to the lobby |
| `game-split-screen-two` | ... 0x26 > 0x1e > 0xe > [game > 0xc3 (pad 2's, window 5.1) > 0xc3 (pad 1's, 5.0) > 0xc3 (pad 2's) > 0x7 (0xa1)] > 0x10 > 0xe > ... > 0x6 | 22 of 26 as run (the four end-game steps after the leave met the post-game statistics) | two views; the second player's leave at 560.8 s signed it out (players 2 > 1), and the game ended by itself at 578.8 s |
| `game-link-host` (menus-c) | ... 0xd > 0xe > 0xe7 > [game > 0xc3 > 0xc4 > 0xc3] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 21 of 25 as run (the same four) | the session 2 members > 1 at 659.7 s (the guest's leave) and the game ended by itself at 683.2 s; 5.2 frames a second |
| `game-link-guest` (menus-d) | ... 0xd > 0xcc > 0xe > 0xe7 > [game > 0xc3 > 0xc4 > 0xc3 > 0xc3 > 0x7 (0x37)] > 0xb6 > 0x6 > 0x7 (0x30) > 0x6 | 17 of 17 | its quit took it out of the session and to the main menu at 662.2 s |
| `game-split-screen-unplug` | ... 0x1e > 0xe > [game > 0xc3 > 0x8 (0x1c) > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 19 of 19 | the unplug at 398.4 s opened the reconnect OK dialog 0x1c in channel 0 at once, over the game; it stayed until A after the plug; the third gamepad's start and A in the game opened nothing and signed no one in (the player slots kept pad 1 alone): a split screen game takes no new player; the level read at 308.4 s and the menus' at 538.7 s |
| `game-link-host-ends` (menus-c) | ... 0xd > 0xe > 0xe7 > [game > 0xc3 > 0xc3 > 0x7 (0xaf)] > 0x10 > 0xe > 0xb6 > 0xd > 0x1e > 0x6 > 0x7 (0x30) > 0x6 | 21 of 21 | end game's A at 658.2 s with the guest still in: the post-game statistics at 668.5 s; B there back to the lobby at 765.2 s, where the session's members went 2 > 1 at 722.4 s (the guest's leave) |
| `game-link-guest-stays` (menus-d) | ... 0xd > 0xcc > 0xe > 0xe7 > [game > 0xc3] > 0x10 > 0x7 (0x98) > 0xd > 0x1e > 0x6 > 0x7 (0x30) | 14 of 14 | the host's end game brought it the post-game statistics too (669.1 s); its B there gave the leave choice 0x98, whose first choice left the session to the games list (0xd), not the main menu |

- **The runtime's level count missed every level change** of these
  runs (the reason under "A game start"): its log names level 1 at the
  start and no other, where the runner read the game's level at 308.7 s
  (tick 1) and the menus' again at 590.4 s (tick 0). The first run, with
  the steps on the runtime's mark alone, had no press after the lobby's
  A reach the game in 530 s of play; the runner's own reading fixed it.
- **A game ends by itself when a player leaves and one is left**, on
  split screen (18 s after the second player's leave) and on system link
  (21 s after the guest's), with the post-game statistics as after an
  end game; the source's rule for it was not traced this round. The
  scripts were trimmed after the runs (the steps that met the post-game
  statistics are gone; the later steps keep their seconds).

**The second-player scripts straight through port/play.** Lane 3's
reader with the pad word is on main since its round 397, so round 251
ran every second-player script once through main's port/play as it is
(no copy, no follow setting): `split-screen-two` 17 of 17,
`split-screen-four` 27, `split-screen-pick` 25, `split-screen-unplug-two`
16, `player-two-pages` 36, `lobby-join-in` 18, `lobby-pick-saved` 22,
`lobby-hand-over` 16, and with `join-host-waits` (14 of 14 each time)
`join-guest-four` 33, `join-guest-join-in` 24 and `join-guest-pick-saved`
28: 304 of 304 presses, 124 of them pads 2 to 4's, and 59 of 59 d-pad
taps moved once, the same press for press as round 250's runs through
lane 3's then-unlanded reader, with the same save counts and session
manager states as one of round 250's runs of each, and no stop.
The three-copy lobby (`join-host-squad` 20 of 20, `join-guest-two`
20, `join-guest-third` 17, on menus-c, -d and -e) ran straight too:
57 of 57, pad 2's 5 presses on the second copy among them, the squad
leader screen (0xb1) twice on the host, as in rounds 248 and 249 through the
followed copy.

## What round 250 reached

Round 250 ran, from this tree on main, the seventeen scripts round 249
had not run there: every single-player path (the variants, their options
and every game type's, the lobbies' game types and options, the profile
and multiplayer pages, the signed-in profile's refused delete, an unplug,
both online choices, system link with and without the native network)
and the pair where the host leaves. On the user's data, with no fault, no
crash and no guard stop, **442 of 442 presses came on the screens their
comments name** and 124 of 124 taps moved the focus once (15 of them
counted by the runtime's release only); each run was still going at its
time limit except `online-settings` (below). Every script reached the
screens, categories and save counts its earlier runs had (rounds 241 to
245, before main had the second player): the variant categories of the
seven game types (`variant-types-a`: 0x3, 0x22, 0x10; 0x2, 0x21, 0xf;
0x6, 0x25, 0x13; `variant-types-b`: 0x0, 0x1f, 0xd; 0x8, 0x27, 0x15;
0x7, 0x26, 0x14; saves 0 to 4), a lobby's game options (0xde: 0x19 on
split screen, 0x17 and 0x18 on system link) and their settings (0xdf),
squad privacy (0x19), the multiplayer pages (the model, four colours and
both emblem screens), OK dialog 0x57 for the signed-in profile's delete,
OK dialog 0x1c for the first pad's unplug (on the main menu and on the
settings), and OK dialog 0x3b for system link with no network. When the
host leaves (`join-host-leaves.txt` with `join-guest-stays.txt`), the
member's session goes through state 8 to state 5 with one member and one
player, as in round 245. The progress screen after a variant's edit
(0xee) is on top for about a tenth of a second, so a reading can miss it
(once in `variant-types-a`, whose variants list then came as after its
other two edits).

`online-settings` ends as before: the online dialog's network settings
choice asks for the console's network configuration page, and the port's
runtime ends the program with status 0 there. That is the only end the
port can give: the game's launch helper (`function_2238f4`,
src/unknown_22376b.cpp) never returns, as it waits in a loop after the
launch call, so a launch call that returned would leave the game hung.

**A second player through lane 3's reader.** Lane 3's round 397 (not on
main) teaches port/play's reader the pad word. Round 250 ran every
second-player script but the three-copy lobby's through it (a scratch
tree with lane 3's port/play and this tree's other folders), so each went
to port/play as it is, with no copy and no follow setting. The game took
every step of pads 2 to 4, but the first run's table (`lobby-hand-over`)
gave those presses to the first pad's reads (6 of 16 "not read"):
port/play's report now gives the pad as a field of its own, and the
runner read only the prefix. With the runner fixed (`report_pad`), the
same run's table gave 16 of 16, and the other runs gave what round 249
gave through the followed copy, press for press and pad for pad
(`split-screen-two` 17 of 17, `split-screen-pick` 25, `split-screen-four`
27, `split-screen-unplug-two` 16, `player-two-pages` 36, `lobby-join-in`
18, `lobby-pick-saved` 22, and with `join-host-waits` (14 of 14 each
time) `join-guest-join-in` 24, `join-guest-pick-saved` 28 and
`join-guest-four` 33: 304 of 304 presses, 124 of them the other pads'),
with the same player slots, sessions and save counts, and the same
screens but for the leave dialog's one-reading return at a guest's leave
(round 249, below). The test suite passes with either reader. So once
lane 3's round 397 is on main, the runner gives port/play each script as
it is with no change here.

Over rounds 249 and 250, main has reached 46 of the 47 screen ids seen
since round 239 (all but 0xda, the campaign options, which only a guard
stop ever met; lane 3's path), with dialogs 0xb, 0x1c, 0x1d, 0x23, 0x30,
0x3b, 0x57, 0x70 and 0x8b. The other 28 ids need Xbox Live, a game start,
the campaign, the start-up legal notice, or a menu entry this build does
not have, as round 246 lists.

## What rounds 248 and 249 reached

Round 248 was cut off early; it wrote `lobby-pick-saved`, `join-guest-four`,
`join-guest-pick-saved` and `join-host-waits` and ran the first three from
the preview tree (all presses on the screens named). Round 249 ran every
second-player script, and some of the others, from this tree on main
itself: lane 12's round 283, lane 3's round 395 and the game source's fix
of the stop round 247 found (`g_54eae8` read through the player slots,
main since 2026-12-16) are all on main. Every run was on the user's data,
with no fault, no crash and no guard stop, and every press came on the
screen its comment names.

- **The stop is gone** (`lobby-join-in.txt`, 18 of 18 presses on the
  screens named; `join-guest-join-in.txt`, 24 of 24, with
  `join-host-waits.txt`, 14 of 14). The second pad, signed in from the
  lobby with the profile the list opens on (a built-in one: its slot holds
  handle 0x1ee00000, controller 1, session user 1), now signs itself out
  with its B: its slot is cleared and the first player's kept (players 2
  to 1; on the system link host 3 to 2). So both scripts take the lobby's A
  again after that B: the second pad's A opens its profile choice again
  (0xa), A signs it in again with the same profile (the list opens on it),
  and its B signs it out again. The first player's B then leaves the
  split screen lobby (`function_199e3c`), and on the guest gives the leave
  choice (0x8b; up and A: the host read one member again).
- **The first player leaves, the second stays** (`lobby-hand-over.txt`,
  new, 16 of 16). With two signed in, the first pad's B signed only that
  player out (its slot cleared, the second player's kept, players 2 to 1),
  and the lobby stayed with the second player. Its B left the lobby, its B
  on the sign-in went back to the main menu, and its B there opened the
  sign-out dialog (0x30), which its own B closed: the dialog is now for the
  second pad's controller (round 247 met it for controller 0, which the
  second pad could not answer). The main menu then took the second pad's
  taps (up, down: one move each).
- **A saved profile picked from a lobby** (`lobby-pick-saved.txt`, 22 of
  22; `join-guest-pick-saved.txt`, 28 of 28, with `join-host-waits.txt`).
  The second pad made a profile on the sign-in and signed out again; in the
  lobby (split screen, or a system link guest's after the join) its A
  opened its profile choice on the profile it made (handle 0x1ec00100,
  controller 1, session user 1), A signed it in (the host's session: two
  members, three players) and its B signed it out. Round 248's preview run
  of `lobby-pick-saved` (before the fix) did the same: a slot the sign-in
  screen's keyboard had set up was never at fault.
- **Four players on a system link guest** (`join-guest-four.txt`, 33 of 33,
  with `join-host-waits.txt`, 14 of 14). The guest's pads 2, 3 and 4 each
  made a profile of their own on its sign-in (four save folders; the slots
  held four handles, controllers 0 to 3), the guest joined the host's game
  with four players (the host's session: two members, five players), the
  fourth, third and second players' B each signed their own player out (5,
  4, 3, 2 players on the host) and the first player's B, up and A left
  (the host: one member, one player; its B at 840 s left with no dialog).
  The leave dialog closes a reading after the online task above it, so the
  tops read 0x7 again for under a second there.
- **The other second-player scripts on main** (`split-screen-two` 17 of 17,
  `split-screen-pick` 25 of 25, `split-screen-four` 27 of 27,
  `split-screen-unplug-two` 16 of 16, `player-two-pages` 36 of 36): the
  same screens, slots and sessions as round 247 on its preview tree.
- **Menu frames on main are faster**: median 0.11 to 0.21 s a frame (0.30
  s for `online`), the slowest under 1 s, where round 247's preview tree
  had 0.21 to 0.52 s and up to 3 s.
- **The three copies on main** (`join-host-squad` 20 of 20,
  `join-guest-two` 20 of 20, `join-guest-third` 17 of 17): the host's
  session read three members and four players, its B opened the squad
  leader screen (0xb1) twice, A on its first entry made that player's copy
  the leader, and the host's B gave the leave choice (0x8b), as in round
  246.
- **The other paths checked on main** (`settings` 12 of 12, `profiles` 21
  of 21, `profile-pick` 13 of 13, `split-screen` 12 of 12, `online` 10 of
  10, `online-native` 10 of 10, `system-link-native` 15 of 15,
  `controller-pages` 31 of 31, `lobby-settings` 30 of 30, and the first
  join pair, `join-host` 14 of 14 with `join-guest` 17 of 17): the same
  screens as before. The online entry still declines politely with no
  network service (choice dialog 0x23, which B closes).

Round 249 in all: 28 runs of 26 scripts, 546 of 546 presses on the
screens named (129 of them another pad's), 118 of 118 taps moved the
focus once, 38 screen ids and 7 dialog ids, none new: over rounds 239 to
249 still 47 of the 75 ids the source names, and the other 28 need what
round 246 lists (Xbox Live, a game start, the campaign, the start-up legal
notice, or a menu entry this build does not have).

## What round 247 reached

Every run of this round was made from a preview tree again
(`build/menus/preview/`: this tree with lane 12's round 283 and lane 3's
round 395 laid over it, as "A second player" says; neither is on main yet),
on the user's data, with no fault and no crash. The runner reads the four
player slots since this round (above), so each table says which profile
each pad holds.

- **Four players** (`split-screen-four.txt`, 27 of 27 presses on the
  screens named): gamepads 2, 3 and 4 each signed in on the split screen
  sign-in with a new profile of their own (four save folders; the slots
  held four handles, files 0 to 3), the first pad's A opened the lobby with
  one member and four players, and the fourth, third and second players'
  B each signed their own player out (4, 3, 2, 1 players), the first
  player's B left.
- **The second player's edit pages** (`player-two-pages.txt`, 36 of 36):
  the new profile's edit menu (0x26) answered the second pad alone, and
  every page it opens came up and closed on that pad: the controller
  settings (0x27) and their thumbsticks (0x29), the multiplayer settings
  (0x2f) and their model (0x34), the voice output (0x37), the voice mask
  (0x36), appear offline (0x3a) and the subtitles (0xf2).
- **A second player signs out and in again** (`split-screen-pick.txt`, 25
  of 25 presses on the screens named): the second pad's B on the sign-in
  opened the sign-out dialog (0x30) for that controller alone, up and A
  signed it out (its slot cleared), and its A opened its profile choice
  again. The list (`function_24a190`) had three entries there: the
  new-profile entry, the profile it made, and one built-in profile (handle
  bit 21 set: 0x1ee00000). It opens with the focus on the profile that
  controller used last (`function_249fcc`, through `function_120e20`), not
  on the first entry, and it wraps at both ends. The round's runs mapped it
  on the title screen's list (`profile-pick.txt` and four scratch
  variants): one down gave the built-in profile, two, five and eight downs
  and one up the new-profile entry (the name keyboard), three downs the
  profile made before; the second pad's list did the same (one down: the
  built-in profile; one up and eight downs: the keyboard). So both scripts
  now take three downs, back round to the profile made before (rounds 242
  to 246 took one down in `profile-pick.txt`, which signed in with the
  built-in profile). With three downs the second pad signed in again with
  the profile it made (its slot: that profile's handle, controller 1), and
  its B in the lobby then signed out its own player; `profile-pick.txt`
  signed in with the profile made before (13 of 13).
- **The second pad unplugged** (`split-screen-unplug-two.txt`, 16 of 16):
  on the sign-in with two signed in, the second pad's removal opened OK
  dialog 0x1d over it at once (round 244: 0x1c for the first pad), the
  plug put it back, and the second pad's A closed it; the player stayed
  signed in.
- **A second player signs in from a lobby** (`lobby-join-in.txt`, and
  `join-guest-join-in.txt` with `join-host.txt` on a system link guest).
  The lobby takes the A of a controller that is not signed in and opens
  its profile choice, which has no new-profile entry while a session is
  there, so A on the first entry signed the second pad in with the first
  built-in profile (on the guest, the host's session read two members and
  three players). **The stop:** that player's B then signed the *first*
  player out (its slot cleared, the session's players 2 to 1), and the
  second player stayed signed in. The slot reading gives why: the second
  slot's sign-in profile object names controller 0. The profile list's
  handler (`c_list_24a64d::function_24a30e`, src/unknown_24a2e7.cpp) sets
  up the profile it signs in through `g_54eae8[controller]`, which the game
  source defines as a global of its own (src/unknown_1a2ca7.cpp,
  `byte g_54eae8[4][0xc70]`), where retail's 0x54eae8 is 0x54e8e0 + 0x208:
  the `profile` field (`s_player_slot_sign_in_view`, +0x208) of the slot
  array `g_54e8e0`. So the copy is initialised with controller 1 and signs
  slot 1 in, while slot 1's own profile object, which the lobby's B signs
  out (`function_2511b6`, `function_251242`, `sign_out`), still names
  controller 0 and signs that controller out. A second player who signed
  in through the sign-in screen's keyboard has that object set up (the
  reading gives controller 1), so a later pick through the same list
  signs out right (`split-screen-pick.txt`). The first runs pressed A
  again on the lobby after the B; with the second player still signed in
  that was the lobby's start entry, and the guard stopped each run at the
  countdown flag (three runs, no game start). The final scripts carry on
  past the stop: the second player, now the only one signed in, leaves
  with its B again (`function_199e3c` on split screen: online task, the
  sign-in; on the guest, with the host's copy in, the leave choice 0x8b
  and up, A: the host read one member again), and its B goes back out to
  the main menu. There its B opens the sign-out dialog for controller 0
  (`show_dialog` takes the same object's controller), which the second
  pad cannot answer, so the dialog stays up: the same cause again
  (`lobby-join-in` 14 of 15 presses on the screens named, the guest 20 of
  20, the host 14 of 14, leaving with no dialog).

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

`python3 port/menus/test.py` (Python 3, standard library; clang for
eighteen checks). It clears every `HALO2_PORT_DRIVE_*` setting first and
needs no game data. 85 checks (four new in round 277, six in round 276, two in round 275, eleven in round 274, seven
in round 273, four in round 272, seven in round 271, four in round 257, two in round 256, two
in round 255, one in round 254, two in round 253, four in round 252, two in
round 251), four at a time (`-j N` for another number),
which pass with this tree's port/play reader (lane 3's, which knows taps
since its round 395 and the pad word since its round 397, on main since
round 251's base), with the older one that knew none (rounds 246 to 248 ran
them in both; round 249 on main), and with lane 3's round 397 reader from a
scratch tree (round 250):

- since round 277, the player's saves: a small 32-bit program makes the steps of a
  save, a rename and a delete under the disk library, and `saves.py` must name the
  steps that lose one; saves are copied, damaged in each of the six ways and put
  right by a stand-in program, the first ones left alone, and a run finds the folder
  its script asks for; each gamepad at one screen is measured by itself, and another
  player's view, walk or button that stirs meanwhile is caught; and on a made-up map
  with vehicle places what stands at each and how long an empty one waits are held to
  the settings, a place another game type uses left out; and a sweep of the look or the
  turn that fewer than 12 drawn views fell in is made again (three times at most);
- since round 276, a player's settings: every place `settings.py` reads in the game
  is where the source's own structures put it; a level played by a small stand-in of
  the game, at even and at slow frames, shows each setting doing what it says, and
  one setting at a time doing something else is caught; a variant is held to the one that was kept, a setting
  left as it was is named, and the shared pages count together; a path's kept saves
  go on to the paths that need them, on each program its own, and never to a path
  that did not ask; and a press is timed from the game's read of it to the
  first picture made after the screens or the row changed;
- since round 276, a start in the game that waits until the screen the step before
  it closed has gone, however long that takes;
- since round 274, the whole set, with a stand-in for the runner: every script
  is in a group, and a script that plays with other copies is with the very
  partners its settings name; no more than three copies at a time; no two runs
  at once on one link tag or one map cache, and the path that fills the cache
  before any other that starts a game; a path that fails once and then goes
  right is good "run 2", one that fails twice makes status 1 and comes first in
  the table with its first wrong step; a set stopped half way ends with status
  130, and `--resume` plays only what is left; and one whose runs leave no table
  gives up after three with status 2;
- since round 274, the Windows program: a stand-in for lane 6's harness and a
  small program with a map of its own, read through `run.py --windows` like a
  game, from its command to its table (one that goes as written, and one that
  dies half way, with its end in words); the harness's commands themselves, and
  the options that do not go together; and a press's own time, with a report that
  notes each one late by another delay;
- since round 275, a tap known only by the runtime's release, with the row it led
  to read at the moment the tap was noted or shortly before: it is held to the row
  from before the runner made it; and a
  main menu that opens on the last run's choice, with the runner's own moves to the
  script's row, and none on fresh preferences or when the menu shows again;
- since round 274, a second game's start: held in the copy that starts it and in
  one that only waits until its level has begun and the joining screen is gone,
  with the lobby still on top for a moment of it, and not made in the level
  behind the lobby;
- since round 274, the pictures: a missing line, a cut line and a moved row are
  each called different, and a moving backdrop alone or its thin rows of dashes
  are not; and a press waits
  until a picture drawn since its screen came is there;
- every script reads with no problem (the lines port/play's reader cannot
  read with the runner's reader, the rest with lane 3's, the runtime's
  format), has a first comment line,
  names a screen id in brackets on every step, keeps time order, and starts
  with port/play's three presses (the first no earlier than lane 3's);
- every d-pad move is a tap (no held d-pad press or `down`), with a time
  in seconds, and the next press comes 4 s after it at least; a tap of A
  only right after a d-pad tap; the runner's reader refuses a tap with a
  `+` time, a time in reads, no button or a button the game does not name;
- no script chooses the campaign: no A or start on the main menu before
  a d-pad move, and since round 253 none with the menu's focus on its
  first entry, the focus followed through each script by the source's
  own rule (five entries that wrap, and the menu selecting its last
  choice when it shows again: `c_main_menu_screen::v19`, so after B back
  from the settings the focus is on the settings); no script can start a lobby's game (the
  lobby and squad settings rules above, also tried on eighteen refused
  sequences, X on a lobby among them, and on nine allowed ones, X on the
  squad settings among them); since round 247 the rule follows each pad:
  a second pad's A on the lobby is its sign-in while it is signed out
  (the lobby's list starts nothing for a controller not signed in), it
  counts as signed in from its first press on a profile choice or name
  keyboard until its B on the lobby or its A on a sign-out dialog after a
  move there, and a signed-in second pad's A on the lobby is refused (its
  d-pad move or B there leaves the first player's focus not known); since
  round 249 also a second pad that signs in, out and in again from the
  lobby (its A refused once signed in again), and the first pad's A after
  its B signed the first player out with the second still in;
  A/B/X/Y/start holds and their spacing as above;
- the `# menus:` settings line: what is passed on and what is refused;
- since round 251, the game-start scripts: only a script whose settings
  give `--game-start` (no value) takes a lobby's start entry (a guest's
  game starts from its host: its A on the games list), and X on a lobby
  stays refused there too; each has one `level mark` after that A, every
  step after it is a tap, a plug or an unplug at `+SECONDS` (counted from
  the mark: `level_offsets`), 4 s apart but for an A right after a d-pad
  move, and it names a cache (`--cache`) of its own for its link tag; a
  pad plugged in during the game needs no time before it; since round 256
  an A on a lobby after the mark is allowed as a second game's start, and
  only as the first pad's next press after its B on the post-game
  statistics (the lobby that B opens afresh); since round 257 also the
  way to another game type from that lobby (one d-pad right and A for its
  second entry, and, once a variant was picked, one d-pad left and A for
  the start entry), and an A on the games list after the mark, the join
  of a copy that has left its own session, right after the move down to
  the game;
- since round 272, the row in focus: from a stand-in memory laid out as the
  game's (a list scrolled past its screen, entries of the pool not in use, an
  empty list, buttons with a text between them, a widget inside an item, and
  no reading for a focus left on another screen or an item whose datum the
  pool no longer holds), its offsets with the window's under the console's
  layout (clang), and the bracket's forms held to the last reading before the
  game's read; in the whole path check below, a run on the right screens
  with another row in focus and one with a row missing are both called
  wrong; and every row a script names is one of its list's, with the rows
  the game source makes that list with (`LISTS`), and follows a tap up or
  down by one, round the list's ends, and none on the lists that open on a
  row picked at random. A stand-in game that does not build is
  a failure now, not a skipped check, where clang builds 32-bit programs; and
  a row that stays unreadable is none, not the last one read;
- since round 271, that a path is called good only when all of it went as
  its script is written: ten stand-in runs side by side (a good one, a
  press that never came, a last press the game did not read, a fault, a
  wrong last screen, a black picture, no report over an older good table,
  half a report, another row in focus, a row missing),
  of which one is good, status 1, then the good one alone, status 0; the
  `--ends` setting; a press that names no screen still held to being read;
  no game left running after an error of the runner's or
  by a harness that ignores SIGTERM; the guard's stop of a game it cannot
  see; and every screen the source names either on some script's way or in
  the list of those that are not ("The screens no path opens");
- since round 252, the readings of teams, the handicap and the finish
  countdown: their offsets under the console's layout (clang: the
  session's variant, the variant's engine and flags, the slot's team and
  handicap, the finish countdown's flag and ticks, the saved game
  cache's built-in files); the three team bits from the source (the
  pause list's view of the flags has `flag0`, `flag5` and `flag6` at
  bits 0, 5 and 6 and offers change teams on (`flag0` or `flag5`) and
  `flag6`, `g_470828`'s descriptors 0xd and 0x16 write bits 5 and 6 of
  +0x48, the defaults clear both, and the finish countdown is 7 s); and
  the readings from a stand-in memory laid out as the game's (the
  session variant only while the session is live, a slot's team and
  handicap, the finish countdown and the tick, a game options screen's
  rows through the tag table, the built-in variants without the
  profiles and none read past the cache's 101), with the table's words,
  the change key (the tick and the ticks left are not changes) and the
  finish countdown's lines;
- since round 253, the session's player records: their offsets under
  the console's layout (clang: the mask and the records in the session,
  a record's size, member, slot and two property blocks, the team and
  the handicap in a block, this copy's member and the host's), and the
  source's writers (the player's own copy writes the first block and
  the host the second; the membership's local and host masks; the
  slot's handicap and team in the record a copy sends; the host's rule
  for the team it sets; the rule that ends a team game counting each
  team once); and from the stand-in memory two records in use, one
  with no team asked and team 0 set, with the table's words; since
  round 254 also the leader's member (clang: its offset; the source's
  end game test and the leader falling back to member 0), read from the
  stand-in memory on the host's copy, a guest's and the second guest of
  a take-over (the leader's records `l`, the host's `h` on its own), and
  a reading kept before round 254 (no leader) written as before;
- since round 254, the system link games' order: the three-copy team
  game, the host's quit with one guest and with two keep their steps in
  the order the game needs, each counted from its own copy's level start
  (the third copy joins first, the host starts 60 s after the second
  join, the team picks before the first quit, the quits 60 s apart, the
  host's post-game B after the finish countdown, the guest's
  post-game B 60 s after the host's quit, the handicap 40 s before the
  leader's end game, the leader's post-game B after the other guest has
  left, and since round 257 each guest's close of its pause screen 5 s
  before the host's quit), and each copy names the other copies' bases;
- since round 253, the variant under edit: its place in the window
  manager under the console's layout (clang, with the flags' offset in
  a variant), and from the stand-in memory its engine and bits read
  only with an editing screen (0xb2, 0xdd, 0xdf) on top and no live
  session (not on a lobby's game options), a bit change as a new
  reading, and the table's words;
- since round 253, the level mark: whether a runtime source has lane
  12's count of a level between two looks; the dry run's command for a
  game-start script (whole and unfollowed, whatever the runtime); since
  round 255 a run of one on a runtime without the count refused before
  the harness is called, and `--level-mark` refused as an option the
  runner no longer has; the runtime's level lines and its making of the
  mark read from a stand-in report, the table's two lines (and no line
  of the runner's own level readings), and the words for a table kept
  from rounds 251 and 252; and in the guard check below the run on the
  runtime's mark (no copy written, the table saying the mark was not
  made, since the stand-in has no runtime) and a `--table-only` rewrite
  that keeps the run's own level mark setting;
- since round 255, the order of the round's system link games: the lead
  handed to a guest in the lobby (each copy names the other two's bases;
  the third copy joins before the second, whose player is then the last
  record and the squad leader list's first entry, the list's last-first
  order checked in the game source; the host's B and A on the squad
  leader screen after both joins, the second copy's A on the start entry
  25 s after that, and no start from the host or the third copy), each
  copy that stays opening and closing its quit dialog before anyone
  quits, the next starts 40 s after the quit (the host's in one group,
  the leader's in the other), the leading copy's end game 40 s after the
  third copy's handicap, the third copy's post-game B 30 s after it and
  the leader's 10 s after the third copy has left; the two-player
  guest (its second pad signed in before the join, the host's start 60 s
  after the join, only the second pad quitting, 40 s after the host's
  quit, and the first pad's post-game B 60 s after that); and the
  leader with two players (the first group's rules; its second pad
  signed in before the join, opening and closing its own quit dialog
  between the host's quit and the game's end, and its B on the lobby
  before the first pad's; the host's order of the copies that may take
  its part, peers reached and then the fewer players, checked in the
  game source);
- since round 256, the order of that round's system link games, and the
  three rules of the game source they stand on: the lead handed on by a
  guest (the host's two hand-overs and the second copy's two requests in
  turn, 25 s apart at least, the second copy's first request on its
  list's second entry after one move down; the third copy alone takes
  the start entry, 25 s after the second request; in the game each copy
  opens and closes its quit dialog once and nobody leaves; the third
  copy ends the game and its B on the post-game statistics comes 30 s
  later at least; back in the lobby the second copy leaves, then the
  host, then the third copy alone); the leader with two players that
  quits (its first pad takes the quit dialog's first choice, its second
  closes one dialog 40 s later at least and takes the next; the host's
  three dialogs before, between and after the two quits, 40 s clear of
  each; the host's end game 40 s after the third copy's handicap, and
  the post-game order); the host with two players that quits (its second
  pad signed in before the new game, the guest's join 60 s after it and
  the start 60 s after the join; the guest's two dialogs before and
  between the quits, and its post-game B 60 s after the second); from
  the source, the host taking a hand-over request from the leader alone
  and a leader that does not host sending one, the lobby's B opening
  the squad leader screen for a leader with one player unless the
  session has two players (the leave choice then), and a quit taking
  only the asking player out while its copy has more than one player
  and more than one controller signed in;
- since round 256, two games from one lobby: the split screen script's
  second A on the lobby 30 s after its B on the first post-game
  statistics, the second game's first start 40 s after that A, both
  games ended and the lobby left after the second; the system link
  pair naming each other's base, the host ending both games, its
  second A on the lobby 30 s after its B on the first post-game
  statistics, the guest pressing nothing between its two games (its
  second start 60 s after the host's second A), its leave through the
  second post-game statistics and the host's B there 10 s later; and
  from the source, B on the post-game statistics being the way back to
  the lobby on the leading copy alone (the leave choice 0x98 on every
  other);
- since round 257, the order of that round's second games. The copy that
  takes the session over: the third copy joins before the second, whose
  second pad signed in first (fewer players take the host's part); only
  the host quits the first game; the third copy ends it 60 s after that
  at least and its B on the post-game statistics comes 30 s after the
  end; the first host is at the main menu 40 s after its quit, joins the
  third copy's lobby 30 s after that B, and the third copy's second A on
  the start entry comes 60 s after the join; in the second game every
  copy closes its quit dialog before the third copy's end game, and the
  copies leave in the order first host, second copy, third copy. The
  guest that joins between two games: its join falls between the host's
  B on the first post-game statistics and its second A on the start
  entry for a first level that begins 10 to 90 s after the first A,
  which comes at 600 s at least, after start-up's map copies; and in
  that pair and the scripts that change the type, a B on the post-game
  statistics comes 90 s after the end game at least (the finish
  countdown took up to 60 s of the run's clock on a loaded machine). The
  game type changed between two games (split screen, and the pair): the
  leader's presses from that B to its second A are the way through the
  squad settings to a type and its variant and no other, change teams is
  opened in the second game alone, and the pair's guest presses nothing
  before it. From the source: the lobby's two entries are the leader's,
  and the pause list has change teams fourth, only when the variant
  allows it;
- since round 257, `--slack`'s script copies: on a small pair whose guest
  joins between two games every wait is known (the join moves with the
  first game's start and end, the guest's steps in the second game with
  the second's); on every game-start script, group by group as its
  opening comment runs it, a copy keeps the script's lines, screens and
  buttons, its time limit grows by the slack for each such moment and once
  more, and the checks of the copies' order hold on the copies too; 0, a
  negative number and more than 600 s are refused;
- since round 273, `--pace`'s script copies: on a small script with every
  kind of line each time and hold is known (a short hold stays, a long one is
  2 s at least, a time in the game's reads stays, the time limit keeps its 45 s);
  on every script here the copy has the same steps, comments, rows and level
  mark, every time is the script's times the factor, and the format check
  finds nothing; a factor or a `--draw-frames` value out of its range is
  refused; and both reach the harness's command and the table's words;
- since round 273, the presses with a picture of their own are counted: one
  read after its picture was taken has none;
- since round 273, on a stand-in game that reads a press of A 40 ms after a
  d-pad move, the press is held to the row the move went to (with the row read
  every tenth of a second only, most of them had the row from before it);
- since round 273, `--ready`, on a clock of the check's own with no game: a
  press is made once its screen and its row are up and as a tap, the other
  copy's later steps wait with it and its earlier ones do not, a game that
  stands still gets no second press, a press whose screen never comes is made
  and named, and a second one ends the run, as does a copy that ends early; the
  steps after a level mark count from the level's own start in every copy, the
  first after its first frames and after a black picture has gone; every script
  here, group by group, is read whole, and no copy waits for its level before
  the press that starts it. On a stand-in game that stands still for seconds
  after each press, a small script goes wrong at its own times and as written
  with `--ready`, and the run ends by itself (each fails with that part of the
  runner taken out: fifteen tried);
- since round 257, one nm for each image a run reads: the lookups of
  every name take one call an image, two images' addresses stay apart,
  an unknown name is none, and an image linked again is read again;
- since round 255, the kept cache's preferences through port/play: the
  tree's harness has the forget and freeze options and its settings word;
  `reset` hands it the first, `frozen` the second and `kept` neither;
  a stand-in for the harness, or an older one, gets none (the runner's
  own deletion stays for `reset`, and `frozen` is refused); the dry
  run's commands for every script under each word (the option only on a
  run with a cache); a script's own word wins over the runner's, a word
  that is none of the three or one without a cache is a format problem;
  and port/play's own words read from a stand-in report;
- since round 252, the kept cache's preferences: before a run that keeps
  a cache the runner deletes the kept z: drive's preferences file alone
  (every map copy on both drives kept), says `none kept` when there is
  none, and touches nothing while a live process holds the cache's lock
  (a lock whose process has gone does not hold it);
- since round 251, the guard with `--game-start`: a stand-in game whose
  lobby sets its countdown, whose session manager goes to its start and
  in-game states with the time globals' tick count back at 0 (a new
  level), and which opens a pause screen with a choice dialog over it in
  channel 5's second window and then the campaign options; the runner
  lets the start go on, names the pause screen and the dialog (0xaf) in
  that window, hands port/play the script whole (no followed copy: the
  steps after the level mark are the runtime's; rounds 251 to 254 also
  checked the runner's own append here), and stops the run at the
  campaign options;
- a native-network script goes through port/play's `--online-loopback` on
  a base none of lane 3's files uses, with a tag of its own, one base per
  tag (scripts on two tags may run at once), and a copy that names another
  copy's base (the join pair) names one a script here runs on;
- since round 248, the join pairs: a joining copy whose opening comment
  says "run with NAME.txt" (a hosting script) and its host name each
  other's base, and when the host's lobby B is written for a lobby the
  other copy has left, the guest leaves (its A on the leave dialog) at
  least 25 s before that B (four pairs; `join-guest-four.txt` signs three
  more players in first, so it pairs with `join-host-waits.txt`);
- the source's screen names for the ids the scripts use, the ids named
  through a screen base that passes the id on (0x32, 0x34) or an inline
  function of a mode (0x31, 0xe9), and no screen named after a mode (0 to
  2);
- the window and input offsets the runner reads, and the session manager's
  and session's (`s_session_states`, `c_class_58d20`), and since round 247
  the player slots' (their size, flags, session user, profile handle and
  the sign-in profile object's controller; the signed-in bit from the
  header's bit-fields), under the console's layout (clang, skipped
  without it), and the buttons' order in the input
  counts from the source's own mask tables (`g_440c38`, `g_440c40`);
- the session rule's words: a countdown flag on a live session or the
  manager past its pre-game state is a start, a lobby at rest is not;
- the dry run's commands: a script with a line port/play's reader cannot
  read names its run copy and the follow setting (a game-start script
  goes whole, with its cache), one it reads whole goes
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
  every script with another pad (2 to 4) plugs it in first, after the first
  pad's first press; the runner refuses a pad script when the tree's runtime has
  no pad word (and still makes the dry run, writing nothing); the
  runtime's `pad N: ` prefix gives a logged step its pad, and a pad-2
  press claims pad 2's read of its button, never the first pad's; since
  round 250 the same report in the form of port/play's reader with the
  pad word (lane 3's round 397: the step's own `pad`, 1 to 4, and its
  text without the prefix) gives the same presses, tap releases and
  claimed reads, and a `pad` of 0, 5, true or text is no pad;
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
  session manager's readings and the player slots' (a second slot signed
  in with the first one's handle: the table names the two pads), also
  through `--table-only`;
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
