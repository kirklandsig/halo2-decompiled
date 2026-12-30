# How the network works

How the port answers the game's network and voice calls. The C++ files answer
the game. The C files talk to the host system. [online_host.h](../online_host.h)
says what passes between them. To play, see [Playing together](playing_together.md).

[online_host_system.h](../online_host_system.h) lists what the host supplies.
Windows has [online_host_windows.c](../online_host_windows.c). Linux, the Mac
and Android share [online_host_posix.c](../online_host_posix.c).
[online_host_android.c](../online_host_android.c) has the phone's rules.
Only with the app's [System Link switch](../../android/docs/playing.md#system-link-in-your-wi-fi)
on can the game open sockets. It closes them all when the game ends.

## Machines and datagrams

**Start-up and the link.** The link is up when the port has an IPv4 address
and the game's ports are free. The game calls `XNetStartup`, `WSAStartup` and
`XOnlineStartup` in that order. When all three succeed it starts its network
transport. The port keeps room for 8 session keys and 40 peers (other copies
of the game), as the game asks. Clean-up drops them all.

**The port base.** Each copy adds the same number to each UDP port it uses.
The game uses 1000, 1001, 1005 and 1006. The port uses 1002 for probes and
hellos and holds 1003 while it has the base it chose. The usual base is
30000, so the PC needs ports 31000 to 31006 free.
[How a copy chooses its ports](strangers_and_failures.md#a-port-the-copy-cannot-bind).

**The machine's address.** The game's address of a machine holds its host
address, its port base and six bytes that the game takes as the machine's name.
A PC with a virtual machine's network or a VPN has several cards, and another
PC's virtual card can have the very same address. So the port makes the name
from the cards' hardware addresses and the port base. With `PORT_ONLINE_ADDRESS`
it uses the given address and the base instead.

The machine's address also holds up to four other cards' addresses. The port
includes them only in the headers of datagrams sent to a peer's secure
address. A secure address identifies a peer in the game. It does not prove
[who sent the datagram](strangers_and_failures.md#what-a-stranger-on-the-network-can-send).
The game itself puts
the host's whole address in its answer to a search for games.
[What happens when a card comes or goes](strangers_and_failures.md#when-the-network-goes-away).

The system can take seconds to say which cards the PC has, while another program
makes or changes a network. The game must not stand still for that. So the port
asks on a thread of its own, at most once a second while the game checks the
network. The game uses the old list until its first check after the answer.
On a desktop the game's own thread asks for the first list and takes over
if the worker cannot start. The first list with a card in it brings the
cards' hardware addresses, which name the machine (`online_host_cards.c`).
On Android only the worker asks for interfaces. Until it answers, the link
stays down. The phone uses a random number for its name and keeps it for
the game, even when it changes networks.

**The ways to a machine.** For 3 seconds after a secure datagram arrives,
the port sends to its sender at the address it came from. Before the first
one arrives, or after 3 seconds of silence, it tries up to eight addresses:

- the last one it heard from under a session's key,
- addresses the peer gives on a local network, on a route such as a VPN or
  in `PORT_ONLINE_BROADCAST`,
- addresses that searches or hellos in the peer's name came from. A hello
  announces that a copy is there, even when nobody is looking for a game.

If none fits, the port tries the peer's main address on a distant network.
Another copy on this PC can use this PC's address with a different port base.

A datagram sent to a peer's secure address, a probe or its reply, or an
answer to a hello carries a mark made from the target machine's name and
port base. Another machine with the same host address drops it. When a
datagram goes several ways, the copies carry the same number so the receiver
reads it once. The port chooses the number at random when it can.

**Secure addresses.** The game knows itself as 127.0.0.1 and each peer by an
address of the form 0.x.y.z. The port gives each peer one such address and
keeps its full machine address and the session keys used with it. The game
calls this an association. A key must be registered before use. Looking up a
secure address gives back the machine address and the last key identifier
used with it. If that key has been released, the port returns the identifier
of another registered key used with the peer.

The association goes when none of its keys is registered any more. The port
can still send to the old address for 2 seconds. A copy leaving a session
releases its key first and sends word of the closed connections a frame later.

**Datagrams.** The 60-byte header (`port_net_frame` in `online_host.h`) holds
a version marker, the kind, a flag for repeated sends, the number, the mark,
the sender's machine address and space for an 8-byte key identifier.
[What the receiver drops](strangers_and_failures.md#what-a-stranger-on-the-network-can-send)
includes a datagram with no header or nothing after it. A different header
version brings a line on standard error naming the sender.

**Reading.** The game reads a socket until it is empty. A steady stream of
datagrams could keep the game in that loop. After at least 8 ms and 64
datagrams without an empty read, the port reports the socket empty until
the game next polls the link or 40 ms pass, whichever comes first.

**Sockets.** A socket is the host's number for it. On desktops UDP, the console's
voice-and-data datagrams (sent as plain UDP) and TCP streams work, over IPv4 and
IPv6. Streams carry no header. A call that has nothing to do yet says "try
again", a missing route "host unreachable", and anything else the host's own
error number.

The phone opens only unconnected IPv4 datagram sockets. For each packet
it chooses a source on the destination's Wi-Fi or hotspot subnet and
forbids a gateway. It never asks for the default route, which could use
mobile data. It also checks the sender against the current subnets.
The game's two local endpoints can still talk to each other over loopback.

**The socket set.** Only `transport_endpoint_test_connection` calls `select`.
It passes 0 as the first argument, which the console ignores. Each socket set
in `xtl_net.h` holds its own count and up to 64 sockets. The port's `select`
in `online_sockets.cpp` reads those counts. A failed connection shows in the
error set and a successful one in the write set.

**Keys** come from the host's random source; one registered twice counts twice.
**Connections:** a known peer and 127.0.0.1 are connected at once, any other
address is not. There is no handshake of the port's own.

## Probes, broadcasts and accounts

**Quality-of-service probes.** A probe is a small datagram that asks another
copy for its session's description or measures the round trip. Each copy
answers on game port 1002 plus the base, for the keys it listens under.

For a round trip the game asks for 8 probes. The port sends them at least
100 ms apart, each asking for the description until it arrives. For the
description alone the game asks for 0 probes. The port then asks at intervals
of at least 250 ms until the other copy sends the data or says it has none.
Either way the port checks for a timeout of 2 seconds whenever it processes
probes. An answer must carry the lookup's number and the key identifier of
the request.

[The probes, call by call](#the-probes-call-by-call) has more, for work on the code.

### Broadcasts

The game broadcasts a search on port 1001 in [`system_link_search_update`](../../../src/network/session_search_lists.cpp).
The host replies in [`network_message_answer_search`](../../../src/network/session_message_dispatch.cpp).
[network_messages_connection.cpp](../../../src/network/network_messages_connection.cpp) shows both messages.

[`port_send_broadcast`](../online_sockets.cpp) sends them. [`port_net_broadcast`](../online_host.c)
chooses the addresses and port bases. By default the port sends both on every card that can
broadcast. On desktops `PORT_ONLINE_ADDRESS` selects one card and
`PORT_ONLINE_BROADCAST` gives a list of destinations in place of the
broadcast addresses. Android ignores both settings. With no local
broadcast address the phone sends no broadcast.

In [online_machines.cpp](../online_machines.cpp), `port_heard` remembers other copies.
`port_everybody` adds the addresses and ports of those heard in the last ten minutes.
So a search can work even when broadcasts go only one way.

A copy in a session, or one that chose a different base because the usual ports
were taken, sends a hello every 5 seconds on game port 1002.
Two clients of one host say nothing else to each other during a game, so the
hello also shows that a member is still at its address. In [online_probes.cpp](../online_probes.cpp),
`port_hello` sends this separate message and `port_hello_heard` can answer it.

### Accounts

**The online service.** Its start-up and clean-up succeed. Its probe
(`qos_service_lookup`, 0x7b5e0) ends at once with a target that nobody reached:
a failure would make the game start it again every frame without end. Every
other call answers as offline, except the accounts.

**Accounts and sign-in.** `PORT_ONLINE_ACCOUNTS` gives the game a list of
names separated by commas. Each takes 1 to 15 letters, digits or spaces.
Without the setting the list is empty. A sign-in attempt lasts a second,
then the game shows its network problems dialog. Nobody signs in. An account's id is made from its name,
so it is the same in every run.

## Voice

`PORT_ONLINE_HEADSET` lists controller ports 0 to 3, separated by commas. The
log reports invalid entries. This setting alone gives the listed ports
scripted headsets for tests. Setting `PORT_ONLINE_HEADSET_MICROPHONE` or
`PORT_ONLINE_HEADSET_EARPIECE` gives the lowest listed port a sound headset,
or port 0 if none is listed. With no headset settings the game hears others
on the speakers and has no microphone. [How to use a headset](playing_together.md).

The engine gives the game one 10-byte frame for each 20 ms of talk, up to
8 frames per controller in one call. The game sends them in its own datagrams
about 12 times a second.

- *Order.* The first byte of a frame is a running number. With three machines or
  more the game relays some frames through one of them, so they come out of
  order. A frame that comes early waits for the ones before it, up to 200 ms or
  until less than 60 ms of that talker's sound is left, with 15 waiting at most.
  A frame 32 or more away from the expected number, or the first after half a
  second, begins a new run.
- *A flood.* The engine allows a burst of 512 frames per talker. It restores
  the allowance by one frame every 20 ms, up to 512. Filling in a missing
  frame costs as much as playing one and counts against the same limit.
- *Talking.* A talker counts as talking until 0.25 seconds after its last frame.
- *Voice mail* records into the game's buffer as a RIFF file of the port's own
  format, and plays it back. Another format does not play.
- *The voice mask* of the player's profile changes what the microphone sends, in
  talk and in voice mail. The anonymous mask halves the pitch and mixes in
  35% breath (`g_voice_port_mask_table`). The game's source gives the numbers
  but leaves out how the console's library used them. The sound may differ.
- *Muting.* The game mutes a player by the list of an online account, and its
  command does nothing without the service. So nobody can be muted from a menu
  in a system link game, nor could they on the console. A player can turn the
  profile's voice output off: it hears nobody then, and nobody hears it. The
  rule for a muted pair, that neither hears the other, is in the game's own
  network code and holds between copies (`--mute` of [the game test](tests.md#the-game-test)).
- *Headset or speakers.* `voice_talker_apply_routes` tells the port where to
  play each voice. By default the lobby and radio use the headset where there
  is one, and the speakers otherwise. Nearby voices come from the talker's
  place on the speakers. A player's voice setting can change the output.
  The shared speakers leave out anyone muted by a player on this PC.

**The scripted headset** makes numbered frames and no sound, so a test can count
what came, what is missing and what is out of order. **The sound headset** is
the one a player uses: a microphone and an earpiece, each the host's sound or a
file. Nothing listens to a microphone unless its setting names the host's sound.
It sends frames only while somebody speaks, with the 40 ms before a word and the
300 ms after it. The earpiece plays all of its talkers at once, each with 120 ms
or more in hand. The devices are the system's default ones, opened on the
headset's own threads, so a slow one does not hold the game up. One that is not
there yet or is pulled out, or a sound server that is started again, is asked
for again every two seconds, with a line that says so. Until then the earpiece
is silent, and the microphone gives a quiet room. A device or a sound server
that hangs counts as gone after two seconds without a sign. On Linux the first
sound of a stream may take ten, since a wireless headset needs seconds to
change over to its microphone.

**The speakers** are the engine's port 4. Each talker's speech is decoded and
fed to the sound device's voice source (`port/sound/voice_source.h`) with the
game's priority and mix bins.

**The codec** (`voice_codec.c`) packs 160 samples into the nine bytes after
the frame number. A ten-step predictor takes 30 bits. Each half of the frame
has a pitch period, a pitch gain and a choice of pulse pattern, sign and gain.

## The probes, call by call

For work on `online_probes.cpp`. The addresses are those of the console's program.

**What the game does** (`network_qos.cpp`, and the users named in `xtl_net.h`):

- It listens under a session's key. `network_session_set_key` (0x5fb00) starts that (flag 1) and
  `network_session_release_key` (0x5fb60) stops it (0x10). Neither reads the result.
  `session_listing_update_probe_reply` (0x731d0) starts it too and goes on only on 0. It then gives the data to answer
  with (5) and the rate (9), so 4 marks the data and 8 the rate.
- One lookup covers up to 64 machines (`qos_lookup`, 0x7b4c0), each by its console address and a key. It asks for 8
  probes to a channel's machine (`network_observer_channel_update_qos_lookup`, 0x77480), and for none where it wants a session's data
  alone (`session_state_joining_update_lookup`, 0x6f4b0).
- The game reads the result directly from memory. It checks how many targets are pending (`qos_is_complete`, 0x7b6c0), then each target's
  flags, probe counts, round trips, rates and data (`qos_target_status`, 0x7b720, and `qos_target_result`, 0x7b7b0).
  `online_search_update` (0xb3200) reads a target at its first answer and again at the end. The port must therefore
  fill in the result as answers arrive. `session_state_joining_update_lookup` waits for the pending count to reach 0 with no
  limit of its own, so every target must complete.
- `qos_release` (0x7b650) clears the result pointer if `XNetQosRelease` returns 0. It frees the game's lookup slot
  even if that call fails.

**What the port does:**

- One socket, on the game port 1002 plus the base (the game does not use that port), sends the probes and answers them,
  with the port's header. The key in the header says whose listener is asked. A machine that listens under that key
  answers with the data and the rate it was given.
- All of it happens when the game polls the link (`transport_update`, 0x8d7e0, does so every frame), starts a lookup or
  sets up a listener.
- The port divides `port_qos_send_time` (800 ms) by the number of probes to get the minimum interval between them.
  A short break in the connection could lose all the probes if they went out together.
- A lookup of no probes wants the data alone: without it an invitation fails and a search drops the session. It asks
  every `port_qos_ask_time` until the machine has given the data, or said that it has none.
- A target is complete once all scheduled attempts have been made and every probe sent has an answer.
  A request for data alone can finish sooner, on the first answer other than "later". Either kind finishes
  if the first send fails or `port_qos_wait` passes.
- A round trip is from the probe's sending to the frame its answer is read in, so it includes up to a frame at each end.
  For member latency, `network_session_get_member_latency` (0x64480) takes the median as 50 ms at least and 2,000 at most.
- No bandwidth is measured. A result gives the lookup's own rate upstream and the target's rate downstream, or the
  lookup's own if the target gives 0.

## How much the tables hold

| Table | Room | The game's use | One past it |
| --- | --- | --- | --- |
| Session keys | 8 | the game asks for 8 and uses one a session | registering a ninth fails |
| Copies heard lately, by where from | 32, and 4 from one address | 15 in a full session, 30 if each has two cards | the one silent for longest gives way |
| Network cards | 32, and four others named to a peer | | left out |
| Peers | 40, as the game asks | 15 machines in a full session | of the peers that only a datagram made or that the game has dropped, the one unused for longest gives way. If there is none, one that the game asked for gives way after a minute without a datagram to it or from it. If there is none of these either, the new one is refused and its datagram dropped |
| Sockets | the host's own limit; 256 on Windows | four for datagrams, and one stream | the call that makes it fails |
| Sockets a frame's read is timed for | 8 | 4 | the last place is shared |
| Ports the host refused | the last one | the four it binds | the port takes another base; with `PORT_ONLINE_PORT_BASE` the link stays down until that one is free, and another then shows when the game binds it |
| Other port bases; addresses named for broadcasts | 16 each | | left out |
| Accounts | 16 | the game's list holds 16 | left out |
| Sign-in tasks | 4 | 1 | the sign-in fails |
| Probe listeners | 8 | one a key | the call fails |
| Lookups at once | 32 | the game's own pool of 32 | the call fails |
| Probes to a target | 16 | 8 | 16 are sent |
| Data in an answer to a probe | 1,020 bytes | the session's description | the call fails |
| Remote talkers | 30, or as the game asks (15) | 15 | registering one more fails |

## How the stand-ins answer (offline)

Build with `port/link.py --no-online-native` to use `online_offline.cpp`
for all network and voice calls. The default build uses the network and
voice code above, with stand-ins for the missing online service.

- The network link is down. The game starts its transport only when the link is
  up, so the transport, sign-in and every online task never start.
- The calls that start the three services fail if they are reached.
- The game asks for random bytes even offline, for session ids. They come from a
  generator of the stand-ins' own, so the game's random sequence is left alone.
  If all eight bytes are zero, `transport_get_random_identifier` asks again.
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

## On Windows: the host side

`online_host_windows.c`, `voice_sound_windows.c` and the shared files are plain
C over the runtime's stand-in headers (`port/runtime/windows`). No Windows
header is used; the system's calls are declared in `online_host_windows.c` or in
the runtime's host layer, under names of the port's own.

**The name rule.** Five of the game's socket calls and some of its runtime
calls have the same names as functions in the system libraries. The port
defines these functions itself. A host object that imported one
would bring the system's into the link beside the port's, and the link would
stop. So the host side imports none: it loads the system's libraries at run time
and calls through pointers, or goes through the runtime's host layer.
`python3 port/online/build_test.py --windows` checks the Windows test programs
for these imports. `python3 port/runtime/test.py --windows` checks the runtime's
names.

**Where Windows's sockets differ** from a POSIX host's, the game sees none of
it:

- Windows cannot report whether a socket is in blocking mode. The port keeps
  that setting for up to 256 sockets.
- For a read that must return at once, the port first checks whether there
  is anything to read.
- A datagram longer than its room is an error there; it is cut off here.
- A datagram that could not be delivered fails the next read or send of the
  socket that sent it. The port turns off these notices. If one still comes,
  it retries the call. After repeated notices a nonblocking read or a send
  says "try again". A blocking read pauses and goes on waiting.
- A send without room for the moment is one that would wait. A network that is
  off and a host known to be down are no route.
- Windows lets two programs hold one port. The port requires exclusive use
  when choosing a base. For the game's own sockets it asks for exclusive
  use when sharing is off, but can go ahead if Windows refuses.
- Windows rejects a wait with no sockets. The port pauses for the requested
  time and rejects a wait with no time limit.
- The interface list does not say what is running. The interface the system
  would send from to a far host is found by pointing a datagram socket at one,
  which sends nothing. The broadcast address is worked out from the mask.

**Threads.** The microphone, earpiece, network cards and menu gamepad threads
each call `port_host_fault_stack` first. On Windows
`port/runtime/host_windows_threads.c` reserves room for a fault report before
the thread's routine starts. On Linux `port/runtime/sse_fixup.c`, or
`arm_faults.c` on ARM, supplies the call and sets up a separate stack.
