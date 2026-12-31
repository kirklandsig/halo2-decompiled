# Networking, online service and voice

This folder answers every networking, online service and voice call the game makes. With it, copies of the port on one
network find each other and play system link games, 16 players at most, and talk while they play. There is no online
service, so nobody is ever signed in to one.

**To play with others**, see [Playing together on a home network](docs/playing_together.md).

It is built in one of two ways:

- **Native**, the usual one: the network, the secure layer over it, the accounts and the voice are real.
- **Offline** (`port/link.py --no-online-native`): every call is answered as a console with no network cable, no sign-in
  and no headset would answer it.

## How it works

**Two sides.** The *game's side* (`.cpp`) is built as a game file is, so each function has the very name and convention
the game calls. The *host's side* (`.c`) is plain C over the system's sockets, clock and sound. `online_host.h` is all
that they know of each other.

**Finding a game.** The game broadcasts its search on its own port. The port sends that to every network the PC has a
card on, and to each copy it has heard lately. The host's answer names its machine by up to five addresses, so a PC with
a VPN or a virtual machine's card is found too.

**Datagrams.** The game knows a peer by a made-up address, one for each machine. The port keeps the list of real
addresses behind it, puts a header of 60 bytes in front of every datagram, and drops what does not carry a registered
key. So a copy of the port plays only with other copies of the port. [The native families](docs/how_it_works.md) has all
of it.

**Voice.** A headset's microphone is packed into nine bytes for each 20 ms and sent with the game's own datagrams; the
engine puts late frames back in order and hands them to the headset or, in a map, to `port/sound` as a sound at the
talker's place.

## What is surprising here

- **The host's world is the one that counts,** but each client owns its own player's movement. A test that moves a
  client's player on the host has to move it more than 3 away, or the client does not follow
  ([more](docs/system_link_game.md)).
- **Nothing in a datagram is signed or encrypted.** Everything that arrives is checked, but whoever is on the network
  can join or spoil a session ([what is checked](docs/strangers_and_failures.md)).
