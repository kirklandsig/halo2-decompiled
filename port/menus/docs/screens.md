# What the game's menus do

Use these screen ids and menu rules to [write a path](writing_a_path.md) or read a run's table.
For the campaign screens and saves, see [How a game ends](measuring.md#how-a-game-ends).
The screens, their rows and their order are the same in every language. To play the settings
path in German, run this from the project root with [your disc image or data folder](../../README.md#run-it)
in place of `copy`.

    python3 port/menus/run.py settings --data copy --ready 90 --play-arg=--env=HALO2_PORT_LANGUAGE=3

## The screens and their ids

| Where | Screens |
| --- | --- |
| The start | 0x9 the title; 0xa choose a profile (also for a second player); 0xa7 the name keyboard, for a profile or a variant (start takes the name); 0x6 the main menu |
| The settings | 0x13 the settings; 0xc1 their profiles; 0xc2 what to do with a profile or a variant; 0x26 a profile's edit menu, with its pages below; 0x3c the game types; 0xf a type's variants; 0xb2 variant editing; 0xdd one of its six pages; 0xdf a setting's values |
| Before a lobby | 0x14 the online account; 0x1e the sign-in for one to four players; 0xd the system link games |
| A lobby | 0xe the lobby; 0x17 the squad settings; 0xce the maps; 0xcf the game types; 0xd0 a type's variants; 0xde the game options; 0x19 the squad's privacy; 0xb1 the squad leader; 0xb9 the last game's statistics |
| A game | 0xe7 the joining screen; 0xc3 the pause screen; 0xc4 the player's settings; 0xc8 the controller settings, with the buttons 0xea, the sticks 0xeb and the look speed 0x2a; 0x2d the handicap; 0xc6 change teams; 0x10 the statistics |
| Dialogs | 0x7 and 0xf0 offer two choices. 0x8 has only OK. A dialog has an id of its own besides, which the tables give too: 0x30 sign out (B on the main menu, or a player's B on the sign-in while another is signed in), 0x23 no online service, 0x8b leave a lobby others are in, 0xaf end the game, 0x37, 0xa1 and 0xb0 quit a game, 0x98 leave after a game, 0x1c to 0x1f a gamepad is out, 0x46 and 0x47 the name is taken, 0x58 and 0x59 the name is empty or has a symbol in it |

## Profiles and variants

- The settings' profile list puts the new-profile entry first and leaves the built-in profiles out.
  It opens on the profile remembered for the gamepad if that profile is listed.
  Choose a saved profile to open its actions (0xc2). The third action asks whether to delete it
  (0x70). If a player is signed in with it, the game refuses (0x57).
- When you close the edit menu with B or back, the gamepad switches to the new profile.
  It also switches to an existing profile if you went into its controller or multiplayer
  settings and came back to the edit menu.
- A profile's edit menu (0x26): the controller settings (0x27), the multiplayer settings (0x2f), the
  voice output (0x37), the voice mask (0x36), appearing offline (0x3a), the subtitles (0xf2). The
  controller settings: thumbsticks 0x29, buttons 0x28, look sensitivity 0x2a, look inversion 0x2b,
  auto level 0x2c, vibration 0xb7. The multiplayer settings: the model 0x34, four colors 0x32, two
  emblem pages 0x31 and 0xe9. On a page of values, A takes the choice and B cancels it.
  B on the edit menu saves the profile.
- A variant is a set of rules for one game type. Game variants in the settings opens the seven
  game types (0x3c). Pick a type to see its variants (0xf). "New variant" comes first, then the
  saved variants, then the built-in ones. Choosing "New variant" saves a file at once with the
  offered name, then opens the keyboard (0xa7) to accept it or type another. Confirming opens the
  editor (0xb2); the typed name and any edits are saved when you leave the editor (canceling
  0xa7 with B deletes the file).
  The editor has six categories (0xdd). Pick a category to see its settings and a setting to
  see its values (0xdf). A lobby's game options (0xde) are a shorter list for the session's
  own variant.
- The game types appear in this order, with the game's engine id beside each name:
  2 (slayer), 4 (king of the hill), 3 (oddball), 7 (juggernaut),
  1 (capture the flag), 9 (assault, with a bomb), 8 (territories). In each cell below the number
  before the colon is the page's category id. The numbers after it are setting ids in menu
  order. `src/game_rules/game_variant_fields.cpp` gives their fields.

| Engine | Its own page | Third page | Fourth page | The lobby's options |
| --- | --- | --- | --- | --- |
| 2 | 0x1: 0x0 0x2 0xa 0xb 0xc | 0x20: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0xe: 0x1c 0x1d 0x1e | 0x17: 0x2 0xa 0x59 0x53 0x14 0x1c 0x58 0x5e 0x5a 0x4c 0x4e |
| 4 | 0x3: 0x0 0x4 0xa 0xb 0xc | 0x22: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0x10: 0x26 0x28 0x27 0x29 0x2a 0x65 | 0x19: 0x4 0x5b 0x26 0x28 0x53 0x27 0x2a 0x59 0x5e 0x6f 0x58 |
| 3 | 0x2: 0x0 0x3 0xa 0xb 0xc | 0x21: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0xf: 0x2b 0x2c 0x2d 0x66 0x64 0x2e 0x2f | 0x18: 0x3 0x5b 0x2b 0x59 0x5e 0x53 0x14 0x2f 0x2d 0x66 0x69 |
| 7 | 0x6: 0x0 0x7 0xa 0xb 0xc | 0x25: 0x18 0x19 0x1a | 0x13: 0x44 0x45 0x46 0x47 0x48 0x49 0x60 0x6c | 0x1c: 0x7 0x47 0x48 0x60 0x46 0x6c 0x45 0x49 0x59 0x5e 0x53 |
| 1 | 0x0: 0x0 0x1 0xa 0xb 0xc | 0x1f: 0x16 0x18 0x19 0x1a 0x6f | 0xd: 0x32 0x33 0x35 0x34 0x36 0x37 0x38 0x6a 0x6b 0x39 0x3a | 0x16: 0x0 0xa 0x34 0x36 0x35 0x3a 0x39 0x54 0x55 0x6f 0x4e |
| 9 | 0x8: 0x0 0x9 0xa 0xb 0xc | 0x27: 0x16 0x18 0x19 0x1a 0x6f | 0x15: 0x3b 0x43 0x3c 0x5c 0x3d 0x3f 0x61 0x40 0x41 0x6d 0x6e 0x42 | 0x1e: 0x0 0xa 0x3f 0x43 0x5c 0x61 0x42 0x54 0x55 0x6f 0x4e |
| 8 | 0x7: 0x0 0x8 0xa 0xb 0xc | 0x26: 0x16 0x18 0x19 0x1a 0x6f | 0x14: 0x4a 0x62 0x63 | 0x1d: 0x0 0x8 0x4a 0x62 0x63 0x6f 0x59 0x5e 0x53 0x15 0x58 |

- The three pages left out of the table are the same for every type. The second is the player
  page 0x9 (0x5a 0x10 to 0x15 0x68 0x69), the fifth is vehicles 0xb (0x4b to 0x4f 0x51 0x52)
  and the sixth is weapons and equipment 0xc (0x59 0x5e 0x58 0x53 0x57 0x56 0x54 0x55). That is 92
  settings. `g_game_variant_fields_table` in `src/game_rules/game_variant_fields.cpp` has ten
  more that no menu offers. One of them is 0xd, a team game's "no team"
  choice, so no menu can turn that on.
- The game offers the first free name from `Halo0001` to `Halo4096` for that save type
  (`src/saves/saved_game_file_names.cpp`). Variants of different types can have the same name.
  The game remembers the last variant by name. If several match, the lobby's types list opens on
  the first match's type. The variant you pick is the one that plays.

## More than one player

- On the split screen sign-in (0x1e) the A of a gamepad not signed in opens its own profile choice. In
  a lobby it does too, without a new-profile entry. The list leaves out the profiles others play with
  and opens on the one the gamepad used last if it is listed. The built-in profile comes last
  unless saved profiles fill all 4,096 places. Up to four local players can share it.
- B in a lobby signs out one player while another is signed in on the same machine. For the
  last local player, B can leave the lobby, ask for confirmation or
  [hand on the lead](#the-host-the-leader-and-who-takes-over). A player who quits a game
  can sign in again in the lobby.
- Unplugging a gamepad needed by a signed-in player or a window opens a dialog for its port
  (0x1c to 0x1f), in the menus, in a lobby and in the game, over that player's own pause screen too.
  A cannot close it while any gamepad needed by a signed-in player or a window is out
  (`controller_reconnect_dialog_accepted`); with two out it names the one with the higher number,
  and the other once that one is back. It covers the whole screen for everybody,
  but a multiplayer game goes on under it, to its end and its results.

## A game

- **The start** includes a countdown, the map copies and the level's load. The countdown
  starts at 10 s. The leader starts it, and every player can shorten it a second at a time down
  to 3 s. A system link level opens behind the joining screen (0xe7).
- **The pause screen** (0xc3) opens in the window of the player who pressed start. Its list: quit,
  the player's settings (0xc4, or 0xc8 on split screen), the handicap (0x2d, 0 to 3), change teams
  (0xc6, see [Teams](#teams)), squad privacy (the leader on system link), end game (the
  leader only). The list wraps, so the leader can move up once from quit to end game.
  The quit and end game dialogs open on their second choice.
- **Quit** asks with dialog 0xb0 in a session of one player, 0xa1 on the copy that leads, 0x37 on
  every other. On a copy with two players it takes out only the one who asked.
- **A game ends by itself** if it had at least two sides and now has fewer than two.
  Count teams with players in a team game and players otherwise. A game played on one side
  throughout can go on. The finish countdown takes 7 seconds on the game's clock.
- **The statistics** (0x10): the leader's B takes every copy still in the session back to the lobby;
  another copy's B asks (0x98) whether to leave. In the lobby, white opens the last game's
  statistics again (0xb9).
- **A second game** starts from that lobby at once, with the players, map and type as they were. The
  leader can pick another type first; a guest can join in between.

## Teams

Engines 1 and 9 always have teams, engine 7 never, the others as the variant says
(`game_variant_validate_or_reset`). Change teams is available in a custom game if the variant
allows team changes (0x16) and has either teams or the "no team" choice (0xd).
See `mp_pause_game_can_change_teams`.

Players start on team 0 unless they choose another. The game balances teams only in online
matchmaking. The host keeps a request for no team. For other requests it keeps the requested
team in a team game and uses the player's own index otherwise.

## The host, the leader, and who takes over

A session has a host, whose machine keeps it, and a leader, whose copy may start and end the game,
take everybody back to the lobby and hand the lead on. At first they are the same copy.

- **The lead is handed on** in the lobby: the leader's B, with one player of its own and three or more
  machines in the session, opens the squad leader screen (0xb1), which lists the other copies'
  players, highest player slot first. A makes that player's copy the leader, whether or not the leader
  hosts. The lead belongs to a machine, not a player. With two machines the leader's B asks whether to
  leave instead (dialog 0x8b, `session_lobby_back_pressed`), and the other machine takes the lobby
  over.
- **A leader that does not host** starts and ends the game, and has dialog 0xa1; the host then has
  0x37 and no end game.
- **The leader leaves.** When the last player on the leader's machine quits, the first
  remaining machine in the session gets the lead.
- **The host leaves.** The host chooses a machine that reaches the most others. Ties go first
  by fewer players, then by the connection's bandwidth and latency. The leader keeps the lead
  if still in the session. On the machines that stay guests this closes an open pause screen.
- **One guest machine left.** Its players can keep playing if enough sides remain. See
  [when a game ends](#a-game).
- **A machine that vanishes** (its program ended) is missed after about 22 s, in the lobby, in a game
  and at the results alike. If it hosted, another takes the session over, which is settled some 20 s
  later, and the lobby, the results or the game goes on there. The round's clock stands still while
  nobody hosts, so the round can take longer than its limit in real seconds.
- **With two or more machines left after the host vanishes**, each asks to be the host. The one with
  the newest list of the machines wins, or else the one that reaches the most of them. Ties go to the
  higher estimated bandwidth, then the lower member index (`network_session_handle_election`).
- **The first host can come back** as a guest: it finds the new host's lobby in its games list.
