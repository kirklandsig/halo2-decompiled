<!-- port/online: the offline stand-ins for the console's networking, online
     service and voice libraries, the native networking and voice that take
     their place, their tests and the scripts that run them. -->

# Networking, online service and voice

This folder answers every networking, online service and voice call the
game makes. It does so in two ways:

- **Offline** (`port/link.py --no-online-native`): every call is answered
  as a console with no network cable, no sign-in and no headset would
  answer it.
- **Native** (`PORT_ONLINE_NATIVE`, which `port/link.py` sets by itself):
  the network, the secure layer over it, the accounts and the voice are
  real. Copies of the port on one network find each other and play
  system link games, with voice. There is no online service behind it, so
  nobody is ever signed in to one.

Nothing here is part of the console build, and nothing here changes the
game source. A copy of the port can play only with other copies of the
port: its datagrams have a header and its voice a codec of its own.

Maps are named by letter here. Map J is the one the system link lobby
offers first; map A is the first by name, which most tests take.

## Playing together on a home network

For two or more people, each with a PC (Linux or Windows), their own copy
of the game's files, and the same home network. No account, no internet.

**1. The game with the network in it.** Everybody needs a folder made from
the same state of this repository. `port/link/README.md` lists the tools;
the network is in the folders it makes for a player:

    # for a Linux PC, and for a Windows PC, also made on Linux
    python3 port/link/player_folder.py --linux FOLDER --windows OTHER

**2. Start it.** Linux: double-click `halo2-port` in that folder. Windows:
double-click `halo2-port.exe`. The first time it asks for the copy of the game: the
image of the disc, or `default.xbe` in the folder that holds it and `maps`;
without the executable no game starts.

**3. Meet.** Take a profile, the main menu's fourth entry, "System Link", and
A on the sign-in screen. One person takes "Create New Game"; the others
see that game in the same list seconds later and pick it. In the lobby the
first person picks map and kind of game under "Game Setup" and starts. That
person's PC runs the game for all, so it ought to be near the others, on a
cable, and show 15 pictures a second or more, or everybody's game suffers.
Friends on the same PC press START on their own gamepads in the lobby and
take "Default", all of them if they like. A profile of one's own is made
before that, with A on the sign-in screen. 16 players is the most; a second
game can go on beside the first on the same network, and the list shows both.
When a map is missing from somebody's folder the lobby says so and A does
nothing: take another map, or give that PC a whole copy of the game.

**4. The firewall** has to let in UDP ports 31000 to 31006. Windows asks at
the first start: allow private networks. Whoever said no gets no second
question: Windows Security, "Allow an app through firewall", tick the game.
Or type, as administrator, and on Linux where a firewall is on, one of the
others (a second copy on the PC has 31100 to 31106):

    netsh advfirewall firewall add rule name="Halo 2 port" dir=in action=allow protocol=UDP localport=31000-31006
    sudo ufw allow 31000:31006/udp
    sudo firewall-cmd --add-port=31000-31006/udp

**5. Two copies on one PC.** The second needs a place of its own for its
files, or it says that the game runs already and ends. Copy the port's
folder, make an empty folder `drives` in the copy, beside the program,
and start both. The second finds ports by itself. Four copies are the most:
"System Link" in a fifth says that there is no network, until one ends.

**6. When it does not work.** With no network, or in a build made with
`--no-online-native`, "System Link" answers "Network Problems: we could not
detect a network connection". When there is only "Create New Game" in the
list, look at `log.txt` on both PCs: on Windows beside the program, on Linux in
`.local/share/halo2-port` in the home folder, or in the terminal it was started
from. A copy that hears another writes "heard another copy of the game":

- Neither has one: they are on two networks (a guest Wi-Fi is one), both
  firewalls said no, or the router keeps back what is sent to everybody.
  For the last, name the other PC's address in the `settings.txt` of one:
  `PORT_ONLINE_BROADCAST = 203.0.113.11` (put in the address its system shows).
  A VPN between two homes often needs it too, with the other PC's address in it.
- One has it and the other has not: the firewall of the one without it.
- A PC with a VPN, two network cards or a virtual machine: keep the game to one
  of its networks, by its address there in its `settings.txt`, as in
  `PORT_ONLINE_ADDRESS = 192.0.2.7`.
- A line "built from another state of the port": make both folders anew.
- In the game the others' vehicles hop: the network's delay is uneven. Try a
  cable in place of wireless.

**7. A headset.** Three settings make the PC's microphone and sound the
headset of one player: number 0 is who plays with the keyboard, 1 the first
gamepad. On Windows, in a command prompt in the port's folder:

    set PORT_ONLINE_HEADSET=0
    set PORT_ONLINE_HEADSET_MICROPHONE=host
    set PORT_ONLINE_HEADSET_EARPIECE=host
    play.cmd

