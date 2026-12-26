/* Capture the Flag and Assault share rules for carrying, dropping and returning flags and bombs. */

#ifndef CTF_ASSAULT_H
#define CTF_ASSAULT_H

#include "base_definitions.h"

/* What g_ctf_objective_table->flags says of a flag or bomb. The flags are macros to match the original's code. */
enum
{
	k_ctf_slot_away_from_home_bit = 0,
	k_ctf_slot_planted_bit = 1,
	k_ctf_slot_fully_charged_bit = 3
};

#define k_ctf_slot_away_from_home_flag 1
#define k_ctf_slot_planted_flag 2
#define k_ctf_slot_fully_charged_flag 8

struct s_line_list;
union point3f;
struct s_ctf_goal_query;

/* Returns the part of the arming time that a bomb was charged, from 0 to 1. An armed bomb gives 1. */
real __fastcall assault_bomb_charge_fraction(long object_index);

void __fastcall collision_add_vertical_capsule(
	real height, real radius, s_line_list *list, long object_index, long bsp_key, long surface_index,
	byte surface_flags, byte breakable_index, point3f const *position, short material_index);

/* Resets the timer and charge and returns the item if it has a spawn marker. */
void __fastcall ctf_return_objective_home(long object_index, bool skips_detonation);

/* Returns a nearby marker where the team can capture a flag or plant a bomb, or -1. */
long __fastcall ctf_find_nearby_goal(s_ctf_goal_query query, long team);

/* Tells a player that a score (flag true) or a return was refused, at most once in four seconds. */
void __fastcall ctf_warn_action_blocked(long player_index, bool flag);

/* Tells whether a unit is inside a goal of another team that has players, by the sizes that
   ctf_compute_goal_bounds found. There the unit's bomb can be armed. */
bool __fastcall assault_is_in_arming_zone(long team, long unit_index);

/* Gives a player a point for a captured flag or a bomb that exploded at the goal of team, and announces
   it. The statistic counts only if the point did. */
void __fastcall ctf_award_objective_point(long player_index, long team);

/* Puts a bomb on a goal marker, notes the player who planted it, starts the fuse (10 seconds if the
   options have none) and announces it. The bomb then belongs to nobody. */
void __fastcall assault_plant_bomb(long marker_index, long object_index, long player_index);

#endif
