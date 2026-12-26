# The paths

Every script with what it plays, how the whole set is played, and what is asked of a path.

## The whole set

`suite.py` plays the copies of one system link game together and the groups one after another, never
more than three copies of the game at once. Only one set can go at a time, for either program. The
largest groups go first and smaller ones fill the free places. A path that needs the saves of
another is played after it, and brings it when only the one is asked for.

- **One map cache.** The first path that starts a game (`game-split-screen-statistics`) fills a
  cache with the game's map copies; the set copies it for the other two places (about 690 MB each)
  and deletes them at the end unless `--keep-cache` is given. Every run after it begins on the
  preferences that path left.
- **A path that goes wrong is played once more**, after all the others and at a pace of 0.25: on a
  machine full of other work a run can go wrong through no fault of the port's. The table says so
  (`good, run 2`), and the tables of the run that went wrong stay in `build/menus/set/wrong/`.
- **The table at the end** has the paths that went wrong first, with the first step that went wrong in
  the script's own words. The status is 0 when all went as written, 1 when one did not, 2 when
  nothing could be played (three runs one after another without a table).
- **How long:** two and a half hours to three on 32 processors that others use too. `menus` takes
  about 20 minutes, `lobbies` 15, `games` 15, `link-games` 65, and the paths that measure settings 4
  to 27 minutes each. Windows takes as long.
- The Linux and the Windows set each keep their state and a log for each group under
  `build/menus/set/`. A set that was stopped ends with status 130.

## When a path is called good

The table has the line "as the script is written: yes", or NO with every reason. A path is good when
all of this is true:

- the run left its report, and ended at its time limit or because the runner ended it after the last
  step, not by a fault, a missing function or the guard;
- every press of the script came, and the game read it on the screen its comment names, with the
  focus on the row it names when it names one;
- every d-pad press moved the focus once;
- the newest picture before the next press is not black (one pixel in 300 is lit); a level fades in
  from black, so a press that began one is held to the picture after the next press instead;
- the run ended on the screen the path ends on;
- every measurement in it says yes.

The tables are in `build/menus/` (`build/menus/windows/` for the Windows program): `NAME.txt` to
read, `NAME.tsv` and `NAME.json` for programs, and `summary.txt` with one line for each path. A
table has the run's settings, each press (the second it came, the second the game read it, the
screens before and after, the row, the frames the game counted it down), the screens in order, the
saves counted on the drives, the session's states, the teams, and where the run stopped. With
`--ready` a press's second is the moment the runner made it (the runtime's own time for it, set to
the runner's clock); the harness's note of it comes up to 0.4 s later. When the game asks for the
console's dashboard, which the port does not have, the program ends with status 0 and the table
names the reason.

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
| `variant-options`, `variant-types-a`, `variant-types-b` | every page of a variant's options, for the first game type and for the other six |
| `variant-every-a`, `variant-every-b` | a new variant of each of the seven types with every one of its settings changed (92 in all) |
| `saves-profiles`, `saves-variants` | all that can be done with a saved profile or variant: made with the offered name, a long one and one that is taken, renamed, changed, deleted |
| `saves-damaged` | the program started on saves of which the newest is cut in half |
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
| `end-one`, `end-two`, `end-three`, `end-four` | every way a game ends, with one to four players on one screen; each time every page of the results, the lobby and the next game |
| `rules-two` | three variants that between them turn every shared setting another way, held to the running game |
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
| `rules-markers-two`, `rules-markers-ball` | two players on two sides: over which flags each of them has a marker, with all at home, one carried and one lying about; the same for a ball that nobody has or one of the two |
| `rules-types-a`, `rules-types-b` | a game of each of the other six types, held to its variant and ended by its time |

### The campaign's menus (`--part campaign`)

| Script | What it plays |
| --- | --- |
| `campaign-one` | a new campaign, its difficulty, the pause screen's five entries, save and quit, the saved game, the list of levels |
| `campaign-two` | two players: the cooperative game's sign-in, its lobby with level and difficulty, each player's pause screen, quit |
| `campaign-four` | the same with four players, which `HALO2_PORT_CAMPAIGN_PLAYERS=4` allows, up to the fourth player's way back to the last save |
| `campaign-two-saves` | what is kept of one player's campaign and of one with two players |
| `campaign-later` | a profile that has come to a later level (`--saves-given later`): its saved game, the list of levels, the level before it from its start and the save its own script makes |