On Linux put the three in front of `sh play.sh`, on the same line. Without
them you hear the others on the speakers and cannot talk. The profile's
"voice mask" makes your voice another's, half as high. In a map only players
near you hear you, from the speakers and from where you stand; in a team game,
hold the white button (F, or a gamepad's left shoulder) and your whole team
does, in the headset.

## The files

| File | What it is |
| --- | --- |
| `online_offline.cpp` | The stand-ins: one definition for every function of the three libraries that the game's objects call. With `PORT_ONLINE_NATIVE` it leaves out the native families. |
| `online_native.h`, `online_native.cpp` | The game's side of the native families, built as game files are, so each definition has the game's declaration and decorated name: what its files ask of each other; start-up and the link. |
| `online_machines.cpp`, `online_sockets.cpp`, `online_probes.cpp` | Keys, addresses and the ways to a machine; the socket calls and the datagram's header; the quality-of-service probes. |
| `online_accounts.cpp`, `voice_engine.cpp` | Accounts and sign-in; the voice engine and voice mail. |
| `online_host.h` | The boundary between the two sides: plain C calls with the convention written out, structures with the same layout in both ABIs, and the notes on the settings and on both traces. |
| `online_host.c` | The host's side, what is the same on every host: the settings, the worse link for tests, the traces. |
| `online_host_posix.c`, `online_host_windows.c` | What differs: the sockets, the network cards, the random source ("On Windows: the host side"). |
| `online_host_system.h` | What those files ask of each other, and the rule for which interface is taken. |
| `voice_headset.c` | Which ports have a headset, the scripted headset, and the talkers' way to the speakers. |
| `voice_sound.h`, `voice_sound.c` | The sound headset: a microphone and an earpiece, each the host's own sound or a sound file. |
| `voice_sound_posix.c`, `voice_sound_windows.c` | The host's own sound: the sound server of a POSIX desktop, Windows's wave devices. |
| `voice_codec.h`, `voice_codec.c` | The speech codec: 20 ms of speech in nine bytes; the voice mask. |
| `menu_pad.c` | Up to four gamepads that a script outside the program drives, for `menu_run.py`. Without its setting it does nothing. |
| `build_test.py` | Builds and runs the two unit tests below; also as Windows programs. |
| `online_offline_test.cpp` | The offline test: every stand-in's answer, and the record of online service calls. |
| `online_native_test.cpp`, `online_native_test_*.h`, `online_native_test_host.c`, `online_native_test_server.c` | The native test, on the loopback interface: the calls made as the game's callers make them. The server file is a library that stands in for the host's sound, so no test opens a real microphone. |
| `voice_speakers_test_stand_in.c` | Stands in for the sound device's voice source in those two programs, which link no sound device. |
| `online_windows_test.c` | What a real Windows PC does to the host code and Wine does not show. |
| `changing_network_test.*`, `changing_network_test_host.c` | A network that changes, and one a stranger fills, on made-up cards. |
| `online_service_calls.h`, `online_service_test.*` | The online service past start-up, through the game's own code. |
| `system_link_test.*`, `system_link_test_host.c` | Copies of the whole game find each other and join. The host file is every whole-game test's host side. |
| `system_link_game_test.*`, `system_link_game_test_*.h` | A system link game from the lobby to its end and back, with the game's maps; what the players do there and how it is judged, by subject. |
| `full_house_test.*`, `full_house_test_objective.h`, `_world.h`, `_board.h`, `_drive.h`, `_jumps.h`, `_hits.h`, `_mouse.h`, `_mute.h`, `full_house_compare_test.py` | Up to 16 players on up to 16 copies, a game of any kind on any map to its own end, and somebody who leaves; and a check of how the copies are compared. |
| `menu_run.py`, `menu_plans.py`, `menu_planner.py`, `menu_screens.py`, `menu_copies.py`, `menu_report.py` | Copies driven from the title through the game's own menus: the command line and the run; which steps a copy takes; how they are taken; what is read from a copy's memory; its process and files; the summary. |
| `menu_fight.py`, `menu_run_test.py` | A player that fights, for those runs, and a check of the script with a small stand-in for Wine. |
| the other `*_test` files | One script each, in "Running the tests". |

The declarations are in `port/platform/xtl_net.h`, `xonline.h` and `xhv.h`.
Beside each family of calls they say what an answer must be and which of the
game's functions decide it: read those before changing an answer.

## How the stand-ins answer (offline)

- The network link is down. The game starts its transport only when the
  link is up, so the transport, sign-in and every online task never start.
- The calls that start the three services fail if they are reached.
- The game asks for random bytes even offline, for session ids. They come
  from a generator of the stand-ins' own, so the game's random sequence is
  left alone, and are never all zero, since `transport_get_random_identifier` asks again
  while they are.
- No socket is opened and every socket call fails, as "host unreachable"
  and never as "try again". The byte-order calls really swap the bytes.
- The machine has no accounts and nobody is signed in. A call that would
  start a task fails and gives no task, and the game frees its slot.
- The voice engine is created, and reports no headset and nobody talking.
  Voice mail neither records nor plays: on success the game would wait for
  a callback that never comes.

Each online service stand-in counts its calls. `port_online_offline_calls`
copies the record out for the tests; the comment above each stand-in names
the game functions that read its answer and what they do with it.

## The native families

**Start-up and the link.** The link is up whenever the port has a host
address ("Settings") and holds the game's ports. The three start-up calls
then succeed and the game starts its transport. The secure layer takes the
number of keys and peers the game asks for, 8 and 40. Clean-up drops them
all.

**The machine's address.** The game's address of a machine holds its host
address, its port base and six bytes that the game takes as the machine's
name. A PC with a virtual machine's network or a VPN has several cards, and
another PC's virtual card can have the very same address. So the name is
made from the hardware addresses of all the PC's cards and the port base
(from the host address and the base when a setting gives the address), and
the machine's address also carries the addresses of up to four other cards.

**The ways to a machine.** While a machine is heard, what is for it goes to
the address its datagrams come from. Before that, and once it has been
silent for 3 seconds, it goes to each address it may have: the last one,
and those it names that are near: on a network of this PC's cards, or one the
system has a way of its own to, as in a VPN that joins PCs one by one. Each datagram
carries a mark of the machine it is for, so another PC with the same
address drops it, and a number, so one that came two ways is read once.

**Secure addresses.** The game takes only 0.x.y.z as a peer's address, and
127.0.0.1 as its own. Turning a machine's address into one to send to
gives an address of that form, one for each peer (an association: the
peer's machine address and the key it was last used under). The key must
be registered, and the address must be one that a machine can have.
Turning it back gives the peer's address and key, whole. A peer goes when
the last key it was used under is released. For two seconds more it takes
what the game sends to it: a copy that leaves a session releases the key
first, and tells the others a frame later that its connections are closed.

**Datagrams.** Each carries a header of 60 bytes in front: a marker, the
kind, the number and the mark, the sender's machine address and, for a
secure one, the key. The far end drops what has no header, nothing after
it, another machine's mark, a key not registered there, or a sender it
cannot come from. The marker has the header's version: a copy with another
one is named on the standard error. The game's datagram ports are the
host's less the port base, at both ends.

**Reading.** The game reads a socket until it is empty. Nothing outside may
keep it there: after 8 ms without a pause, and at least 64 datagrams, the
socket reads as empty until the next frame, or for 40 ms.

**Sockets.** A socket is the host's number for it. UDP, the console's
voice-and-data datagrams (sent as plain UDP) and TCP streams work, over
IPv4 and IPv6. Streams carry no header. A call that has nothing to do yet
says "try again", a missing route "host unreachable", and anything else the
host's own error number.

**Keys** come from the host's random source; one registered twice counts
twice. **Connections:** a known peer and 127.0.0.1 are connected at once,
any other address is not. There is no handshake of the port's own.

**Quality-of-service probes.** Each copy answers probes itself, on game
port 1002 plus the base, for the keys the game listens under. The game
asks for 8 probes where it wants a round trip, and for none where it wants
only the session's data. The 8 go out over 0.8 seconds, and each asks for
the data until it has come; for none, the question is repeated every
quarter of a second until it is answered. A target is complete when all
are answered or after 2 seconds, so a lookup always ends. An answer counts
only with its lookup's random number and under the key it was asked under.
Round trips count from a probe's sending to the frame its answer is read
in. No bandwidth is measured: the result gives the rates the two games
asked for.

**Broadcasts.** The game broadcasts on its port 1001: the search for games,
and a host's answer. The port sends each to the broadcast address of every
network the PC has a card on, and to each copy of the port it heard in the
last ten minutes, at the address it was heard from. A router that hands
broadcasts on one way only is no hindrance so, and a second copy on the PC
is reached at its own ports. A copy in a session, or on other ports than
the usual ones, also says every 5 seconds that it is there.

**The online service.** Its start-up and clean-up succeed. Its probe
(`qos_service_lookup`, 0x7b5e0) ends at once with a target that nobody
reached: a failure would make the game start it again every frame without
end. Every other call answers as offline, except the accounts.

**Accounts and sign-in.** `PORT_ONLINE_ACCOUNTS` gives the machine
accounts. The game's list of accounts shows them. Signing in with one gives
a task that runs for a second and ends as an attempt to reach a service
that does not answer; the game shows its network problems dialog. An
account's id is made from its name, so it is the same in every run.

**Voice.** `PORT_ONLINE_HEADSET` names the controllers that have a headset;
without it the answers are the offline ones. The engine hands the game a
frame of 10 bytes for each 20 ms of talk, at most 8 a port in a call, and
the game sends them with its own datagrams about 12 times a second.

- *Order.* The first byte of a frame is a running number. With three
  machines or more the game relays some frames through the host, so they
  come out of order. A frame that comes early waits for the ones before it,
  up to 200 ms or until less than 60 ms of that talker's sound is left,
  with 15 waiting at most. A frame 32 or more away from the expected
  number, or the first after half a second, begins a new run.
- *A flood.* A talker gets one frame for each 20 ms, with 512 saved up.
- *Talking.* A talker counts as talking until 0.25 seconds after its last frame.
- *Voice mail* records into the game's buffer as a RIFF file of the port's
  own format, and plays it back. Another format does not play.
- *The processing modes* are not told apart. The game itself drops the
  frames of a port that is off (`voice_send_local_chat_data`).
- *The voice mask* of the player's profile changes what the microphone
  sends, in talk and in voice mail: the pitch is halved and a third of the
  voice is breath, by the numbers of the game's own table (`g_voice_port_mask_table`). How
  the console's library did it is not in the game's source, so it will not
  sound the same. A voice under 108 hertz comes out rougher, since the codec
  holds no pitch under 54.
- *Muting.* The game mutes a player by the list of an online account, and
  its command does nothing without the service. So nobody can be muted from
  a menu in a system link game, nor could they on the console. A player can
  turn the profile's voice output off: it hears nobody then, and nobody
  hears it. The rule for a muted pair, that neither hears the other, is in
  the game's own network code and holds between copies (`--mute`, below).
- *Headset or speakers.* The game says for each talker which headsets are to
  play it and whether the speakers are (`voice_talker_apply_routes`), and the
  port goes by it. In the lobby and by radio it is the headset, in a map the
  speakers, from the talker's place. Where several people share a PC, its
  guests hear by the speakers, and whom one of them has muted these leave out.
- *A headset's mix bins* are kept and not used.

**The scripted headset** makes numbered frames and no sound, so a test can
count what came, what is missing and what is out of order. **The sound
headset** is the one a player uses: a microphone and an earpiece, each the
host's sound or a file. Nothing listens to a microphone unless its setting
names the host's sound. It sends frames only while somebody speaks, with the
40 ms before a word and the 300 ms after it. The earpiece plays all of its
talkers at once, each with 120 ms or more in hand. The devices are the system's
default ones. One that is not there yet, is pulled out or hangs, or a sound
server that is started anew, is asked for again every two seconds, with a line
that says so. Until then the earpiece drops what it is given, and the
microphone gives a quiet room and not silence: the headset would take that for
the room's own, and send the real room as speech once the device is back.

**The speakers** are the engine's port 4. Each talker's speech is decoded and
fed to the sound device's voice source (`port/sound/voice_source.h`) with the
game's priority and mix bins.

**The codec** packs 160 samples into 72 bits: a ten-step predictor (30
bits), and for each half the pitch period, its gain and five pulses. On
recorded speech its segment signal-to-noise ratio is about 8 dB, and 6.7 dB
with one frame in twenty lost. Coding one takes half a millisecond at most.

## How much the tables hold

| Table | Room | The game's use | One past it |
| --- | --- | --- | --- |
| Session keys | 8 | the game asks for 8 and uses one a session | registering a ninth fails |
| Copies heard lately | 32 | 15 in a full session | the one silent for longest gives way |
| Network cards | 32, and four others named to a peer | | left out |
| Peers | 40, as the game asks | 15 machines in a full session | the peer that only a datagram made longest ago gives way, or one the game asked for that has been silent for a minute; when there is none, the new one is refused and its datagram dropped |
| Sockets | the host's own limit; 256 on Windows | four for datagrams, and one stream | the call that makes it fails |
| Sockets a frame's read is timed for | 8 | 4 | the last place is shared |
| Sockets in one wait | 3 times 64 | 1 | |
| Ports the host refused | the last one | the four it binds | the link stays down until that one is free; another then shows when the game binds it |
| Other port bases; addresses named for broadcasts | 16 each | | left out |
| Accounts | 16 | the game's list holds 16 | left out |
| Sign-in tasks | 4 | 1 | the sign-in fails |
| Probe listeners | 8 | one a key | the call fails |
| Lookups at once | 32 | the game's own pool of 32 | the call fails |
| Targets in a lookup | 64 | 64 | the call fails |
| Probes to a target | 16 | 8 | 16 are sent |
| Data in an answer to a probe | 1,020 bytes | the session's description | the call fails |
| Remote talkers | 30, or as the game asks (15) | 15 | registering one more fails |
| Local headsets | 4 | 4 | |
| Datagrams kept by the worse link of a test | 4,096 | | the rest are read later |

## What a stranger on the network can send

Every datagram comes from outside, and a session's key is announced to the
whole network, so any machine there can send datagrams that look like a
member's. Every size and index in a datagram is checked before it is used.
What else could be sent, and what stops it:

| What could be sent | What stops it |
| --- | --- |
| Datagrams under the session's key with made-up senders, to fill the peers' table | a sender the game never asked for gives its place to the next one |
| A datagram with a member's address, from another machine | dropped, unless the member has been silent for 2 seconds or its own address is the one it came from |
| A member's datagram under another registered key | the member stays while any key it was used under is registered |
| This machine, a group's address, everyone's or 0.x.y.z as the sender | dropped, and no such address is a peer's |
| The port's header with nothing after it, which the game reads as the end of the socket | dropped, and the next one is read |
| Datagrams faster than the game reads them | the socket reads as empty after 8 ms |
| Many searches in one datagram (99 fit), each answered with a broadcast | at most 32 broadcasts at once, then 20 a second |
| Probes for a session's data with a made-up sender | a machine gets the data 16 times at once and then 10 times a second, all together 256 and 250; past that the answer says "later" |
| Answers to a lookup's probes | the lookup's number is random, and the key has to be the one asked under |
| Voice frames made to upset the decoder | the decoder starts again when its sound grows past every number |
| Voice frames faster than talk | a frame for each 20 ms, with up to 512 saved up |

Nothing in a datagram is signed or encrypted. So:

- Whoever has a session's key can join it or spoil a join, and everybody on
  the network has the key of a system link session, since the game
  announces it.
- A machine that can send from a member's own host address can speak for
  that member, and so end the session.
- Whoever can read the network's traffic can read the game's.

None of these stops a copy. Play with people on a network you trust.

## A port the copy cannot bind

The game reads no reason from a failed bind. When another program, or
another copy with the same base, holds one of the game's ports, the port
writes a line on the standard error:

    port online: ERROR: cannot bind the game's port 1001 (the host's port 31001): ...

Without `PORT_ONLINE_PORT_BASE` a copy tries the bases 30000, 30100, 30200
and 30300 in turn and says when it passes over the first. It takes port
1003 plus the base before trying the others and keeps it for the rest of
the run. So even four copies started together take different ports.
With the base the settings name taken, or none of the four free, the link
reads as down, so the main menu's system link item says that there is no
network. The ports are tried again once a second. That line comes once, and
again only for another reason or another set of ports; a line that begins with
`port online: a set of ports came free` or `the port came free` says when the
copy has them, and System Link opens at once.

## When the network goes away

The game asks every frame whether the link is up. When it is not, it stops
its transport, which ends its session. The port looks at the interfaces
once a second and keeps the address it has for as long as it can:

- While an interface that is up holds the address, it stays. With no
  session, a better interface takes its place; with one, nothing does.
- With a session it also stays while any other card is up: the game goes on
  by that one (a cable pulled out of a notebook that has wireless too).
- When no interface holds it, it stays for 3 seconds longer, and for 10
  while there is a session: from a lobby made or joined until the main menu.
- After that the link is down for one look, so that the game stops its
  transport, and then comes up with whatever address there is.

While the address is kept with no network under it, what is sent counts as lost:
the game would close the connection at the first "no route".

**A PC that is on for weeks.** Its clock comes round after 49.7 days, and past half
of that after 24.9. A game over either moment goes on as any other.

**A PC that sleeps** goes without a word. After a few seconds it plays on.
After 22 the others play on without it, and awake again it stands in the game
as it was for 22 seconds. Its player can join the same game again.

A loss of 8 seconds ends no game; after 40 the two copies have lost each other.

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

**A join takes frames.** It is six datagrams that go back and forth, and
each waits for the next frame of the copy that reads it. A copy that draws
a frame in 2 seconds or less joins nearly always; one that takes more than
2.7 does not. `PORT_ONLINE_TEST_JOIN_FRAME_MS` slows the join test's frame.

**A game drops out of the list** when two answers come more than 2 seconds
apart, with frames of a second or more on either copy or with a lost
datagram, and comes back with the next answer. Its going puts the list's
focus back on "Create New Game".

## The online service past start-up

With the native families the transport starts, so the game's later calls
reach the stand-ins. `online_service_test.cpp` checks what the game does with
them: its frames make none, signing in without an account fails at once, the
lists of accounts, users and invitations are empty, and everything else is
behind the game's own sign-in test. From the title to a lobby the game makes
three calls, and one more when the main menu's Xbox Live item is chosen:

| When | The call | From | The answer |
| --- | --- | --- | --- |
| the first frame | the start-up | `transport_start_network_libraries` | it succeeds and the transport starts |
| START on the title | the accepted invitation | `online_get_accepted_game_invite`, 0x6d210 | none, so the first user picks a profile |
| the profile taken | the list of accounts | `online_get_users`, 0x6c800 | the port's accounts, if any |
| the main menu's Xbox Live item | the same | the same | the same |
| an account chosen | the sign-in | `online_logon_add_user`, from `sign_in_live`, 0x24b824 | a task that ends without a service |

The sign-in ends at the network problems dialog. Cancel gives the title
again; Start Troubleshooter leaves for the console's dashboard, which ends
the program.

**Profiles.** The title's list starts with "create new profile", then the
drive's profiles in the order of their folders' names, then the game's own
"Default". The focus starts on the profile the global preferences name for
that gamepad.

**A profile that remembers an account** is signed in at once by A, when
the console's automatic sign-in is on (`HALO2_PORT_AUTO_LOGON=1`) and the
account is among the port's. The game tries that once a run
(`online_find_automatic_signin_user`). After Cancel the same profile gives the
list of accounts, and "Don't sign in" there makes it forget its own.

### The map cache and the preferences

A copy started on a new drive first copies the maps a game needs into its
cache, one step a frame, the most urgent first (`g_cache_copy_globals.requests`):
the main menu's, the first shared map, the campaign's first level when one is
begun, the second shared map, and only then the lobby's. So the first game waits
for both shared maps, as on a console. Which maps the slots hold and each
gamepad's last profile are in the global preferences, which reach the drive once a
main menu item is chosen (`global_preferences_write_if_changed`): a run that ends
before that copies the maps again. To start with another run's cache a copy needs
its slots 0 to 3 and `z/preferences.dat`.

## A system link game, as far as it goes

A game runs from the lobby through the map to its end and back, any number
of times, with 2 to 16 copies and up to 16 players. The host's world is the
one that counts: each client takes the host's state of every player but its
own, and sends its own player's.

### The stops

What can stop a game or a player, by the numbers that the tests use:

- **6. The physics library's start-up values** are in no source file. The port's
  loader reads them in place from the player's own executable
  (`HALO2_PORT_XBE`). Without it a copy faults on a map's first tick (stop 9 in
  `port/link/README.md`).
