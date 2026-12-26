# What the game's menus do

What the scripts rest on, as the source says it and the runs showed it on both programs.

## The screens and their ids

| Where | Screens |
| --- | --- |
| The start | 0x9 the title; 0xa choose a profile (also for a second player); 0xa7 the name keyboard, for a profile or a variant (start takes the name); 0x6 the main menu |
| The settings | 0x13 the settings; 0xc1 their profiles; 0xc2 what to do with a profile or a variant; 0x26 a profile's edit menu, with its pages below; 0x3c the game types; 0xf a type's variants; 0xb2 variant editing; 0xdd one of its six pages; 0xdf a setting's values |
| Before a lobby | 0x14 the online account; 0x1e the sign-in for one to four players; 0xd the system link games |
| A lobby | 0xe the lobby; 0x17 the squad settings; 0xce the maps; 0xcf the game types; 0xd0 a type's variants; 0xde the game options; 0x19 the squad's privacy; 0xb1 the squad leader; 0xb9 the last game's statistics |
| A game | 0xe7 the joining screen; 0xc3 the pause screen; 0xc4 the player's settings; 0xc8 the controller settings, with the buttons 0xea, the sticks 0xeb and the look speed 0x2a; 0x2d the handicap; 0xc6 change teams; 0x10 the statistics |
| Dialogs | 0x7 a choice of two; 0x8 a message with OK. A dialog has an id of its own besides, which the tables give too: 0x30 sign out (B on the main menu, or a second player's B on the sign-in), 0x23 no online service, 0x8b leave a lobby others are in, 0xaf end the game, 0x37, 0xa1 and 0xb0 quit a game, 0x98 leave after a game, 0x1c to 0x1f a gamepad is out, 0x46 and 0x47 the name is taken, 0x58 and 0x59 the name has no letters |

## Profiles and variants

- The settings' profile list has the new-profile entry first and opens on the signed-in profile. Its
  third action deletes: a built-in profile gives dialog 0x53, a signed-in one 0x57, any other asks
  (0x70). A profile made or edited in the settings becomes that gamepad's own.
- A profile's edit menu (0x26): the controller settings (0x27), the multiplayer settings (0x2f), the
  voice output (0x37), the voice mask (0x36), appearing offline (0x3a), the subtitles (0xf2). The
  controller settings: thumbsticks 0x29, buttons 0x28, look sensitivity 0x2a, look inversion 0x2b,
  auto level 0x2c, vibration 0xb7. The multiplayer settings: the model 0x34, four colours 0x32, two
  emblem pages 0x31 and 0xe9. A sets a value and closes the page; B puts the profile back as it was.
- The settings' game variants open the seven game types (0x3c), a type its variants (0xf): "new
  variant", then the saved ones, then the built-in ones. A new variant is saved at once with the
  offered name. Its editing screen (0xb2) opens six categories (0xdd), each a list of settings, each
  setting a list of values (0xdf). A lobby's game options (0xde) are a shorter list for the
  session's own variant.
- The types list's order is the engines 2, 4, 3, 7, 1, 9, 8. The numbers are the settings' own
  places in the game's table:

| Engine | Its own page | Third page | Fourth page | The lobby's options |
| --- | --- | --- | --- | --- |
| 2 | 0x1: 0x0 0x2 0xa 0xb 0xc | 0x20: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0xe: 0x1c 0x1d 0x1e | 0x17: 0x2 0xa 0x59 0x53 0x14 0x1c 0x58 0x5e 0x5a 0x4c 0x4e |
| 4 | 0x3: 0x0 0x4 0xa 0xb 0xc | 0x22: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0x10: 0x26 0x28 0x27 0x29 0x2a 0x65 | 0x19: 0x4 0x5b 0x26 0x28 0x53 0x27 0x2a 0x59 0x5e 0x6f 0x58 |
| 3 | 0x2: 0x0 0x3 0xa 0xb 0xc | 0x21: 0x5b 0x17 0x16 0x18 0x19 0x1a 0x6f | 0xf: 0x2b 0x2c 0x2d 0x66 0x64 0x2e 0x2f | 0x18: 0x3 0x5b 0x2b 0x59 0x5e 0x53 0x14 0x2f 0x2d 0x66 0x69 |
| 7 | 0x6: 0x0 0x7 0xa 0xb 0xc | 0x25: 0x18 0x19 0x1a | 0x13: 0x44 0x45 0x46 0x47 0x48 0x49 0x60 0x6c | 0x1c: 0x7 0x47 0x48 0x60 0x46 0x6c 0x45 0x49 0x59 0x5e 0x53 |
| 1 | 0x0: 0x0 0x1 0xa 0xb 0xc | 0x1f: 0x16 0x18 0x19 0x1a 0x6f | 0xd: 0x32 0x33 0x35 0x34 0x36 0x37 0x38 0x6a 0x6b 0x39 0x3a | 0x16: 0x0 0xa 0x34 0x36 0x35 0x3a 0x39 0x54 0x55 0x6f 0x4e |
| 9 | 0x8: 0x0 0x9 0xa 0xb 0xc | 0x27: 0x16 0x18 0x19 0x1a 0x6f | 0x15: 0x3b 0x43 0x3c 0x5c 0x3d 0x3f 0x61 0x40 0x41 0x6d 0x6e 0x42 | 0x1e: 0x0 0xa 0x3f 0x43 0x5c 0x61 0x42 0x54 0x55 0x6f 0x4e |
| 8 | 0x7: 0x0 0x8 0xa 0xb 0xc | 0x26: 0x16 0x18 0x19 0x1a 0x6f | 0x14: 0x4a 0x62 0x63 | 0x1d: 0x0 0x8 0x4a 0x62 0x63 0x6f 0x59 0x5e 0x53 0x15 0x58 |

- Every type shares three pages: 0x9 (0x5a 0x10 to 0x15 0x68 0x69), 0xb (vehicles: 0x4b to 0x4f 0x51
  0x52) and 0xc (weapons and equipment: 0x59 0x5e 0x58 0x53 0x57 0x56 0x54 0x55). That is 92
  settings; ten more in the table are on no page. One of them is 0xd, a team game's "no team"
  choice, so no menu can turn that on.
- A variant saved without a name of its own gets the default one, the same for every type. The game
  remembers the last variant by its name and takes the first that has it, so with several of them
  the types list opens on the first one's type. The one that is picked is the one that plays.

## More than one player

- A on the split screen sign-in (0x1e) opens that gamepad's own profile choice. In a lobby the A of
  a gamepad not signed in opens it too, without a new-profile entry. The list leaves out the
  profiles others play with and opens on the one the gamepad used last. The built-in profile is
  never left out: any number of guests can play.
- B in a lobby signs that player out while more than one is signed in; the last one's B leaves the
  lobby. A player who quits a game leaves the others in it, the first player too, and can sign in
  again in the lobby.
- A gamepad that comes out opens a dialog for its port (0x1c to 0x1f), in the menus, in a lobby and in
  the game, over that player's own pause screen too. A cannot close it while the gamepad of a
  signed-in player is out (`controller_reconnect_dialog_accepted`); with two out it names the last of
  them, and the other once that one is back. It covers the whole screen for everybody, but a
  multiplayer game goes on under it, to its end and its results.

## A game

- **The start** is a countdown of 10 s, the map copies, and the level's load. A system link level
  opens behind the joining screen (0xe7).
- **The pause screen** (0xc3) opens in the window of the player who pressed start. Its list: quit,
  the player's settings (0xc4, or 0xc8 on split screen), the handicap (0x2d, 0 to 3), change teams
  (0xc6; only when the variant has teams that players may change), squad privacy (a host on system
  link), end game (the leader only). It wraps, so end game is one up from quit. Both dialogs open on
  their second choice.
- **Quit** asks with dialog 0xb0 in a session of one player, 0xa1 on the copy that leads, 0x37 on
  every other. On a copy with two players it takes out only the one who asked.
- **A game ends by itself** when too few are left: with teams, when fewer than two teams have a
  player, once two have had one; without teams, when fewer than two players are left. The finish
  countdown is 7 s of the game's own ticks, which is 15 to 20 s at 6 to 12 frames a second. A game
  whose players were all on one team throughout is not ended by a leave.
- **The statistics** (0x10): the leader's B takes every copy still in the session back to the lobby;
  another copy's B asks (0x98) whether to leave. In the lobby, white opens the last game's
  statistics again (0xb9).
- **A second game** starts from that lobby at once, with the players, map and type as they were. The
  leader can pick another type first; a guest can join in between.

## Teams

Engines 1 and 9 always have teams, engine 7 never, the others as the variant says
(`game_variant_validate_or_reset`). Change teams is in the pause list only when the variant has teams
and lets players change them (setting 0x16). The handicap page opens on the player's own value.

Every player starts on team 0, from however many copies, until it picks another: the game balances
teams in matchmaking only, which needs the online service. The host keeps the team a player asks for
when the variant has teams, and gives each player its own when it has none.

## The host, the leader, and who takes over

A session has a host, whose machine keeps it, and a leader, whose copy may start and end the game,
take everybody back to the lobby and hand the lead on. At first they are the same copy.

- **The lead is handed on** in the lobby: the leader's B, with one player of its own and three or more
  machines in the session, opens the squad leader screen (0xb1), which lists the other copies'
  players, the last to join first. A makes that player's copy the leader, whether or not the leader
  hosts. The lead belongs to a machine, not a player. With two machines the host's B asks whether to
  leave instead (dialog 0x8b, `session_lobby_back_pressed`), and the other machine takes the lobby
  over.
- **A leader that does not host** starts and ends the game, and has dialog 0xa1; the host then has
  0x37 and no end game.
- **The leader quits a game:** the lead goes to the session's first machine. **The host quits:**
  another machine takes the session over within 3 s, and the lead stays where it was. The host picks
  the machine that reaches the most others, then the one with fewer players, then the better
  connection. The game goes on: at its own tick on the new host, and again from tick 0 on the other
  guest. The joining screen shows for 1 to 3 s and closes a guest's open pause screen.
- **One guest alone:** when the host quits, its player is the last one, and the game ends by itself.
- **A machine that vanishes** (its program ended) is missed after about 22 s, in the lobby, in a game
  and at the results alike. If it hosted, another takes the session over, which is settled some 20 s
  later, and the lobby, the results or the game goes on there. The round's clock stands still while
  nobody hosts, so that round lasts longer than its limit (10 and 23 s in two runs).
- **With two or more others left**, each of them asks to be the host, and the others follow the one
  that reaches the most machines; of those that reach as many, the one with the better line, and then
  the one that joined first (`network_session_handle_election`).
- **The first host can come back** as a guest: it finds the new host's lobby in its games list.