### Two and three copies, a game (`--part link-games`)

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

The source gives 77 screen ids a name; the scripts name 55 of them (test.py holds the list below to
that). Of the rest:

- 0x5 is the empty screen behind every menu; 0xb6, 0xcc, 0xd1, 0xe7 and 0xee come and go by themselves
  (a task; the games list's search; a saved game that loads; the joining screen; an edited save's
  progress) and are in the tables;
- those that need a user signed in to the online service, which the port answers as unreachable:
  0x15, 0x1b, 0x1f, 0x22, 0x24, 0xba, 0xc0, 0xd2, 0xd3, 0xd7, 0xd8, 0xd9, 0xe6, 0xec;
- two that nothing in this build opens: 0xcb, the legal notice (its flag is only ever cleared), and
  0x11, the maps from the second kind of variant list
  (`variant_game_engine_type_screen_load_with_maps` has no caller).

## Map packs

    python3 port/menus/packs.py                 # every case, on the program that port/link.py made
    python3 port/menus/packs.py whole faults    # some of them
    python3 port/menus/packs.py --windows       # on the Windows program

`packs.py` plays the game's own map packs ([port/runtime/README.md](../../runtime/README.md), [Map packs](#map-packs)).
It makes them with `made_packs.py` in a folder of its own in `build/menus/packs`: copies of your own maps under made-up
names, and files `patch.lvl` and `patch_v3.lvl` that are made up as a whole. The folder goes at the end, with every copy
of a map in it. The logs stay. The scripted gamepad waits for each screen, so a case takes one to four minutes.

| Case | What it plays |
| --- | --- |
| `whole` | a good pack beside the maps, in a folder with dots and spaces in its name: its place and its picture in the list, two matches for two players, the way back to the main menu |
| `several` | a pack with five maps and one with two, with the files that a player told us of: all in the list, a match on the second, back to the main menu, and one on the fifth |
| `several-faults` | such packs with bytes in front of the first record, with a bad record among good ones, and with a file cut in the middle of a record: the menu's dialog, and matches on the good ones |
| `replaced` | another map in the place of the pack's between two starts: the game plays the new one, not its copy of the old |
| `faults` | a pack for each fault, one that the list hides and one a folder deeper: the menu's dialog, a lobby that does not start the map, a match on a map of another build, and the good one |
| `sixty` | more packs than the menu has places for |
| `link` | system link with the same pack in folders of different names |
| `link-several` | system link with the same pack of five maps in folders of different names: a match on the second and one on the fifth |
| `link-lacking` | system link where the guest lacks the pack: no match on it, and then one on a map of the disc |

## On the Windows program

    python3 port/menus/run.py settings --windows --ready 90 --draw-frames 1s --pace 0.1
    python3 port/menus/run.py settings --windows --ready 90 --relink   # link the image again after a change, and end

The same scripts are judged by the same rules. port/winplay starts the program under Wine, in a Wine
folder of its own and with no display. A path that plays alone is kept off the network, as on Linux. A
run takes the image that is there; it cannot tell that a source file changed, so link again after a
change (`suite.py --windows` does at its start). A kept map cache is the Linux runs' own: the two
programs read each other's copies. A run ends as with Ctrl+C, by the program's own handler.

## A picture of each screen

    python3 port/menus/suite.py --pictures build/menus/pictures/linux settings
    python3 port/menus/suite.py --windows --pictures build/menus/pictures/windows settings
    python3 port/menus/pictures.py build/menus/pictures/linux build/menus/pictures/windows --sheets build/menus/pictures/sheets

`--pictures` keeps the newest picture before each press, drawn 1.2 s after its screen came or later,
as `PATH-LINE-SCREEN.bmp`. `pictures.py` compares the writing on each pair line by line, since the
backdrop moves: a line that is missing, cut or moved in one of the two shows as a high number and
the screen is called DIFFERENT. It compares up to three pairs of each screen; what is really missing
is missing in all, and only then is the command's status 1. A line that blinks (the title's, of
which most paths keep one picture only) and what the game draws by lot (a new player's name, colours
and emblem) differ in some. `--sheets` puts the pairs side by side. The pictures show your own game:
they stay under `build/`; delete them once you have looked.
