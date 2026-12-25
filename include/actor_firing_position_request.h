/* The request an actor makes when it looks for a firing position: what the place must offer, the candidates
   the search lists, and the search itself (actor_find_firing_position). */

#ifndef ACTOR_FIRING_POSITION_REQUEST_H
#define ACTOR_FIRING_POSITION_REQUEST_H

#include <string.h>

/* A candidate place that firing_position_collect_candidates lists for an actor. */
struct s_firing_position_candidate_view
{
	byte location[0xc];
	point3f point;
	byte unknown18[0x30 - 0x18];
	real target_distance_squared;
	byte unknown34[0x78 - 0x34];
};

/* What the actor looks for. s_firing_position_search is another view of the same bytes. */
struct s_firing_position_request
{
	short type;
	byte unknown002[0x8 - 0x2];
	real minimum_travel_distance;
	real minimum_target_distance;
	real preferred_target_distance;
	byte allows_flagged_positions;
	bool allows_random_fallback;
	byte unknown016[0x18 - 0x16];
	union
	{
		/* The 64-bit member keeps requests 8-byte aligned on the stack, to match the original's code. */
		__int64 unknown018;
		struct
		{
			byte unknown018_[4];
			real maximum_distance;
		};
	};
	byte has_explicit_point[0x46 - 0x20];
	bool uses_target_attractor;
	byte unknown047;
	real pull_weight;
	real attractor_radius;
	bool allows_traversing_attractor;
	bool checks_hazard_clearance;
	byte unknown052;
	bool needs_target_path;
	bool needs_target_path_direction;
	bool needs_direct_target_direction;
	bool uses_flight_paths;
	bool requires_perch;
	bool can_fly_without_landing;
	byte allows_perches;
	bool checks_perch_flight;
	bool prefers_forward_positions;
	byte unknown05c[0x618 - 0x5c];
	bool has_point;
	byte unknown619[0x620 - 0x619];
	point3f point;
	byte target_aim_origin[0x64c - 0x62c];
	long node_index;
	byte location[0x660 - 0x650];
	byte target_cluster_index[0x664 - 0x660];
	long prop_ref_index;
	byte unknown668[0x698 - 0x668];
	bool uses_flag_bonus;
	byte unknown699;
	short preferred_flags;
	bool restricts_default_areas;
	byte unknown69d[0x6a0 - 0x69d];
	/* path_collect_area_flight_points adds up to 30 flight points from the search areas to this list. */
	byte flight_point_cache[0xb6];
	byte unknown756[0x758 - 0x756];
};

inline void request_initialize(s_firing_position_request *request)
{
	memset(request, 0, sizeof(*request));
	request->allows_random_fallback = true;
	request->preferred_flags = 1;
	request->uses_flag_bonus = true;
}

short __stdcall firing_position_collect_candidates(long actor_index, s_firing_position_candidate_view *entries, long maximum_count, s_firing_position_request const *request);

/* Picks the firing position the actor should go to, or g_firing_position_none. */
s_reference actor_find_firing_position(long actor_index, s_firing_position_request const *request, s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *unknown3);

#endif
