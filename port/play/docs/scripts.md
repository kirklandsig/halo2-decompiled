# The scripts

These scripts press the buttons of a gamepad to get through the menus and into a game.
Give `port/play/run.py` a name such as `--script campaign` for
`port/play/scripts/campaign.txt`, or give it the path to your own file.
See [Running it](../README.md#running-it) for the first run.

For each step write when to act and what to do. See
[A scripted gamepad](../../runtime/docs/gamepad_script.md) for the format.
Keep the comments after `#` when changing a script. `run.py` looks for
`choose difficulty` to change the difficulty and `title screen` to time
presses before the title. `harness/script_copy.py` lists the other words it uses.

**Screens, seconds, reads or ticks.** The game reads the gamepad once a pass of
its main loop, which in the menus is once a frame.

- `campaign.txt`, `split-campaign.txt`, `system-link-host.txt` and
  `system-link-join.txt` wait for each menu screen. A film or a slow frame can put a
  timed press on the wrong screen.
- Start and A act on the first read that sees them down. A timed press can fall
  between reads, so `campaign-timed.txt` holds them for 8 s. A `tap` lasts one read.
- The direction pad moves on the first read. Held down, it repeats after
  250 ms (`controller_button_pressed_or_held` in `src/players/player_slot_state.cpp`).
  Use `tap` for one step or `focus` to move to a particular row.
- In a level the player moves with the game's ticks. Time a walk in ticks
  to hold the stick for the same amount of game time at any frame rate.
  [Where the walk ends](levels.md#the-first-and-the-second-level) can still vary.

**The way to the first level.** `campaign.txt` presses Start at the title,
chooses a new profile and accepts the offered name. If the game offers
online sign-in, `maybe:0x14` declines it. The script then chooses the
campaign, a new game, the first level and the difficulty. Loading follows
the last press. The timed scripts allow spare A presses in case an earlier
one came before the screen could take it.

**The films.** With the films in `bink` beside `maps` and a working decoder,
the game begins with a film of 18.6 s. Once the menu's map loads, the game checks
for a button held down. Wait until then to tap. A press of Start
that ends the film never reaches the title.

For scripts in `port/play/scripts/`, `run.py` looks for a `.bik` file one
folder below the top of your copy. If it finds one and the title press is timed in seconds,
it delays that press until at least 30 s and shifts all later absolute times
in seconds by the same amount. It adds X taps 20, 14 and 8 s before the press.
It makes these changes in the run's copy. Scripts elsewhere get no such taps.
A script waiting for the title screen lets the film play. When the driver
handles the menus it watches for the film and taps X itself.

A long look at the title or main menu can include
[the film over an idle menu](../../menus/docs/films.md#the-film-over-an-idle-menu).
The film at the campaign's end cannot be skipped. Without the files the game
passes over all three.

**The menus by their screens.** With `--drive`, the [driver](driver.md)
reads the running game's memory to decide what to press next. `run.py`
normally hands it the menus for the script names below, even for a file
of the same name in another folder. The list gives the value of the
driver's `menus` option for each. `new` begins the first level with a new profile,
`saved` loads a kept profile's saved game, `levels` begins the level its level list
opens on, and `shared` sets up the campaign for several players on one copy.

- `campaign`, `campaign-timed`, `campaign-slow` and `tutorial` use `new`.
- `resume` uses `saved` and `level-list` uses `levels`.
- `split-campaign` uses `shared`. With `--saves-from` it uses `shared-kept`
  so each player takes an existing profile.

`run.py` comments out the menu lines in the copy, keeping the line numbers.
`--menus timed` leaves the script's own presses in place, including any
screen waits. Giving `--drive-opt menus=...` yourself also bypasses the
automatic removal of menu presses.

At each sample the driver reads the screen and the row with the focus.
Normally it waits 1.5 s, moves the focus and presses the button. Once the
runtime reports the press, `menu_taken` waits for two observed changes of
tick or 25 ticks. It gives up waiting for an unreported press after 60 s.
A screen still up normally gets another press after 15 s. The shared lobby's
last press gets 45 s.

In solo play, if choosing an existing profile opens the name keyboard, the driver has
picked a new profile by mistake. It presses B to return to the title and
allows 8 s on the next visit to the profile list.

## The other menu paths

The main menu has five entries: the campaign, the online service, split
screen, system link and the settings. `split-screen.txt` chooses the third
entry, signs in one player and starts a game in the lobby.
`system-link.txt` chooses the fourth entry and makes a new game.
Give it `--online-loopback 47300` for the native network. After
the profile choice the game offers online sign-in. The script declines it
before going to the main menu. Without the native network the online service
and system link end at a message that there is no connection.
Give these timed scripts more than the default 120 s. The last press is at
280 s for `split-screen.txt` and 410 s for `system-link.txt`, before any
delay for the film. Allow time for loading too, for example `--seconds 900`.
See [the paths through the lobbies](../../menus/docs/paths.md).

## The campaign for two and more players on one copy

Run the examples from the repository's root. `COPY` is the disc image or
the folder containing `maps`. Omit `--xbe FILE` for an image or if
`default.xbe` is beside `maps`. Otherwise replace `FILE` with the path
to your `default.xbe`. See [Running it](../README.md#running-it).

    python3 port/play/run.py --script split-campaign --drive --difficulty easy \
        --seconds 3600 --every 15 --png --no-trace --data COPY --xbe FILE --name two

The split screen lobby opens on a custom game; the fourth row of its settings switches
it to the campaign for two. Expect play to begin in the third level.

To keep the profiles, add `--keep-saves NAME` to the first run.
To start farther on, give the next run `--saves-from NAME` and
`--drive-opt resume=GOAL`. Replace `GOAL` with the
[level's first goal](driver.md#the-drivers-options). The lobby offers levels
up to the furthest reached by any signed-in profile. This starts the chosen
level from the beginning.

The driver plays the first player as in the campaign for one. The second
(`driver/other_player.py`) follows on foot, takes a seat when one is offered
and flies a second vehicle. It never shoots. Add a third or fourth player
with `--drive-opt players=3` or `--drive-opt players=4`. They follow too,
but stay behind when the first two fly. `build/play/two/drive.log` records
falls and moves made by the level's scripts.

A fallen player can return after three seconds beside a teammate on the ground,
while no enemy threatens any of the players. Normally the game restores the last
checkpoint when all have fallen. On legendary, or with a modifier that prevents
players returning, one death is enough. A player far behind can be put beside
another as the next structure loads.

Some of the game's scripts wait for all players to enter the same box,
called a trigger volume. `FOR_BOTH` in `driver/levels/__init__.py` gathers
the goals for these volumes from the levels' files, including those listed
under `both` in `driver/levels/later.py`. The leader waits up to 1,800 ticks
for all followers to stay inside for 45 ticks. At a drop the leader can wait
up to 300 ticks for the others to come near.

Pausing on any pad stops the game for all. Quitting returns to the title.
Changed profiles can be saved, but the shared campaign leaves no checkpoint
to resume. If a pad is pulled out, the game asks for it by port number.

## System link with two copies

Run one command in each of two terminals on the same computer. Start them
in either order and leave both running. Use `COPY` and `FILE` as in
[the campaign example](#the-campaign-for-two-and-more-players-on-one-copy).
Each command gives its own port base first and the other copy's second.
The game uses UDP ports 1000 to 1006 above its base. Give each copy its
own cache and run name.

    python3 port/play/run.py --script system-link-host --online-loopback 47300,47400 \
        --seconds 900 --every 15 --png --no-trace --cache host --name host \
        --data COPY --xbe FILE

    python3 port/play/run.py --script system-link-join --online-loopback 47400,47300 \
        --seconds 900 --every 15 --png --no-trace --cache join --name join \
        --data COPY --xbe FILE

The host makes a game. The other copy should see it on the second row and
join it. The host waits for two players in the lobby, then starts the match.
These scripts stop pressing buttons there. See [the lobby paths](../../menus/docs/paths.md).

After more than 2 s without news of a host, the list drops it. Once the host
is back, the focus stands on the first row, a new game. The joining script
waits for that, moves to the second row and presses A only on a read that
finds the focus there.

## The lobby's wait for the map copies

A lobby waits for the game to copy the maps it needs from `d:` to `z:` and
`n:`. In the menus the port asks for the next piece as soon as the last one
arrives. See [The copies of the maps](../../runtime/docs/files.md#the-copies-of-the-maps).

To keep the copies between runs:

1. Give the first run `--cache NAME` and let it start a game. The game writes
   `z:\preferences.dat`. `run.py` sets `HALO2_PORT_KEEP_COPIES` so the menu's
   map stays too.
2. On the next run give the same `--cache NAME` and `--freeze-preferences`.
   Look for `saved for later runs` in the report. If it says `not there to save`,
   let the game start and repeat this step.
3. Give both options on later runs to put those preferences back before play.

The game checks the language and version in the preferences before keeping
the copies. `--forget-preferences` costs the copies too. With `--cache`,
`--saves-from` implies `--forget-preferences` unless you give `--freeze-preferences`.
