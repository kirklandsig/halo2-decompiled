/* An actor looks for a firing position that suits its orders, target and route. The search collects
   candidates, checks how to reach them and scores the places it finds. */

#ifndef ACTOR_FIRING_POSITION_REQUEST_H
#define ACTOR_FIRING_POSITION_REQUEST_H

#include <string.h>
#include "actor_datum.h"
#include "firing_position_approaches.h"

/* What a search looks for (s_firing_position_request::type). It selects the scoring rules.
   A lost target and a squad leader use the same search. The scoring context's
   is_following_leader flag selects the rules for staying near the leader. */
enum e_firing_position_search_type
{
	_firing_position_search_combat = 0,
	_firing_position_search_retreat = 1,
	_firing_position_search_cover = 2,
	_firing_position_search_inspection = 3,
	_firing_position_search_squad_area = 4,
	_firing_position_search_target_or_leader = 5,
	_firing_position_search_avoid_hazard = 6,
	_firing_position_search_reposition = 7,
	_firing_position_search_after_search = 8
};

/* The usage flags that a position can have and still earn the bonus after a target search (preferred_flags). */
enum { k_after_search_preferred_flags = 1 };
enum { k_maximum_firing_position_candidates = 0x200 };

struct s_object_marker;

enum { k_maximum_firing_position_exclusion_spheres = 32 };

/* The firing position search penalizes candidates inside these spheres. */
struct s_firing_position_exclusion_sphere
{
	real radius;
	point3f center;
};

/* One entry in the search's list. is_flagged marks a broken search rule. Unless allows_flagged_positions
   is set, scoring rejects the candidate. skips_landing lets a flyer that can stay aloft skip the ground
   route. has_on_foot_bonus gives actors on foot extra points.
   The search starts with a path point and sets is_in_search_area as a bool. The scorer reads the same
   bytes as s_firing_position_candidate in firing_position_scoring.h, with the position definition,
   grouped geometry and is_in_search_area as a byte. */
struct s_firing_position_candidate_view
{
	union
	{
		byte location[sizeof(s_path_node_position *) + sizeof(s_reference)];
		struct
		{
			s_path_node_position *path_position;
			s_reference reference;
		};
	};
	short visibility_rating; /* Clear, partial or blocked as in ai_visibility_probes.h. */
	byte unknown0a[2];
	point3f position; /* Starts at the path point in world space. Cover scoring can move it to the peek point. */
	real approach_length;
	vector3f initial_travel_direction;
	real target_path_distance;
	real path_clearance;
	real target_distance_squared;
	/* Both directions start at zero. When requested, the first follows the start
	   of the route from the target or points straight toward the candidate without
	   a route search. The second, when requested, points straight toward the candidate. */
	vector3f target_path_direction;
	vector3f direct_target_direction;
	bool is_valid;
	bool is_flagged;
	byte unknown4e[2];
	real score_before_finalization;
	real score;
	bool is_perch;
	bool skips_landing;
	bool has_on_foot_bonus;
	bool is_in_search_area;
	short cover_side; /* e_cover_side */
	byte unknown5e[2];
	point3f cover_point;
	vector3f cover_normal;
};
CHECK_SIZE(s_firing_position_candidate_view, 0x78);
CHECK_OFFSET(s_firing_position_candidate_view, reference, 4);
CHECK_OFFSET(s_firing_position_candidate_view, visibility_rating, 8);
CHECK_OFFSET(s_firing_position_candidate_view, is_perch, 0x58);
CHECK_OFFSET(s_firing_position_candidate_view, skips_landing, 0x59);
CHECK_OFFSET(s_firing_position_candidate_view, has_on_foot_bonus, 0x5a);
CHECK_OFFSET(s_firing_position_candidate_view, cover_side, 0x5c);
CHECK_OFFSET(s_firing_position_candidate_view, cover_point, 0x60);
CHECK_OFFSET(s_firing_position_candidate_view, cover_normal, 0x6c);

