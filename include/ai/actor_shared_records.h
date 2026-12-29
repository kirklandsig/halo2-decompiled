/* Actor behaviors share a firing position search record and functions for finding positions,
   measuring routes, looking up scenario script points and updating target scores. */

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
#include "collision_result.h"

/* Object type 15 is outside the object kind table. Target scoring excludes it and the
   gunner test compares it with a unit type that can only be 0 or 1. */
enum { k_untargetable_object_type = 15 };

/* Holds the rules for one firing position search, as a behavior sets them.
   This is a short view of s_firing_position_request in actor_firing_position_request.h.
   That record has the same size and names most of the bytes left unknown here.
   s_firing_position_search_context in firing_position_scoring.h is the scorer's view of the same bytes.
   The comment there lists the values of type. Behaviors set the full short.
   The scoring tables select rules by its low byte. Cover and visibility also test the full short.
   The search can allow perches and reject candidates
   flagged for breaking a search rule. Separately, a position can earn a bonus when
   its usage flags are among the preferred flags. */
struct s_firing_position_search
{
	short type;
	byte unknown02[0x14 - 0x2];
	bool allows_flagged_positions;
	byte unknown15[0x18 - 0x15];
	real travel_score_range; /* The search sets the default travel limit in world units before scoring. */
	byte unknown1c[0x59 - 0x1c];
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
CHECK_OFFSET(s_firing_position_search, travel_score_range, 0x18);
CHECK_OFFSET(s_firing_position_search, cover_markers, 0x64);
CHECK_OFFSET(s_firing_position_search, uses_flag_bonus, 0x698);
CHECK_OFFSET(s_firing_position_search, preferred_flags, 0x69a);
CHECK_OFFSET(s_firing_position_search, restricts_default_areas, 0x69c);
CHECK_OFFSET(s_firing_position_search, area_type_mask, 0x69e);

/* Returns the script point named by reference.
   The high half of reference selects the point set and the low half selects the point within it. */
inline s_scenario_script_point *scenario_script_point_get(long reference)
{
	s_loaded_scenario *scenario = g_scenario;

	return &scenario->scripting_data->point_sets[(reference >> k_high_word_shift) & k_point_reference_mask]
		.points[reference & k_point_reference_mask];
}

/* Set the starting point, clearance radius and link penalty for the actor's path search.
   Drivers use the vehicle's clearance radius when set. Flyers start at their world
   position and ground actors start in their current sector. */
void actor_initialize_path_source(long actor_index, s_path_source *source);

/* Measure the route to target in world units and return true if the search reached its sector,
   sector_index. buffer holds the s_path_search_state of a search that has already run.
   The last two arguments are optional addresses of a real and a vector3f.
   The real receives the closest sampled distance to the point the route tries to avoid.
   Earlier segments count only inside its radius. The final segment always counts.
   Without such a point the distance is zero. The vector receives the initial direction.
   If the node is missing, return false, set distances to FLT_MAX and clear the direction. */
bool path_estimate_distance(byte *buffer, long sector_index, s_actor_point_target const *target,
	real *distance, long repeller_distance_out, long direction_out);

/* Look for a firing position. If the search fails, fall back to the position the actor already
   claims, provided its can_reuse_firing_position is set. The fallback displaces
   nobody and supplies no search path. Passing NULL for entry also skips evaluation of the fallback.
   Return g_firing_position_none when neither position works.
   Supply space for an s_path_search_state in buffer. Both other_claimant_index_out and
   has_valid_search_path_out must be valid pointers. */
s_reference firing_position_search_with_fallback(
	s_firing_position_search *search, long actor_index, s_firing_position_candidate_view *entry,
	long *other_claimant_index_out, byte *buffer, bool *has_valid_search_path_out);

/* Recalculates the target score of each tracked prop, a shared record of an object or swarm. */
void actor_refresh_target_scores(long actor_index);

/* Return the slot for sector_index in the search buffer, or NONE if the search has no such node. */
short path_find_search_node(s_path_search_state *state, long sector_index);

#endif
