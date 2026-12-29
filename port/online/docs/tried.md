# What was tried

These tests check how System Link finds games, how closely the copies agree
and what happens when datagrams arrive late or go missing. Up to 16 copies
ran on private networks on one Linux machine. Windows programs ran under Wine.

## The networks people have at home

[home_network_test.py](../home_network_test.py) puts two copies on the
networks below. The host makes a game. A "yes" means the client found it
with the game's own search, kept it on the list and joined it. No map loads.
Where one PC names the other, the setting is
[`PORT_ONLINE_BROADCAST`](playing_together.md).

| The network | They meet |
| --- | --- |
| One card each; or each PC twice on one network, by cable and wireless | yes |
| A virtual machine's card on both PCs, with the same address, and no router | yes |
| A VPN is the default route on both PCs or on either one. The VPN itself gives no way to the other PC | yes, over the shared local network |
| One PC has two networks. Its default route goes through the one the other PC is off | yes |
| One cable from PC to PC and no router, each card with an address of its own choice | yes |
| Two homes that a VPN joins PC by PC, with no broadcast and datagrams of 1,280 bytes at most | no; yes once a setting of one names the other |
| No broadcast reaches one of the two | yes |
| No broadcast reaches either | no; yes once a setting of one names the other |
| The client's firewall lets in replies only | no, until the client's setting names the host |
| The host's firewall lets in replies only | no. The client sees only "Create New Game" |
| Two copies on one PC, also with a virtual card and a VPN | yes |

The results were the same with the Windows program as host or as client.

## A full house

[The full house test](tests.md#the-full-house-test) fills a session with 16 players.
It uses 16 copies with one player each, eight with two or four with four.
Everybody runs, jumps, shoots and throws grenades, so players die and come back.

Distances here and below are in the game's own units. A player on foot covers
up to 2.3 units a second.

- **Players and scores.** The median distance between a player's position on
  a client and on the host was 0.02 to 0.04 units. The most was 1.1, except
  in the tenth of a second after a player was put in a new place. Every copy
  showed the same results. The tests covered every kind of game, the menu's
  39 presets, every map on the disc, radio, headsets, vehicles, a Windows
  host and four homes joined by a VPN.
- **What a player looks like.** Name, colours, emblem, the weapon in each hand,
  camouflage and an overshield were the same on every copy, on all 12 maps. An
  overshield shows two seconds late on the others, since the game's host tells of
  it only when it is full.
- **A weapon in each hand.** Shots of the second hand hit, kill and are seen by
  the others like any, from a client too.
- **Who killed whom.** Each announcement of the host's (a kill, a flag taken, a
  new leader) came to every other copy once, after 0.02 seconds. With 90 ms of delay
  each way and 2 datagrams in 100 lost it took 0.43 at most.
- **Messages between PCs.** Of the game's 26 kinds (a shot, a boarded vehicle, a
  used switch) 25 were seen to arrive and to be carried out. No game sent the last,
  a second weapon put away.
- **Objects at rest.** Positions of vehicles, crates, weapons and a flag
  agreed within 0.4 units. A crate can sink if it appears before the one
  under it. Some dropped weapons fell through the floor on every client.
- **Traffic.** The host sent 49 KB a second in all with four copies and
  385 KB a second with 16. The peak was 532 KB a second. Each client sent
  about 5 KB a second.
- **Somebody leaves.** A member that leaves in the game can join it again, and
  its players have their points from before: two who left a game of
  King of the Hill with 26 and 20 points came back with 26 and 20. When the host leaves, another
  copy leads within 0.6 seconds, and the players left keep their places, points
  and flags.
- **Another address.** In a game of three copies, PCs were without a network
  for three seconds and then had another address: two clients at once, one
  client twice, the host. The game went on for everybody. Players jumped by up
  to 6 units when the network was back. When the host left after its clients had
  changed, another copy led in half a second. A client that left, got another
  address and came back could join again, also as a Windows program.
- **A slow PC.** At normal speed the game needs 30 ticks a second and runs
  at most two per ordinary frame (`game_time_compute_frame_ticks`). Below
  15 frames a second it falls behind. A slow client affected only its own
  players. With the host at 13 frames a second, other players' vehicles
  hopped about once a second on every screen. With the host at 5 frames
  a second, a minute of play took three minutes.
- **A slow disk.** The lobby starts nothing until every PC has its copy of the
  map, and the game stands still for all until each has loaded it. A PC that took
  about 20 seconds came in, also as the host. A PC says nothing while it loads, so
  one that needs more than [the game's 22 seconds](system_link_game.md#the-games-own-limits)
  is left out.
- **A map pack.** A Windows and a Linux PC with the same pack, in folders of
  different names, played its map to the end, whichever was the host.

[How to join on another gamepad](playing_together.md). The lobby leaves out
the new-profile row and saved profiles already in use (`profile_list_rebuild`).
Built-in profiles never count as in use (`player_slot_profile_in_use`).

## A network that is not perfect

`poor_network_test.py` puts a relay between the copies that delays and drops
datagrams. The last column compares the position of a remote player on a client
with the position on the host, in [game units](#a-full-house).

| Delay each way | Datagrams lost | Successful joins | Distance from the host's position (median / 95th percentile / maximum) |
| --- | --- | --- | --- |
| 0 ms | none | all | 0.03 / 0.07 / 0.08 |
| 20 ms | 1 to 10 in 100 | all | 0.03 / 0.10 / 0.19 |
| 60 ms | 1 to 10 in 100 | all | 0.10 / 0.18 / 0.32 |
| 150 ms | 3 in 100 | 12 of 13 | 0.25 / 0.38 / 0.61 |
| 150 ms | 10 in 100 | 4 of 5 | 0.26 / 0.38 / 0.52 |

- **Joining was the hard part.** The game allows 8 seconds to open a channel
  to the host and another 8 to join the session
  ([the game's own limits](system_link_game.md#the-games-own-limits)). Once in, nobody
  was thrown out in these tests. If the host misses word that a player left,
  it may still have the old connection when the player tries to rejoin.
  If the join times out, wait a few seconds and try again.
- **When a hit counts.** A client's shot goes to the host, which alone finds
  what it hit. With 90 ms of delay each way, the host counted the hit about
  90 ms later than on a local network. The shooter saw the shield fall about
  200 ms later. This held for vehicle guns too. The host's own player had
  no network delay.
- **Who only looks on sees the shots.** On a local network a third PC showed
  1,737 of 1,754 rounds of seven weapons, the first within 0.1 seconds. With
  90 ms each way and 2 datagrams in 100 lost it showed 1,249 of 1,286.
- **Who aims with the mouse itself** ([`HALO2_PORT_WINDOW_MOUSE_AIM`](../../window/docs/mouse_aim.md)) gets no help with
  the aim from any copy, near or far. Shots that fly after their target do so for the mouse too.
- **Uneven delay makes other players' vehicles hop.** A client corrects a
  remote vehicle's position at once when it is more than 0.2 units off
  (`simulation_object_choose_correction`). At 6 units a second a vehicle
  travels that far in one tick. The game smooths small corrections to other
  players on foot (`simulation_object_move_at_once`). In these tests they
  showed no sudden shifts. A player's own vehicle hardly ever hopped.
