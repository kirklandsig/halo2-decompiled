/* Tells whether a team has taken part in the multiplayer match, including teams now empty.
   game_engine_statistics_access.cpp also holds game_engine_get_statborg, which returns the scores of the players
   and teams. That function is declared in game_engine_shared_rules.h. */

#ifndef GAME_ENGINE_STATISTICS_ACCESS_H
#define GAME_ENGINE_STATISTICS_ACCESS_H

/* Returns true if the team has had a player in this match, even if all its players have left.
   Returns false without teams or for a team outside slots 0 through 7. */
bool __fastcall game_engine_team_has_participated(long team);

#endif
