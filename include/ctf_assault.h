/* Capture the Flag and Assault share rules for carrying, dropping and returning flags and bombs. */

#ifndef CTF_ASSAULT_H
#define CTF_ASSAULT_H

#include "base_definitions.h"

/* Status of each flag or bomb in the objective table. The flags are macros to match the original's code. */
enum
{
	k_ctf_slot_away_from_home_bit = 0,
	k_ctf_slot_planted_bit = 1,
	k_ctf_slot_fully_charged_bit = 3
};

#define k_ctf_slot_away_from_home_flag 1
#define k_ctf_slot_planted_flag 2
#define k_ctf_slot_has_eligible_player_nearby_flag 4
#define k_ctf_slot_fully_charged_flag 8

struct s_collision_shape_collection;
union point3f;
struct s_ctf_goal_query
{
	point3f const *carrier_position;
};

/* Returns nonnegative charge time divided by arming time, using one second for a zero setting.
   A fully charged bomb gives 1 and a bomb without an objective slot gives 0. */
real __fastcall assault_bomb_charge_fraction(long object_index);

/* Adds a sphere at position. Positive height adds a second sphere that far below it and a joining cylinder.
   Each part carries the same surface and object information. Parts that do not fit are skipped. */
void __fastcall collision_add_vertical_capsule(
	real height, real radius, s_collision_shape_collection *list, long object_index, long bsp_key, long surface_index,
	byte surface_flags, byte breakable_index, point3f const *position, short material_index);

/* Does nothing without an objective slot. A planted bomb detonates first unless skips_detonation is set
   or the game is ending. A valid planter scores at a target goal. Resets the timer and bomb charge,
   but clears the slot flags and moves the item home only if it has a spawn marker. */
void __fastcall ctf_return_objective_home(long object_index, bool skips_detonation);

/* Returns a goal marker less than one world unit from the carrier, or NONE. Takes the first match
   per active team and keeps the last matching team's result. Flags need the carrier's own team,
   bombs another team, restricted to the defender in one-sided Assault. */
long __fastcall ctf_find_nearby_goal(s_ctf_goal_query query, long team);

/* Warns the player of a refused score if true, a refused return otherwise. Both share a four-second delay.
   A distributed client sends no warning. */
void __fastcall ctf_warn_action_blocked(long player_index, bool is_score_refused);

/* Returns whether the unit is inside the arming cylinder of another base whose team has players. */
bool __fastcall assault_is_in_arming_zone(long team, long unit_index);

/* Announces the score against team even if the point is refused. Only an accepted point counts
   toward the player's flag or bomb statistics. */
void __fastcall ctf_award_objective_point(long player_index, long team);

/* A bomb with a slot earns its planter credit in Assault even if marker_index is NONE. With a marker,
   places the bomb, records the planter, starts the fuse (default 10 seconds), announces it and clears ownership. */
void __fastcall assault_plant_bomb(long marker_index, long object_index, long player_index);

#endif