/* Holds the rules and the working data of one search for a firing position. The behavior sets the rules
   here or through s_firing_position_search (actor_shared_records.h), a view of the same bytes.
   Preparation adds the target and route data in place. Scoring uses a third view of these bytes,
   s_firing_position_search_context (firing_position_scoring.h), which sees the low byte of type.
   Cover scoring tests the full short for combat or inspection. */
struct s_firing_position_request
{
	short type; /* e_firing_position_search_type */
	byte unknown002[2];
	bool checks_visited_areas;
	byte unknown005[3];

	/* Searching for a lost target shares these bytes with the distance bonuses for retreat
	   and repositioning. The minimum distances are where the bonuses start, in world units. */
	union
	{
		real minimum_travel_distance;
		long search_prop_ref_index;
	};
	union
	{
		real minimum_target_distance;
		long last_detection_time; /* Game tick of the last detection. */
	};
	union
	{
		real preferred_target_distance;
		bool allows_visible_points;
	};
	byte allows_flagged_positions; /* Consider positions that break a rule after the unflagged ones. */
	bool allows_random_fallback;
	byte unknown016[0x18 - 0x16];
	union
	{
		/* The 64-bit member keeps requests 8-byte aligned on the stack, to match the original's code. */
		__int64 distance_limits_storage;
		struct
		{
			byte travel_score_range_bytes[sizeof(real)];
			real maximum_distance; /* Zero selects the travel limit for walking, flying or driving. */
		};
	};

	/* An explicit point replaces the target or threat. Squad area searches ignore both. */
	union
	{
		bool has_explicit_point;
		byte explicit_point_flag;
	};
	byte unknown021[3];
	point3f explicit_point;
	s_location_view explicit_location;
	short explicit_cluster_index;

	/* A repeller raises the cost of a route near its center. The target can serve as the repeller
	   in place of a nearby hazard. Unless allows_traversing_repeller is set, the route also
	   treats the repeller as an obstacle to steer around. */
	bool uses_target_repeller;
	byte unknown047;
	real repeller_weight;
	real repeller_radius;
	bool allows_traversing_repeller;
	bool checks_hazard_clearance;
	bool unused_search_flag; /* A retreat copies its own unused_search_flag here, always false. Nothing reads it. */
	bool needs_target_path;
	bool needs_target_path_direction;
	bool needs_direct_target_direction;
	bool uses_flight_paths;
	bool requires_perch;
	bool can_fly_without_landing;
	byte allows_perches;
	bool checks_perch_flight;
	bool prefers_forward_positions;
	byte forward_approach_flags[0x60 - 0x5c]; /* First byte requires a forward approach. */
	real forward_score_weight;
	s_object_marker *cover_markers; /* Null when no object offers cover. */
	byte scoring_context[0x618 - 0x68]; /* Includes exclusion spheres, firing lines and flight origin. */

	/* Target chosen during preparation. Its path point can move with an object. */
	bool has_point;
	byte target_distance_data[0x620 - 0x619];
	point3f point;
	point3f target_aim_origin;
	point3f visibility_point; /* A cover search can test the last sighting of an unseen unit here. */
	byte visibility_flags[0x648 - 0x644]; /* First byte allows blocked views. */
	long target_root_index; /* NONE for an explicit point. */
	long target_sector_index; /* Target sector, or NONE if the ground route is unknown. */
	byte target_path_point[sizeof(s_path_node_position)];
	short target_cluster_index;
	byte unknown662[2];
	long prop_ref_index; /* NONE for an explicit point. */

	bool has_preferred_direction;
	byte unknown669[3];
	vector3f preferred_direction;
	/* s_firing_position_search_context uses these bytes for character_minimum_range,
	   can_stop and remaining_score_bonus, which bounds how much the score can still rise. */
	byte score_limits[0x684 - 0x678];
	long minimum_inspection_distance;
	long preferred_inspection_distance;

