/* The request an actor makes when it looks for a firing position: what the place must offer, the candidates
   the search lists, and the search itself (actor_find_firing_position). */

#ifndef ACTOR_FIRING_POSITION_REQUEST_H
#define ACTOR_FIRING_POSITION_REQUEST_H

#include <string.h>
#include "actor_datum.h"
#include "firing_position_approaches.h"

struct s_object_marker;

/* A candidate place that firing_position_collect_candidates lists for an actor. */
struct s_firing_position_candidate_view
{
	union
	{
		byte location[8];
		struct
		{
			s_path_node_position *path_position;
			s_reference reference;
		};
	};
	short visibility_rating;
	byte unknown0a[2];
	point3f point;
	byte unknown18[0x30 - 0x18];
	real target_distance_squared;
	byte unknown34[0x5c - 0x34];
	short cover_side;
	byte unknown5e[0x78 - 0x5e];
};
CHECK_SIZE(s_firing_position_candidate_view, 0x78);
CHECK_OFFSET(s_firing_position_candidate_view, reference, 4);
CHECK_OFFSET(s_firing_position_candidate_view, visibility_rating, 8);
CHECK_OFFSET(s_firing_position_candidate_view, cover_side, 0x5c);

/* What the actor looks for. s_firing_position_search is another view of the same bytes. */
struct s_firing_position_request
{
	short type;
	byte unknown002[2];
	bool checks_visited_areas;
	byte unknown005[3];
	union { real minimum_travel_distance; long search_prop_ref_index; };
	union { real minimum_target_distance; long last_detection_time; };
	union { real preferred_target_distance; bool allows_visible_points; };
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
	union { bool has_explicit_point; byte explicit_point_flag; };
	byte unknown021[3];
	point3f explicit_point;
	s_location_view explicit_location;
	short explicit_cluster_index;
	bool uses_target_attractor;
	byte unknown047;
	real pull_weight;
	real attractor_radius;
	bool allows_traversing_attractor;
	bool checks_hazard_clearance;
	union { byte unknown052; bool retreat_search_flag; };
	bool needs_target_path;
	bool needs_target_path_direction;
	bool needs_direct_target_direction;
	bool uses_flight_paths;
	bool requires_perch;
	bool can_fly_without_landing;
	byte allows_perches;
	bool checks_perch_flight;
	bool prefers_forward_positions;
	byte unknown05c[4];
	real forward_score_weight;
	s_object_marker *cover_markers;
	byte unknown068[0x618 - 0x68];
	bool has_point;
	byte unknown619[0x620 - 0x619];
	point3f point;
	point3f target_aim_origin;
	point3f visibility_point;
	byte unknown644[4];
	long target_root_index;
	long node_index;
	byte location[0x660 - 0x650];
	short target_cluster_index;
	byte unknown662[2];
	long prop_ref_index;
	bool has_preferred_direction;
	byte unknown669[3];
	vector3f preferred_direction;
	byte unknown678[0x684 - 0x678];
	long minimum_inspection_distance;
	long preferred_inspection_distance;
	byte restricts_to_area;
	byte unknown68d;
	short required_zone_index;
	short required_area_index;
	bool has_preferred_position;
	byte unknown693;
	s_reference preferred_reference;
	bool uses_flag_bonus;
	byte unknown699;
	short preferred_flags;
	bool restricts_default_areas;
	byte unknown69d[0x6a0 - 0x69d];
	/* path_collect_area_flight_points adds up to 30 flight points from the search areas to this list. */
	s_flight_point_list flight_point_cache;
	byte unknown756[0x758 - 0x756];
};
CHECK_SIZE(s_firing_position_request, 0x758);
CHECK_OFFSET(s_firing_position_request, search_prop_ref_index, 8);
CHECK_OFFSET(s_firing_position_request, last_detection_time, 0xc);
CHECK_OFFSET(s_firing_position_request, allows_visible_points, 0x10);
CHECK_OFFSET(s_firing_position_request, maximum_distance, 0x1c);
CHECK_OFFSET(s_firing_position_request, explicit_point, 0x24);
CHECK_OFFSET(s_firing_position_request, retreat_search_flag, 0x52);
CHECK_OFFSET(s_firing_position_request, explicit_location, 0x30);
CHECK_OFFSET(s_firing_position_request, explicit_location.sector_index, 0x40);
CHECK_OFFSET(s_firing_position_request, explicit_cluster_index, 0x44);
CHECK_OFFSET(s_firing_position_request, forward_score_weight, 0x60);
CHECK_OFFSET(s_firing_position_request, cover_markers, 0x64);
CHECK_OFFSET(s_firing_position_request, visibility_point, 0x638);
CHECK_OFFSET(s_firing_position_request, target_root_index, 0x648);
CHECK_OFFSET(s_firing_position_request, target_cluster_index, 0x660);
CHECK_OFFSET(s_firing_position_request, preferred_direction, 0x66c);
CHECK_OFFSET(s_firing_position_request, minimum_inspection_distance, 0x684);
CHECK_OFFSET(s_firing_position_request, preferred_inspection_distance, 0x688);
CHECK_OFFSET(s_firing_position_request, required_zone_index, 0x68e);
CHECK_OFFSET(s_firing_position_request, required_area_index, 0x690);
CHECK_OFFSET(s_firing_position_request, preferred_reference, 0x694);
CHECK_OFFSET(s_firing_position_request, flight_point_cache.point_count, 0x754);

inline void request_initialize(s_firing_position_request *request)
{
	memset(request, 0, sizeof(*request));
	request->allows_random_fallback = true;
	request->preferred_flags = 1;
	request->uses_flag_bonus = true;
}

short __stdcall firing_position_collect_candidates(long actor_index, s_firing_position_candidate_view *entries, long maximum_count, s_firing_position_request const *request);

/* Picks the firing position the actor should go to, or g_firing_position_none. */
s_reference actor_find_firing_position(long actor_index, s_firing_position_request const *request,
	s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *path_found);

#endif
