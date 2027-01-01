# The larger tests and their options

The options of three scripts in `port/online/` that play whole games. The short table of all tests is in [the
folder's README](../README.md#testing-a-change), with what each needs. In all three `--drive-d DIR` names the folder
that has your copy's `maps` in it, and `HALO2_PORT_XBE` names your copy's executable, unless it lies beside `maps` as `default.xbe`. The two tests link the game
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
| `--radio` | With `--voice`, and `--variant 4` to 6: who talks out of reach holds the white button. Its team must hear it, and with two clients or more there is a player of another team, who must not. |
| `--mute` | With `--voice` and not `--radio`: the first client mutes the host, takes it back, turns its voice output off and on; in the map the host is muted again. Its list stands in for the online service's. |
| `--speak FILE` | The host speaks a sound file (16-bit samples, one channel, 8,000 a second, five minutes at most), and each earpiece's sound must follow it. |
| `--speakers` | With `--speak`: the last client has no headset and must play the talk on its speakers. |
| `--host-sound [system]` | With `--speak`: the sound output and the headset go through the host's own sound calls, on a stand-in library or, on Windows, the system's. |
| `--lag D,J,L` | A worse link inside each copy: every datagram comes D milliseconds late, plus a random part of J more, and L in a thousand are dropped. |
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

### What the game test checks

**The copies.** Three at once: one that only loads the main menu, as the game does first (`--mode menu`), and a host and a
client on 127.0.0.1 that load it too and start a game (`--mode game`). Each of the pair has a port base of its own and the
other's in `PORT_ONLINE_LINK_BASES`, so broadcasts go to 127.255.255.255 and nothing leaves the PC. A copy's writable
drives (its cache, saves, preferences and fonts) lie under its own folder and are deleted after the run.

**In the map** the host and the client run `--map-seconds` of frames, 10 by default, in which the game time must advance.
Each plugs a gamepad in by the runtime's slot calls, with no input device searched, and walks its player with the left
stick. The host checks that its player walks on the ground and that the others stand, and writes every frame's places to
the shared folder (`host-samples`). The client checks its own against them: every player's unit where the host has it, and
the host's player walking as far as the host has it walk. The host must also see the client's player walk as far as the
client has it walk.

**The actions.**

- `--actions 1`: a jump, shots with a short step forward and back, a grenade, a melee, a reload, the other weapon, a
  crouch, the white and the black button, in a cycle, and the game must make objects meanwhile. The step wakes a player that [the physics put to
  sleep](system_link_game.md#what-can-stop-a-game-or-a-player) at the top of the jump.
- `--actions 3`: the cycle takes forty seconds of game time. On foot the gamepads strafe, crouch, turn and fire. Then the
  host puts each living player that has no seat beside a vehicle of its own, if the map has one that nobody rides, near its
  first place and low. Each takes a seat with X, drives and leaves again.
- `--actions 4`: a turn takes thirty seconds of game time. The shooter is put beside a vehicle with a weapon until X gives it
  the gunner's seat, the host puts the others 8, 12 or 16 from that vehicle, on a clear line if there is one, and the shooter
  aims at the nearest and holds the right trigger. Some shooter must hurt another player from its seat, and every client
  must see each hurt that the host saw. With `--kill-edge` the host first moves the first vehicle to the edge of a kill volume.
- In every cycle a copy presses X only while its own player lives.

**The end.** The host ends the game as its pause menu does. Both copies run frames until the session's states have left the
game and the main menu's map is loaded again. The host leaves the post-game state as its screen does, both wait for the
lobby, and the host starts the countdown again for a second game on the same map.

**Voice.** With `--voice` every copy has the scripted headset (`PORT_ONLINE_HEADSET=0`), which carries numbered frames and no
sound. In the lobby all copies talk for four seconds and each must hear every other. In the map the players take turns of
eight seconds, while the host puts the others just inside and just outside the distance a talker's voice goes: a copy must
hear a talker inside it and nothing of one outside. With `--mute` everybody talks after each of the first client's changes.

**A spoken file.** With `--speak FILE` the copies have the sound headset instead.

- In the lobby each client's earpiece writes what it plays to `heard.wav`. The script compares the two: how loud each 20 ms is
  must follow the file's, later by the time the voice takes. A file of 20 seconds or more is judged in parts of ten seconds,
  each at its own place, since the earpiece's queue may make a pause a little longer or shorter.
- With `--map-seconds` of 12, the file's length and 2 more, and no `--actions`, the host speaks it again in the map. After 10 s
  of the walk the gamepads rest, the host puts the others just inside its voice's reach where it finds level ground, and
  talks from 12 s on. Each copy judges by where its player stood. In such a run the host's walk keeps off drops: a walk that
  took its player off a ledge left it with no unit when the talk began, and then nobody was moved.
- With `--speakers` the last client checks that the game turned the talker on at the speakers (the engine's port 4; in the map
  with the bins the game gives from the talker's place), that the talk was fed to the sound device's voice source, and that
  this played it all. Its sound device writes its whole output to `speakers.wav`, which is compared with a lower mark, as the
  game's own sound is in it too.
- The sound files are deleted after they are judged, unless `--keep-drives`.

**The host's own sound calls.** With `--host-sound` one library stands in for all of them (`online_native_test_server.c`), named in
the sound output's setting and in the headset's: on Windows the wave calls (`port_test_wave.dll`, which `build_test.py
--windows` builds, loaded by the runtime's `host_wave.h` for both users), on Linux the sound server's client library. Each
copy's sound device plays through it (`HALO2_PORT_SOUND_OUTPUT` `windows` or `pulse`), and so does each earpiece. A client with
a headset records silence from it. The stand-in writes what each device takes, and lists every device that it opens in the
process in one count (`wave-devices.txt`). The script judges both sounds as above and checks that one copy of the library
served them all.

`--host-sound system`, for Windows alone, names no library, so both get the system's own, Wine's. Every Wine sound driver but
the kernel sound library's is switched off for the copies, the sound server is out of reach, and that library's configuration
has one device, which takes samples, plays nothing and records silence. Nothing can be heard, so no sound is judged. The
output is asked for by `auto`, which must choose `windows`. No copy may say that a device could not open or stopped, and Wine's
trace of the libraries it loads (`WINEDEBUG=+loaddll`) must show the system's wave library and the kernel sound library's driver
each loaded once in every copy.

**Machines that go or come.** With `--vanish` a program just ends after its frames in the map, as when a console is switched
off. The others must notice by the session's own timeouts, leave it out and play on. Without the host the session makes one of
them its host, which then ends the game. With one player left the game ends itself. With `--late` the last client must find the
running session, load the map, get a unit and walk, and have every player where the host has it, by the PC's clock, since a
late client counts its ticks from 0. With `--lag` some datagrams overtake others and some are lost, and the way there and back
takes twice the delay (`PORT_ONLINE_LAG`).

**Faults.** Every copy reports one with the functions on its stack (`fault.txt`). A move that needs a 16-byte boundary and has
none is made unaligned by the runtime (`port/runtime/sse_fixup.c`), and the script lists each such place with its callers
(`fixups.txt`) and the count.

**Windows programs** run under Wine. Every path that a copy is given is named as it sees it (Z: and the path). The start-up's
time limit (`HALO2_PORT_WINDOWS_SECONDS`, set to the run's seconds) ends one that is still going, and nothing here stops a Wine
process. With `--mixed host` the host and the menu copy are Windows programs, with `--mixed client` every client is.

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
| `--new-address` | With `--scene client-leaves`: the PC of who left has another address when it comes back. |
| `--moves COPY,COPY` | In the first game these copies' PCs get other addresses, all at the same moment, and once more 20 seconds later for each time that a copy is named again. |
| `--finds` | Players are put where second weapons and power-ups lie, and take them. |
| `--voice`, `--mute` | Everybody talks, in a game of teams by radio too; players with guests mute each other. |
| `--switch`, `--board`, `--drive` | A player presses the map's switch; players throw each other out of vehicles; they drive at each other at full speed and fire. |
| `--hits WAY,WAY` | Players of two copies meet and one fires at the other: when a hit counts, and whether the other copies show the shots. A game for each way: `start` (the weapon that the kind of game gives, also when no way is named), a weapon by its number in the game's own setting (3 to 18), `blow`, `grenade`, `pair` (a weapon in each hand), `second` (only the second hand's fires), `stick` (grenades that stick), and `beside`, `scope`, `needles` and `charged`, which with `--mouse COPY` tell a mouse's shots from a gamepad's. |
| `--delay MS`, `--spread MS`, `--loss PERCENT`, `--swap PERCENT` | A worse network, with `--far COPY` for that copy alone. |
| `--slow COPY:MS` | Each of that copy's frames takes so much longer. |
| `--vpn`, `--one-pc`, `--houses N` | Each PC in a home of its own, joined one by one; up to four copies on one PC; so many sessions on one network. |
| `--lacks` | The last client lacks the first map. |
| `--windows COPY,COPY`, `--windows N` | These copies, or the last N, are Windows programs. |

### What the full house test compares

**The results** of every copy that saw the game to its end: each player's identifier, name, score, place, numbers, medals, and
whom it killed how often. At the end of the play every copy has to be connected to every other member, also after somebody left or
came back. Only a PC that slept, or got its other address outside a game, may stop its transport and start it again. The script
also says what each copy sent a second in the map, how fast each copy's game ran, how far the copies had the players from where the
host had them, and the most memory each copy held. The relay delays and loses nothing unless asked to.

**What everybody looks like,** in every game: the name, colors and emblem, the weapon in each hand, camouflage and an
overshield (`full_house_test_looks.h`). It has to be the same on all copies. Every copy also has to get each announcement of the
host's once: who killed whom, a flag taken, a new leader (`full_house_test_messages.h`).

**Kinds of game.** The host puts players where the kind wants one (`full_house_test_objective.h`), and each copy writes down what
its own game says: the scores, who carries the ball, a flag or the bomb, the hill and who is on it, who holds a territory, who
the juggernaut is. Each other copy's list has to say at every moment what the leader's said a moment before, also after somebody
left or joined the running game, and a ball, a flag or a bomb that lies still has to lie where the leader has it
(`full_house_compare.py`). Flags, bombs and territories are played by two teams, on the first map of the game's own tables unless
`--map` names one. The game's own menu has 9 ready-made games of slayer, 6 of ball, 5 of juggernaut, 5 of hill, 4 of flag, 5 of
bomb and 5 of territories. Those may be of teams or not, and go in rounds of `--time-limit` each: four, and their overtime, where the
game would go on until somebody has won three or four.

**One game after another.** With `--then` the same people play on, each game judged as the first. Of the lists of kinds and of maps
the shorter one goes round. Each copy also writes down where it has the map's own vehicles and crates and how far its machines
have moved (`full_house_test_world.h`).

**Voice.** The first player of every copy has the scripted headset. In the lobby they talk one after another and then all at once,
in the map two at a time while everybody plays, and each copy counts what it hears. In a game of teams every second turn in the
map is by radio. With `--loss` a turn may lack what that network takes away (`frames_lost`). With `--mute` the first client's player
mutes the host's and then its guest does, and what the headsets and the speakers play has to go by it (`full_house_test_mute.h`).

**Things done on purpose.** With `--switch` the switch is pressed on another machine in each game, and the gate has to open on every
copy. With `--board` players also turn over the vehicles that lie on their roofs (`--board roofs`: only that), and every copy has to
have the same player in the same seat (`full_house_test_board.h`); `--drive` is `full_house_test_drive.h`. The map has to have a switch,
or vehicles with a seat for that. With `--scene boot` one player of a team kills another three times, the dead one has the game boot
its killer, and the others play on (`full_house_test_boot.h`).

**Hits** (`full_house_test_hits.h`): when does the hit count, when does who fired see it, do all copies say the same, and do those that
only look on show the shots. 8 is the rocket launcher, 17 the sword. The mouse gets no help with the aim from the game, so `beside`
and `scope` aim a rifle a little beside the other, the second through its scope, and only that help makes a hit. `needles` and
`charged` aim beside too, with what flies after its target, and hit with either (`full_house_test_mouse.h`).

**Networks.** With `--houses 2` half of the copies play a session of their own on the same network: every client has to find both on
its list and join its own, and no session may hear or see anything of the other. With `--one-pc` the copies start at the same moment,
and each has to find ports of its own. With `--vpn` every PC is at a home of its own and a VPN joins them one by one: no broadcast
reaches anybody, a datagram holds 1,280 bytes at most, and each client's setting names the host and nobody else. With `--delay` and its
like each copy writes down who jumps on its screen, on foot or with a vehicle (`full_house_test_jumps.h`). How much they jump is told and
not judged. With `--lacks` the lobby has to say on every copy that the map is missing and start nothing, and all play on the next map.

**Windows programs.** `--windows` takes `host`, `client`, `client2` and so on, with commas between them, or a number for so many of the
last clients. All programs of one Wine prefix are in the network its first one started in, so each has a prefix of its own: a layer
(overlay) over one copy of the user's, which has to be up to date. Nothing stops a Windows copy: it ends itself.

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

[Copies driven through the menus](menu_run.md) explains a run and its files, `--help`
has every option, and `menu_plans.py` every plan and step. On a slow machine give `--taps`, since a hold can fall between two
reads of the gamepad, and `--env HALO2_PORT_DRAW_FRAMES=8s`, since drawing takes
most of the time.
