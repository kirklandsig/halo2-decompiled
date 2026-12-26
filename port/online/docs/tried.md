# What was tried

With whole games of up to 16 copies, Linux and Windows programs, in private
networks on one machine.

## The networks people have at home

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

## A full house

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

## A network that is not perfect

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
  within [the game's own limits](system_link_game.md#the-games-own-limits). The player tries again.
  Once in, nobody was thrown out. A machine that leaves can join again at once,
  but when the leaver's last word is lost, the host's game may keep the old
  connection for some seconds and give it to that machine's next join, which
  then ends without an answer after 8 seconds.
- **When a hit counts.** A client's shot goes to the host, which alone finds
  what it hit. With 90 ms one way a hit counts 0.09 seconds later than near each
  other, and who fired sees the shield fall 0.2 later, whatever the weapon, a
  vehicle's gun too. The host's own player waits for nothing.
- **Who aims with the mouse itself** ([`HALO2_PORT_WINDOW_MOUSE_AIM`](../../window/docs/mouse_aim.md)) gets no help with
  the aim from any copy, near or far. Shots that fly after their target do so for the mouse too.
- **Nobody on foot jumps,** but others' vehicles hop when the delay is uneven.
  The game puts a vehicle right at once when it is more than 0.2 off
  (`simulation_object_move_at_once`, which draws the way smoothly for players
  alone), and one that goes 6 a second is that much off when a datagram comes a
  tick late. One's own hardly ever hops.