- **9. A player hangs at the top of a jump.** The console does it too: the
  physics library puts a body to sleep when two looks 0.2 seconds apart find it
  in the same place, and it wakes when its stick moves. The tests step forward
  and back after each jump, as a thumb would.
- **10. A shape in a buffer that is not aligned.** `havok_tree_walk_ray_cells`
  reads a leaf's shape from a `char` array with moves that need a 16-byte
  boundary. The runtime makes such a move itself and goes on
  (`port/runtime/sse_fixup.c`), as `system_link_test_host.c` does for the tests.

### The host's moves of a client's player

A client's machine owns its own player's movement. When a test moves that player
on the host, the host keeps the move only from 2 away from where the client has
it (5 for a vehicle), and the client follows only from 3 (8 for a vehicle;
`simulation_object_choose_correction`). So a test's move must be longer than 3.

### The end of a game

- **The host ends it** from its pause list (`session_party_request_game_end`), after a
  dialog that asks. Every copy then shows the results, the main menu's map
  is loaded again, and the members stay. B on the results takes everybody
  back to the lobby when the host presses it (`session_party_return_to_lobby`); any other
  copy is asked whether to leave.
- **It ends by itself** at its time limit or score to win. The lobby's own
  game has 8 minutes and 25 points. The clock is the game's tick count, so
  on a slow machine the 8 minutes take longer. With flags or bombs its last
  five seconds wait while one is carried or armed, or somebody who could take
  it is near, at its home too (0x2431a0).