- **Times in the game's own code decide what a slow PC can do:** a join must be done in 8 seconds, a game leaves the
  list after 2 ([the list](docs/system_link_game.md#the-games-own-limits)).

## The files

| The game's side | |
| --- | --- |
| `online_offline.cpp` | Every stand-in. With `PORT_ONLINE_NATIVE` it leaves out the families below and answers the rest. |
| `online_native.h`, `online_native.cpp` | What the native files ask of each other; start-up, clean-up and the link. |
| `online_machines.cpp` | Session keys, machine addresses, routes and channel states. [connection_test.cpp](connection_test.cpp) checks them on a made-up network. |
| `online_sockets.cpp` | The socket calls, the header of a datagram, and what goes to everybody. |
| `online_probes.cpp` | The quality-of-service probes, and the word that a copy is here. |
| `online_accounts.cpp` | The machine's accounts and the sign-in. |
| `voice_engine.cpp` | The voice engine: who can talk, the order of the frames, voice mail. |

| The host's side | |
| --- | --- |
| `online_host.h`, `online_bytes.h` | The boundary: plain C calls, structures with the same layout on both sides, the notes on the traces; and numbers as bytes, for both sides. |
| `online_host.c`, `online_host_lag.c`, `online_host_trace.c` | What is the same on every host: the settings, the choice of card and ports; for tests, a worse link; the two traces. |
| `online_host_cards.c` | The worker that asks for network cards and the list the game uses while it waits for an answer. |
| `online_host_system.h` | What each system supplies, how to compare IPv4 addresses under a subnet mask and which address settings the desktops share. |
| `online_host_windows.c` | Windows sockets, network cards and random bytes. |
| `online_host_posix.c`, `online_host_posix.h` | The socket calls and interface list Linux, the Mac and Android share. The desktop calls are at the end of the C file. |
| [online_host_android.c](online_host_android.c) | The app's System Link switch, Wi-Fi and hotspot addresses, the checks on each datagram and the sockets to close when the game ends. |
| `voice_headset.c` | Which gamepads have a headset, the scripted headset, and the talkers' way to the speakers. |
| `voice_sound.h`, `voice_sound.c` | The sound headset: a microphone and an earpiece, each the host's own sound or a sound file. |
| `voice_sound_posix.c`, `voice_sound_windows.c` | The host's own sound: the sound server of a POSIX desktop, Windows's wave devices. |
| `voice_codec.h`, `voice_codec.c` | The speech codec, 20 ms of speech in nine bytes, and the voice mask. |
| `menu_pad.c` | Up to four gamepads that a script outside the program drives, for `menu_run.py`. Without its setting it does nothing. |

| Tests of the calls | |
| --- | --- |
| `test_checks.h`, `test_output.h` | How the C++ tests count their checks; what a tested part prints, kept for a check to search. |
| `build_test.py`, `build_test_windows.py` | Build and run the programs below, down to `network_cards_test.c`, and `menu_pad_test.c`, `online_windows_parts_test.c`, `voice_codec_test.c` and `online_host_parts_test.c`; the second has the Windows part. |
| `online_offline_test.cpp` | Every stand-in's answer, and the record of online service calls. |
| `online_native_test.cpp`, with `online_native_test_sockets.h`, `_probes.h`, `_strangers.h`, `_voice.h`, `_sound.h`, `_lag.h` | The native families on the loopback interface, called as the game's callers call them. |
| `online_native_test_host.c`, with `_posix.h`, `_windows.h` | That test's host side: the far end of a connection, a second process, sound files. |
| `online_native_test_server.c`, with `_posix.h`, `_windows.h` | A library that stands in for the host's sound, so no test opens a real microphone. |
| `online_windows_test.c` | What a real Windows PC does to the host's side and Wine does not show. |
| `network_cards_test.c` | The system takes three seconds over the list of network cards, or never answers, and the game's frames go on; a PC whose first card comes late. |
| `voice_speakers_test.h`, `voice_speakers_test_stand_in.c` | Stand in for the sound device's voice source in these programs, which link no sound device. |
| `voice_heard_test.h` | What a headset has heard of each talker, for the native, the system link and the full house tests. |
| `online_host_test.py`, `online_host_test.c` | Several copies on one PC choose their ports. |
| `changing_network_test.py`, `.cpp`, `changing_network_test_host.h`, `.c` | A network that changes, and one that a stranger fills, on made-up cards. |
| `headset_server_test.py`, `.c`, `headset_server_test_stand_in.c`, `headset_server_test_states.h`, `voice_sound_test.c` | A sound server that comes, goes and hangs. Speech detection, playback delay, lost frames and shutdown. |
| `menu_pad_test.c` | The scripted gamepads. |
| `online_windows_parts_test.c` | Windows route lookup, socket waits and the state passed to a second process, checked on Linux with stand-in calls. |
| `voice_codec_test.c`, `online_host_parts_test.c` | The speech codec's arithmetic; the POSIX host's port and wait limits and the packet trace. `build_test.py --native` runs both. |
| `voice_play_test.c` | The calls round each write to the earpiece, for which the app waits before it pauses. `python3 port/small_tests.py voice_play` builds and runs it. |

| Tests of the whole game | |
| --- | --- |
| `whole_game.py`, `private_network.py`, `code_addresses.py` | What they share: a test in the place of the game's start-up, starting copies; networks of a test's own; the names of the code addresses in a report. |
| [code_addresses_test.py](code_addresses_test.py) | A Windows linker map and two reports made up for the test. Check the function and offset of each fault, SSE fix-up and caller after relocation with `python3 -B port/small_tests.py code_addresses`. |
| `system_link_test_host.h`, `.c` | The host side of every whole-game program: a clock, files, a fault's report (`fault_report_test.c` tries that). |
| `system_link_test_network.h`, `_streams.h` | The game's network part without a map; a look at the message streams. |
| `system_link_test.py`, `.cpp` | Copies find each other and join. |
| `online_service_test.py`, `.cpp`, `online_service_calls.h` | The online service past start-up. |
| `stranger_test.py` | Searches without end, noise, damaged datagrams and messages in another's name, in the lobby and in a match. |
| `home_network_test.py` | The networks people have at home. |
| `system_link_game_test.py`, `.cpp` | A system link game from the lobby to its end and back. |
| `system_link_game_test_run.h`, `_map.h`, `_end.h` | Its parts: a copy's start and frames; the frames in the map and what is checked after them; the game's end, and who leaves or comes late. |
| `system_link_game_test_walk.h`, `_actions.h`, `_places.h`, `_kill_volumes.h`, `_seats.h`, `_seat_entry.h`, `_fire.h`, `_fire_places.h`, `_fire_pad.h`, `_voice.h`, `_voice_mail.h`, `_mute.h`, `_voice_map.h` | What the players do there, by subject. |
| `system_link_game_parts_test.py`, `.cpp` | Whether that test says so when something goes wrong round it, and whether its frame is the game's. |
| `network_away_test.py`, `poor_network_test.py` | The same game on a network that goes away, and on a slow and lossy one. |
| `full_house_test.py`, `.cpp` | Up to 16 players on up to 16 copies, a game of any kind to its own end. |
| `full_house_test_pad.h`, `_objective.h`, `_world.h`, `_switch.h`, `_board.h`, `_drive.h`, `_jumps.h`, `_looks.h`, `_hits.h`, `_mouse.h`, `_messages.h`, `_voice.h`, `_mute.h`, `_voice_map.h`, `_meet.h`, `_boot.h`, `_scenes.h` | Its players and what each copy writes down, by subject. |
| `full_house_compare.py`, `full_house_compare_test.py` | Whether the copies of a full house agree; and whether that finds a fault. |
| `full_house_plans_test.py`, `.cpp` | Whether its host and its drivers do what they are to, in a made-up world. |

| Copies driven through the menus | |
| --- | --- |
| `menu_run.py` | The command line and the run. |
| `menu_plans.py`, `menu_planner.py` | Which steps a copy takes; how they are taken. |
| `menu_profile_steps.py`, `menu_guest_steps.py`, `menu_end_steps.py` | The planner's steps for profiles and accounts, for guests, and for a game's end. |
| `menu_screens.py`, `menu_copies.py`, `menu_report.py` | What is read from a copy's memory; its process and files; the summary. |
| `menu_fight.py` | A player that fights. |
| `menu_run_test.py` | A check of the script, with a small stand-in for Wine. |
| `online_tools_test.py` | Checks of the menu planner, the fighter, the relay of `home_network_test.py` and `online_host_test.py`, on made-up screens, memory and packets. |
| `system_link_command_test.py` | A check of the commands with which `system_link_test.py` starts its copies. |

The console's calls are declared in `port/platform/xtl_net.h`, `xonline.h` and `xhv.h`, with what an answer must be and
which of the game's functions decide it: read those before changing an answer. `port/link.py` takes this folder's files
by itself and leaves out what has `_test` in its name.

## Testing a change

    python3 port/online/build_test.py --native           # the calls, a minute
    python3 port/online/system_link_test.py              # links the whole game, then copies find each other and join
    python3 port/online/system_link_game_test.py --drive-d DIR --reuse     # a whole game

`DIR` is the folder that holds the `maps/` folder of your own copy of the game;
the tests read it and never write it. `--reuse` keeps an earlier link of the
same `--tag` (`online-system-link` without it). Anything in a map also needs
`HALO2_PORT_XBE`, the path of your copy's `default.xbe`. No window opens, and
everything runs on the loopback interface or in private networks: nothing leaves
the machine. Output goes to `build/port/TAG/`.

| Script | What it checks | Needs |
| --- | --- | --- |
| `build_test.py` | Every offline answer. `--native`: the native calls on the loopback interface, that no host file refers to a name the game's side defines ([the name rule](docs/how_it_works.md#on-windows-the-host-side)), the scripted gamepads, the speech codec, the POSIX host's limits and the packet trace, the parts of the Windows side that run on Linux, the list of network cards from a system that is slow, and a stack overflow on each of the headset's threads. `--windows` builds the offline, native and network card tests as Windows programs, and `online_windows_test.c` with them, for what a real PC does and Wine does not show; `--wine` runs them; `--windows-library ucrtbase` takes the other C library. `--cc`, `--std`, `--compiler gcc` and `--host-headers` are other ways to build. | clang; for Windows, `lld-link` and Wine's 32-bit DLLs |
| `online_host_test.py` | Two, three and four copies on one PC wait until all have chosen their ports, then take them; one that finds no ports says so once; the highest base a setting may name; what a copy says of a headset that lacks an end, and of a list of addresses or bases that it cannot read whole; and the ports that the tests take. | Linux with user namespaces |
| `fault_report_test.py` | A fault on the main thread, on another one, and where a stack has run out: the whole-game tests report each and end with their own status. | Linux |
| `changing_network_test.py` | 20 parts, 20 seconds: every set of ports taken, and one port of the copy's own; which card is taken; a system that takes seconds to list its cards; a VPN started after the game; whom the PC's other addresses are told; a cable out, another address, a network away for 1.5 to 13 seconds; a datagram that comes twice or to the wrong machine; a session that names no machine; floods. | Linux with user namespaces |
| `headset_server_test.py` | The sound server starts after the game, goes and comes back, and stands still for a while: the headset plays and records again each time, can be switched off meanwhile, and sends nothing of a room in which nobody speaks, nor when its mute switch goes off again. | Linux |
| `full_house_compare_test.py` | Made-up lists with a fault each: the comparison of the copies finds every one. | nothing |
| `full_house_plans_test.py` | A made-up world without the game: every vehicle is laid on its roof in turn, a driver who is stuck backs off, players are put at what lies about, every copy hears of a meeting, whichever copy leads, and whoever was near until just before a turn of talk may still be heard in it. | Linux |
| `system_link_game_parts_test.py` | The whole-game tests' frame makes the calls of the game's own main loop, in its order; and in a made-up world without the game: a copy that never comes, a frame that takes seconds, a full disk and a game too long for its samples are told of. | Linux |
| `menu_run_test.py` | `menu_run.py --windows-desktop`: the program is found and followed on its own desktop, one that never starts ends the copy. | nothing |
| `online_service_test.py` | The online service past start-up. | the link |
| `system_link_test.py` | Five copies: find, stay alone, join. `--no-join` finds only. | the link |
| `stranger_test.py` | Searches without end, noise, damaged datagrams from outside and in the members' names, and whole messages about the session from a machine outside it. 45 seconds. With `--drive-d` the same in a whole match of three copies, 10 minutes, and two parts more: damaged datagrams that the game reads in the place of a member's next one, and a host that stands still for eight seconds. `--windows COPY` makes one copy a Windows program. | the link; a match: the maps; Linux with user namespaces |
| `home_network_test.py` | 21 layouts of two PCs' networks, 10 seconds each. `--windows host` or `client` makes that copy a Windows program. | the link; Linux with user namespaces and `nft` |
| `system_link_game_test.py` | [A game](docs/tests.md#the-game-test). | the link, the maps |
| `network_away_test.py` | A game that loses its network again and again, 90 seconds. `--how`, `--away`, `--every`, `--map-seconds` and `--expect` set how: `--how sleep` has the PC sleep, `--second-card` leaves it another card. | the link, the maps; Linux with user namespaces |
| `poor_network_test.py` | A game over a relay with a delay, a loss and swapped datagrams. `--grid` plays nine networks; on the worst of them a join can fail, and so the test. | the link, the maps; Linux with user namespaces |
| `full_house_test.py` | [Up to 16 players](docs/tests.md#the-full-house-test). | the link, the maps; Linux with user namespaces |
| `menu_run.py` | [Copies driven through the menus](docs/menu_run.md). | the link, the maps |

"The link" is `port/link.py`'s build of the whole game, which a script makes
itself unless `--reuse` finds one. The whole-game tests take `--windows` for
Windows programs under Wine, with a tag built with `port/link.py --windows`, and
some `--mixed` for both kinds in one session. No script here stops or signals
anything of Wine's: each copy has a time limit and ends itself. Copies of both
kinds compare what they saw by the wall clock, since Wine's steady clock drifts
from the POSIX programs'. On a busy machine run one at a time: a copy whose
frames take seconds meets the game's own limits.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Playing together on a home network](docs/playing_together.md) | the steps for players: starting, the firewall, two copies on one PC, when it does not work, a headset |
| [How the network works](docs/how_it_works.md) | [The native families](docs/how_it_works.md); [Machines and datagrams](docs/how_it_works.md#machines-and-datagrams), [Probes, broadcasts and accounts](docs/how_it_works.md#probes-broadcasts-and-accounts), [The probes, call by call](docs/how_it_works.md#the-probes-call-by-call), [Voice](docs/how_it_works.md#voice), [How much the tables hold](docs/how_it_works.md#how-much-the-tables-hold), [How the stand-ins answer (offline)](docs/how_it_works.md#how-the-stand-ins-answer-offline), [On Windows: the host side](docs/how_it_works.md#on-windows-the-host-side) |
| [Strangers on the network, and a network that fails](docs/strangers_and_failures.md) | [What a stranger on the network can send](docs/strangers_and_failures.md#what-a-stranger-on-the-network-can-send), [When the network fails](docs/strangers_and_failures.md#when-the-network-fails) |
| [How a system link game goes](docs/system_link_game.md) | whose word counts, who leaves, what the menus ask an online service; [What can stop a game or a player](docs/system_link_game.md#what-can-stop-a-game-or-a-player), [The host's moves of a client's player](docs/system_link_game.md#the-hosts-moves-of-a-clients-player), [The end of a game](docs/system_link_game.md#the-end-of-a-game), [The game's own limits](docs/system_link_game.md#the-games-own-limits), [The online service past start-up](docs/system_link_game.md#the-online-service-past-start-up) |
| [What was tried](docs/tried.md) | [The networks people have at home](docs/tried.md#the-networks-people-have-at-home), [A full house](docs/tried.md#a-full-house), [A network that is not perfect](docs/tried.md#a-network-that-is-not-perfect) |
| [The larger tests and their options](docs/tests.md) | [The game test](docs/tests.md#the-game-test), [The full house test](docs/tests.md#the-full-house-test), [Through the menus](docs/tests.md#through-the-menus) |
| [Copies driven through the menus](docs/menu_run.md) | `menu_run.py`: [what a copy is](docs/menu_run.md#what-a-copy-is), [what it writes](docs/menu_run.md#what-it-writes), [kept drives](docs/menu_run.md#drives-kept-for-the-next-run), [presses](docs/menu_run.md#presses), [a game to its end](docs/menu_run.md#a-game-to-its-end), [Windows programs](docs/menu_run.md#windows-programs) |

The settings begin with `PORT_ONLINE_` and are in [Settings](../docs/settings.md#more-on-some-of-them).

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
- **Most real networks.** Two Windows PCs in one home have played. Nobody has
  tried two phones, or a phone and a PC. On the Mac two copies on one machine
  have met. The tests have all their copies on one machine.
- **The internet.** Copies find each other on one network, and nothing here gets
  through a router with address translation. Players have played over a VPN that
  makes one network of two homes; one that joins PC by PC is tested here alone.
- **IPv6** works for the socket calls and carries no game.
