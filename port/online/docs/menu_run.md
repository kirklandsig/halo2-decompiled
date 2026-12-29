# Copies driven through the menus

`menu_run.py` starts copies of the whole game, each as a player's own start would, and drives them through the menus by
scripted gamepads, on the loopback network. This page is for whoever writes or reads such a run. From the repository's
root on Linux, `python3 port/online/menu_run.py --help` lists the options. `menu_plans.py` has the plans and steps.

**Choose a fresh output folder.** The runner deletes the whole folder before each run, even if the last run used
`--keep`. The default is `build/port/TAG/menu-run/run/`. Give each run a different `--name NAME` or `--out DIR`
to keep earlier runs. [Through the menus](tests.md#through-the-menus) has three commands to begin with.

## What a copy is

Each copy is the image that `port/link.py --run` would run, started here so that two or more run side by side. It has:

- console drives of its own, a folder under the run's folder, deleted afterwards unless `--keep`;
- your game folder on d:, read only. Give `--drive-d` the folder containing `default.xbe` and `maps`. The runner
  requires a folder even though the game can also read a disc image;
- a port base of its own on the loopback network (`PORT_ONLINE_ADDRESS=127.0.0.1`). Its `PORT_ONLINE_LINK_BASES` names
  the other copies' port bases, so a system link search reaches them. `--offline` sets `PORT_ONLINE_ADDRESS=off`
  and the link stays down;
- a gamepad of its own. A *plan* (`menu_plans.py`) names presses and the screen each one is for, and the runner makes
  them through `menu_pad.c` (`PORT_ONLINE_MENU_PAD`) when the copy shows that screen. A [gamepad
  script](../../runtime/docs/gamepad_script.md) of fixed times can take its place;
- a [trace of online service calls](#what-it-writes) in `stderr.txt` (`PORT_ONLINE_TRACE`).

`--tag TAG`, `--drive-d DIR` and at least one `--copy NAME=PLAN` or `--copy NAME=SCRIPT-FILE` are required.
Joining plans wait for a copy named `host`. The plans `system-link-host` and `system-link-host-start` wait for a
copy named `client`.

With `--link` the runner builds the image first (`port/link.py --compiler clang --online-native`, with each
`--link-arg` passed on). Without it the runner builds only if an image it needs is missing. Use `--link` after a
source change. By default no window opens, whichever renderer `--graphics` selects.

**The end.** The run ends when all plans finish their last wait or `--seconds` runs out (300 seconds by default).
A TERM or INT signal to the runner also ends the run. The runner sends TERM to each Linux copy still running.
Its handler reports where it was, as at a fault. The runner kills a Linux copy still going 10 seconds later.
[Windows copies](#windows-programs) end themselves. The runner writes the summary and deletes the drives unless
you gave `--keep`.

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

1. Give the first run `--name seed --keep`. To wait for particular cache slots to fill, add `--until-cached 0,1,2`
   with the slots you want, separated by commas. Slots 0 and 1 are on z:, 2 to 5 on n:. Check `summary.txt` for
   the finished copies before using them.
2. Give the next run the same tag and `--name next --root-from seed`. Each copy starts with the drives of the
   copy of the same name in `seed`. With `--root-from seed/host` every copy gets the drives of `host`.
   If you use `--out`, the runner looks for `seed` beside the new run's folder.
3. To take only the cache files, add `--root-files 'z/cache*.map' --root-files 'n/cache*.map'` to the second run.
   Each pattern is relative to the folder of the drives.

## Presses

`--taps` makes every press of a plan a tap (one gamepad read for a digital button, two for an analog button). `--last-stay SECONDS` changes the last wait of every plan.
`--end-after-join SECONDS` ends the run that long after the first join step ends, whether the copy joined or gave up.

**The list of profiles.** By default (`--profile any`) the plan presses A on the item in focus. On a new drive this
is "create new profile". The plan presses START to accept the name the game offers. On a kept drive the game puts
the focus on the gamepad's last profile if the preferences still name one on the drive. The summary shows the
choice, the saved profiles and the list as the plan saw it. Its count of named saves also includes game variants.

- The step reads the list from the copy's memory (`ProfileList`): its items in order, the profile each stands for with its
  name and the account it remembers, and the item in focus. It moves the focus one tap of the direction pad at a time, checks
  each in memory, and presses A only with the focus on the item it wants.
- `--profile-name NAME` chooses a profile by name for every copy. Use `--profile-name COPY=NAME` for one copy.
  The plan stops if it cannot find the name. `--profile new` moves to "create new profile" and stops the plan if
  it took a saved one. `--profile kept` takes the saved profile in focus, or the first visible profile saved on
  the drive. It skips "Default" and stops if no saved profile is visible.
- The list also holds the game's own "Default" profile, a cached one and not a file of the drive
  (`saved_game_list_by_type`), which the game sorts among the drive's.
- The list shows up to four items at a time. With more items, a move down from the last visible item
  shows the next profile there, with the focus still on the last item. The step waits for that item to stand for another
  profile, not for the focus to change its place.
- If the list or its focus cannot be read, `--profile-name` stops the plan. Otherwise the step presses A on the
  item in focus. If `--profile kept` reaches the name screen and the drive had a named save at the start, the
  step goes back with B, reopens the list if needed and tries the second item once.

**A profile that remembers an account** can trigger an automatic sign-in attempt when the network is up.
Use `--env HALO2_PORT_AUTO_LOGON=1 --env PORT_ONLINE_ACCOUNTS=NAME`, replacing `NAME` with the remembered account.
The attempt ends in the network problems dialog. Nobody signs in.

All controllers on a copy share one attempt per run. `online_find_automatic_signin_user` sets
`g_online_auto_signin_attempted` even if the profile remembers no account. From then on
`online_can_sign_in_automatically` answers no. If the plan needs the account list next, it chooses Cancel in the
dialog, presses START if the title returns and chooses a profile again. It can now choose "Don't sign in" from
the account list. A plan that stays after the profile step
(`title-profile`) keeps the dialog on the screen.

## A game to its end

Use `--copy host=system-link-host-game-end --copy client=system-link-join-game-end` (`GAME_PLANS`).
Give each further joining copy a different name.

1. The host makes a game, waits for every joining copy and starts the game from the lobby.
2. After `--game-seconds` in the map it ends the game as a player does: START, the pause screen's item that ends the game, the
   first choice of the dialog that asks. The pause list and the dialog are read from the copy's memory (`PauseList`,
   `ChoiceDialog`) and the focus is moved a checked tap at a time. Nothing is pressed in a game on a list that was not read.
3. When the results have been shown for a while the host presses B, which for the session's leader is the way back to the
   lobby. A joining copy presses nothing after its join.
4. `--games N` plays N games in the same session. Each later game starts from the lobby after the previous results.
   Allow time for all N games with `--seconds`.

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
own, `--make-guests [COPY=]N` has that many more gamepads try to create profiles on the sign-in screen before the lobby.
The host waits until every guest has had a turn. A guest with no profile to choose stays out. The summary says how
each guest's turn went. In the map the guests walk, turn, jump, shoot and throw grenades.

**Other maps and kinds of game.** `--map N` and `--type N` have the leader move N items down the lobby's lists before the first
game, `--next-map N` and `--next-type N` before each later one. The summary has the machines and players of the session, its game
type and its map each time they changed.

## Windows programs

With `--windows` the copies are Windows programs under Wine: the tag's Windows image, which `port/link.py --windows` builds beside
the run image (`windows/image-msvcrt.exe`, or `image-ucrtbase.exe` with `--windows-library ucrtbase`).
[Prepare the Wine prefix](../../link/docs/running.md#running-under-wine) first. The runner requires a prefix that
needs no update and starts or stops no Wine service. With `--windows-copy NAME`, given once for each, only those copies are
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

With `--windows-desktop [WxH]` each Windows copy starts on a Wine desktop of its own without a display driver.
To test the game's window there, add `--env HALO2_PORT_WINDOW=1`. The window can open without appearing on the host's
display. The runner finds the game's process by its image and its drives' folder. Its output comes back through files
in the copy's folder `windows-desktop`. It ends itself as every Windows copy does, and Wine's desktop goes with it.