- **A member leaves** from its pause list, or from the results. The others
  play on, and the results keep its row in the last place. It can join the same
  game again while that runs.
- **The host leaves** from its pause list, or in the lobby. One of the others,
  not always the same, leads within a second, with the host's items in its
  lists. With one copy left the game ends by itself.
- **A machine that goes without a word** (its power goes, its cable is out)
  is left out after the game's own 22 seconds. When it was the host, the
  world stands still from about 10 seconds after until a new host leads, and
  a client that joins the new host's world starts its game clock from 0.
- **A machine that comes late** gets the world as it is, and counts its ticks
  from 0.
- **A betrayed player who presses X while dead** asks the game to boot the
  machine that killed it, and a host can boot itself so
  (`players_update_spawns_and_actions`). The tests' dead players never press X.

## The networks people have at home

`home_network_test.py` puts two copies on made-up networks of these kinds,
with no setting but where the table says so. The client has to find the
host's game with the game's own search, keep it on its list, and join it:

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

The game stands in the list 1.3 seconds after the list opens, which is when the
game first asks. All of it holds with either of the two a Windows program.

## A full house

A session holds 16 machines and 16 players. `full_house_test.py` fills it:
16 copies with a player each, eight with two, or four with four (split
screen). Everybody runs, jumps, shoots and throws grenades, so players die
and come back.

