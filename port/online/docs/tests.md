# The larger tests and their options

The options of the three scripts in `port/online/` that play whole games. The short table of all tests is in [the
folder's README](../README.md#testing-a-change), with what each needs. In all three `--drive-d DIR` names the folder
that has your copy's `maps` in it, and `HALO2_PORT_XBE` has to name your copy's executable. The two tests link the game
first, unless `--reuse` finds a link. A *copy* is one running program of the game.

## The game test

`system_link_game_test.py` plays two games of one host and one client, with the
lobby between them, beside a copy that loads the main menu alone. Every copy
walks its own player with a scripted gamepad. The host checks that every player
walks on the ground; a client checks that it has the players where the host has
them (within 0.25 of the host's path) and that the host has its own player's
walk. A `stop:` line says where a copy stopped.

| Option | What it does |
| --- | --- |
| `--clients N` | 1 to 3 clients. |
| `--map NAME`, `--map-seconds S`, `--variant N` | The map, how long, and the kind of game (0 to 6: slayer, oddball, juggernaut, king of the hill, capture the flag, assault, territories). |
| `--one-game`, `--no-end` | Stop after the first game, or in the map. |
| `--actions 1` | Every button in turn. |
| `--actions 2` | Every player walks one way, off most maps' edges. |
| `--actions 3` | Strafes, crouches and grenades, then a seat in a vehicle and a drive. At least 60 seconds. |
| `--actions 4` | The players take turns to fire from a vehicle's gunner seat at the others, and a client says when its shots counted. At least 100 seconds. |
| `--kill-edge` | With 4: a vehicle at the edge of a place that kills, so that the rules for places must refuse some. |
| `--voice` | Everybody talks in the lobby, then in turns in the map, in reach and out of it, and the host records and plays voice mail. At least 62 seconds with two machines, 85 with three, 110 with four. |
| `--radio` | With it, and `--variant 4` to 6: who talks out of reach holds the white button. Its team must hear it, and with two clients or more there is a player of another team, who must not. |
| `--mute` | With `--voice` and not `--radio`: the first client mutes the host, takes it back, turns its voice output off and on; in the map the host is muted again. Its list stands in for the online service's. |
| `--speak FILE` | The host speaks a sound file (16-bit samples, one channel, 8,000 a second, five minutes at most), and each earpiece's sound must follow it. |
| `--speakers` | With it: the last client has no headset and must play the talk on its speakers. |
| `--host-sound [system]` | With it: the sound output and the headset go through the host's own sound calls, on a stand-in library or, on Windows, the system's. |
| `--lag D,J,L` | A worse link inside each copy. |
| `--late` | The last client joins when the game is on. |
| `--vanish client`, `--vanish host` | A machine goes without a word. |
| `--windows`, `--mixed host`, `--mixed client` | Windows programs, all or one side. |
| `--name NAME` | The run's folder; runs side by side need one each. |
| `--no-sse-fixup` | A move that needs a 16-byte boundary faults where there is none. |

For a seat (`--actions 3`) the host puts each player beside a vehicle of its
own, where the game's own test would offer one (`vehicle_seat_is_in_reach`,
`vehicle_seat_can_take_unit`), not in a place that kills and not within 2 of
another player. A miss counts only when the player lived, stood by a free
vehicle and held X.

## The full house test

`full_house_test.py` plays a game to its own end and compares what every copy
wrote down: where each player and thing was, who carried what, who hit whom, what
everybody looked like, what the announcer had to say, and the results. Its last
lines say which kinds of the game's messages went between the copies, and which
the run did not test.

| Option | What it does |
| --- | --- |
| `--copies N`, `--players N` | 2 to 16 copies with 1 to 4 players each, 16 players in all. |
| `--type KIND`, `--then KIND,KIND` | The kind of game: `slayer`, `ball`, `juggernaut`, `hill`, `flag`, `bomb` or `territories` (`flag:2` is the second ready-made flag game of the game's own menu); and more to play after it. |
| `--map NAME,NAME`, `--map every` | A map for each game, or a game on every map. |
| `--scene WHO` | Who leaves, or whose PC sleeps, and when; `joins` counts the joins that hold; `boot` has a player kill its own team until the game puts it out. |
| `--finds` | Players are put where second weapons and power-ups lie, and take them. |
| `--voice`, `--mute` | Everybody talks, in a game of teams by radio too; players with guests mute each other. |
| `--switch`, `--board`, `--drive` | A player presses the map's switch; players throw each other out of vehicles; they drive at each other at full speed and fire. |
| `--hits WAY,WAY` | Players of two copies meet and one fires at the other: when a hit counts, and whether the other copies show the shots. A game for each way: a weapon by its number in the game's own setting (3 to 18), `blow`, `grenade`, `pair` (a weapon in each hand), `second` (only the second hand's fires), `stick` (grenades that stick), and `beside`, `scope`, `needles` and `charged`, which with `--mouse COPY` tell a mouse's shots from a gamepad's. |
| `--delay MS`, `--spread MS`, `--loss PERCENT`, `--swap PERCENT` | A worse network, with `--far COPY` for that copy alone. |
| `--slow COPY:MS` | Each of that copy's frames takes so much longer. |
| `--vpn`, `--one-pc`, `--houses N` | Each PC in a home of its own, joined one by one; up to four copies on one PC; so many sessions on one network. |
| `--lacks` | The last client lacks the first map. |
| `--windows COPY,COPY`, `--windows N` | These copies, or the last N, are Windows programs. |

## Through the menus

`menu_run.py` starts copies of the port as a player would and drives each from
the title. It reads each copy's screens, lists and session from the copy's
memory, and presses when the screen a press is for is there. `--link` builds the
program first, with the network in it. The three calls below are a first game's
lobby, the maps copied once for later runs, and a whole game:

    python3 port/online/menu_run.py --tag T --link --link-arg=--port-opt --link-arg=3 --drive-d DIR \
        --copy host=system-link-host --copy client=system-link-join --taps
    python3 port/online/menu_run.py --tag T --drive-d DIR --name seed --copy host=system-link-host \
        --keep --until-cached 0,1,2,3 --seconds 5400       # fill a copy's map cache once and keep its drives
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host --taps \
        --env HALO2_PORT_XBE=EXECUTABLE --copy host=system-link-host-game-end \
        --copy client=system-link-join-game-end             # a game from the title to its end

Its first comment has every option and output file, and `menu_plans.py` every
plan and step. On a slow machine give `--taps`, since a hold can fall between two
reads of the gamepad, and `--env HALO2_PORT_DRAW_FRAMES=8s`, since drawing takes
most of the time.
