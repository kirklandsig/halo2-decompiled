# Strangers on the network, and a network that fails

What may arrive that no copy of the game sent, and what a copy does when its ports or its network are gone.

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
