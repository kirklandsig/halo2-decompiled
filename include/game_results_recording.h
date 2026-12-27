/* Medals, damage statistics and objective events are recorded only while recording is enabled and unlocked.
   The postgame report reads each player's team, appearance and level from the final results. */

#ifndef GAME_RESULTS_RECORDING_H
#define GAME_RESULTS_RECORDING_H

#include "base_definitions.h"
#include "game_results_queries.h"

struct s_game_results_appearance;

/* Returns the player's team from the final results, or NONE.
   The team, appearance and adjusted skill level lookups take a player slot from 0 through 15.
   Before the finish, for NONE or for an inactive slot, they return NONE for the team and level
   and clear the appearance. */
long __fastcall game_results_get_player_team(long index);

/* Copies the model, colors and emblem of a player from the final results, or clears them. */
void __fastcall game_results_get_player_appearance(long index, s_game_results_appearance *appearance);

/* Returns the player's adjusted skill level.
   In s_game_results_player_record, hopper_skill_level follows adjusted_skill_level.
   It holds the player's skill level for the matchmaking playlist (the hopper). */
long __fastcall game_results_get_player_level(long index);

/* Adds delta to one damage counter, clamped to its range. Statistics run from kills (0) to headshots (6).
   This function and game_results_add_medal take a player slot from 0 through 15, without the high bits of the
   player index. The two functions that record events also accept a full player index. */
void __fastcall game_results_add_category_statistic(
	long player_slot, long statistic_index, long damage_category, long delta);

/* Maps the low six bits of the damage code to a category from 0 through 40. Unmapped codes return zero. */
long __fastcall game_results_category_from_damage_type(byte damage_code);

/* Adds delta to the player's count of this medal (e_game_medal), clamping the count to its range. */
void __fastcall game_results_add_medal(long player_slot, long medal_index, long delta);

/* The objective_type of the two functions below */
enum e_result_objective_type
{
	_result_objective_flag = 1,
	_result_objective_bomb = 2,
	_result_objective_ball = 3,
	_result_objective_hill = 4
};

/* Records the scoring position if the current or previous unit can be found.
   A flag has the type _result_objective_flag and objective_index equal to its team slot or 8 for neutral. */
void __fastcall game_results_record_flag_score(long player_index, long objective_type, long objective_index);

/* Records the objective holder's position at most once per second across all players.
   A failed position lookup resets the timer without recording an event.
   objective_type is an e_result_objective_type.
   objective_index is the team slot (8 for neutral), the ball slot or NONE for a hill. */
void __fastcall game_results_record_objective_holder(long player_index, long objective_type, long objective_index);

#endif
