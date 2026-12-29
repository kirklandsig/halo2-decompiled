# Copies driven through the menus

`menu_run.py` starts copies of the whole game, each as a player's own start would, and drives them through the menus by
scripted gamepads, on the loopback network. This page is for whoever writes or reads such a run. `menu_run.py --help`
has every option in a line or two, and `menu_plans.py` every plan and step. [Through the menus](tests.md#through-the-menus)
has three commands to begin with.

## What a copy is

Each copy is the image that `port/link.py --run` would run, started here so that two or more run side by side. It has:

- console drives of its own, a folder under the run's folder, deleted afterwards unless `--keep`;
- your copy of the game's `maps` folder on d: (`--drive-d`), read only;
- a port base of its own on the loopback network (`PORT_ONLINE_ADDRESS=127.0.0.1`). Its `PORT_ONLINE_LINK_BASES` names
  the others', so a system link search reaches them. `--offline` leaves the address out, and the link stays down;
- a gamepad of its own. A *plan* (`menu_plans.py`) names presses and the screen each one is for, and the runner makes
  them through `menu_pad.c` (`PORT_ONLINE_MENU_PAD`) when the copy shows that screen. A [gamepad
  script](../../runtime/docs/gamepad_script.md) of fixed times can take its place;
- the trace of the online service calls (`PORT_ONLINE_TRACE`): each call the game makes writes a line.

With `--link` the run image is built first (`port/link.py --compiler clang --online-native`, with each `--link-arg`
passed on). Without it the image is built only when the tag does not have it yet. No window is opened, whatever `--graphics` says.

**The end.** At its time limit each copy gets the signal that `link.py`'s run uses, and its handler reports where it was,
as at a fault. A copy still going 10 s later is killed. Only the copies started here are ever signalled. A TERM or INT
signal to the runner ends the run in the same way, with the summary written and the drives deleted unless `--keep`.

## What it writes

Under `build/port/TAG/menu-run/NAME/`, or `--out`:

| File | What it has |
| --- | --- |
| `COPY/stderr.txt`, `COPY/stdout.txt` | the copy's error output, each line with the second of the run it came in; its standard output |
| `COPY/frames/` | the newest presented frame every `--frame-every` seconds when it changed, as PNG pictures. The device writes one at most once a second |
| `COPY/plan.txt`, `COPY/pad.txt` | a plan's screens and presses, and the presses asked of `menu_pad.c` |
| `COPY/session.txt`, `COPY/results.txt` | the session's state (1 the lobby, 3 in the game, 4 after it) each time it changed, and the results as the game keeps them while their screen is shown |
| `COPY/fight.txt` | with `--fight`, each score as it changed and how the round ended |
| `COPY/cache.txt` | the copy's map cache slots (`CacheSlots` in `menu_copies.py`): the map a slot's file holds, once its copy has finished |
| `COPY/watch.txt` | with `--watch`, a global's bytes each time they changed |
| `summary.txt` | for each copy how it ended (the stop, or a fault's place and its frame chain, named from the image's symbols), the screens it showed, the presses, the frame times over the run, each minute and each join, and the port's error lines (a game port it could not bind, a copy built from another state of the port) |

The summary also has the online service calls in the order the game first made them: when, from which of its functions,
and how many the trace showed from there. The trace has each of a function's first 16 calls, then each power of two;
past 16 the function's own count stands beside it.

## Drives kept for the next run

`--root-from RUN` starts each copy with the drives that a run with `--keep` left, its map copies done: the copy of the same
name's, or with `RUN/COPY` that one copy's for every copy. `--root-files GLOB` takes only the files that match, for example
the cache slots (`z/cache*.map` and `n/cache*.map`) without the profiles. `--until-cached SLOTS` ends a run once every copy
holds a finished map in each of those slots (0 and 1 on z:, 2 to 5 on n:).

## Presses

`--taps` makes every press a tap, which the game's next read of the gamepad is sure to see. `--last-stay SECONDS` changes the
last wait of every plan. `--end-after-join SECONDS` ends the run that long after a copy's join step has ended.

**The list of profiles.** On a new drive the title's list has only "create new profile", and the name screen that follows
takes the name the game offers. On a kept drive the game puts the focus on the profile that the kept preferences name as the
gamepad's last, and A takes it with no name asked. So a plan's `profile` step takes the list as it finds it. The summary
says which a copy took, how many saved profiles its drives had at the start, and the list each time the step acted.

- The step reads the list from the copy's memory (`ProfileList`): its items in order, the profile each stands for with its
  name and the account it remembers, and the item in focus. It moves the focus one tap of the direction pad at a time, checks
  each in memory, and presses A only with the focus on the item it wants.
- `--profile-name NAME` takes a saved profile by its name, and the plan stops when no item has it. `--profile new` moves to
  "create new profile" and stops a plan that took a saved one. `--profile kept` moves to the first saved profile, even when the
  focus starts on "create new profile" (drives seeded with `u/` and without the preferences), and stops a plan only when the
  drive has none.
- The list also holds the game's own "Default" profile, a cached one and not a file of the drive
  (`saved_game_list_by_type`), which the game sorts among the drive's.
- It shows four items, "create new profile" and three profiles. A drive with more scrolls: a move down from the last item
  shows the next profile there, with the focus still on the last item. The step waits for that item to stand for another
  profile, not for the focus to change its place.
- When the list cannot be read the step presses A on the item in focus. `--profile kept` then goes back from the name screen
  with B and takes the item under the first.

**A profile that remembers an account** is signed in at once by A when the console's automatic sign-in is on
(`HALO2_PORT_AUTO_LOGON=1`, and the account among `PORT_ONLINE_ACCOUNTS`). With no service to answer, that ends in the network
problems dialog. The game tries it once a run (`online_find_automatic_signin_user` sets `g_online_auto_signin_attempted`, which
nothing clears, and `online_can_sign_in_automatically` then answers no). So when the plan's next step is the list of accounts,
the step answers the dialog with Cancel, where its focus starts, presses START on the title and takes the same profile again.
The list of accounts follows, and the plan answers it with "Don't sign in". A plan that stays after the profile step
(`title-profile`) keeps the dialog on the screen.

## A game to its end

The plans `system-link-host-game-end` and `system-link-join-game-end` (`GAME_PLANS`).

1. The host makes a game, waits for every joining copy and starts the game from the lobby.
2. After `--game-seconds` in the map it ends the game as a player does: START, the pause screen's item that ends the game, the
   first choice of the dialog that asks. The pause list and the dialog are read from the copy's memory (`PauseList`,
   `ChoiceDialog`) and the focus is moved a checked tap at a time. Nothing is pressed in a game on a list that was not read.
