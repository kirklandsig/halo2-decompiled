# How a system link game goes

What the game itself does in a game over system link, from the lobby through the map to its end and back: for work on
`port/online`, and for telling a fault of the port from the console's own ways. Each PC runs one *copy* of the game, 2
to 16 in all. One copy is the *host*, the others are its *clients*. The host's world is the one that counts: each client
takes the host's state of every player but its own, and sends its own player's.

## The list of games

The System Link browser opens a shared search with 32 slots. A new search
clears the list and picks a random ID. Each broadcast repeats that ID. A
host broadcasts its description with the ID it heard. The browser ignores
a reply with a different version or search ID. Closing the last view and
opening it again starts another search, even in the same frame.

[The search](../../../src/network/session_search_lists.cpp) matches the
whole host address. Two hosts can use the same title. A reply refreshes
that host's row or takes the first free slot. In a full list a public game
with a nonzero state can replace the last game with a higher state number.
For example, a lobby can take the place of a game already in play.
The [menu](../../../src/menus_and_screens/network_session_screens.cpp)
skips unlisted games and the local copy's own address.

The last reply **received** wins. Two replies from one search can arrive
in reverse order. Even a previous session at the same address can briefly
take the place of a new one. The next reply refreshes the row. The game
asks again once more than 1,500 ms have passed and clears a slot once
more than 2,000 ms have passed since its last reply.

When the player chooses a row, [the join](../../../src/network/network_session_client.cpp)
takes the host address, session ID and key from that slot's description.
The browser already has the description before any
[quality-of-service probes](how_it_works.md#the-probes-call-by-call).
The channel observer asks for eight probes of one peer, once per channel.
The separate online search would probe a list of hosts for descriptions.

## What can stop a game or a player

- **No executable of the game** (`HALO2_PORT_XBE`): a copy faults on a map's
  first tick, for want of [the physics library's start-up
  values](../../library/README.md#physics-start-up).
- **A shape in a buffer that is not aligned.** `physlib_tree_walk_ray_cells` reads a leaf's shape from a `char` array with
  moves that need a 16-byte boundary, which the console's compiler happened to
  give it. The runtime makes such a move itself and goes on
  (`port/runtime/sse_fixup.c`), so it stops nobody.
- **A player hangs at the top of a jump.** The console does it too: the physics
  library puts a body to sleep when two looks 0.2 seconds apart find it in the
  same place, and it wakes when its stick moves. The tests step forward and back
  after each jump, as a thumb would.
- **A betrayed player who presses X while dead** asks the game to boot the
  machine that killed it, and a host can boot itself so
  (`players_update_spawns_and_actions`). The tests' dead players press X only in
  the scene that is about it (`--scene boot` of [the full house test](tests.md#the-full-house-test)).

## The host's moves of a client's player

This is for a test that puts a client's player somewhere by changing the host's
world. The client's copy owns its player's movement, so the host keeps such a
move only when it is 2 or more away from where the client has the player (5 for
a vehicle), and the client follows only from 3 on (8 for a vehicle;
`simulation_object_choose_correction`). So a test's move must be longer than 3.
Distances are in the game's own units.

## The end of a game

- **The host ends it** from its pause list (`session_party_request_game_end`),
  after a dialog that asks. Every copy then shows the results, the main menu's
  map is loaded again, and the members stay. B on the results takes everybody
  back to the lobby when the host presses it (`session_party_return_to_lobby`);
  any other copy is asked whether to leave.
- **It ends by itself** at its time limit or score to win. The lobby's own game
  has 8 minutes and 25 points. The clock is the game's tick count, so on a slow
  machine the 8 minutes take longer. With flags or bombs its last five seconds
  wait while one is carried or armed, or while somebody who could take it is near,
  even at its home (`ctf_update_overtime_eligibility`, 0x2431a0).
- **A member leaves** from its pause list, or from the results. The others play
  on, and the results keep its row in the last place. It can join the same game
  again while that runs.
- **The host leaves** from its pause list, or in the lobby. One of the others,
  not always the same, leads within a second, with the host's items in its
  lists. With one copy left the game ends by itself.
- **A program that the system ends** (at a logout, a shutdown or Ctrl+C) leaves the
  session first, as when its player [closes the window](../../window/docs/closing.md).
- **Who kills its own team can be put out.** The game counts such kills and takes one
  off every ten minutes. With three on the count a dead teammate has ten seconds to
  boot the killer by holding X. The killer's whole PC leaves the game with a dialog
  that says why, and may join again at once.
- **A machine that goes without a word** (its power goes, its cable is out) is
  left out after the game's own 22 seconds, or as soon as its program
  [is back](how_it_works.md#a-program-that-is-back). When it was the host, the
  world stands still from about 10 seconds after it went until a new host leads, and a client
  that joins the new host's world starts its game clock from 0.
- **A machine that comes late** gets the world as it is, and counts its ticks
  from 0.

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

**A join takes frames.** The port now [checks the channel](how_it_works.md#machines-and-datagrams)
before the game sends its join request. The probe and its reply each wait for
a frame of the copy that reads them. In earlier tests the six game datagrams
alone let a copy join nearly always at 2 seconds a frame and fail above 2.7.
The extra round trip still needs timing on slow machines.
`PORT_ONLINE_TEST_JOIN_FRAME_MS=2000 python3 port/online/system_link_test.py` gives
both copies of the join test a frame of that many milliseconds, 1 to 10000.

**A game drops out of the list** when two answers come more than 2 seconds
apart, with frames of a second or more on either copy or with a lost datagram,
and comes back with the next answer. Its going puts the list's focus back on
"Create New Game".

## The online service past start-up

There is no online service, but the game still asks for one. The port's
stand-ins ([how they answer](how_it_works.md#how-the-stand-ins-answer-offline))
give the answers, and `online_service_test.cpp` checks what the game does with
them. Signing in without an account fails at once, the lists of
accounts, users and invitations are empty, and the game requires sign-in
for every other call. From the title to a lobby the game makes the first
three calls below. The main menu's Xbox Live item asks for the list of accounts
again, and an account chosen there starts the sign-in:

| When | The call | From | The answer |
| --- | --- | --- | --- |
| the first frame | the start-up | `transport_start_network_libraries` | it succeeds and the transport starts |
| START on the title | the accepted invitation | `online_get_accepted_game_invite`, 0x6d210 | none, so the first user picks a profile |
| the profile taken, and the main menu's Xbox Live item | the list of accounts | `online_get_users`, 0x6c800 | the port's accounts, if any |
| an account chosen | the sign-in | `online_logon_add_user`, from `sign_in_live`, 0x24b824 | a task that ends without a service |

The sign-in ends at the network problems dialog. Cancel gives the title again;
Start Troubleshooter leaves for the console's dashboard, which ends the program.

**Profiles.** The title's list starts with "create new profile", then the
drive's profiles in the order of their folders' names, then the game's own
"Default". The focus starts on the profile the global preferences name for that
gamepad.

**A profile that remembers an account** is signed in at once by A, when the
console's automatic sign-in is on (`HALO2_PORT_AUTO_LOGON=1`) and the account is
among the port's. The game tries that once a run
(`online_find_automatic_signin_user`). After Cancel the same profile gives the
list of accounts, and "Don't sign in" there makes it forget its own.