- **To the end.** The game ends by itself at its time limit and everybody comes
  back to the lobby. Every copy has every player 0.02 to 0.04 from where the host
  has it in the middle, and 1.1 at most but for the tenth of a second in which it
  is set down at a new place. Every copy's results screen shows the same: names,
  scores, places, kills, deaths, medals and the teams' rows. The same with 60 ms
  one way and 3 in 100 lost, with 16 copies, all Windows programs, with a Windows
  host, or in four homes on a VPN that joins PC by PC, where three name the host.
- **Everybody talks.** With a headset on each of 16 machines, everybody hears
  everybody in the lobby, one at a time or all at once (198 of 200 frames at
  the least). In the map, while they fight, each hears those within reach
  and not one frame of the others. The host sends no more for it. Talk goes
  on when the host leaves the game, and for a member that comes back.
- **Every kind of game,** and each of the menu's 39 ready-made ones: `--type
  hill`, `--type flag:2` (the second ready-made flag game), `--then` for more.
  Each copy says what the leader's says, at most 0.2 seconds later: the scores,
  who carries what, where a flag lies.
- **Every map** of the disc (`--map every`, or a name for each game). Vehicles,
  crates, weapons and grenades that lie still do so on every copy, within 0.4,
  and the machines that turn or open are as far. The differences are the game's
  own: of a new round's crates one that stands on another can come first and
  sink, and one in 160 dropped weapons falls through the floor on every client.
- **A switch, and vehicles.** `--switch` has a player press the switch that one
  map has: the gate opens on every copy, once a round. `--board` has players
  throw each other out of vehicles and turn over those that lie on their roofs
  (`--board roofs`: only that), `--drive` drive at each other at full speed and
  fire. Every copy has the same player in the same seat and the same results.
- **Muting with guests** (`--mute`): the first client's player mutes the host's,
  then its guest does. Every headset and all speakers play whom the game's rule
  says, and nobody else.
- **Two games at once** on one network (`--houses 2`): every client finds both
  on its list and joins its own, and hears and sees nothing of the other.
- **A map that one machine lacks** (`--lacks`): after three tries to copy it
  the lobby says so on every copy, and A starts no countdown. The host picks
  another map, and all play.
- **What it sends.** The host 49 KB a second in all with four copies, 385 KB
  with 16 (at most 532, which is 4 Mbit); each client 5 KB.
- **A member leaves in the game** and joins it again while it runs. The others
  notice in 0.1 seconds; who comes back has no points, as on a console.
- **The host leaves in the game.** Another copy leads within 0.6 seconds, also
  with 16 machines, and the players left keep their places, their points and
  the flags. The new host ends the game and takes everybody back to the lobby.
  When the host leaves in the lobby, another leads after 0.2 seconds.
- **A slow PC.** The game runs two ticks a frame at most (0x146660), so a copy
  that shows fewer than 15 frames a second falls behind the clock. A client at
  14 (`--slow client:70`) or at 5 is slower itself, and the others notice
  nothing. With a host at 13 all agree, and who fired sees a hit 0.03 seconds
  later, but on everybody's screen the others' vehicles hop once a second, since
  the clients' game runs ahead of the host's. With a host at 5 a game of one
  minute takes three.
- **What a copy takes.** Without drawing, 60 MB (Windows under Wine: 97) and a tenth of a processor.

The guests of a machine sign in at the lobby: START on another gamepad opens a
list of the saved profiles nobody on that machine plays, and "Default", which
serves any number of players (`profile_list_rebuild`, 0x24a190). Of players with
the same name the later ones get other names.

`menu_run.py` plays the same house from the title as people would, with a
second game on another map and of another kind.

## On a network that is not perfect

`poor_network_test.py` puts a relay between the copies. Each datagram took so
long one way, a quarter more or less, and one in a hundred was overtaken by
others. Every copy walked its player for half a minute:

| One way | Lost | Joins that held | Others' players from where the host has them (middle / 95 of 100 / most) | The client's own player |
| --- | --- | --- | --- | --- |
| 0 ms | none | all | 0.03 / 0.07 / 0.08 | 0.05 / 0.09 / 0.13 |
| 20 ms | 1 to 10 in 100 | all | 0.03 / 0.10 / 0.19 | 0.04 / 0.11 / 0.16 |
| 60 ms | 1 to 10 in 100 | all, 61 of 61 at 10 | 0.10 / 0.18 / 0.32 | 0.13 / 0.26 / 0.31 |
| 150 ms | 1 or 3 in 100 | 36 of 39 at 3 | 0.25 / 0.38 / 0.61 | 0.18 / 0.45 / 0.52 |
| 150 ms | 10 in 100 | 42 of 54 | 0.26 / 0.38 / 0.52 | 0.17 / 0.41 / 0.49 |

The places are the worst run's, with two copies or four, in the game's own
units. A player covered up to 2.3 of them a second.

- **Once in, nobody was thrown out** in any of the 20 games.
- **The places differ by the delay**, not by the loss: shifted by that time the
  two walks agree within 0.05 to 0.18.
- **What each copy sends** does not depend on it: 32 datagrams a second from a
  client to the host, and from the host to each client.
- **When a hit counts.** A client's shot goes to the host, which alone finds what
  it hit. `full_house_test.py --hits` has players of two copies meet and one
  fire at the other. With 90 ms one way (20 more or less, 1 in 100 lost) a hit
  counts 0.09 seconds later than near each other, and who fired sees the shield
  fall 0.2 later: 0.14 and 0.24 after the first shot. So it is with every weapon
  tried, a sword's lunge and a rocket too, which take their time on top. The
  host's own player waits for nothing. Far clients (`--far client2,client3`)
  play so alone; with a far host all the others do.
- **Who aims with the mouse itself** (`HALO2_PORT_WINDOW_MOUSE_AIM`,
  `port/window/README.md`) gets no help with the aim from any copy. Aimed 0.3
  beside a player 8 away, or 16 away through the scope (`--hits beside,scope
  --mouse host,client`), a gamepad's rifle hits, since the game bends its shots.
  The mouse's misses, but for 6 rounds in 600 by the rifle's own spread, also
  with a Windows copy at either end and 90 ms. Aimed straight it hits as often as
  the others, and needles and charged bolts, which fly after their target, do so
  for the mouse too.
- **Nobody on foot jumps.** With 16 players in a fight at 90 ms no copy drew one
  more than 0.4 from where it was a tick before; a run is 0.08.
- **Others' vehicles hop when the delay is uneven.** The game puts a vehicle
  right at once when it is more than 0.2 off (`simulation_object_move_at_once`,
  which draws the way smoothly for players alone), and one that goes 6 a second
  is that much off when a datagram comes a tick late. With 90 ms, 20 more or
  less, one hops 7 to 32 times in a minute of driving, by 0.2 to 1.0; with an
  even 30 or 90 ms 4 to 13 times, near each other 2 to 6. One's own hardly ever.
- **A join is what a bad network spoils.** It takes several datagrams in
  turn, and the game's own limits of 2, 6 and 8 seconds, which the port does
  not change, end one that loses too many: at 150 ms one way one in thirteen
  with 3 in 100 lost, and one in four or five with 10. The player tries again.
- **A machine that leaves can join again at once**: all 329 tries a second
  after leaving held. When a bad network loses the leaver's last word, the
  host's game may keep the old connection for some seconds and give it to
  that machine's next join, which ends without an answer after 8 seconds.

## Settings

Read from the environment at the first networking call, and again each time
the secure layer starts up.

| Setting | What it does |
| --- | --- |
| `PORT_ONLINE_ADDRESS` | The host's IPv4 address to use, and no other card's, or `off` for none. Without it: all of the PC's cards, and first in the machine's address one that is up and running and not the loopback one, by preference one that can broadcast, then the one the system sends to far hosts from, then one whose address was given rather than its own choice. In the Android app, which has no network play, `off` is the default. |
| `PORT_ONLINE_PORT_BASE` | Added to the game's datagram ports, 1000 to 1006, and to the port's own, 1002. Without it 30000, or the first of 30100, 30200 and 30300 whose ports are free. |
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
`PORT_TEST_` are read by the test programs alone, whose first comment lists them.

## The socket set

The game waits on sockets in one place, for a connection being made, and gives
the wait 0 for the number of sockets, where the host's would look at none. So
`xtl_net.h` declares the console's own set, or sends the wait to a function of the
port's. A failed connection shows in the error set and a made one in the write set.

## On Windows: the host side

`online_host_windows.c`, `voice_sound_windows.c` and the shared files are plain
C over the runtime's stand-in headers (`port/runtime/windows`). No
Windows header is used; everything of the system's that these files call is
declared in them, under names of their own.

**The name rule.** Five of the game's socket calls, and the 41 system calls
the runtime gives the game, have the very names of the system libraries'
own functions, and the port's objects define them. A host object that
imported one would bring the system's into the link beside the port's, and
the link would stop. So the host side imports none: it loads the socket
library at run time and calls through pointers, and takes everything else
from the runtime's host layer. `build_test.py` checks it on every build.

**Where Windows's sockets differ** from a POSIX host's, the game sees none
of it:

- A socket cannot be asked whether it waits, so the host part keeps the
  answer, for 256 sockets.
- A read has no flag for not waiting, so the socket is asked first.
- A datagram longer than its room is an error there; it is cut off here.
- A datagram that could not be delivered fails the next read or send of the
  socket that sent it, and anyone on the network can cause that. Both
  notices are turned off; one that comes all the same is passed over, and
  after 64 in a row the read says that nothing is there now.
- A send without room for the moment is one that would wait. A network that
  is off and a host known to be down are no route.
- Two programs may hold one port, so a port is asked for alone.
- A wait on no socket is an error there; it is a pause here.
- The interface list does not say what is running. The interface the
  system would send from to a far host is found by pointing a datagram
  socket at one, which sends nothing. The broadcast address is worked out
  from the mask.

**Threads.** The microphone's, the earpiece's and the menu pad's each ask the
runtime first for a stack for a fault's report (`port_host_fault_stack`), so who
links `voice_sound.c` or `menu_pad.c` links `port/runtime/sse_fixup.c` too.

**The whole game as a Windows program.** The whole-game tests take
`--windows`, under Wine, and `system_link_game_test.py` `--mixed` for both
kinds in one session. They need a tag built with `port/link.py --windows`.
No script here stops or signals anything of Wine's: each copy has a time
limit and ends itself. Copies of both kinds compare their samples by the
wall clock, since Wine's steady clock drifts from the POSIX programs'.

## Running the tests

    python3 port/online/build_test.py --native           # the two unit tests, a minute
    python3 port/online/system_link_test.py              # links the whole game, then find and join
    python3 port/online/system_link_game_test.py --drive-d DIR --reuse

`DIR` is the folder that holds the `maps/` folder of your own copy of the
game; the tests read it and never write it. `--reuse` keeps an earlier link
of the same `--tag` (`online-system-link` without it). The whole-game tests
need `HALO2_PORT_XBE` for anything in a map. No window opens and no copy
draws, but for `menu_run.py`'s, which draw to files. Everything runs on the
loopback interface or in private networks; nothing leaves the machine.
Output goes to `build/port/TAG/`.

| Script | What it checks | Needs |
| --- | --- | --- |
| `build_test.py` | Offline answers: 159 checks. `--native`: 103 offline checks on the native build and 390 native ones, the name rule, and a stack overflow on each of the headset's threads. `--windows` builds both as Windows programs, with 70 checks of a real PC's ways, `--wine` runs them, `--windows-library ucrtbase` takes the other C library. `--cc`, `--std`, `--compiler gcc` and `--host-headers` are other ways to build. | clang; for Windows, `lld-link` and Wine's 32-bit DLLs |
| `online_host_test.py` | Two, three and four copies on one PC wait until all have chosen their ports, then take them; and one that finds no ports says so once. | Linux with user namespaces |
| `changing_network_test.py` | 15 parts, 20 seconds: every set of ports taken, which card is taken, a cable out, another address, a network away for 1.5 to 13 seconds, a datagram that comes twice or to the wrong machine, floods. | Linux with user namespaces |
| `home_network_test.py` | 21 layouts of two PCs' networks, 10 seconds each, above. `--windows host` or `client` makes that copy a Windows program. | the link; Linux with `nft` |
| `headset_server_test.py` | The sound server starts after the game, goes and comes back: the headset plays and records again, and sends nothing of a room in which nobody speaks. 8 seconds. | Linux |
| `online_service_test.py` | 66 checks of the online service past start-up. | the link |
| `system_link_test.py` | Five copies: find, stay alone, join. 59 checks. `--no-join` finds only. | the link |
| `stranger_test.py` | Searches without end, noise, damaged datagrams from outside and in the members' names. 35 seconds. | the link; Linux |
| `system_link_game_test.py` | A game, below. | the link, the maps |
| `network_away_test.py` | A game that loses its network again and again, 90 seconds. `--how`, `--away`, `--every`, `--map-seconds` and `--expect` set how: `--how sleep` has the PC sleep, `--second-card` leaves it another card. | the same; Linux |
| `poor_network_test.py` | A game over a relay with a delay, a loss and swapped datagrams. `--grid` plays nine networks; on the worst of them a join can fail, and so the test. | the same |
| `full_house_compare_test.py` | Made-up lists with a fault each: the comparison of the copies finds every one. | nothing |
| `menu_run_test.py` | `menu_run.py --windows-desktop`: the program is found and followed on its own desktop, one that never starts ends the copy, the option is refused where it means nothing. | nothing |
| `full_house_test.py` | Up to 16 players on 2 to 16 copies (`--copies`, `--players`), and the results each copy holds at the end. `--map`, `--houses`, `--lacks`, `--switch`, `--board`, `--drive` and `--mute` as above. `--delay`, `--spread` and `--loss` make the network worse, with `--far COPY` for that copy alone, and `--hits` measures when a hit counts: `--hits 8,17,blow,grenade` plays a game for each: the weapons of these numbers in the game's own setting (3 to 18; 8 is the rocket launcher, 17 the sword), blows, grenades; with `--mouse COPY` that copy's first player aims with the mouse, which `beside` and `scope` tell apart. `--slow host:70` makes each of that copy's frames take 70 ms longer. `--vpn` has each PC in a home of its own, joined one by one. `--scene` says who leaves, or whose PC sleeps, and when; `--scene joins` counts the joins that hold. `--type` takes another kind of game than slayer, and `--then` names more to play after it. `--one-pc` has up to four copies on one PC. `--voice` has everybody talk, in a game of teams by radio too; `--windows host,client2` or `--windows 4` (the last four) makes those copies Windows programs. | the same |

On a busy machine run one at a time: a copy whose frames take seconds meets the
game's own limits.

### The game test

`system_link_game_test.py` plays two games of one host and one client, with
the lobby between them, beside a copy that loads the main menu alone. Every
copy walks its own player with a scripted gamepad. The host checks that
every player walks on the ground; a client checks that it has the players
where the host has them (within 0.25 of the host's path) and that the host
has its own player's walk. A `stop:` line says where a copy stopped.

| Option | What it does |
| --- | --- |
| `--clients N` | 1 to 3 clients. |
| `--map NAME`, `--map-seconds S`, `--variant N` | The map, how long, and the kind of game (0 to 6: slayer, oddball, juggernaut, king of the hill, capture the flag, assault, territories). |
| `--one-game`, `--no-end` | Stop after the first game, or in the map. |
| `--actions 1` | Every button in turn. |
| `--actions 2` | Every player walks one way, off most maps' edges. |
| `--actions 3` | Strafes, crouches and grenades, then a seat in a vehicle and a drive. At least 60 seconds. |
| `--actions 4` | The players take turns to fire from a vehicle's gunner seat at the others. At least 100 seconds. |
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
| `--no-sse-fixup` | Stop 10 as it faults. |

For a seat (`--actions 3`) the host puts each player beside a vehicle of its
own, where the game's own test would offer one (`vehicle_seat_is_in_reach`,
`vehicle_seat_can_take_unit`), not in a place that kills and not within 2 of
another player. A miss counts only when the player lived, stood by a free
vehicle and held X.

### Through the menus

`menu_run.py` starts copies of the port as a player would and drives each
from the title. It reads each copy's screens, lists and session from the
copy's memory, and presses when the screen a press is for is there. It
needs a run image with the native families:

    python3 port/online/menu_run.py --tag T --link --link-arg=--port-opt --link-arg=3 --drive-d DIR \
        --copy host=system-link-host --copy client=system-link-join --taps
    python3 port/online/menu_run.py --tag T --drive-d DIR --name seed --copy host=system-link-host \
        --keep --until-cached 0,1,2,3 --seconds 5400       # fill a copy's map cache once and keep its drives
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host --taps \
        --env HALO2_PORT_XBE=EXECUTABLE --copy host=system-link-host-game-end \
        --copy client=system-link-join-game-end             # a game from the title to its end

Its first comment has every option and output file, `menu_plans.py` every plan
and step. In short:
`system-link-host` and `system-link-join` meet in a lobby,
`system-link-host-start` starts a game, and the two `-game-end` plans play one
to its end, `--games N` of them. `--fight` has the players fight until the game
ends by its own rules (`menu_fight.py` steers each on its gamepad alone, on a
grid of the map read from the copy's memory). `--guests N` has N more gamepads of
each copy press START in the lobby and play; `--make-guests N` gives a copy the
profiles for them. `--map` and `--type` take another map or kind of game, so many
items down the lobby's lists. `--quit COPY` and `--leave COPY` have a copy go, in
the game or at its results. The `xbox-live-` plans sign in with an account
(`--env PORT_ONLINE_ACCOUNTS=NAME`). `--windows` and `--windows-copy NAME` take
the Windows image; with `--windows-desktop [WxH]` each Windows copy starts on a
desktop of Wine's own with no display driver, where nobody sees its window. On a
slow machine give `--taps`, since a hold can fall between two reads of the
gamepad, and `--env HALO2_PORT_DRAW_FRAMES=8s`, since drawing takes most of the
time.

## Linking the port

`port/link.py` collects this folder with the native families on, and `--no-online-native`
leaves them out. By hand: the `.cpp` files that are no test's are built as
game files, the `.c` files that are no test's as host code (`RUNTIME_CC` in
`build_test.py`: SSE2 floating point, and the stack realigned on entry, since the
game keeps it on 4 bytes), all with `-DPORT_ONLINE_NATIVE`. Each host's part is
empty on the other host.

## What is not done, or was never tried

- **An online service.** Nobody is ever signed in to one, so there are no
  friends, messages, statistics, matchmaking or downloads, and no profile
  is signed in with its account in a game.
- **Most of a real Windows PC.** Players have joined two of them over system link
  and played. The tests run Windows copies under Wine, whose sockets never send
  the notice of a datagram that was not delivered (`online_windows_test.c` has a
  made-up library for that).
- **Windows's own firewall.** What a "no" to its question does was tried
  with a Linux filter that lets in only answers. Windows may let in more.
- **Most real networks.** System link between two Windows PCs in one home
  works. The tests have their copies on one machine, on the loopback
  interface or in private networks.
- **The internet.** Copies find each other on one network, and nothing here gets
  through a router with address translation. Players have played over a VPN that
  makes one network of two homes; one that joins PC by PC is tested here alone.
- **Protection.** Nothing is signed or encrypted ("What a stranger on the
  network can send").
- **IPv6** works for the socket calls and carries no game.