3. When the results have been shown for a while the host presses B, which for the session's leader is the way back to the
   lobby. A joining copy presses nothing after its join.
4. `--games N` makes all of it N times, each game started from the lobby that the last one came back to.

The runner reads each copy's session state with its screens (`Session`: 1 the lobby, 3 in the game, 4 after it) and, while the
results are shown, the rows the game keeps for them (`Results`: each player's name, score and place). The summary has both, and
a line for each game.

**Somebody leaves.** With `--quit COPY` a copy quits the first game from its pause list: the list's first item and the first
choice of the dialog. A joining copy's plan ends there and the host goes on without it. When the host quits, the session has a
new leader among those that stay. With one copy left its game ends by itself. With more the game goes on, so each staying copy
opens its pause list, and the one that finds the item there ends the game. Each then taps B on the results: the lobby follows for
the leader, and any other is asked whether to leave, answers with B and waits. With `--games N` whichever copy leads the session
(read from its memory: the test that `network_session_manager_is_leader` makes) starts each next game from the lobby and ends it.

**A game that ends by its own rules** (`--fight`). Nobody opens a pause screen. Each copy's player walks to the others and fights
them (`menu_fight.py`, through the pad file's steer lines) until one has the score to win or the time limit has passed. With
`--fight-copy COPY` only that copy's player fires and strikes, so the points go to one player. The summary has the limits the
game's options hold, every score as it changed, and how the round ended.

**Guests** (`--guests [COPY=]N`) are one to three more gamepads on a copy, whose players press START in the lobby, as people who
share a television do. The game offers each the drive's saved profiles that nobody on the machine has yet, and its own
"Default", which serves any number, but never "create new profile" (`profile_list_rebuild`). For guests with profiles of their
own `--make-guests [COPY=]N` has that many more gamepads sign in before the lobby, each with a new profile. The host starts the
game when every guest is in. In the map the guests walk, turn, jump, shoot and throw grenades.

**Other maps and kinds of game.** `--map N` and `--type N` have the leader move N items down the lobby's lists before the first
game, `--next-map N` and `--next-type N` before each later one. The summary has the machines and players of the session, its game
type and its map each time they changed.

## Windows programs

With `--windows` the copies are Windows programs under Wine: the tag's Windows image, which `port/link.py --windows` builds beside
the run image (`windows/image-msvcrt.exe`, or `image-ucrtbase.exe` with `--windows-library ucrtbase`). The prefix must need no
update, and no Wine service is started or stopped here. With `--windows-copy NAME`, given once for each, only those copies are
Windows programs, and the two kinds find and join each other on the loopback network, as Wine's sockets are the host's.

What differs from a Linux copy:

- the names come from the linker's map file beside the image, and a copy's memory is read at the address the image has in its
  Wine process;
- the settings that name a file or a folder are paths on Wine's drive Z:;
- the copy's error output goes to a file (`stderr-wine.txt`), which the runner follows as it follows a pipe. A service of Wine's
  may outlive the program and hold a pipe open;
- no copy is ever signalled or stopped. It ends itself: at the time limit through the port's Windows start-up
  (`HALO2_PORT_WINDOWS_SECONDS`, which says where the main thread was), and before it through the line `end` that the runner
  adds to its pad file (`menu_pad.c`). A copy with a script of fixed times has no pad file, so it runs to its time limit. One
  still running 60 s past its limit is left to end itself, with its drives kept, and the summary says so.

With `--windows-desktop [WxH]` each Windows copy starts on a desktop of Wine's own that has no display driver, by the functions of
`port/link.py`'s option of that name. Wine's ordinary desktop opens no window when the host has no display. On its own one the
program can open its window, which nobody sees, so a test of the window can come through the menus. The copy's process is then a
grandchild of the one the runner starts: it is found by its image and its drives' folder, and its output comes back through files
in the copy's folder `windows-desktop`. It ends itself as every Windows copy does, and Wine's desktop goes with it.
