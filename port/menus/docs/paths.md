# The paths

A path is one gamepad script in `port/menus/scripts/`. Use [the list](#the-scripts) to find
a path that visits the menu you are working on. To try `settings.txt` from the project root on Linux,

    python3 port/menus/run.py settings --data copy --ready 90

Replace `copy` with [your disc image or game folder](../../docs/playing.md#your-copy-of-the-game).
For Windows or commands without `--data`, see [what to set first](../README.md#running-it).
Look for `as the script is written: yes` in `build/menus/settings.txt`. For a NO, see [the checks](#when-a-path-is-called-good).
To add a script, see [Writing a path](writing_a_path.md).

## The whole set

    python3 port/menus/suite.py
    python3 port/menus/suite.py --part menus

The first command plays the whole set. The second plays just the
[paths for one copy without a game](#one-copy-no-game---part-menus).
`suite.py` runs up to three copies of the game at once. The copies in one system link game
run together as a group. The suite tries larger groups first when their cache and saves are ready.
Only one set can run at a time for each program.

If a path needs saves made by another path, the suite runs that other path first, even when
you ask for the second path alone.

- **One map cache.** The first path that starts a game (`game-split-screen-statistics`) fills a
  cache with the game's map copies; the set copies it for the other two places (about 690 MB each)
  and deletes them at the end unless `--keep-cache` is given. A script can ask for fresh
  preferences with `--preferences reset` even when it uses a kept cache.
- **A path that goes wrong goes to the back of the queue** with its group for one more run,
  at a pace of 0.25 unless you set `--pace`. On a busy machine a run can go wrong through
  no fault of the port's. The table says so
  (`good, run 2`), and the tables of the run that went wrong stay in `build/menus/set/wrong/`.
- **The table at the end** has the paths that went wrong first, with the first step that went wrong in
  the script's own words. The status is 0 when all went as written, 1 when one did not, 2 if the suite
  refuses the run or three groups in a row leave no table.
- **How long:** two and a half hours to three for the whole set, on 32 processors that others use too.
- The Linux and Windows sets each keep their state and a log for each group under
  `build/menus/set/`. A set that was stopped ends with status 130.

## When a path is called good

The table has the line "as the script is written: yes", or NO with every reason. A path is good when
all of this is true:

- The run left a report and the guard did not stop it. It reached its time limit or the runner
  ended it after the last step. A script can also ask for a particular dashboard exit with
  `--ends dashboard:REASON` or stop the program itself with `{program stops}`.
- The game read every press. The screen, focused row and list length must agree with
  the numbers in the comment. `[any]` accepts any screen and `?` leaves a number unchecked.
- No d-pad press lasted three or more consecutive reads
  ([how the runner counts moves](writing_a_path.md#one-tap-one-move)).
- Where a picture was kept, at least one pixel in 300 is lit in the last picture before the
  next press. If the last menu screen went away, the runner also accepts a black picture
  followed by a lit one after the next press.
- If the runner could read the font count, the last count was above zero.
  Without fonts the game shows its screens with no text.
- The last screen agrees with `--ends`, by default the main menu (0x6). `--ends any`,
  `--ends dashboard:REASON` and `{program stops}` skip this check.
- Every measurement finished and passed.

The tables are in `build/menus/` (`build/menus/windows/` for the Windows program): `NAME.txt` to
read, `NAME.tsv` for the presses and `NAME.json` for the whole table. `summary.txt` covers
every path with a table in that folder, including earlier runs. For this run alone,
look for `this time` at the end of `run.py`'s output.

The table gives the run's settings and frame rate, counting even the frames `--draw-frames`
leaves out. Each press has its time, when the game read it, the screens before and after,
the focused row and how many frames the button stayed down. With `--ready` the runner
uses presses timed by both the runtime and the runner to put the two clocks in step.
It needs at least three such presses.

The table also lists the screens in order, the number of saves, the session's states,
the teams and where the run stopped. A request for the console's dashboard ends the
game with status 0. The table names the reason. The path still has to pass the checks above.

## The scripts

### One copy, no game (`--part menus`)

| Script | What it plays |
| --- | --- |
| `settings` | the settings and each of its two pages |
| `profiles`, `profile-pick` | a second profile made, its actions, the delete dialog; signing out and picking a profile the player already has |
| `profile-delete-signed-in` | the delete the game refuses: the signed-in profile's |
| `profile-edit`, `profile-pages` | a profile's edit menu: its first three pages, its last three |
| `controller-pages`, `player-pages` | each of the six pages of the controller settings, each of the seven of the multiplayer settings |
| `variants` | the game types, a type's variants, a new one made and deleted |
| `variant-options`, `variant-types-a`, `variant-types-b` | the six pages of a variant's options for the first game type, and for the other six types the three pages that differ |
| `variant-every-a`, `variant-every-b` | a new variant of each of the seven types; between them every one of the 92 settings is changed |
| `saves-profiles`, `saves-variants` | all that can be done with a saved profile or variant: made with the offered name, a long one and one that is taken, renamed, changed, deleted |
| `saves-damaged` | the program started on saves of which one, the last by its folder's name, is cut in half |
| `saves-twin` | the program started on two profiles of one name: the second signs in and is changed, and the first keeps its own settings |
| `online`, `online-settings` | the online entry with no service there: the dialog, and its other choice, which asks for the dashboard |
| `online-native`, `system-link`, `system-link-native` | the online entry with the port's own network; system link with the network down and with it up |
| `split-screen`, `lobby-settings`, `lobby-type-options` | split screen to its lobby; the lobby's map, game type and game options; the options after a change of type |
| `system-link-lobby`, `system-link-options`, `system-link-type-options` | the same for a system link lobby, with the squad's privacy |
| `split-screen-two`, `split-screen-four`, `split-screen-pick` | two and four players signing in on the sign-in screen; a second player out and in again with its saved profile |
| `player-two-pages` | the second player's own edit pages |
| `lobby-join-in`, `lobby-pick-saved`, `lobby-hand-over` | a second player signing in from the lobby itself, with a saved profile, and staying when the first one leaves |
| `idle-film` | nobody presses: the film over the title and over the main menu, to its end and ended by a button; none over the settings |
| `gamepad-unplug`, `split-screen-unplug-two` | a gamepad out and in again in the menus, for one player and for a second |

### Two and three copies in a lobby (`--part lobbies`)

With `run.py`, give all the scripts of one game together and use `--parallel`.
For example, to have a guest join a lobby and leave again, run

    python3 port/menus/run.py join-host join-guest --parallel --ready 90

Look for `this time 2 of 2 paths went as their scripts are written`.

| Scripts | What they play |
| --- | --- |
| `join-host`, `join-guest` | a copy finds the other's game in its list, joins its lobby and leaves it |
| `join-host-leaves`, `join-guest-stays` | the host leaves with the guest still in |
| `join-host-waits` with `join-guest-join-in`, `join-guest-pick-saved` or `join-guest-four` | a guest with a second player who signs in from the lobby, with a saved profile, or with four players |
| `join-host-squad`, `join-guest-two`, `join-guest-third` | three copies, one with two players; the host hands the lead to a guest and leaves |

### One copy, a game (`--part games`)

| Script | What it plays |
| --- | --- |
| `game-split-screen` | the pause screen and each of its pages, end game, the statistics, back to the lobby and out |
| `game-split-screen-statistics` | the last game's statistics opened again from the lobby |
| `game-split-screen-again`, `game-split-screen-type` | a second game from the same lobby; one of another type |
| `game-split-screen-two` | two players; the second quits and the game ends by itself |
| `game-split-screen-unplug` | the gamepad out and in again during the game |
| `game-team-split`, `game-team-two`, `game-team-same-side`, `game-team-four` | team games: change teams, the handicap, a team that leaves, two players on one side, four on two teams |
| `game-variant-edited` | a variant made with team changes off, and a game of it |
| `game-four-settings`, `game-four-kept` | four players, each with settings of its own, measured one by one; the same again after a new start |
| `game-three-guest` | a guest as third player who leaves and joins again; the first player quits |
| `settings-default`, `settings-changed`, `settings-kept` | a new profile measured in a level; every setting changed; the program started again on it |
| `variant-kept-a`, `variant-kept-b` | a game on each kept variant |
| `variant-vehicles`, `variant-vehicles-half` | the seven settings that need a map with vehicles; vehicles that come back in half the time |
| `end-one`, `end-two`, `end-three`, `end-four` | games ended by time, score, a quit or the pause menu, with one to four players on one screen, then the results pages and the lobby after each game |
| `rules-two` | three variants with different lives, shields and weapons, checked in play |
| `rules-weapons` | six choices of the weapons on the map and of those a life begins with |
| `rules-teams` | two players on one team: friendly fire on, with the wait for a betrayal, and off |
| `rules-hits` | two players and three variants: what one shot takes of the other's shields, plain, with more damage, with damage resistance |
| `rules-hill` | two players and four variants: who has points with one or two in the hill, alone or on a team; what one shot takes of who stands in it, and one from it; whether it hides |
| `rules-ball`, `rules-flag`, `rules-bomb` | two players and two variants each: the second player picks the ball, the flag or the bomb up and runs with it, and the first fires at it |
| `end-rounds` | a game that goes on until one has won two rounds, the first of them a tie; one of four rounds |
| `end-ties` | a game that ends with nobody ahead, without the setting that settles ties and with it |
| `end-pads` | three players: two gamepads out at once, one out at the results, one that stays out until the game is over |
| `rules-respawn` | four players: a team that comes back together and one that comes back in waves; no more than two at once; teams of three and one |
| `rules-juggernaut` | two players and two variants: what one shot takes from the juggernaut and at it |
| `rules-return` | a flag that lies about: a touch of its own side sends it home, or only its time does |
| `rules-vehicle` | a vehicle driven away from its place and left: when the next one comes, with the map's own time, twice of it and never |
| `rules-seats-on`, `rules-seats-off` | the setting that lets a carrier of the ball, the flag or the bomb drive |
| `rules-strikes` | three players: the points of a strike with the first type's bonus points and without, for any life and the leader's; and what a life costs that one hunter of a juggernaut takes from another |
| `rules-own-flag` | two players who have each other's flags: no point while a player's own flag is away, or one all the same |
| `rules-arming` | a bomb that is armed for a moment and let fall, touched by the other side, brought again, armed to the end and planted; two variants |
| `rules-extra-time` | a flag and a bomb held past the round's time, with extra time and without |
| `rules-markers` | one player: whether a ball, a flag and a bomb have a marker over them, with the setting at two values each |
| `rules-markers-two`, `rules-markers-bomb`, `rules-markers-armed`, `rules-markers-ball` | two players on two sides: over which flags each of them has a marker, with all at home, one carried and one lying about; the same for one bomb that is nobody's and for a bomb of each side; for a bomb whose marker the other side sees only once it is armed; the same for a ball that nobody has or one of the two |
| `rules-types-a`, `rules-types-b` | a game of each of the other six types, held to its variant and ended by its time |

### The campaign's menus (`--part campaign`)

| Script | What it plays |
| --- | --- |
| `campaign-one` | a new campaign, its difficulty, the pause screen's five entries, save and quit, the saved game, the list of levels |
| `campaign-two` | two players: the cooperative game's sign-in, its lobby with level and difficulty, each player's pause screen, quit |
| `campaign-four` | the same with four players, which `HALO2_PORT_CAMPAIGN_PLAYERS=4` allows, up to the fourth player's way back to the last save |
| `campaign-language` | a new campaign with the game in German and its speech in English: a player who has set nothing gets the spoken lines as text; the pause screen and its settings, save and quit |
| `campaign-two-saves` | what is kept of one player's campaign and of one with two players |
| `campaign-later` | a profile that has come to the tenth level (the runner puts it there): the list of ten levels, the tenth from its start and its saved game, the ninth from its start and the save its own script makes |

### Two and three copies, a game (`--part link-games`)

Run the copies [together](#two-and-three-copies-in-a-lobby---part-lobbies).
A name beginning with `-` replaces the last part of the preceding name.
For example, `three-quit-host`, `-guest`, `-third` stand for `game-link-three-quit-host`,
`game-link-three-quit-guest` and `game-link-three-quit-third`.

| Scripts (`game-link-` before each) | What they play |
| --- | --- |
| `host`, `guest` | the guest quits; the host's game ends by itself |
| `host-ends`, `guest-stays` | the host ends the game with the guest in |
| `late-host`, `late-guest` | a guest joins a game that is already going |
| `team-host`, `team-guest` | the same in a team game, with a change of team |
| `three-host`, `three-guest`, `three-third` | three copies, two teams; the two guests' team leaves |
| `host-quits`, `guest-takes-over` | the host quits; the guest takes the session over |
| `three-quit-host`, `-guest`, `-third` | the same with two guests |
| `two-player-host`, `two-player-guest` | a guest with two players takes the session over |
| `lead-host`, `-guest`, `-third` | the lead handed to a guest, who starts the game; the host quits |
| `leader-quits-host`, `-guest`, `-third` | the same, but the leader quits |
| `lead-two-host`, `-guest`, `-third` | the leader has two players |
| `lead-on-host`, `-guest`, `-third` | a guest that leads hands the lead back, then to the third copy |
| `leader-two-quits-host`, `-guest`, `-third` | a leader with two players quits, one after the other |
| `host-two-quits`, `host-two-guest` | the same for a host |
| `again-host`, `again-guest` | two games from one lobby |
| `type-host`, `type-guest` | the second of another type |
| `back-host`, `back-guest` | a guest joins between the two games |
| `rehost-host`, `-guest`, `-third` | the host quits, the new host starts a second game, the first host joins it |

| Scripts (`end-link-` before each) | What they play |
| --- | --- |
| `rules-host`, `rules-guest` | a game to its score, one to its time, and a third in which the guest's program stops |
| `two-host`, `two-guest` | a guest with two players; the host's program stops in the second game, and the guest goes on alone |
| `lead-host`, `lead-guest` | the host leaves its lobby to a guest with two players, joins it as a guest, and leaves again at the results |
| `lobby-host`, `lobby-guest`; `results-host`, `results-guest` | the host's program stops in the lobby after a game; at the results |
| `guest-lobby-host`, `-guest`; `guest-results-host`, `-guest` | the same with the guest's |
| `three-host`, `-guest`, `-third` | three copies: the host's program stops in the game, and the two others play on and again |
| `three-lobby-host`, `-guest`, `-third`; `three-results-host`, `-guest`, `-third` | the same in the lobby after a game; at the results |

## The screens no path opens

The source gives 77 screen ids a name; the scripts name 55 of them (`test.py` holds these counts
and the list below to that). `runner/screen_names.py` finds the names in the source. The scripts aim
presses at these 55. Some of the other 22 still appear in the tables.

- 0x5 is the empty screen behind every menu; 0xb6, 0xcc, 0xd1, 0xe7 and 0xee come and go by themselves
  (a task; the wait while a lobby is joined; a campaign level that loads; the joining screen; a save's
  progress) and are in the tables;
- those that need an account of the online service, which the port answers as unreachable:
  0x15, 0x1b, 0x1f, 0x22, 0x24, 0xba, 0xc0, 0xd2, 0xd3, 0xd7, 0xd8, 0xd9, 0xe6, 0xec;
- two that nothing in this build opens. The legal notice (0xcb) needs
  `g_window_manager.requires_online_play`, which the game only ever clears.
  The map list (0x11) follows a variant list opened with `chooses_map_next` set.
  Only `variant_game_engine_type_screen_load_with_maps` sets it, and nothing starts
  that sequence.

## Map packs

Set `HALO2_PORT_DRIVE_D` to the folder containing `maps`.

    python3 port/menus/packs.py                 # every case, on the link build by default
    python3 port/menus/packs.py whole faults    # some of them
    python3 port/menus/packs.py --windows       # on the Windows program

`packs.py` checks how the game handles [map packs](../../docs/map_packs.md). It copies your maps under
made-up names, and `made_packs.py` makes `patch.lvl` and `patch_v3.lvl` for them from scratch. At the
end `packs.py` removes the temporary folder under `build/menus/packs` and all the copies in it. It
keeps the logs.

| Case | What it plays |
| --- | --- |
| `look` | no game: the program's look at the player's files, which comes before one, with a good pack |
| `whole` | a good pack beside the maps, in a folder with dots and spaces in its name: its place and its picture in the list, two matches for two players, the way back to the main menu |
| `several` | a pack with five maps and one with two, whose `patch_v3.lvl` has a record for each: all in the list, a match on the second, back to the main menu, and one on the fifth |
| `several-reported` | a pack of five maps with a `patch_v3.lvl` that the game cannot read, in the lengths that a player told us of: the first map comes from `patch.lvl`, the others from what their own files say. A match on the second and one on the fifth |
| `several-faults` | packs as in `several`, with bytes in front of the first record, with a bad record among good ones, and with a file cut in the middle of a record, where the maps without a good record do not say their number themselves: the menu's dialog, and matches on the good ones |
| `replaced` | another map in the place of the pack's between two starts: the game plays the new one, not its copy of the old |
| `faults` | a pack for each fault, one that the list hides and one a folder deeper: the menu's dialog, a lobby that does not start the map, a match on a map of another build, and the good one |
| `sixty` | more packs than the menu has places for |
| `link` | system link with the same pack in folders of different names |
| `link-several` | system link with the same pack of five maps in folders of different names: a match on the second and one on the fifth |
| `link-lacking` | system link where the guest lacks the pack: no match on it, and then one on a map of the disc |

## On the Windows program

    python3 port/menus/run.py settings --windows --ready 90 --draw-frames 1s --pace 0.1
    python3 port/menus/run.py settings --windows --ready 90 --relink   # link the image again after a change, and end

Run these commands on Linux with [the Windows build tools and 32-bit Wine support](../../winplay/README.md#running-it).
`--windows` needs `--ready SECONDS`. `port/winplay` starts the Windows program under Wine,
in a Wine folder of its own and with no display. The scripts and checks are the same as on Linux.
The network is off unless the script asks for it. Even a single copy can ask for loopback.

The runner can reuse an image after its source has changed. After a change run the `--relink`
command above, then the first command to play the path. `suite.py --windows` links before play
unless you give `--no-relink`.
Both programs can read the same kept map copies. The program handles the end of a run as it
handles Ctrl+C.

To run `idle-film`, you need the films in `bink` beside `maps` and
[the Windows decoder](../../library/docs/movies.md#the-windows-decoder).
Give `run.py` `--film-decoder FOLDER` with exactly one `avcodec-*.dll` and one
`avutil-*.dll` in `FOLDER`. The runner copies each missing file beside the program.
Every link empties that folder, so keep the originals elsewhere. Without a decoder
the game skips its films, the table says so and `idle-film` fails.

## A picture of each screen

    python3 port/menus/suite.py --pictures build/menus/pictures/linux settings
    python3 port/menus/suite.py --windows --pictures build/menus/pictures/windows settings
    python3 port/menus/pictures.py build/menus/pictures/linux build/menus/pictures/windows --sheets build/menus/pictures/sheets

`--pictures` waits for a frame begun after the screen settled. At the press it saves the latest frame
available as `PATH-LINE-SCREEN.bmp`. `pictures.py` matches pictures by path, script line and screen.
Since the backdrop moves, it compares the bright strokes of the writing in horizontal
bands. `missing` is the largest fraction of those pixels in a band of the first picture
with no writing nearby in the second. `extra` measures the reverse. By default either
score reaching 0.5 marks the pair DIFFERENT.

By default it checks up to three pairs per screen. Set `--most` to change the limit. A press in a
level with no menu open keeps a picture of the level as screen 0x0. Such pairs are on the sheets
only.

The status is 1 if **any** pair is DIFFERENT. A screen with pictures on one side alone is
reported separately and does not fail the check. Check that there were pairs to compare even on status 0.

`--sheets` puts the pairs side by side. Look for blinking text and for differences the game
picks at random, such as a new player's colors and emblem. The pictures show your own
game. Keep them under `build/` and delete them once you have looked.
