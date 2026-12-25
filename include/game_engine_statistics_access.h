/* Two questions about the multiplayer match: whether a team takes part, and where the scores are. */

#ifndef GAME_ENGINE_STATISTICS_ACCESS_H
#define GAME_ENGINE_STATISTICS_ACCESS_H

/* Tells whether a team has had a player in this match, also if all of them have left. False in a game
   without teams. */
bool __fastcall game_engine_team_is_active(long team);

#endif
