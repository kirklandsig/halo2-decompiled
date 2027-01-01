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
and the game's ports are free. After a bind failure the
[first poll can still say the link is up](strangers_and_failures.md#a-port-the-copy-cannot-bind).
The game calls `XNetStartup`, `WSAStartup` and `XOnlineStartup` in that order.
When all three succeed it starts its network transport. The port keeps room
for 8 session keys and 40 peers (other copies of the game), as the game asks.
Clean-up drops them all.

**The port base.** Each copy adds its base to the game's nonzero UDP ports.
The game uses 1000, 1001, 1005 and 1006. The port uses 1002 for probes,
hellos and close notices and holds 1003 while it has the base it chose. By default it tries
30000 (ports 31000 to 31006) first, then up to three other bases.
[How a copy chooses its ports](strangers_and_failures.md#a-port-the-copy-cannot-bind).

**The machine's address.** The game's address of a machine holds its host
address, its port base and six bytes that the game takes as the machine's name.
A PC with a virtual machine's network or a VPN has several cards, and another
PC's virtual card can have the very same address. So the port makes the name
from the cards' hardware addresses and the port base. If the hardware addresses
give no usable sum, it uses a random number in their place, or the process id
and clock if that fails. With `PORT_ONLINE_ADDRESS`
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
stays down. The phone uses the same substitute for hardware addresses throughout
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
a version marker, the kind, a flag for repeated sends, the send order, the
number for recognizing duplicates, the mark, the sender's machine address
(with [the mark of its run](#a-program-that-is-back)) and space for an
8-byte key identifier.
[What the receiver drops](strangers_and_failures.md#what-a-stranger-on-the-network-can-send)
includes a datagram with no header or nothing after it. A different header
version brings a line on standard error once for each of the first four distinct IPv4 senders.

**Reading.** The game reads a socket until it is empty. A steady stream of
datagrams could keep the game in that loop. After at least 8 ms and 64
datagrams without an empty read, the port reports the socket empty until
the game next polls the link or 40 ms pass, whichever comes first.

**Sockets.** A socket is the host's number for it. On desktops UDP, the console's
voice-and-data datagrams (sent as plain UDP) and TCP streams work, over IPv4 and
IPv6. Streams carry no header. A call that has nothing to do yet says "try
again", a missing route "host unreachable", and anything else the host's own
error number. A send to a known peer with no route counts as lost while this
copy still has an address.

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

**Connections.** Looking up a machine gives the game an address. The game
then asks `XNetConnect` to open the channel. `XNetGetConnectStatus` reports
the state for that peer.

| Number | State | When |
| --- | --- | --- |
| 0 | Idle | Initially, and after this copy closes the channel |
| 1 | Pending | Waiting for the other copy to answer |
| 2 | Connected | A matching probe reply or a secure game datagram arrived |
| 3 | Lost | A close took effect, the port detected a [new run](#a-program-that-is-back) on an open channel, no first answer came within 10 seconds, or an open channel went quiet for 130 seconds |

The game waits for 2 before sending a join request. So the port sends a
probe under the session key first. It asks for no data and uses target 255,
outside the game's lookup table. Older copies already echo the target and
request ID. The port asks every 250 ms with the same ID for up to 10 seconds
from the first request. The console made eleven attempts in those 10 seconds.
A retry or another call to `XNetConnect` while waiting leaves the deadline
alone. An incoming game packet can open the channel before either side
has an answer.

At 3, [the observer](../../../src/network/session_channel_observer.cpp)
forgets the address and tries the next owner. If both copies call and
one takes time to load, the other keeps asking while its call is pending.
A fresh `XNetConnect` after loss starts a new request. Loopback gives 2
and an unknown address gives 0.

Two clients can go a whole match without sending game packets to each
other. After 30 seconds of silence the port probes again, at most once
every 30 seconds. A timely answer to an outstanding probe or a timely
secure game packet restarts the 130 seconds. The game's startup record has
no field for a different timeout. The game also has [shorter limits of
its own](system_link_game.md#the-games-own-limits).

When the game forgets an address, it flushes its last messages and calls
`XNetUnregisterInAddr`. For a pending or open channel the port sends a close
notice (kind 6, one zero byte) to the peer's probe port. It can also send one
on a route kept after key release. The receiver can read that socket before
the game socket, even when both messages arrived in order.

**Send order.** Each running copy counts secure messages, probes, replies
and closes together, from 1 through 65535 and back to 1. All routes carry
the same count in bytes 6 and 7 of the header, low byte first. The packet
trace shows it as `seq`. An older copy ignores these bytes and sends zero.
A packet marked zero follows the old rules, including a close ending a pending call.

Each association remembers the count of the last game message or answer that
opened the channel and of the last close, and when they came. A message sent before the last close still reaches
the game, which can read a farewell, but it does not open the channel again. An
answer from before that close doesn't either. A close sent before the last
message belongs to an earlier visit and ends nothing. A close that is in order
ends an open channel. A call that still waits for its first answer goes on,
since the close can belong to the visit before.

Both counts are forgotten after three seconds, so a copy that was started again
is heard. A packet that takes longer than that can still open a closed channel
or end a new one, as every such packet could before.

[The two-machine test](../connection_test_search.h) prints how many orders of
calls, messages, closes, crashes, returns and late or lost packets it tries,
with and without the count and the mark of the run.

### A program that is back

A program that crashes sends no close. The others can keep its channel and
its player for about 22 seconds. If the program is back before that, its join can wait for
a channel that they think is open and fail after 8 seconds.

So each run of the program has a mark, a random number or a clock reading if need
be. It is in the header of each search, answer to a search and hello, in the last
four bytes of the sender's address, which no address uses. A copy that hears a new
mark from an accepted address takes it that the machine's last run is over. It
drops the open channel to that run at once (state 3). The game can then let the old
player go in time for the first join. Each copy tries to say hello as its network
starts, so this can happen before the new run has reached the list of games. A
machine with two cards is heard through both, and a word of the last run can come
late, so only a mark that is new to all places of the machine counts.
`port_note_run` in [online_machines.cpp](../online_machines.cpp) does this.

The header of a session's datagram has no mark. An older copy compares every byte of
a member's address, so it would take a marked member for a stranger. An older copy
sends zeros in place of a mark and reads none. Where it is the host, or the one that
crashed, the first join can fail as before.

## Probes, broadcasts and accounts

**Quality-of-service probes.** A probe is a small datagram that asks another
copy for its session's description or measures the round trip. Each copy
answers on game port 1002 plus the base, for the keys it listens under.

For a round trip the game asks for 8 probes. The port sends them at least
100 ms apart, each asking for the description until it arrives. For the
description alone the game asks for 0 probes. The port then asks at intervals
of at least 250 ms until the other copy sends the data or says it has none.
Either way the port stops counting answers at 2 seconds. An answer must
carry the lookup's number and the key identifier of the request.

[The probes, call by call](#the-probes-call-by-call) has more, for work on the code.

### Broadcasts

The game broadcasts a search on port 1001 in [`system_link_search_update`](../../../src/network/session_search_lists.cpp).
The host replies in [`network_message_answer_search`](../../../src/network/session_message_dispatch.cpp).
For a valid reply, `system_link_search_store_reply` updates the host's entry or takes a free slot.
If the list is full, a new host appears only if it can replace an existing entry.
The game [refreshes the list and joins the selected game](system_link_game.md#the-list-of-games)
using the descriptions in these replies.
[network_messages_connection.cpp](../../../src/network/network_messages_connection.cpp) shows both messages.

[`port_send_broadcast`](../online_sockets.cpp) sends them. [`port_net_broadcast`](../online_host.c)
chooses the addresses and port bases according to [the network settings](../../docs/settings.md#network-settings).
With no local broadcast address a phone sends no broadcast.

In [online_machines.cpp](../online_machines.cpp), `port_heard` remembers other copies.
`port_everybody` adds the addresses and ports of those heard in the last ten minutes.
So a search can work even when broadcasts go only one way.

Every copy sends a hello on game port 1002 as its network starts.
A copy in a session normally repeats it every 5 seconds. A copy that
automatically chose another base repeats it every 3 seconds even outside
a session. A browser that has just regained its network needs to hear
that base before it can send a search there. The shorter interval leaves
time for the next search within the first five seconds.
Even when two clients exchange no game packets, a hello can show that a
member is still at its address. In [online_probes.cpp](../online_probes.cpp),
`port_hello` sends this separate message and `port_hello_heard` can answer it.

[The three-copy test](../online_native_test_search.h) varies when hosts open,
change and close games, the order of replies and the return of a network card.
It models the menu's slots and timers and runs the port's send, receive,
address and probe calls. It also tries the observer's lookups separately,
including a new channel while the last one's replies are still on the way.

### Accounts

**The online service.** Its start-up and clean-up succeed. The service probe
(`qos_service_lookup`, 0x7b5e0) reports one unreachable target at once.
The game would retry a failed call every frame while signed in. Here no sign-in
connects, so only the tests reach the probe. Other calls outside accounts answer as offline.

**Accounts and sign-in.** Without [`PORT_ONLINE_ACCOUNTS`](../../docs/settings.md#network-settings)
the list is empty. With a listed account the sign-in task runs for a second,
then the game shows its network problems dialog. Nobody signs in. An account's id is made from its name,
so it is the same in every run.

## Voice

On Linux and Windows, `PORT_ONLINE_HEADSET` alone sets up scripted headsets.
Invalid entries go in the log. A microphone or earpiece gives the lowest listed
port a sound headset, or port 0 if none is listed. See [headset setup](playing_together.md#7-a-headset-on-linux-or-windows)
and [network play on the Mac](../../macos/README.md#network-play).

The engine gives the game one 10-byte frame for each 20 ms of talk, up to
8 frames per controller in one call. The game sends them in its own datagrams
about 12 times a second.

- *Order.* The first byte of a frame is a running number. With three machines or
  more the game relays some frames through one of them, so they come out of
  order. A frame that comes early waits for the ones before it, up to 200 ms or
  until less than 60 ms of that talker's sound is left, with 15 waiting at most.
  A frame more than 25 numbers (500 ms) ahead or behind is out of step.
  The engine drops 32 such frames in a row and starts again at the 33rd.
  Any number in range clears the count. The first frame after more than
  half a second without an arrival also starts a new run.
- *A flood.* The engine allows a burst of 512 frames per talker. It restores
  the allowance by one frame every 20 ms, up to 512. Filling in a missing
  frame costs as much as playing one and counts against the same limit.
- *Talking.* The mark beside a name lasts an estimated 120 ms plus 20 ms per
  frame, up to 800 ms ahead. It does not measure playback. A frame still waiting,
  a discarded frame and a decoder's substitute for a lost one all leave the mark
  alone.
- *Voice mail* records into the game's buffer as a RIFF file of the port's own
  format, and plays it back. Another format does not play.
- *The voice mask* of the player's profile changes what the microphone sends, in
  talk and in voice mail. The anonymous mask keeps the pitch, lowers the
  resonances and mixes the voice with a whisper at about half the original
  overall level. The controls are described below.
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

**When a word starts.** In a quiet room a single sample of either sign
above 600 in magnitude starts speech. Right after such a block of 20 ms the
next one has to pass 800, and after a softer one the peak must exceed 600 again. Thus a
soft voice between the two limits is sent whole. The headset sends up to
40 ms before the word and ten blocks after the last one that was loud.

Microphones differ in sensitivity. The port keeps measuring the background,
ignoring a mute switch's silence. Once the estimated floor exceeds 33 dB
above one sample unit and a block falls within 9 dB of it, the headset uses
the port's rule for audible rooms. A word must rise more than 9 dB above
that floor. This also catches soft voices. In the headset test a word at
50 dB over a room at 38 dB has peaks of only 316. A quiet background
returns the headset to the peak test.

**The earpiece** mixes talkers. Playback starts for each when 120 to 400 ms
of speech has arrived or the first block has waited that long. While you speak the others fade
to a quarter of their usual level in 340 ms. They take as long to return
after speech ends. The speakers and voice mail keep their levels.

**The devices** are the system's default ones, opened on the headset's own
threads, so a slow one does not hold the game up. The port retries a missing
device every two seconds and logs changes in availability. Meanwhile the earpiece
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

**How the mask works.** The game's `g_voice_port_mask_table` gives the
anonymous mask four values. Measurements of the console library in an
emulator give the scales. A negative setting turns that control off.

| Control | Anonymous | Effect |
| --- | --- | --- |
| Resonances | 0.95 | At frequency *f* read the spectral envelope at `(0.65 + 0.85 v) × f`, about `1.46 × f` here. |
| Pitch | 0.5 | With whisper off, multiply the pitch by `0.5 + 3p`. |
| Whisper | 0.35 | Keep this fraction of the voice and mix in breath. Zero gives pure whisper. Pitch stays unchanged whenever whisper is on. |
| Robot | off | Unmeasured and unused. |

Only one of pitch and whisper acts at a time. [The headset call](../voice_codec.h)
takes resonance and either the fraction of voice left or the negative of
the pitch factor. [The mask](../voice_codec.c) combines 160 new samples
with 96 from the previous block. It measures the envelope by smoothing
the spectrum across neighboring harmonics and gives the breath the same
envelope with random phases. The overlapping ends fade into each other.
The smoothing and breath level approximate the measured sound.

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
  answers with its rate. It includes available data on request within the [reply limits](strangers_and_failures.md#what-a-stranger-on-the-network-can-send).
- All of it happens when the game polls the link (`transport_update`, 0x8d7e0, does so every frame), starts a lookup or
  sets up a listener.
- The port divides `port_qos_send_time` (800 ms) by the number of probes to get the minimum interval between them.
  A short break in the connection could lose all the probes if they went out together.
- A lookup of no probes wants the data alone: without it an invitation fails and a search drops the session. It makes
  up to eight attempts at least `port_qos_ask_time` apart, stopping on the first answer other than "later".
- Only the first reply to each probe counts. The port checks the time when it reads the answer,
  even if the poll started before the two seconds ran out.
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
| Session keys | 8 | the game asks for 8 and uses one a session | registering a ninth distinct key id fails |
| Copies heard lately, by where from | 32, and 4 from one address | 15 in a full session, 30 if each has two cards | the one silent for longest gives way |
| Network cards | 32, and four others named to a peer | | left out |
| Peers | 40, as the game asks | 15 machines in a full session | of the peers that only a datagram made or that the game has dropped, the one unused for longest gives way. If there is none, one that the game asked for gives way after a minute without use. If there is none of these either, the new one is refused and its datagram dropped |
| Sockets | the system limit, capped at 256 on Windows and 192 on Android | four for datagrams and, on desktops, one stream | the call that makes it fails |
| Sockets a frame's read is timed for | 8 | 4 | the last place is shared |
| Ports the host refused | the last one | the four it binds | the port takes another base; with `PORT_ONLINE_PORT_BASE` the link stays down until that one is free, and another then shows when the game binds it |
| Other port bases; addresses named for broadcasts | 16 each | | left out |
| Accounts | 16 | the game's list holds 16 | left out |
| Sign-in tasks | 4 | 1 | the sign-in fails |
| Probe listeners | 8 | one a key | the call fails |
| Lookups at once | 32 | the game's own pool of 32 | the call fails |
| Targets per lookup | 64 | the game trims its list to 64 | the call fails |
| Probes to a target | 16 | 8 | at most 16 are sent |
| Data in an answer to a probe | 1,020 bytes | the session's description | the call fails |
| Remote talkers | as many as requested, up to 30 | 15 for full chat, otherwise 0 | registering one more fails |

## How the stand-ins answer (offline)

Build with `python3 port/link.py --no-online-native` to use [online_offline.cpp](../online_offline.cpp)
for all network and voice calls. Both builds use [online_service_offline.cpp](../online_service_offline.cpp)
for the online service. In the default build, [online_native.cpp](../online_native.cpp) handles
its start-up and clean-up and [online_accounts.cpp](../online_accounts.cpp) handles accounts and sign-in.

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
calls have the same C names as functions in the system libraries. The port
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
