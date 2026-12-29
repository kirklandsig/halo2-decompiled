/* Finding objective items and teams that still have players in a multiplayer match. */

#ifndef GAME_ENGINE_TEAM_LOOKUP_H
#define GAME_ENGINE_TEAM_LOOKUP_H

struct s_game_engine_object_entry;

/* Returns the first item in the objective slot, or null if absent or outside multiplayer.
   In Capture the Flag and Assault, slots 0 through 7 belong to teams and 8 is neutral.
   In Oddball the slot identifies a ball, and in Territories it identifies a territory. */
s_game_engine_object_entry *__fastcall game_engine_find_objective_entry(short objective_slot);

/* Tells whether a team has a player who has not left. False in a game without teams. */
bool __fastcall game_engine_team_has_players(long team);

/* Finds the next team with players after this one, going on with team 0 after team 7, or returns NONE.
   With NONE as the team, the search starts at team 0 and leaves out team 7. */
long __fastcall game_engine_next_playing_team(long team);

#endif
