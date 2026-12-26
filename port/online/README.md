<!-- port/online: the network, the voice and the answers of the online
     service: what the folder holds, how it works, its settings and tests. -->

# Networking, online service and voice

This folder answers every networking, online service and voice call the game
makes. With it, copies of the port on one network find each other and play
system link games, 16 players at most, and talk while they play. There is no
online service, so nobody is ever signed in to one.

- **Native**, the usual way (`port/link.py` sets `PORT_ONLINE_NATIVE`): the
  network, the secure layer over it, the accounts and the voice are real.
- **Offline** (`port/link.py --no-online-native`): every call is answered as a
  console with no network cable, no sign-in and no headset would answer it.

The game's source is not changed for it, and nothing here is part of the console
build. A copy of the port plays only with other copies of the port: its
datagrams have a header and its voice a codec of its own.

| Part | What it tells |
| --- | --- |
| [The files](#the-files) | which file does what |
| [Testing a change](#testing-a-change) | the three commands that show whether it still works |
| [Playing together on a home network](#playing-together-on-a-home-network) | for players: starting, the firewall, what to do when it fails, a headset |
| [How the stand-ins answer (offline)](#how-the-stand-ins-answer-offline) | the build without a network |
| [The native families](#the-native-families) | addresses, datagrams, probes, broadcasts, accounts, voice, and [how much the tables hold](#how-much-the-tables-hold) |
| [What a stranger on the network can send](#what-a-stranger-on-the-network-can-send) | what is checked, and what nothing protects |
| [When the network fails](#when-the-network-fails) | a port that is taken, a cable out, a PC that sleeps |
| [The game's own limits](#the-games-own-limits) | times and distances in the game's code, which the port keeps |
| [The online service past start-up](#the-online-service-past-start-up) | what the menus ask for, and the map cache |
| [How a system link game goes](#how-a-system-link-game-goes) | whose word counts, how a game ends, who leaves |
| [What was tried](#what-was-tried) | home networks, 16 players, slow and lossy networks |
| [Settings](#settings) | every setting in one table |
| [On Windows: the host side](#on-windows-the-host-side) | the name rule, and how Windows's sockets differ |
| [The tests](#the-tests) | every test script and its options |
| [What is not done, or was never tried](#what-is-not-done-or-was-never-tried) | an online service, the internet, most real PCs |

Maps are named by letter here. Map J is the one the system link lobby offers
first; map A is the first by name, which most tests take.

## The files

Each call goes from the game's side to the host's. The **game's side** (`.cpp`)
is built as a game file is, so each function has the very name and convention
the game calls. The **host's side** (`.c`) is plain C over the system's sockets,
clock and sound. `online_host.h` is all that they know of each other.

| The game's side | |
| --- | --- |
| `online_offline.cpp` | Every stand-in. With `PORT_ONLINE_NATIVE` it leaves out the families below and answers the rest. |
| `online_native.h`, `online_native.cpp` | What the native files ask of each other; start-up, clean-up and the link. |
| `online_machines.cpp` | The session keys, this machine's address, the others' and the ways to them. |
| `online_sockets.cpp` | The socket calls, the header of a datagram, and what goes to everybody. |
| `online_probes.cpp` | The quality-of-service probes, and the word that a copy is here. |
| `online_accounts.cpp` | The machine's accounts and the sign-in. |
| `voice_engine.cpp` | The voice engine: who can talk, the order of the frames, voice mail. |

| The host's side | |
| --- | --- |
| `online_host.h`, `online_bytes.h` | The boundary: plain C calls, structures with the same layout on both sides, the notes on the traces; and numbers as bytes, for both sides. |
| `online_host.c`, `online_host_lag.c`, `online_host_trace.c` | What is the same on every host: the settings, the choice of card and ports; for tests, a worse link; the two traces. |
| `online_host_system.h`, `online_host_posix.c`, `online_host_windows.c` | What differs: the sockets, the network cards, the random source. |
| `voice_headset.c` | Which gamepads have a headset, the scripted headset, and the talkers' way to the speakers. |
| `voice_sound.h`, `voice_sound.c` | The sound headset: a microphone and an earpiece, each the host's own sound or a sound file. |
| `voice_sound_posix.c`, `voice_sound_windows.c` | The host's own sound: the sound server of a POSIX desktop, Windows's wave devices. |
| `voice_codec.h`, `voice_codec.c` | The speech codec, 20 ms of speech in nine bytes, and the voice mask. |
| `menu_pad.c` | Up to four gamepads that a script outside the program drives, for `menu_run.py`. Without its setting it does nothing. |

| Tests of the calls | |
| --- | --- |
| `test_checks.h` | How the C++ tests count their checks. |
| `build_test.py`, `build_test_windows.py` | Build and run the three programs below; the second has the Windows part. |
| `online_offline_test.cpp` | Every stand-in's answer, and the record of online service calls. |
| `online_native_test.cpp`, with `online_native_test_strangers.h`, `_voice.h`, `_sound.h` | The native families on the loopback interface, called as the game's callers call them. |
| `online_native_test_host.c`, with `_posix.h`, `_windows.h` | That test's host side: the far end of a connection, a second process, sound files. |
| `online_native_test_server.c`, with `_posix.h`, `_windows.h` | A library that stands in for the host's sound, so no test opens a real microphone. |
| `online_windows_test.c` | What a real Windows PC does to the host's side and Wine does not show. |
| `voice_speakers_test_stand_in.c` | Stands in for the sound device's voice source in these programs, which link no sound device. |
| `online_host_test.py`, `online_host_test.c` | Several copies on one PC choose their ports. |
| `changing_network_test.py`, `.cpp`, `changing_network_test_host.c` | A network that changes, and one that a stranger fills, on made-up cards. |
| `headset_server_test.py`, `.c`, `headset_server_test_stand_in.c` | A sound server that comes and goes. |
| `menu_pad_test.c` | The scripted gamepads. |

| Tests of the whole game | |
| --- | --- |
| `whole_game.py`, `private_network.py` | What they share: a test in the place of the game's start-up, starting copies; networks of a test's own. |
| `system_link_test_host.h`, `.c` | The host side of every whole-game program: a clock, files, a fault's report (`fault_report_test.c` tries that). |
| `system_link_test_network.h`, `_streams.h` | The game's network part without a map; a look at the message streams. |
| `system_link_test.py`, `.cpp` | Copies find each other and join. |
| `online_service_test.py`, `.cpp`, `online_service_calls.h` | The online service past start-up. |
| `stranger_test.py` | Searches without end, noise and damaged datagrams. |
| `home_network_test.py` | The networks people have at home. |
| `system_link_game_test.py`, `.cpp` | A system link game from the lobby to its end and back. |
| `system_link_game_test_run.h`, `_map.h`, `_end.h` | Its parts: a copy's start and frames; the frames in the map and what is checked after them; the game's end, and who leaves or comes late. |
| `system_link_game_test_walk.h`, `_actions.h`, `_places.h`, `_kill_volumes.h`, `_seats.h`, `_seat_entry.h`, `_fire.h`, `_fire_places.h`, `_fire_pad.h`, `_voice.h`, `_mute.h`, `_voice_map.h` | What the players do there, by subject. |
| `network_away_test.py`, `poor_network_test.py` | The same game on a network that goes away, and on a slow and lossy one. |
| `full_house_test.py`, `.cpp` | Up to 16 players on up to 16 copies, a game of any kind to its own end. |
| `full_house_test_objective.h`, `_world.h`, `_board.h`, `_drive.h`, `_jumps.h`, `_hits.h`, `_mouse.h`, `_voice.h`, `_mute.h`, `_voice_map.h`, `_meet.h` | Its players and what each copy writes down, by subject. |
| `full_house_compare_test.py` | Whether the comparison of the copies finds a fault. |
| `full_house_plans_test.py`, `.cpp` | Whether its host and its drivers do what they are to, in a made-up world. |

| Copies driven through the menus | |
| --- | --- |
| `menu_run.py` | The command line and the run. |
| `menu_plans.py`, `menu_planner.py` | Which steps a copy takes; how they are taken. |
| `menu_screens.py`, `menu_copies.py`, `menu_report.py` | What is read from a copy's memory; its process and files; the summary. |
| `menu_fight.py` | A player that fights. |
| `menu_run_test.py` | A check of the script, with a small stand-in for Wine. |

The console's calls are declared in `port/platform/xtl_net.h`, `xonline.h` and
`xhv.h`, with what an answer must be and which of the game's functions decide
it: read those before changing an answer.

`port/link.py` takes this folder's files into the program by itself: the `.cpp`
files as game files and the `.c` files as host code (`RUNTIME_CC` in
`build_test.py`: SSE2 floating point, and the stack realigned on entry, since
the game keeps it on 4 bytes), all with `-DPORT_ONLINE_NATIVE`. It leaves out
what has `_test` in its name. Each host's part is empty on the other host.

## Testing a change

    python3 port/online/build_test.py --native           # the calls, a minute
    python3 port/online/system_link_test.py              # links the whole game, then copies find each other and join
    python3 port/online/system_link_game_test.py --drive-d DIR --reuse     # a whole game

`DIR` is the folder that holds the `maps/` folder of your own copy of the game;
the tests read it and never write it. `--reuse` keeps an earlier link of the
same `--tag` (`online-system-link` without it). Anything in a map also needs
`HALO2_PORT_XBE`, the path of your copy's `default.xbe`. No window opens, and
everything runs on the loopback interface or in private networks: nothing leaves
the machine. Output goes to `build/port/TAG/`. [The tests](#the-tests) lists the
other scripts, for each subject.

## Playing together on a home network

For two or more people, each with a PC (Linux or Windows), their own copy of the
game's files, and the same home network. No account, no internet.

**1. The game with the network in it.** Everybody needs a folder made from the
same state of this repository. `port/link/README.md` lists the tools; the
network is in the folders it makes for a player:

    # for a Linux PC, and for a Windows PC, also made on Linux
    python3 port/link/player_folder.py --linux FOLDER --windows OTHER

**2. Start it.** Linux: double-click `halo2-port` in that folder. Windows:
double-click `halo2-port.exe`. The first time it asks for the copy of the game:
the image of the disc, or `default.xbe` in the folder that holds it and `maps`;
without the executable no game starts.

**3. Meet.** Take a profile, the main menu's fourth entry, "System Link", and A
on the sign-in screen. One person takes "Create New Game"; the others see that
game in the same list seconds later and pick it. In the lobby the first person
picks map and kind of game under "Game Setup" and starts. That person's PC runs
the game for all, so it ought to be near the others, on a cable, and show 15
pictures a second or more, or everybody's game suffers. Friends on the same PC
press START on their own gamepads in the lobby and take "Default", all of them
if they like. A profile of one's own is made before that, with A on the sign-in
screen. 16 players is the most; a second game can go on beside the first on the
same network, and the list shows both. When a map is missing from somebody's
folder the lobby says so and A does nothing: take another map, or give that PC a
whole copy of the game.

**4. The firewall** has to let in UDP ports 31000 to 31006. Windows asks at the
first start: allow private networks. Whoever said no gets no second question:
Windows Security, "Allow an app through firewall", tick the game. Or type, as
administrator, and on Linux where a firewall is on, one of the others (a second
copy on the PC has 31100 to 31106):

    netsh advfirewall firewall add rule name="Halo 2 port" dir=in action=allow protocol=UDP localport=31000-31006
    sudo ufw allow 31000:31006/udp
    sudo firewall-cmd --add-port=31000-31006/udp

**5. Two copies on one PC.** The second needs a place of its own for its files,
or it says that the game runs already and ends. Copy the port's folder, make an
empty folder `drives` in the copy, beside the program, and start both. The
second finds ports by itself. Four copies are the most: "System Link" in a fifth
says that there is no network, until one ends.

**6. When it does not work.** With no network, or in a build made with
`--no-online-native`, "System Link" answers "Network Problems: we could not
detect a network connection". When there is only "Create New Game" in the list,
look at `log.txt` on both PCs: on Windows beside the program, on Linux in
`.local/share/halo2-port` in the home folder, or in the terminal it was started
from. A copy that hears another writes "heard another copy of the game":

- Neither has one: they are on two networks (a guest Wi-Fi is one), both
  firewalls said no, or the router keeps back what is sent to everybody. For the
  last, name the other PC's address in the `settings.txt` of one:
  `PORT_ONLINE_BROADCAST = 203.0.113.11` (put in the address its system shows).
  A VPN between two homes often needs it too, with the other PC's address in it.
- One has it and the other has not: the firewall of the one without it.
- A PC with a VPN, two network cards or a virtual machine: keep the game to one
  of its networks, by its address there in its `settings.txt`, as in
  `PORT_ONLINE_ADDRESS = 192.0.2.7`.
- A line "built from another state of the port": make both folders anew.
- In the game the others' vehicles hop: the network's delay is uneven. Try a
  cable in place of wireless.

**7. A headset.** Three lines of `settings.txt` make the PC's microphone and
sound the headset of one player. They are in the file (`port/README.md`,
"Settings") with a `#` in front, which has to go. The number 0 is who pressed
first at the title, 1 the next one:

    PORT_ONLINE_HEADSET = 0
    PORT_ONLINE_HEADSET_MICROPHONE = host
    PORT_ONLINE_HEADSET_EARPIECE = host

It takes all three: `log.txt` says when the microphone or the earpiece is
missing. Without them you hear the others on the speakers and cannot talk. The
profile's "voice mask" makes your voice another's, half as high. In a map only
players near you hear you, from the speakers and from where you stand. In a team
game, hold the white button (F, or a gamepad's left shoulder) for your whole team.

## How the stand-ins answer (offline)

- The network link is down. The game starts its transport only when the link is
  up, so the transport, sign-in and every online task never start.
- The calls that start the three services fail if they are reached.
- The game asks for random bytes even offline, for session ids. They come from a
  generator of the stand-ins' own, so the game's random sequence is left alone,
  and are never all zero, since `transport_get_random_identifier` asks again
  while they are.
- No socket is opened and every socket call fails, as "host unreachable" and
  never as "try again". The byte-order calls really swap the bytes.
- The machine has no accounts and nobody is signed in. A call that would start a
  task fails and gives no task, and the game frees its slot.
- The voice engine is created, and reports no headset and nobody talking. Voice
  mail neither records nor plays: on success the game would wait for a callback
  that never comes.

Each online service stand-in counts its calls for the tests
(`port_online_offline_calls`); the comment above it names the game functions
that read its answer and what they do with it.

## The native families

### Machines and datagrams

**Start-up and the link.** The link is up whenever the port has a host address
("Settings") and holds the game's ports. The three start-up calls then succeed
and the game starts its transport. The secure layer takes the number of keys and
peers the game asks for, 8 and 40. Clean-up drops them all.

**The machine's address.** The game's address of a machine holds its host
address, its port base and six bytes that the game takes as the machine's name.
A PC with a virtual machine's network or a VPN has several cards, and another
PC's virtual card can have the very same address. So the name is made from the
hardware addresses of all the PC's cards and the port base (from the host
address and the base when a setting gives the address), and the machine's
address also carries the addresses of up to four other cards. Those go to a
session's members, and in the host's answer to who looks for games, which the
game writes; the port's other datagrams leave them out. When a card comes with a
new address, as a VPN's does, the link goes down for a second and comes up with
it, but never in a session.

**The ways to a machine.** While a machine is heard under a session's key, what
is for it goes to the address its datagrams come from. Before that, and once it
has been silent for 3 seconds, it goes to each address it may have: the last
one; those it names that are near, on a network of this PC's cards, or one the
system has a way of its own to, as in a VPN that joins PCs one by one; and those
a search or a hello in its name came from. An address that is everybody's on a
network, or this PC's own, is no other machine's. Each datagram carries a mark
of the machine it is for, so another PC with the same address drops it, and one
that goes two ways a random number, so it is read once.

**Secure addresses.** The game takes only 0.x.y.z as a peer's address, and
127.0.0.1 as its own. Turning a machine's address into one to send to gives an
address of that form, one for each peer (an association: the peer's machine
address and the key it was last used under). The key must be registered, and the
address must be one that a machine can have. Turning it back gives the peer's
address and key, whole. A peer goes when the last key it was used under is
released. For two seconds more it takes what the game sends to it: a copy that
leaves a session releases the key first, and tells the others a frame later that
its connections are closed.

**Datagrams.** Each carries a header of 60 bytes in front: a marker, the kind,
the number and the mark, the sender's machine address and, for a secure one, the
key. The far end drops what has no header, nothing after it, another machine's
mark, a key not registered there, or a sender it cannot come from. The marker
has the header's version: a copy with another one is named on the standard
error. The game's datagram ports are the host's less the port base, at both
ends.

**Reading.** The game reads a socket until it is empty. Nothing outside may keep
it there: after 8 ms without a pause, and at least 64 datagrams, the socket
reads as empty until the next frame, or for 40 ms.

**Sockets.** A socket is the host's number for it. UDP, the console's
voice-and-data datagrams (sent as plain UDP) and TCP streams work, over IPv4 and
IPv6. Streams carry no header. A call that has nothing to do yet says "try
again", a missing route "host unreachable", and anything else the host's own
error number.

**The socket set.** The game waits on sockets in one place, for a connection
being made, and gives the wait 0 for the number of sockets, where the host's
would look at none. So `xtl_net.h` declares the console's own set, or sends the
wait to a function of the port's. A failed connection shows in the error set and
a made one in the write set.

**Keys** come from the host's random source; one registered twice counts twice.
**Connections:** a known peer and 127.0.0.1 are connected at once, any other
address is not. There is no handshake of the port's own.

### Probes, broadcasts and accounts

**Quality-of-service probes.** Each copy answers probes itself, on game port
1002 plus the base, for the keys the game listens under. The game asks for 8
probes where it wants a round trip, and for none where it wants only the
session's data. The 8 go out over 0.8 seconds, and each asks for the data until
it has come; for none, the question is repeated every quarter of a second until
it is answered. A target is complete when all are answered or after 2 seconds,
so a lookup always ends. An answer counts only with its lookup's random number
and under the key it was asked under. Round trips count from a probe's sending
to the frame its answer is read in. No bandwidth is measured: the result gives
the rates the two games asked for.

**Broadcasts.** The game broadcasts on its port 1001: the search for games, and
a host's answer. The port sends each to the broadcast address of every network
the PC has a card on, and to each copy of the port it heard in the last ten
minutes, at the address it was heard from. A router that hands broadcasts on one
way only is no hindrance so, and a second copy on the PC is reached at its own
ports. A copy in a session, or on other ports than the usual ones, also says
every 5 seconds that it is there.

**The online service.** Its start-up and clean-up succeed. Its probe
(`qos_service_lookup`, 0x7b5e0) ends at once with a target that nobody reached:
a failure would make the game start it again every frame without end. Every
other call answers as offline, except the accounts.

**Accounts and sign-in.** `PORT_ONLINE_ACCOUNTS` gives the machine accounts. The
game's list of accounts shows them. Signing in with one gives a task that runs
for a second and ends as an attempt to reach a service that does not answer; the
game shows its network problems dialog. An account's id is made from its name,
so it is the same in every run.

### Voice

`PORT_ONLINE_HEADSET` names the controllers that have a headset; without it the
answers are the offline ones. The engine hands the game a frame of 10 bytes for
each 20 ms of talk, at most 8 a port in a call, and the game sends them with its
own datagrams about 12 times a second.

- *Order.* The first byte of a frame is a running number. With three machines or
  more the game relays some frames through the host, so they come out of order.
  A frame that comes early waits for the ones before it, up to 200 ms or until
  less than 60 ms of that talker's sound is left, with 15 waiting at most. A
  frame 32 or more away from the expected number, or the first after half a
  second, begins a new run.
- *A flood.* A talker gets one frame for each 20 ms, with 512 saved up. A number
  that never came counts as a frame, since filling it in costs as much.
- *Talking.* A talker counts as talking until 0.25 seconds after its last frame.
- *Voice mail* records into the game's buffer as a RIFF file of the port's own
  format, and plays it back. Another format does not play.
- *The voice mask* of the player's profile changes what the microphone sends, in
  talk and in voice mail: the pitch is halved and a third of the voice is
  breath, by the numbers of the game's own table (`g_voice_port_mask_table`).
  How the console's library did it is not in the game's source, so it will not
  sound the same.
- *Muting.* The game mutes a player by the list of an online account, and its
  command does nothing without the service. So nobody can be muted from a menu
  in a system link game, nor could they on the console. A player can turn the
  profile's voice output off: it hears nobody then, and nobody hears it. The
  rule for a muted pair, that neither hears the other, is in the game's own
  network code and holds between copies (`--mute`, below).
- *Headset or speakers.* The game says for each talker which headsets are to
  play it and whether the speakers are (`voice_talker_apply_routes`), and the
  port goes by it. In the lobby and by radio it is the headset, in a map the
  speakers, from the talker's place. Where several people share a PC, its guests
  hear by the speakers, and whom one of them has muted these leave out.

**The scripted headset** makes numbered frames and no sound, so a test can count
what came, what is missing and what is out of order. **The sound headset** is
the one a player uses: a microphone and an earpiece, each the host's sound or a
file. Nothing listens to a microphone unless its setting names the host's sound.
It sends frames only while somebody speaks, with the 40 ms before a word and the
300 ms after it. The earpiece plays all of its talkers at once, each with 120 ms
or more in hand. The devices are the system's default ones, opened on the
headset's own threads, so a slow one does not hold the game up. One that is not
there yet, is pulled out or hangs, or a sound server that is started anew, is
asked for again every two seconds, with a line that says so. Until then the
earpiece is silent, and the microphone gives a quiet room.

**The speakers** are the engine's port 4. Each talker's speech is decoded and
fed to the sound device's voice source (`port/sound/voice_source.h`) with the
game's priority and mix bins.

**The codec** packs 160 samples into 72 bits: a ten-step predictor (30 bits),
and for each half the pitch period, its gain and five pulses. Coding one takes
half a millisecond at most.

### How much the tables hold

| Table | Room | The game's use | One past it |
| --- | --- | --- | --- |
| Session keys | 8 | the game asks for 8 and uses one a session | registering a ninth fails |
| Copies heard lately, by where from | 32 | 15 in a full session, 30 if each has two cards | the one silent for longest gives way |
| Network cards | 32, and four others named to a peer | | left out |
| Peers | 40, as the game asks | 15 machines in a full session | the peer that only a datagram made longest ago gives way, or one the game asked for that has been silent for a minute; when there is none, the new one is refused and its datagram dropped |
| Sockets | the host's own limit; 256 on Windows | four for datagrams, and one stream | the call that makes it fails |
| Sockets a frame's read is timed for | 8 | 4 | the last place is shared |
| Ports the host refused | the last one | the four it binds | the link stays down until that one is free; another then shows when the game binds it |
| Other port bases; addresses named for broadcasts | 16 each | | left out |
| Accounts | 16 | the game's list holds 16 | left out |
| Sign-in tasks | 4 | 1 | the sign-in fails |
| Probe listeners | 8 | one a key | the call fails |
| Lookups at once | 32 | the game's own pool of 32 | the call fails |
| Probes to a target | 16 | 8 | 16 are sent |
| Data in an answer to a probe | 1,020 bytes | the session's description | the call fails |
| Remote talkers | 30, or as the game asks (15) | 15 | registering one more fails |

## What a stranger on the network can send

Every datagram comes from outside, and a session's key is announced to the whole
network, so any machine there can send datagrams that look like a member's.
Every size and index in a datagram is checked before it is used. What else could
be sent, and what stops it:

| What could be sent | What stops it |
| --- | --- |
| Datagrams under the session's key with made-up senders, to fill the peers' table | a sender the game never asked for gives its place to the next one |
| A datagram with a member's address, from another machine | dropped, unless the member has been silent for 2 seconds or its own address is the one it came from |
| A search or a hello in a member's name | the sender is one more way to that member, beside its own, and none at all while the member is heard |
| A datagram with the number of one that a member is about to send, so that the member's own is dropped as a double | the numbers are random |
| A member's datagram under another registered key | the member stays while any key it was used under is registered |
| This machine's address, a group's, everybody's on a network or 0.x.y.z, as a sender's or as the address of a session's host | dropped, and nothing is sent there |
| The port's header with nothing after it, which the game reads as the end of the socket | dropped, and the next one is read |
| Datagrams faster than the game reads them | the socket reads as empty after 8 ms |
| Many searches in one datagram (99 fit), each answered with a broadcast | at most 32 broadcasts at once, then 20 a second |
| Probes for a session's data with a made-up sender | a machine gets the data 16 times at once and then 10 times a second, all together 256 and 250; past that the answer says "later" |
| Answers to a lookup's probes | the lookup's number is random, and the key has to be the one asked under |
| Voice frames made to upset the decoder | the decoder starts again when its sound grows past every number |
| Voice frames faster than talk, or with gaps between their numbers | a frame or a missing one for each 20 ms, with up to 512 saved up |

Nothing in a datagram is signed or encrypted. So:

- Whoever has a session's key can join it or spoil a join, and everybody on the
  network has the key of a system link session, since the game announces it.
- A machine that can send from a member's own host address can speak for that
  member, and so end the session.
- Whoever can read the network's traffic can read the game's.

None of these stops a copy. Play with people on a network you trust.

## When the network fails

### A port the copy cannot bind

The game reads no reason from a failed bind. When another program, or another
copy with the same base, holds one of the game's ports, the port writes a line
on the standard error:

    port online: ERROR: cannot bind the game's port 1001 (the host's port 31001): ...

Without `PORT_ONLINE_PORT_BASE` a copy tries the bases 30000, 30100, 30200 and
30300 in turn and says when it passes over the first. It takes port 1003 plus
the base before trying the others and keeps it, so even four copies started
together take different ports. With the base the settings name taken, or none of
the four free, the link reads as down, so the main menu's system link item says
that there is no network. The ports are tried again once a second. When another
program takes one while the copy has them closed, the copy chooses another base.
That line comes once, and again only for another reason or another set of ports;
a line that begins with `port online: a set of ports came free` or `the port
came free` says when the copy has them, and System Link opens at once.

### When the network goes away

The game asks every frame whether the link is up. When it is not, it stops its
transport, which ends its session. The port looks at the interfaces once a
second and keeps the address it has for as long as it can:

- While an interface that is up holds the address, it stays. With no session, a
  better interface takes its place; with one, nothing does.
- With a session it also stays while any other card is up: the game goes on by
  that one (a cable pulled out of a notebook that has wireless too).
- When no interface holds it, it stays for 3 seconds longer, and for 10 while
  there is a session: from a lobby made or joined until the main menu.
- After that the link is down for one look, so that the game stops its
  transport, and then comes up with whatever address there is.

While the address is kept with no network under it, what is sent counts as lost:
the game would close the connection at the first "no route".

**A PC that is on for weeks.** Its clock comes round after 49.7 days, and past
half of that after 24.9. A game over either moment goes on as any other.

**A PC that sleeps** goes without a word. After a few seconds it plays on. After
22 the others play on without it, and awake again it stands in the game as it
was for 22 seconds. Its player can join the same game again.

## The game's own limits

These are the game's, in its own code, and the port changes none of them:

| What | Limit | Where |
| --- | --- | --- |
| A copy that looks for games asks | every 1.5 seconds | `system_link_search_update` |
| A game it has not heard from leaves its list | after 2 seconds | `system_link_search_update` |
| A join: the channel to the host | within 8 seconds | the network configuration's `join_channel_wait_time` |
| A join: the membership, from the channel on | within 8 seconds, asked for again every second | `join_state_wait_time`, `join_request_retry_time` |
| The host gives up a channel that does not come about | after 2 seconds | the connection settings |
| The host puts a joining machine out that has not finished | 6 seconds after its first request | `member_properties_grace_time`, `network_session_admit_machine` |
| A silent machine leaves the session | after about 22 seconds | |
| A new host leads, when the host went without a word | about 40 seconds after it went | |
| The longest datagram | 1,304 bytes | `network_link_send_packet` |
| Voice in a map | to players within 9.5 of the talker | `voice_player_settings_update_proximity` |
| Voice by radio, in a team game with white held | to the talker's team, however far, for 10 seconds at a time | `voice_observer_update_talk_button`, `voice_observer_update_local_talkers` |

**A join takes frames.** It is six datagrams that go back and forth, and each
waits for the next frame of the copy that reads it. A copy that draws a frame in
2 seconds or less joins nearly always; one that takes more than 2.7 does not.
`PORT_ONLINE_TEST_JOIN_FRAME_MS` slows the join test's frame.

**A game drops out of the list** when two answers come more than 2 seconds
apart, with frames of a second or more on either copy or with a lost datagram,
and comes back with the next answer. Its going puts the list's focus back on
"Create New Game".

## The online service past start-up

With the native families the transport starts, so the game's later calls reach
the stand-ins, and `online_service_test.cpp` checks what the game does with
their answers. Signing in without an account fails at once, the lists of
accounts, users and invitations are empty, and everything else is behind the
game's own sign-in test. From the title to a lobby the game makes three calls,
and one more when the main menu's Xbox Live item is chosen:

| When | The call | From | The answer |
| --- | --- | --- | --- |
| the first frame | the start-up | `transport_start_network_libraries` | it succeeds and the transport starts |
| START on the title | the accepted invitation | `online_get_accepted_game_invite`, 0x6d210 | none, so the first user picks a profile |
| the profile taken, and the main menu's Xbox Live item | the list of accounts | `online_get_users`, 0x6c800 | the port's accounts, if any |
| an account chosen | the sign-in | `online_logon_add_user`, from `sign_in_live`, 0x24b824 | a task that ends without a service |

The sign-in ends at the network problems dialog. Cancel gives the title again;
Start Troubleshooter leaves for the console's dashboard, which ends the program.

**Profiles.** The title's list starts with "create new profile", then the
drive's profiles in the order of their folders' names, then the game's own
"Default". The focus starts on the profile the global preferences name for that
gamepad.

**A profile that remembers an account** is signed in at once by A, when the
console's automatic sign-in is on (`HALO2_PORT_AUTO_LOGON=1`) and the account is
among the port's. The game tries that once a run
(`online_find_automatic_signin_user`). After Cancel the same profile gives the
list of accounts, and "Don't sign in" there makes it forget its own.

### The map cache and the preferences

A copy started on a new drive first copies the maps a game needs into its cache,
one step a frame, the most urgent first (`g_cache_copy_globals.requests`): the
main menu's, the first shared map, the campaign's first level when one is begun,
the second shared map, and only then the lobby's. So the first game waits for
both shared maps, as on a console. Which maps the slots hold and each gamepad's
last profile are in the global preferences, which reach the drive once a main
menu item is chosen (`global_preferences_write_if_changed`): a run that ends
before that copies the maps again. To start with another run's cache a copy
needs its slots 0 to 3 and `z/preferences.dat`.

## How a system link game goes

The host's world is the one that counts: each client takes the host's state of
every player but its own, and sends its own player's. A game goes from the lobby
through the map to its end and back, any number of times, with 2 to 16 copies.

### What can stop a game or a player

- **The physics library's start-up values** are in no source file. The port's
  loader reads them in place from the player's own executable
  (`HALO2_PORT_XBE`); without it a copy faults on a map's first tick.
- **A shape in a buffer that is not aligned** (`port/runtime` calls it stop 10).
  `havok_tree_walk_ray_cells` reads a leaf's shape from a `char` array with
  moves that need a 16-byte boundary, which the console's compiler happened to
  give it. The runtime makes such a move itself and goes on
  (`port/runtime/sse_fixup.c`).
- **A player hangs at the top of a jump.** The console does it too: the physics
  library puts a body to sleep when two looks 0.2 seconds apart find it in the
  same place, and it wakes when its stick moves. The tests step forward and back
  after each jump, as a thumb would.
- **A betrayed player who presses X while dead** asks the game to boot the
  machine that killed it, and a host can boot itself so
  (`players_update_spawns_and_actions`). The tests' dead players never press X.

### The host's moves of a client's player

A client's machine owns its own player's movement. When a test moves that player
on the host, the host keeps the move only from 2 away from where the client has
it (5 for a vehicle), and the client follows only from 3 (8 for a vehicle;
`simulation_object_choose_correction`). So a test's move must be longer than 3.

### The end of a game

- **The host ends it** from its pause list (`session_party_request_game_end`),
  after a dialog that asks. Every copy then shows the results, the main menu's
  map is loaded again, and the members stay. B on the results takes everybody
  back to the lobby when the host presses it (`session_party_return_to_lobby`);
  any other copy is asked whether to leave.
- **It ends by itself** at its time limit or score to win. The lobby's own game
  has 8 minutes and 25 points. The clock is the game's tick count, so on a slow
  machine the 8 minutes take longer. With flags or bombs its last five seconds
  wait while one is carried or armed, or somebody who could take it is near, at
  its home too (0x2431a0).
- **A member leaves** from its pause list, or from the results. The others play
  on, and the results keep its row in the last place. It can join the same game
  again while that runs.
- **The host leaves** from its pause list, or in the lobby. One of the others,
  not always the same, leads within a second, with the host's items in its
  lists. With one copy left the game ends by itself.
- **A machine that goes without a word** (its power goes, its cable is out) is
  left out after the game's own 22 seconds. When it was the host, the world
  stands still from about 10 seconds after until a new host leads, and a client
  that joins the new host's world starts its game clock from 0.
- **A machine that comes late** gets the world as it is, and counts its ticks
  from 0.

## What was tried

With whole games of up to 16 copies, Linux and Windows programs, in private
networks on one machine.

### The networks people have at home

`home_network_test.py` puts two copies on made-up networks of these kinds, with
no setting but where the table says so. The client has to find the host's game
with the game's own search, keep it on its list, and join it:

| The network | They meet |
| --- | --- |
| One card each; or each PC twice on one network, by cable and wireless | yes |
| A virtual machine's card on both PCs, with the same address, and no router | yes |
| A VPN that looks like any card and that the system sends everything through, on both, on the host or on the client | yes, past it |
| One PC on two networks, whose way out is the network the other is not on | yes |
| One cable from PC to PC and no router, each card with an address of its own choice | yes |
| Two homes that a VPN joins PC by PC, with no broadcast and datagrams of 1,280 bytes at most | no; yes once a setting of one names the other |
| No broadcast reaches one of the two | yes |
| No broadcast reaches either | no; yes once a setting of one names the other |
| A firewall told no, on the client | no; yes once its setting names the host |
| A firewall told no, on the host | no: its game is on nobody's list, which holds "Create New Game" alone |
| Two copies on one PC, also with a virtual card and a VPN | yes |

All of it holds with either of the two a Windows program.

### A full house

`full_house_test.py` fills a session: 16 copies with a player each, eight with
two, or four with four (split screen). Everybody runs, jumps, shoots and throws
grenades, so players die and come back.

- **All copies agree.** In the middle a copy has each player 0.02 to 0.04 from
  where the host has it, and 1.1 at most but for the tenth of a second in which
  a player is set down at a new place. Every copy's results screen shows the
  same. So it is with every kind of game and each of the menu's 39 ready-made
  ones, on every map of the disc, by radio and headset, with players in
  vehicles, with a Windows host, and in four homes on a VPN.
- **What lies about** (vehicles, crates, weapons, a flag) does so within 0.4 on
  every copy. The differences are the game's own: of a new round's crates one
  that stands on another can come first and sink, and one in 160 dropped weapons
  falls through the floor on every client.
- **What it sends.** The host 49 KB a second in all with four copies, 385 KB
  with 16 (at most 532, which is 4 Mbit); each client 5 KB.
- **Somebody leaves.** A member that leaves in the game can join it again, with
  no points, as on a console. When the host leaves, another copy leads within
  0.6 seconds, and the players left keep their places, points and flags.
- **A slow PC.** The game runs two ticks a frame at most (0x146660), so a copy
  that shows fewer than 15 frames a second falls behind the clock. A slow client
  is slower itself, and the others notice nothing. With a host at 13 the others'
  vehicles hop once a second on everybody's screen, since the clients' game runs
  ahead of the host's; with a host at 5 a game of one minute takes three.

The guests of a machine sign in at the lobby: START on another gamepad opens a
list of the saved profiles nobody on that machine plays, and "Default", which
serves any number of players (`profile_list_rebuild`, 0x24a190). Of players with
the same name the later ones get other names.

### A network that is not perfect

`poor_network_test.py` puts a relay between the copies. Distances are in the
game's own units, of which a player covers up to 2.3 a second:

| One way | Lost | Joins that held | Others' players from where the host has them (middle / 95 of 100 / most) |
| --- | --- | --- | --- |
| 0 ms | none | all | 0.03 / 0.07 / 0.08 |
| 20 ms | 1 to 10 in 100 | all | 0.03 / 0.10 / 0.19 |
| 60 ms | 1 to 10 in 100 | all | 0.10 / 0.18 / 0.32 |
| 150 ms | 3 in 100 | 12 of 13 | 0.25 / 0.38 / 0.61 |
| 150 ms | 10 in 100 | 4 of 5 | 0.26 / 0.38 / 0.52 |

- **A join is what a bad network spoils.** It takes several datagrams in turn
  within [the game's own limits](#the-games-own-limits). The player tries again.
  Once in, nobody was thrown out. A machine that leaves can join again at once,
  but when the leaver's last word is lost, the host's game may keep the old
  connection for some seconds and give it to that machine's next join, which
  then ends without an answer after 8 seconds.
- **When a hit counts.** A client's shot goes to the host, which alone finds
  what it hit. With 90 ms one way a hit counts 0.09 seconds later than near each
  other, and who fired sees the shield fall 0.2 later, whatever the weapon, a
  vehicle's gun too. The host's own player waits for nothing.
- **Who aims with the mouse itself** (`HALO2_PORT_WINDOW_MOUSE_AIM`,
  `port/window/README.md`) gets no help with the aim from any copy, near or far.
  Shots that fly after their target do so for the mouse too.
- **Nobody on foot jumps,** but others' vehicles hop when the delay is uneven.
  The game puts a vehicle right at once when it is more than 0.2 off
  (`simulation_object_move_at_once`, which draws the way smoothly for players
  alone), and one that goes 6 a second is that much off when a datagram comes a
  tick late. One's own hardly ever hops.

## Settings

Read from the environment at the first networking call, and again each time the
secure layer starts up.

| Setting | What it does |
| --- | --- |
| `PORT_ONLINE_ADDRESS` | The host's IPv4 address to use, and no other card's, or `off` for none. Without it: all of the PC's cards, and first in the machine's address one that is up and running and not the loopback one, by preference one that can broadcast, then the one the system sends to far hosts from, then one whose address was given rather than its own choice. In the Android app, which has no network play, `off` is the default. |
| `PORT_ONLINE_PORT_BASE` | A number from 0 to 64529, added to the game's datagram ports, 1000 to 1006, and to the port's own, 1002. Without it, or with one that is none, 30000, or the first of 30100, 30200 and 30300 whose ports are free. |
| `PORT_ONLINE_LINK_BASES` | The bases of other copies on the same network, a comma list of up to 16. Each broadcast goes to them too. Needed only for a base that was set and is not 30000. |
| `PORT_ONLINE_BROADCAST` | Where a broadcast goes, a comma list of up to 16 addresses: other PCs', where a router lets no broadcast through. Without it: each card's own broadcast address, 127.255.255.255 for a 127 address, or 255.255.255.255. |
| `PORT_ONLINE_ACCOUNTS` | The machine's accounts: up to 16 gamertags with commas between them, each of 1 to 15 letters, digits and spaces. One that does not read so is left out. |
| `PORT_ONLINE_HEADSET` | The controllers that have a headset: numbers 0 to 3 with commas between them. |
| `PORT_ONLINE_HEADSET_MICROPHONE`, `PORT_ONLINE_HEADSET_EARPIECE` | Either makes the headset the sound one. `host` is the host's own sound; anything else names a sound file of 16-bit samples, one channel, 8,000 a second, which is spoken or written. There is one of each, for the first controller with a headset. **To talk, set both to `host`.** |
| `PORT_ONLINE_HEADSET_LIBRARY` | The library the host's sound is reached through. For tests. |
| `PORT_ONLINE_HEADSET_TALK` | `on`: a scripted headset talks all the time, and a microphone that is a file speaks. Without it they talk when a test says so. |
| `PORT_ONLINE_LAG` | `DELAY,JITTER,LOSS`: each datagram is read that many milliseconds late, plus a random part of the second number, and that many in a thousand never. For tests. |
| `PORT_ONLINE_TRACE` | A line on the standard error for each online service call, key call and address call: the game's functions that led to it, its count and the time. |
| `PORT_ONLINE_TRACE_PACKETS` | A line for each datagram sent, read or dropped, with the reason (`online_host.h` has the form). |
| `PORT_ONLINE_MENU_PAD` | The file whose lines `menu_pad.c` presses: `press`, `tap`, `steer` and `end`, described in that file. Taps need `HALO2_PORT_GAMEPADS=0`. |

The other folders' settings are in `port/README.md`. Those that begin with
`PORT_TEST_` are read by the test programs alone, whose first comment lists
them.

## On Windows: the host side

`online_host_windows.c`, `voice_sound_windows.c` and the shared files are plain
C over the runtime's stand-in headers (`port/runtime/windows`). No Windows
header is used; everything of the system's that these files call is declared in
them, under names of their own.

**The name rule.** Five of the game's socket calls, and the 41 system calls the
runtime gives the game, have the very names of the system libraries' own
functions, and the port's objects define them. A host object that imported one
would bring the system's into the link beside the port's, and the link would
stop. So the host side imports none: it loads the socket library at run time and
calls through pointers, and takes everything else from the runtime's host layer.
`build_test.py` checks it on every build.

**Where Windows's sockets differ** from a POSIX host's, the game sees none of
it:

- A socket cannot be asked whether it waits, so the host part keeps the answer,
  for 256 sockets.
- A read has no flag for not waiting, so the socket is asked first.
- A datagram longer than its room is an error there; it is cut off here.
- A datagram that could not be delivered fails the next read or send of the
  socket that sent it, and anyone on the network can cause that. Both notices
  are turned off; one that comes all the same is passed over, and after 64 in a
  row the read says that nothing is there now.
- A send without room for the moment is one that would wait. A network that is
  off and a host known to be down are no route.
- Two programs may hold one port, so a port is asked for alone.
- A wait on no socket is an error there; it is a pause here.
- The interface list does not say what is running. The interface the system
  would send from to a far host is found by pointing a datagram socket at one,
  which sends nothing. The broadcast address is worked out from the mask.

**Threads.** The microphone's, the earpiece's and the menu pad's each ask the
runtime first for a stack for a fault's report (`port_host_fault_stack`), so who
links `voice_sound.c` or `menu_pad.c` links `port/runtime/sse_fixup.c` too.

## The tests

| Script | What it checks | Needs |
| --- | --- | --- |
| `build_test.py` | Offline answers: 159 checks. `--native`: 103 offline checks on the native build and 406 native ones, the name rule, the scripted gamepads, and a stack overflow on each of the headset's threads. `--windows` builds them as Windows programs, with 70 checks of a real PC's ways; `--wine` runs them; `--windows-library ucrtbase` takes the other C library. `--cc`, `--std`, `--compiler gcc` and `--host-headers` are other ways to build. | clang; for Windows, `lld-link` and Wine's 32-bit DLLs |
| `online_host_test.py` | Two, three and four copies on one PC wait until all have chosen their ports, then take them; one that finds no ports says so once; the highest base a setting may name; what a copy says of a headset that lacks an end, and of a list of addresses or bases that it cannot read whole; and the ports that the tests take. | Linux with user namespaces |
| `changing_network_test.py` | 19 parts, 20 seconds: every set of ports taken, and one port of the copy's own; which card is taken; a VPN started after the game; whom the PC's other addresses are told; a cable out, another address, a network away for 1.5 to 13 seconds; a datagram that comes twice or to the wrong machine; a session that names no machine; floods. | the same |
| `headset_server_test.py` | The sound server starts after the game, goes and comes back: the headset plays and records again, and sends nothing of a room in which nobody speaks. | Linux |
| `fault_report_test.py` | A fault on the main thread, on another one, and where a stack has run out: the whole-game tests report each and end with their own status. | Linux |
| `full_house_compare_test.py` | Made-up lists with a fault each: the comparison of the copies finds every one. | nothing |
| `full_house_plans_test.py` | A made-up world without the game: every vehicle is laid on its roof in turn, a driver who is stuck backs off, and every copy hears of a meeting, whichever copy leads. | Linux |
| `menu_run_test.py` | `menu_run.py --windows-desktop`: the program is found and followed on its own desktop, one that never starts ends the copy. | nothing |
| `online_service_test.py` | 66 checks of the online service past start-up. | the link |
| `system_link_test.py` | Five copies: find, stay alone, join. 59 checks. `--no-join` finds only. | the link |
| `stranger_test.py` | Searches without end, noise, damaged datagrams from outside and in the members' names. 35 seconds. | the link; Linux |
| `home_network_test.py` | 21 layouts of two PCs' networks, 10 seconds each. `--windows host` or `client` makes that copy a Windows program. | the link; Linux with `nft` |
| `system_link_game_test.py` | [A game](#the-game-test). | the link, the maps |
| `network_away_test.py` | A game that loses its network again and again, 90 seconds. `--how`, `--away`, `--every`, `--map-seconds` and `--expect` set how: `--how sleep` has the PC sleep, `--second-card` leaves it another card. | the same; Linux |
| `poor_network_test.py` | A game over a relay with a delay, a loss and swapped datagrams. `--grid` plays nine networks; on the worst of them a join can fail, and so the test. | the same |
| `full_house_test.py` | [Up to 16 players](#the-full-house-test). | the same |
| `menu_run.py` | [Copies driven through the menus](#through-the-menus). | the same |

"The link" is `port/link.py`'s build of the whole game, which a script makes
itself unless `--reuse` finds one. The whole-game tests take `--windows` for
Windows programs under Wine, with a tag built with `port/link.py --windows`, and
some `--mixed` for both kinds in one session. No script here stops or signals
anything of Wine's: each copy has a time limit and ends itself. Copies of both
kinds compare what they saw by the wall clock, since Wine's steady clock drifts
from the POSIX programs'. On a busy machine run one at a time: a copy whose
frames take seconds meets the game's own limits.

### The game test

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

### The full house test

`full_house_test.py` plays a game to its own end and compares what every copy
wrote down: where each player and thing was, who carried what, who hit whom, and
the results.

| Option | What it does |
| --- | --- |
| `--copies N`, `--players N` | 2 to 16 copies with 1 to 4 players each, 16 players in all. |
| `--type KIND`, `--then KIND,KIND` | The kind of game (`hill`, `flag:2` for the second ready-made flag game), and more to play after it. |
| `--map NAME,NAME`, `--map every` | A map for each game, or a game on every map. |
| `--scene WHO` | Who leaves, or whose PC sleeps, and when; `joins` counts the joins that hold. |
| `--voice`, `--mute` | Everybody talks, in a game of teams by radio too; players with guests mute each other. |
| `--switch`, `--board`, `--drive` | A player presses the map's switch; players throw each other out of vehicles; they drive at each other at full speed and fire. |
| `--hits WAY,WAY` | Players of two copies meet and one fires at the other: when a hit counts. A game for each way: a weapon by its number in the game's own setting (3 to 18), `blow`, `grenade`, and `beside`, `scope`, `needles` and `charged`, which with `--mouse COPY` tell a mouse's shots from a gamepad's. |
| `--delay MS`, `--spread MS`, `--loss PERCENT`, `--swap PERCENT` | A worse network, with `--far COPY` for that copy alone. |
| `--slow COPY:MS` | Each of that copy's frames takes so much longer. |
| `--vpn`, `--one-pc`, `--houses N` | Each PC in a home of its own, joined one by one; up to four copies on one PC; so many sessions on one network. |
| `--lacks` | The last client lacks the first map. |
| `--windows COPY,COPY`, `--windows N` | These copies, or the last N, are Windows programs. |

### Through the menus

`menu_run.py` starts copies of the port as a player would and drives each from
the title. It reads each copy's screens, lists and session from the copy's
memory, and presses when the screen a press is for is there. It needs a run
image with the native families:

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

## What is not done, or was never tried

- **An online service.** Nobody is ever signed in to one, so there are no
  friends, messages, statistics, matchmaking or downloads, and no profile is
  signed in with its account in a game.
- **Most of a real Windows PC.** Players have joined two of them over system
  link and played. The tests run Windows copies under Wine, whose sockets never
  send the notice of a datagram that was not delivered (`online_windows_test.c`
  has a made-up library for that).
- **Windows's own firewall.** What a "no" to its question does was tried with a
  Linux filter that lets in only answers. Windows may let in more.
- **Most real networks.** Two Windows PCs in one home have played. The tests have
  all their copies on one machine.
- **The internet.** Copies find each other on one network, and nothing here gets
  through a router with address translation. Players have played over a VPN that
  makes one network of two homes; one that joins PC by PC is tested here alone.
- **IPv6** works for the socket calls and carries no game.