	/* Area restrictions and bonuses for a particular position or its usage flags. */
	byte restricts_to_area;
	byte unknown68d;
	short required_zone_index;
	short required_area_index;
	bool has_preferred_position;
	byte unknown693;
	s_reference preferred_reference;
	bool uses_flag_bonus;
	byte unknown699;
	short preferred_flags; /* The bonus applies if all the position's usage flags are in this mask. */
	bool restricts_default_areas; /* Skip default areas only if the order lists a preferred area. */
	byte unknown69d;
	short area_type_mask; /* Bit n includes squad areas of type n. */

	/* The flight planner reuses points gathered from the search areas. */
	s_flight_point_list flight_point_cache;
	byte unknown756[0x758 - 0x756];
};
CHECK_SIZE(s_firing_position_request, 0x758);
CHECK_OFFSET(s_firing_position_request, search_prop_ref_index, 8);
CHECK_OFFSET(s_firing_position_request, last_detection_time, 0xc);
CHECK_OFFSET(s_firing_position_request, allows_visible_points, 0x10);
CHECK_OFFSET(s_firing_position_request, maximum_distance, 0x1c);
CHECK_OFFSET(s_firing_position_request, explicit_point, 0x24);
CHECK_OFFSET(s_firing_position_request, unused_search_flag, 0x52);
CHECK_OFFSET(s_firing_position_request, explicit_location, 0x30);
CHECK_OFFSET(s_firing_position_request, explicit_location.sector_index, 0x40);
CHECK_OFFSET(s_firing_position_request, explicit_cluster_index, 0x44);
CHECK_OFFSET(s_firing_position_request, forward_score_weight, 0x60);
CHECK_OFFSET(s_firing_position_request, cover_markers, 0x64);
CHECK_OFFSET(s_firing_position_request, visibility_point, 0x638);
CHECK_OFFSET(s_firing_position_request, target_root_index, 0x648);
CHECK_OFFSET(s_firing_position_request, target_sector_index, 0x64c);
CHECK_OFFSET(s_firing_position_request, target_path_point, 0x650);
CHECK_OFFSET(s_firing_position_request, target_cluster_index, 0x660);
CHECK_OFFSET(s_firing_position_request, preferred_direction, 0x66c);
CHECK_OFFSET(s_firing_position_request, minimum_inspection_distance, 0x684);
CHECK_OFFSET(s_firing_position_request, preferred_inspection_distance, 0x688);
CHECK_OFFSET(s_firing_position_request, required_zone_index, 0x68e);
CHECK_OFFSET(s_firing_position_request, required_area_index, 0x690);
CHECK_OFFSET(s_firing_position_request, preferred_reference, 0x694);
CHECK_OFFSET(s_firing_position_request, restricts_default_areas, 0x69c);
CHECK_OFFSET(s_firing_position_request, area_type_mask, 0x69e);
CHECK_OFFSET(s_firing_position_request, flight_point_cache.point_count, 0x754);

/* Starts the request for the move that follows a target search, with a bonus for matching usage flags and a
   random fallback if nothing is in range. Only actor_behavior_after_search_move calls this. It sets type
   afterward. */
inline void after_search_request_initialize(s_firing_position_request *request)
{
	memset(request, 0, sizeof(*request));
	request->allows_random_fallback = true;
	request->preferred_flags = k_after_search_preferred_flags;
	request->uses_flag_bonus = true;
}

/* Returns the number of eligible positions written, up to maximum_count. Squad areas come first.
   A squad-area search can omit dynamic points when the squad has a target and its areas yielded positions.
   A null request skips the search-specific filters. A supplied request can gain flight points and an area mask. */
short __stdcall firing_position_collect_candidates(
	long actor_index, s_firing_position_candidate_view *entries, long maximum_count,
	s_firing_position_request *request);

/* Finds the best firing position for the actor and returns its reference or g_firing_position_none.
   The search fills in the target and movement limits in the request.
   On success the optional reports give the candidate and any other claimant, or NONE.
   Supply space for an s_path_search_state in scratch and a valid pointer for path_found.
   The search sets path_found to tell whether the next move can reuse the data in scratch,
   even if no position wins. Swarms leave all outputs untouched. */
s_reference actor_find_firing_position(long actor_index, s_firing_position_request *request,
	s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *path_found);

#endif
