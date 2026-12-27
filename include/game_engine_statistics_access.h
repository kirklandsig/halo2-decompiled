/* Teams that have taken part in the multiplayer match, including teams now empty. */

#ifndef GAME_ENGINE_STATISTICS_ACCESS_H
#define GAME_ENGINE_STATISTICS_ACCESS_H

/* Returns true if the team has had a player in this match, even if all its players have left.
   Returns false without teams or for a team outside slots 0 through 7. */
bool __fastcall game_engine_team_has_participated(long team);

#endif
