# How the network works

The port's own network, family by family: machines and datagrams, probes and broadcasts, accounts, voice; then the build
without a network, and what is different on Windows.

## Machines and datagrams

**Start-up and the link.** The link is up whenever the port has a host address
([Settings](../../docs/settings.md)) and holds the game's ports. The three start-up calls then succeed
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

## Probes, broadcasts and accounts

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

## Voice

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
  network code and holds between copies (`--mute` of [the game test](tests.md#the-game-test)).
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

## How much the tables hold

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
