# Strangers on the network, and a network that fails

What System Link accepts from other machines, why you should play on a
network you trust, and what happens when ports or connections are lost.

## What a stranger on the network can send

A System Link game announces its session key on the network. The port puts
the key's identifier in the header of each session datagram. Any machine
on the network can send a datagram with that identifier. It tells the port
which session the datagram belongs to, but cannot prove who sent it.
[How the port knows a peer](how_it_works.md#machines-and-datagrams).

| What could be sent | What stops it |
| --- | --- |
| Datagrams under the session's key with made-up senders, to fill the peers' table | a sender the game never asked for gives its place to the next one |
| A datagram with a member's address or name, from another machine | dropped while the member is still there, unless it comes from the last address the member used or one of the addresses it listed. See below for how long the port waits |
| A request that does not come from the machine it names, or a vote from one that is no member | refused |
| A search or a [hello](how_it_works.md#probes-broadcasts-and-accounts) in a member's name | the port keeps the member's address and records the sender's as another possible address. It uses the member's last address alone for 3 seconds after a session datagram arrives. While the member is still there, [the mark of a run](how_it_works.md#a-program-that-is-back) counts only from the member's own addresses |
| A datagram with the number of one that a member is about to send, so that the member's own is dropped as a double | the port picks the numbers at random when it can |
| A member's datagram under another registered key | the member stays while any key it was used under is registered |
| This machine's address, a group's, everybody's on a network or 0.x.y.z, as a sender's or as the address of a session's host | dropped, and nothing is sent there |
| The port's header with nothing after it | dropped and the next datagram read, since a read of zero bytes would end the game's look at that socket for the frame |
| Datagrams faster than the game reads them | after at least 64 datagrams and 8 ms without an empty read, the game socket reads as empty until the next link poll or 40 ms, whichever comes first |
| Many searches in one datagram, each answered with a broadcast | at most 32 broadcasts at once, then 20 a second |
| Probes for a session's data with a made-up sender | per remembered address, 16 replies with data at once and then 10 a second. For all addresses together, 256 at once and then 250 a second. Beyond either limit the reply says "later" |
| Answers to a lookup's probes | the port picks the lookup's number at random when it can, and the key has to be the one asked under |
| Voice frames made to upset the decoder | the decoder starts again if the sound grows far louder than speech or its level is no longer a number |
| Voice frames faster than talk, or with gaps between their numbers | each talker may send a burst of 512 frames, then one more every 20 ms. A missing frame counts too |

**How long a member counts as still there.** For 2 seconds after a session
datagram arrives, the port treats the member as still there. After that,
it keeps doing so while the game still wants the member, a search or hello
has come from the same address in the last 12 seconds, and this copy has
not spent 2 seconds sending to the member without an answer.

Nothing in a datagram is signed or encrypted. So:

- A stranger can use the announced key to interfere with a join.
- A machine that can send from a member's own host address can speak for that
  member.
- Once a member no longer counts as present, a stranger can speak
  for it. If that member is the host, the stranger can end the match.
- Whoever can read the network's traffic can read the game's.

Play with people on a network you trust.

## When the network fails

### A port the copy cannot bind

Each copy adds its [port base](how_it_works.md#machines-and-datagrams) to the
game's port numbers. If the game cannot bind a port, it reads the reason for
the failure and ignores it. The port writes the reason on standard error, for example:

    port online: ERROR: cannot bind the game's port 1001 (the host's port 31001): ...

A copy tries the [automatic bases](../../docs/settings.md#network-settings)
in turn and says when it passes over the first. It takes port 1003 plus
the base before trying the others and keeps it, so even four copies started
together take different ports. If another program later takes one of the
ports while the game has it closed, the copy can choose another base.

With a valid `PORT_ONLINE_PORT_BASE` the copy sticks to that base.
If a port the game needs there is taken, or all four automatic choices are
taken, System Link reports no network. The port tries again once a second.
After a game socket fails to bind, the first link poll with an address says up
and the second down, even if the port is free by then. With no free automatic
base the link stays down from the start.

The error is printed once, then only if the reason or set of ports changes.
Look for `port online: a set of ports came free` or `port online: the port
came free` when the next try succeeds.

### When the network goes away

The game asks every frame whether the link is up. When it is not, it stops its
transport, which ends its session. On desktops `PORT_ONLINE_ADDRESS` keeps a
valid nonzero IPv4 address even if no card has it. `off`, `0.0.0.0` or an invalid
address leaves the link down. Android ignores this setting and follows Wi-Fi or the hotspot.
Without the setting the port checks the network cards at most once
a second, from a [list that a thread of its own asks for](how_it_works.md#machines-and-datagrams).
If the system does not answer for 10 seconds, the log says so once and the game
goes on with the cards it knows.

- Outside a session, a better card or a new address can make the port choose
  again. If the old address disappears, the port waits 3 seconds.
- As long as a session key is registered and any card is up, the copy keeps its address. A
  notebook can go on by wireless when its cable comes out. If all cards go down, the wait is 21
  seconds from the first check that finds them down. The game itself gives up a silent machine
  after [about 22 seconds](system_link_game.md#the-games-own-limits), here and on the other
  PCs. So a cable that is in again within 20 seconds can save the match. If it stays out, the
  link normally goes down first, and the game tells the player that the network is gone.
  A join allows 8 seconds to open the channel and another 8 for membership.
  Outside a session the 3 seconds above count.
- When the port gives up an address, the link goes down. The game stops
  its network. The port looks again at once and takes a new address as
  soon as one is available.

While the address is kept with no network under it, what is sent counts as lost:
the game would close the connection at the first "no route".

**A PC that is on for weeks.** The network's 32-bit millisecond counter
returns to zero after 49.7 days. The game can go on across that change.

**A PC that sleeps.** In [the full house test](tests.md#the-full-house-test) the program was
stopped and its network taken away. After a short pause it could play on.
After a longer one the others played on without it. On waking, its player
could leave the old game and join again.

**A PC that gets another address.** If the new address was among those
the PC listed, the others can accept it at once. Otherwise they wait until
the PC no longer counts as present at the old address, as described
[above](#what-a-stranger-on-the-network-can-send).
[What happened when PCs changed address during play](tried.md#a-full-house).
