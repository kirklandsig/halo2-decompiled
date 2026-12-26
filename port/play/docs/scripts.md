# The scripts

A script has one step a line: a time, an action, and after `#` the screen or place it is meant for.
[A scripted gamepad](../../runtime/docs/gamepad_script.md) has the format: every time, action and button.

**Screens, seconds, reads or ticks.** The game reads the gamepad once a pass of
its main loop, which in the menus is once a frame.

- `campaign.txt`, `system-link-host.txt` and `system-link-join.txt` wait for each
  menu screen. A film or a slow frame can put a timed press on the wrong screen.
- Start and A act on the first read that sees them down. A timed press can fall
  between reads, so `campaign-timed.txt` holds them for 8 s. A `tap` lasts one read.
- The direction pad moves on the first read and repeats from the third.
  Use `tap` for one step or `focus` to move to a particular row.
- In a level the unit moves by the game's ticks, so a walk timed in ticks goes
  the same way at any pace; one timed in seconds or reads does not.

**The screens on the way to the first level** are the title, the profile
choice, the profile's name keyboard, the main menu, the campaign's options,
the level list, the difficulty, and the loading screen. Start or A moves on
each of them, and neither goes back. That is why the timed scripts end with
spare A presses: a press that came too early is made up for by a spare. The
title comes in slowly and takes no start until it has.

**The films.** With the player's film files beside `maps` the game begins with a film of
18.6 s. A button ends it, but only once the game has read the menus' map; until then,
some seconds with a fresh cache, every press is lost. A start pressed in the film never
reaches the title. So where those files are there, the run's own copy of a kept script
with seconds taps X 20, 14 and 8 s before its title's start, and moves its times on so
that this start comes at 30 s or later. One that waits for its screens lets the film
play. A script from elsewhere is played as written. With `--drive` the driver watches
for a film and taps X as soon as the game takes it (`driver/menus.py`). The title and
the main menu show another film after 75 s without a press, and come back after it, so a
longer look at the menu measures that film as well. The campaign's end has a third one,
some six minutes long, which no button ends. Without the files the game passes over all
three.

**The menus by their screens.** With `--drive`, the driver makes the menu presses
itself. `run.py` turns the script's own menu lines into comments (their numbers stay)
and tells the driver the way: `new`, `saved`, `levels` or `shared` (the campaign for
two, with the second gamepad's presses). At each sample the driver reads which screen is
in front and which row of its list has the focus. A screen that has been up for 1.5 s
gets its press, after taps that move the focus to the wanted row. No press is sent
before the game has read the last one and has had a frame to answer it (`menu_taken`),
so at 3 s a frame none lands on the next screen. A screen still up after 15 s gets its
press again. On the way of a kept profile the name keyboard (the press made a new one)
gets B, which leads back to the title, and the profile list then 8 s. All this takes
about 50 s, the timed script 180 to 260. `--menus timed` turns it off. The way `shared`
becomes `shared-kept` with `--saves-from`: both players take a profile that is there
already.

## The other menu paths

The main menu has five entries: the campaign, the online service, split
screen, system link and the settings. `split-screen.txt` goes from the third
through the profile choice (four quarters, one a player) to the lobby and
starts the game there. `system-link.txt` does the same from the fourth; it
needs the native network (`--online-loopback`), and with it the game first
offers an online sign-in, whose first choice is not to. Without the native
network the online service and system link end at a message that there is no
connection, as on a console with no cable. [port/menus](../../menus/README.md) goes much
further into the lobbies.

## The campaign for two and more players on one copy

    python3 port/play/run.py --script split-campaign --drive --difficulty easy \
        --seconds 3600 --every 15 --png --no-trace --data FOLDER --xbe FILE --name two

The split screen lobby opens on a custom game; the fourth row of its settings switches
it to the campaign for two, whose first level is the third of the list. With
`--drive-opt resume=GOAL` the driver chooses that goal's level from the lobby's own
list, which offers what the first player's profile has come to. It plays the first
player as in the campaign for one. The second (`driver/other_player.py`) walks after
it, takes a seat beside it where the game offers one, flies a vehicle of its own, and
never shoots, so a run shows what the game does with somebody who is only there. So do a
third and a fourth (`--drive-opt players=4`). Where the first one flies there is one more
vehicle. It is the second player's, for the scripts ask after the first two alone; the
others stay behind. The log tells each time one falls or a script puts it somewhere.

A player who falls comes back beside another after some seconds, once no enemy is near
that one. When all have fallen, on legendary one, the level goes back to its last
checkpoint. A player left far behind is put beside another where the level goes over to
its next structure. Some scripts go on only once all stand in one volume (`FOR_BOTH`, and
`both` in `levels/later.py`: on the third, fourth, sixth, seventh, ninth, tenth and
fourteenth level); the first player stands there until the others are in, and at the edge
of a hole until they are near. Each one's pause screen holds the game for all; its last
entry leaves for the title screen without a save. A gamepad pulled out is asked for by its port.

## System link with two copies

    python3 port/play/run.py --script system-link-host --online-loopback 47300,47400 \
        --seconds 900 --every 15 --png --no-trace --cache host --name host
    python3 port/play/run.py --script system-link-join --online-loopback 47400,47300 \
        --seconds 900 --every 15 --png --no-trace --cache join --name join

One a terminal, in any order. The first copy makes a game and waits in its lobby
for a second player. The second waits until that game is in its list and joins
it, and the first starts the game. Playing on from there is `port/menus`' part.

After more than 2 s without news of a host, the list drops it and the
focus returns to the first row, a new game. The joining script waits for
the second row to return, moves back to it and presses A only on a read
that finds the focus there.

## The lobby's wait for the map copies

Before a lobby starts its game, the game copies the maps it needs from `d:`
into its cache drives, 1 MB in two passes of its main loop: at one frame a
second, most of an hour. With `--cache NAME` the copies stay from run to run.
Such a run sets `HALO2_PORT_KEEP_COPIES`, without which each start of the game
copies the menu's map again; the opening film then has the menu and its music
behind it.

The game keeps the copies only while its preferences file on `z:` has the
language and version it stored there, and writes that file as each game starts.
So a deleted file (`--forget-preferences`) costs the copies too.
`--freeze-preferences` saves the file once and puts it back before every later
run; save it after a run that has started a game.
