# Strangers on the network, and a network that fails

What may arrive that no copy of the game sent, and what a copy does when its ports or its network are gone.

## What a stranger on the network can send

A System Link game announces its session key on the network. Any machine
there can send datagrams that look like a member's. The port checks incoming
datagrams, but the key alone cannot tell it who sent one.
[How the port knows a peer](how_it_works.md#machines-and-datagrams).

| What could be sent | What stops it |
| --- | --- |
| Datagrams under the session's key with made-up senders, to fill the peers' table | a sender the game never asked for gives its place to the next one |
| A datagram with a member's address or name, from another machine | dropped, unless it came from the member's own address, or the member is no longer there: the game has dropped it, this copy has been sending to it for 2 seconds without an answer, or not even its [hello](how_it_works.md#machines-and-datagrams) has come from its address for 12 seconds |
| A request that does not come from the machine it names, or a vote from one that is no member | refused |
| A search or a hello in a member's name | the sender is one more way to that member, beside its own, and none at all while the member is heard |
| A datagram with the number of one that a member is about to send, so that the member's own is dropped as a double | the numbers are random |
| A member's datagram under another registered key | the member stays while any key it was used under is registered |
| This machine's address, a group's, everybody's on a network or 0.x.y.z, as a sender's or as the address of a session's host | dropped, and nothing is sent there |
| The port's header with nothing after it | dropped and the next datagram read, since a read of zero bytes would end the game's look at that socket for the frame |
| Datagrams faster than the game reads them | after at least 64 datagrams and 8 ms without a pause, the socket reads as empty until the next frame or 40 ms, whichever comes first |
| Many searches in one datagram, each answered with a broadcast | at most 32 broadcasts at once, then 20 a second |
| Probes for a session's data with a made-up sender | per address, 16 replies with data at once and then 10 a second. For all addresses together, 256 at once and then 250 a second. Beyond either limit the reply says "later" |
| Answers to a lookup's probes | the lookup's number is random, and the key has to be the one asked under |
| Voice frames made to upset the decoder | the decoder starts again if the sound grows far louder than speech or its level is no longer a number |
| Voice frames faster than talk, or with gaps between their numbers | a frame or a missing one for each 20 ms, with up to 512 saved up |

Nothing in a datagram is signed or encrypted. So:

- A stranger can use the announced key to interfere with a join.
- A machine that can send from a member's own host address can speak for that
  member.
- While a member's PC stands still for more than 2 seconds, a stranger can speak
  for it. If that member is the host, the stranger can end the match.
- Whoever can read the network's traffic can read the game's.

Play with people on a network you trust.

## When the network fails

### A port the copy cannot bind

Each copy adds its [port base](how_it_works.md#machines-and-datagrams) to the
game's port numbers. If the game cannot bind a port, it gets no reason for
the failure. The port writes the reason on standard error, for example:

    port online: ERROR: cannot bind the game's port 1001 (the host's port 31001): ...

Without `PORT_ONLINE_PORT_BASE` a copy tries the bases 30000, 30100, 30200 and
30300 in turn and says when it passes over the first. It takes port 1003 plus
the base before trying the others and keeps it, so even four copies started
together take different ports. If another program later takes one of the
ports while the game has it closed, the copy can choose another base.

With `PORT_ONLINE_PORT_BASE` set to a valid base, the copy sticks to it.
If a port the game needs there is taken, or all four automatic choices are
taken, System Link reports no network. The port tries again once a second.
The game sees the link go down once even if the port is free by then, since it
opens its ports only with a new start of its network.

The error is printed once, then only if the reason or set of ports changes.
Look for `port online: a set of ports came free` or `port online: the port
came free` when the next try succeeds.

### When the network goes away

The game asks every frame whether the link is up. When it is not, it stops its
transport, which ends its session. With `PORT_ONLINE_ADDRESS` set, the port
uses the address given. Otherwise it checks the network cards at most once
a second, from a [list that a thread of its own asks for](how_it_works.md#machines-and-datagrams).
If the system does not answer for 10 seconds, the log says so once and the game
goes on with the cards it knows.

- Outside a session, a better card or a new address can make the port choose
  again. If the old address disappears, the port waits 3 seconds.
- From the time a copy makes or joins a System Link session until it leaves it, it keeps its
  address while any card is up. A notebook can go on by wireless when its cable comes out. If all
  cards go down, the wait is 10 seconds from the first check that finds them down.
- When the port gives up an address, the link goes down. The game stops its
  network for that, and the port has a new address at the next frame.

While the address is kept with no network under it, what is sent counts as lost:
the game would close the connection at the first "no route".

**A PC that is on for weeks.** The network's 32-bit millisecond counter
returns to zero after 49.7 days. The game can go on across that change.

**A PC that sleeps.** In [the full house test](tests.md#the-full-house-test) the program was
stopped and its network taken away. After a short pause it could play on.
After a longer one the others played on without it. On waking, its player
could leave the old game and join again.

**A PC that gets another address.** It can happen in the game, when a cable
comes out and the PC goes on by wireless. The others drop what comes from the
new address until the PC has not answered from the old one for 2 seconds. Then
the game goes on, also when two PCs change at once or one changes twice. A
player can also leave, change the network and join again: a member's name
belongs to its address only while the member is in the session.
