/* Medals, damage statistics and objective events are recorded only while recording is enabled and unlocked.
   The postgame report reads each player's team, appearance and level from the final results. */

#ifndef GAME_RESULTS_RECORDING_H
#define GAME_RESULTS_RECORDING_H

#include "base_definitions.h"
#include "game_results_queries.h"

struct s_game_results_appearance;

/* Gets the team of a player from the final results, or -1. */
long __fastcall game_results_get_player_team(long index);

/* Copies the model, colors and emblem of a player from the final results, or clears them. */
void __fastcall game_results_get_player_appearance(long index, s_game_results_appearance *appearance);

/* Gets the matchmaking level of a player from the final results, or -1. */
long __fastcall game_results_get_player_level(long index);

/* Adds delta to one damage counter, clamped to its range. Statistics run from kills (0) to headshots (6). */
void __fastcall game_results_add_category_statistic(
	long player_index, long statistic_index, long damage_category, long delta);

/* Maps the low six bits of the damage code to a category from 0 through 40. Unmapped codes return zero. */
long __fastcall game_results_category_from_damage_type(byte damage_code);

/* Adds to how many of a medal (e_game_medal) a player has earned, held within its limits. */
void __fastcall game_results_add_medal(long player_index, long medal_index, long delta);

/* Records the flag slot and scoring position if the current or previous unit can be found. */
void __fastcall game_results_record_flag_score(long player_index, long objective_type, long objective_index);

/* Records a holder position at most once per second across all players. A failed position lookup
   still uses that second's opportunity. */
void __fastcall game_results_record_objective_holder(long player_index, long objective_type, long objective_index);

#endif
