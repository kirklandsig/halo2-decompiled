/* Records what happens in a multiplayer game into its results: medals, statistics by kind of damage and
   between two players, and a list of events with their places and times. */

#ifndef GAME_RESULTS_RECORDING_H
#define GAME_RESULTS_RECORDING_H

#include "base_definitions.h"

struct s_game_results_appearance;

/* Gets the team of a player from the final results, or -1. */
long __fastcall game_results_get_player_team(long index);

/* Copies the model, colors and emblem of a player from the final results, or clears them. */
void __fastcall game_results_get_player_appearance(long index, s_game_results_appearance *out);

/* Gets the matchmaking level of a player from the final results, or -1. */
long __fastcall game_results_get_player_level(long index);

/* Adds to one of the statistics that player b has for damage category c, held within its limits. a is 0
   for kills, then deaths, betrayals, suicides, shots fired, shots that hit, and 6 for headshots. */
void __fastcall game_results_add_category_statistic(long b, long a, long c, long delta);

/* Turns a damage code into the category its statistics are kept under. */
long __fastcall game_results_category_from_damage_type(byte code);

/* Adds to the number of medal a (0 to 31) that player b earned, held within its limits. */
void __fastcall game_results_add_medal(long b, long a, long delta);

/* Records where and when a player scored with a flag. value14 is the type of the objective and value10 its
   index. */
void __fastcall game_results_record_flag_score(long player_index, long value14, long value10);

/* Records where a player holds a flag, bomb, ball or hill, at most once a second for all players together. */
void __fastcall game_results_record_objective_holder(long player_index, long value14, long value10);

#endif
