/* Questions about the state of the multiplayer match (g_multiplayer_match_state): whether a round is being
   played, whether the game has teams, and who leads alone. */

#ifndef GAME_ENGINE_STATE_QUERIES_H
#define GAME_ENGINE_STATE_QUERIES_H

/* Tells whether a round is being played. It is over as soon as another state is requested, but on a
   distributed client (mode 4) only the current state counts. */
bool __fastcall game_engine_is_round_active();

bool __fastcall game_engine_is_team_game();

/* Returns the team, or in a game without teams the player, that leads the current round alone. NONE if the
   first place is tied. The parameter is not used. */
long __fastcall game_engine_get_sole_leader(bool unused_teams);

#endif
