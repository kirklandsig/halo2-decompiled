/* Player statistics, medals and results against other players. */

#ifndef GAME_RESULTS_QUERIES_H
#define GAME_RESULTS_QUERIES_H

/* Gets a player's count for one category of damage, or -1. statistic is 0 kills, 1 deaths, 2 betrayals, 3
   suicides, 4 shots fired, 5 shots that hit or 6 headshots. */
long __fastcall game_results_get_player_category_statistic(long player, long statistic, long category);

long __fastcall game_results_get_player_medal_count(long player, long medal);
long __fastcall game_results_get_player_versus_statistic(long player, long opponent, long statistic);
long __fastcall game_results_get_game_type();

/* Stores a player's score and standing, 0 for first place. The score is cut to 16 bits, not clamped as
   that of a team is. */
void __fastcall game_results_set_player_score(long player, long score, short standing);

void __fastcall game_results_set_team_score(long team, long score, char standing);
long __fastcall game_results_get_player_score(long player);
long __fastcall game_results_get_team_score(long team);

/* Returns the player's standing or -1 if unavailable. In team games this reads the team's standing from
   any of the 16 slots, although game_results_get_team_standing accepts only teams 0 through 7. */
long __fastcall game_results_get_player_standing(long player);

long __fastcall game_results_get_team_standing(long team);
void *__fastcall game_results_get_player_name(long player);
void *__fastcall game_results_get_player_identifier(long player);

#endif
