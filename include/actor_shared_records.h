/* Actors use their character's melee settings and collision tests to decide when to strike.
   They search for firing positions, measure routes and follow points from scenario scripts. */

#ifndef ACTOR_SHARED_RECORDS_H
#define ACTOR_SHARED_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "object_markers.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "pathfinding_surfaces.h"
#include "path_sector_traces.h"
#include "path.h"
#include "actor_path_settings.h"
#include "collision_queries.h"

enum
{
	k_maximum_firing_position_exclusion_spheres = 32
};

/* The character tag sets melee ranges in world units and times in seconds.
   The attack and leap probabilities are chances over one second. */
struct s_character_melee_settings
{
	union
	{
		long unknown00;
		byte flags;
	};
	real initiation_range;
	real attack_probability;
	real strike_range;
	real pursuit_range;
	union
	{
		long maximum_approach_time; /* Vehicle melee reads these bits as seconds. */
		real maximum_pursuit_time;
	};
	real cooldown_time;
	real minimum_leap_distance;
	real maximum_leap_distance;
	real leap_probability; /* A negative value rules out a leap even against a flying target. */
	real launch_speed; /* World units per second. */
	real maximum_launch_speed;
	byte unknown30[4];
	real leap_cooldown_time;
	byte unknown38[4];
	long flinch_weapon_index; /* Weapon tag to replace a non-melee primary after a flinch, or NONE. */
};
CHECK_OFFSET(s_character_melee_settings, strike_range, 0xc);
CHECK_OFFSET(s_character_melee_settings, maximum_pursuit_time, 0x14);
CHECK_OFFSET(s_character_melee_settings, launch_speed, 0x28);
CHECK_OFFSET(s_character_melee_settings, leap_cooldown_time, 0x34);
CHECK_OFFSET(s_character_melee_settings, flinch_weapon_index, 0x3c);
CHECK_SIZE(s_character_melee_settings, 0x40);

/* collision_trace_line needs a 0x5c-byte result. On a miss, point holds the line's end.
   On a hit, surface_type_index holds the material type. */
struct s_collision_test_result
{
	union
	{
		byte type_and_fraction[sizeof(long) + sizeof(real)];
		struct
		{
			long type;
			real t; /* Fraction of the traced line. */
		};
	};
	point3f point;
	byte unknown14[0x24 - 0x14];
	short surface_type_index;
	byte unknown26[0x5c - 0x26];
};
CHECK_OFFSET(s_collision_test_result, t, 4);
CHECK_SIZE(s_collision_test_result, 0x5c);

/* The firing position search penalizes candidates inside these spheres. */
struct s_firing_position_exclusion_sphere
{
	real radius;
	point3f center;
};

/* The behavior's view of s_firing_position_request. The search can reject flagged
   positions, allow perches and give a bonus to positions with preferred flags. */
struct s_firing_position_search
{
	short type;
	byte unknown02[0x14 - 0x2];
	bool allows_flagged_positions;
	byte unknown15[0x19 - 0x15];
	bool unknown19; /* Within travel_score_range in the scoring view. */
	byte unknown1a[0x59 - 0x1a];
	bool allows_perches;
	byte unknown5a[0x64 - 0x5a];
	s_object_marker *cover_markers;
	byte unknown68[0x70 - 0x68];
	long sphere_count;
	s_firing_position_exclusion_sphere spheres[k_maximum_firing_position_exclusion_spheres];
	byte unknown274[0x698 - 0x274];
	bool uses_flag_bonus;
	byte unknown699;
	short preferred_flags;
	bool restricts_default_areas;
	byte unknown69d;
	short area_type_mask;
	byte unknown6a0[0x758 - 0x6a0];
};
CHECK_SIZE(s_firing_position_search, 0x758);
CHECK_OFFSET(s_firing_position_search, cover_markers, 0x64);
CHECK_OFFSET(s_firing_position_search, uses_flag_bonus, 0x698);
CHECK_OFFSET(s_firing_position_search, preferred_flags, 0x69a);
CHECK_OFFSET(s_firing_position_search, area_type_mask, 0x69e);

/* The high half of reference selects the point set and the low half selects the point within it. */
inline s_scenario_script_point *scenario_script_point_get(long reference)
{
	s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_scenario;

	return &scenario->scripting_data->point_sets[(reference >> 16) & 0xffff].points[reference & 0xffff];
}

/* Use the controlled object's clearance and the actor's link penalty. Flyers start at their
   world position and ground actors start in their current sector. */
void actor_initialize_path_source(long actor_index, s_path_source *source);

/* Measure the route through node_index to target in world units. The last two arguments are optional
   addresses of a real for the closest attractor distance and a vector3f for the initial direction.
   Without an attractor its distance is zero. If the node is missing, return false, set distances
   to FLT_MAX and clear the direction. */
bool path_estimate_distance(byte *buffer, long node_index, s_actor_point_target const *target,
	real *distance, long attractor_distance_out, long direction_out);

/* Look for a firing position, falling back to a reusable claim. The fallback displaces
   nobody and supplies no search path. Passing NULL for entry also skips evaluation of the fallback.
   Return g_firing_position_none when neither position works. */
s_reference firing_position_search_with_fallback(
	s_firing_position_search *search, long actor_index, s_firing_position_candidate_view *entry,
	long *displaced_actor_index_out, byte *buffer, bool *has_valid_search_path_out);

/* Recalculate the target score of each prop the actor tracks. */
void actor_refresh_target_scores(long actor_index);

/* Return the slot for node_index in the search buffer, or NONE if the search has no such node. */
short path_find_search_node(s_path_search_state *state, long node_index);

#endif
