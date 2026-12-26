/* Records what happens in a multiplayer game into its results: medals, statistics by kind of damage and
   between two players, and a list of events with their places and times. */

#ifndef GAME_RESULTS_RECORDING_H
#define GAME_RESULTS_RECORDING_H

#include "base_definitions.h"
#include "game_results_queries.h"

struct s_game_results_appearance;

/* Gets the team of a player from the final results, or -1. */
long __fastcall game_results_get_player_team(long index);

/* Copies the model, colors and emblem of a player from the final results, or clears them. */
void __fastcall game_results_get_player_appearance(long index, s_game_results_appearance *out);

/* Gets the matchmaking level of a player from the final results, or -1. */
long __fastcall game_results_get_player_level(long index);

/* Damage category statistics run from kills (0) through headshots (6). */
void __fastcall game_results_add_category_statistic(long player_index, long statistic_index, long damage_category, long delta);

/* Turns a damage code into the category its statistics are kept under. */
long __fastcall game_results_category_from_damage_type(byte damage_code);

/* Adds to how many of a medal (e_game_medal) a player has earned, held within its limits. */
void __fastcall game_results_add_medal(long player_index, long medal_index, long delta);

// Record the flag slot and the position of the player who scored.
void __fastcall game_results_record_flag_score(long player_index, long objective_type, long objective_index);

/* Records where a player holds a flag, bomb, ball or hill, at most once a second for all players together. */
void __fastcall game_results_record_objective_holder(long player_index, long objective_type, long objective_index);

#endif
