/* Defines the records and rules for rating firing positions by travel, cover, visibility and
   the needs of the current search. Start with s_firing_position_candidate for one position
   and s_firing_position_search_context for the rules the search requests.
   firing_position_score_candidates scores the list. firing_position_finalize_candidate
   tests one position at a time, in rank order except on fallback. Some of its rules score the
   view that firing_position_classify_visibility rates.
   The hash and key comparison declared here serve a second subject, g_firing_position_owners,
   the table of which actor claims which position. */

#ifndef FIRING_POSITION_SCORING_H
#define FIRING_POSITION_SCORING_H

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "actor_firing_position_request.h"
#include "aim_origin_modes.h"

/* One firing position as the level or a dynamic set defines it. This is the part of
   s_firing_position_definition_view before the facing angles. The flag constants are in
   firing_position_ownership.h. Scoring tests the low byte of the flags separately and reads
   the pair as a signed short. */
struct s_firing_position_source_record
{
	point3f position;
	short binding_index; /* Index into g_path_node_bindings for the object and node, or NONE for world coordinates. */
	union
	{
		struct
		{
			byte flags_low;
			byte usage_flags_high;
		};
		short usage_flags;
	};
	short area_index;
	short cluster_index;
	long sector_index;
};
CHECK_SIZE(s_firing_position_source_record, 0x18);
CHECK_OFFSET(s_firing_position_source_record, position, 0);
CHECK_OFFSET(s_firing_position_source_record, binding_index, 0xc);

/* Where a candidate stands, with its distances and directions from the actor and the target.
   Distances are in world units. Unmeasured path lengths and clearance start at FLT_MAX.
   Combat and inspection can move the position to a peek point, a spot just past a cover corner,
   without updating distances or directions. */
struct s_firing_position_geometry
{
	point3f position;
	real approach_length; /* Length of the route from the actor. */
	vector3f initial_travel_direction;
	real target_path_distance; /* Length of the route from the target. */
	/* Ground routes record the closest sampled distance to the target or hazard the route
	   tries to avoid, or zero without one. Each segment gives one sample.
	   Samples outside the radius of that target or hazard count only on the last segment.
	   Flight measures from the request's point to the straight approach segment, even without a target.
	   A segment 0.01 units long or shorter counts as its start point. */
	real path_clearance;
	real target_distance_squared;
	/* Initial heading from the target, zero until measured. Flight and searches
	   without a target route use the straight bearing. Flight measures a requested
	   target route only at distances under 20 units. */
	vector3f target_path_direction;
	vector3f direct_target_direction; /* Straight bearing from the target, zero until measured. */
};

/* One firing position under consideration, with its measurements, its score and its validity.
   The search and the scorer use two views of the same candidate. The search stores a path
   point pointer in s_firing_position_candidate_view. Scoring reads the first 0x18 bytes
   of the position definition through that pointer and treats is_in_search_area as a byte.
   The search tries valid, unflagged positions first. A flag disqualifies a position
   unless the request allows it. Ground fallback still requires a valid sector. */
struct s_firing_position_candidate
{
	s_firing_position_source_record *definition;
	s_reference reference;
	/* One of the _sight constants in ai_visibility_probes.h. _sight_clear initially or
	   for a clear view, _sight_partial if center and side traces disagree.
	   On blocked lines at least one unit long, a hit less than one unit from
	   the source gives _sight_blocked_near_source. Otherwise retreat and cover give
	   _sight_blocked_near_target for a hit less than four units from the target on
	   such a line. Other blockages give _sight_blocked, including lost-target
	   approaches of at least 6 units. */
	short visibility_rating;
	byte unknown0a[2];
	union
	{
		s_firing_position_geometry geometry;
		struct
		{
			point3f position;
			real approach_length;
			vector3f initial_travel_direction;
			real target_path_distance;
			real path_clearance;
			real target_distance_squared;
			vector3f target_path_direction;
			vector3f direct_target_direction;
		};
	};
	bool is_valid;
	bool is_flagged;
	byte unknown4e[2];
	real score_before_finalization;
	real score;
	/* Scenario positions with k_firing_position_perch_flag set this unless the search reuses
	   a claim. A perch is a place where an actor takes _unit_pose_perch. */
	bool is_perch;
	bool skips_landing; /* Scenario positions without the standing flag set this bit unless the search reuses a claim. */
	/* Worth 4 points on foot in preferred areas. The suitability test marks
	   every scenario position. */
	bool has_on_foot_bonus;
	byte is_in_search_area;
	short cover_side; /* e_cover_side */
	byte unknown5e[2];
	/* Both use the bound node's path coordinates, or world coordinates if unbound.
	   For a scenario position the normal points toward the target's side of the cover.
	   For a dynamic one it is the marker's up axis, which points away from the target.
	   A dynamic marker can set cover_side before either field is written. */
	point3f cover_point;
	vector3f cover_normal;
};

/* The scoring rules read and update the actor's s_firing_position_request through this view.
   type is an e_firing_position_search_type (actor_firing_position_request.h). In order, the searches are for combat,
   retreat, cover, inspection, a place in the squad's area, a lost target or a leader to follow,
   safety from a hazard, repositioning and the move after a search. Each rule selects the types it serves by bit. */
struct s_firing_position_search_context
{
	enum
	{
		k_maximum_firing_lines = 0x20
	};

	/* Rule tables use the low byte. Cover and visibility test the whole short. */
	union
	{
		short full_type;
		struct
		{
			byte type;
			byte type_high;
		};
	};
	byte unknown02[2];
	bool checks_visited_areas;
	byte unknown05[3];

	/* Retreat and repositioning use the same distance settings.
	   These share storage with the settings for seeking a lost target. */
	union
	{
		struct
		{
			/* A prop is an object the actor tracks. This reference identifies the prop
			   whose previously searched areas the scorer checks. NONE skips the check. */
			long search_prop_ref_index;
			long last_detection_time; /* Game ticks when looking for a lost target. */
			bool allows_visible_points;
			bool is_following_leader;
			byte unknown12[2];
		};
		struct
		{
			/* The travel bonus rises from the minimum to twice that distance.
			   If travel_score_range extends farther, the bonus reaches 8 and fades to zero
			   at travel_score_range. Otherwise it drops to zero at twice the minimum. */
			real minimum_travel_distance;
			real minimum_target_distance;
			real preferred_target_distance;
		};
	};
	bool allows_flagged_positions;
	bool allows_random_fallback; /* Tries one random position when none is in range. */
	byte unknown16[2];
	real travel_score_range; /* Default travel limit in world units. */
	real maximum_distance; /* Zero selects travel_score_range during search preparation. */

	/* An explicit point can replace the target or threat. Its location gives the
	   path point and sector (a patch of walkable ground) for route searches. */
	bool has_explicit_point;
	byte unknown21[3];
	point3f explicit_point;
	s_location_view explicit_location;
	short explicit_cluster_index; /* Region of the level used for visibility. */

	/* A repeller makes routes near its center more costly. The target takes
	   precedence over a nearby hazard when both could serve as repellers. */
	bool uses_target_repeller;
	byte unknown47;
	real repeller_weight;
	real repeller_radius;
	bool allows_traversing_repeller;
	bool checks_hazard_clearance;
	bool unused_search_flag; /* A retreat copies its own unused_search_flag here, always false. Nothing reads it. */
	bool needs_target_path;
	bool needs_target_path_direction;
	bool needs_direct_target_direction;
	bool uses_flight_paths;
	byte requires_perch;
	bool can_fly_without_landing;
	byte allows_perches;
	bool checks_perch_flight;
	bool prefers_forward_positions;
	bool requires_forward_approach;
	byte unknown5d[3];
	real forward_score_weight;
	s_object_marker *cover_markers; /* Dynamic positions select a marker by reference.entry_index. */
	byte unknown68[0x70 - 0x68];
	/* The search keeps away from these spheres. With at least one sphere, a position earns
	   10 points times its smallest distance-to-radius ratio, capped at one. Only positive
	   radii enter the calculation. If none is positive, the position earns all 10 points. */
	long sphere_count;
	s_firing_position_exclusion_sphere spheres[k_maximum_firing_position_exclusion_spheres];
	/* Lines of fire from other actors in the group (_search_line_ally) and nonhostile players
	   (_search_line_player) count toward firing_line_count. _search_line_clearance marks a line
	   to avoid. Search preparation adds none of that type. e_search_line_type in
	   firing_position_selection.h defines the types. */
	short line_count;
	short firing_line_count;
	short clearance_line_count;
	byte unknown27a[2];
	struct
	{
		short type;
		byte unknown02[2];
		point3f point;
		vector3f direction;
	} lines[k_maximum_firing_lines];
	/* The search copies the weapon offset to predict the aim origin if its squared length exceeds 0.0001. Retreat
	   and cover start crouched. */
	union
	{
		byte weapon_aim_offset[0x60c - 0x5fc];
		struct
		{
			byte has_weapon_aim_offset;
			byte unknown5fd[3];
			vector3f aim_offset;
		};
	};
	byte flight_origin[0x618 - 0x60c]; /* World position (point3f) of the unit or its vehicle. */
	bool has_point;
	byte unknown619[3];
	real target_distance;
	point3f point; /* Target position used for distance and route estimates. */
	point3f target_aim_origin; /* Sets the horizontal bearing for the predicted weapon offset. */
	point3f visibility_point; /* A cover test can use the last sighting of an unseen unit. */
	bool allows_blocked_views;
	byte unknown645[3];
	long target_root_index;
	long target_sector_index;
	point3f target_path_point;
	short target_binding_index; /* Binding table index for the target path point, or NONE for world coordinates. */
	byte unknown65e[2];
	short target_cluster_index;
	byte unknown662[2];
	/* Target or threat reference, NONE for an explicit point. Unchanged without a point. */
	long prop_ref_index;
	bool has_preferred_direction;
	byte unknown669[3];
	vector3f preferred_direction;
	real character_minimum_range;
	/* When true, the search stops if the next candidate cannot beat the best score even with all remaining bonuses.
	   The best score starts at zero. */
	bool can_stop;
	byte unknown67d[3];
	real remaining_score_bonus;
	long minimum_inspection_distance;
	long preferred_inspection_distance;
	bool restricts_to_area;
	byte unknown68d;
	short required_zone_index;
	short required_area_index;
	bool has_preferred_position;
	byte unknown693;
	long preferred_reference;
	bool uses_flag_bonus;
	byte unknown699;
	short preferred_flags; /* The bonus requires every usage flag to be in this mask. No flags also qualifies. */
	bool restricts_default_areas;
	byte unknown69d;
	short area_type_mask;
	long flight_point_cache; /* First four bytes of the request's s_flight_point_list.
	   Pass this field's address for the list only when the context occupies
	   a full s_firing_position_request. The rest of the list extends past this field. */
};
CHECK_OFFSET(s_firing_position_search_context, full_type, 0);
CHECK_OFFSET(s_firing_position_search_context, type, 0);
CHECK_OFFSET(s_firing_position_search_context, type_high, 1);
CHECK_OFFSET(s_firing_position_search_context, checks_visited_areas, 4);
CHECK_OFFSET(s_firing_position_search_context, search_prop_ref_index, 8);
CHECK_OFFSET(s_firing_position_search_context, minimum_travel_distance, 8);
CHECK_OFFSET(s_firing_position_search_context, last_detection_time, 0xc);
CHECK_OFFSET(s_firing_position_search_context, is_following_leader, 0x11);
CHECK_OFFSET(s_firing_position_search_context, allows_flagged_positions, 0x14);
CHECK_OFFSET(s_firing_position_search_context, allows_random_fallback, 0x15);
CHECK_OFFSET(s_firing_position_search_context, travel_score_range, 0x18);
CHECK_OFFSET(s_firing_position_search_context, maximum_distance, 0x1c);
CHECK_OFFSET(s_firing_position_search_context, has_explicit_point, 0x20);
CHECK_OFFSET(s_firing_position_search_context, explicit_point, 0x24);
CHECK_OFFSET(s_firing_position_search_context, explicit_location, 0x30);
CHECK_OFFSET(s_firing_position_search_context, explicit_cluster_index, 0x44);
CHECK_OFFSET(s_firing_position_search_context, uses_target_repeller, 0x46);
CHECK_OFFSET(s_firing_position_search_context, repeller_weight, 0x48);
CHECK_OFFSET(s_firing_position_search_context, repeller_radius, 0x4c);
CHECK_OFFSET(s_firing_position_search_context, allows_traversing_repeller, 0x50);
CHECK_OFFSET(s_firing_position_search_context, checks_hazard_clearance, 0x51);
CHECK_OFFSET(s_firing_position_search_context, needs_target_path, 0x53);
CHECK_OFFSET(s_firing_position_search_context, cover_markers, 0x64);
CHECK_OFFSET(s_firing_position_search_context, has_weapon_aim_offset, 0x5fc);
CHECK_OFFSET(s_firing_position_search_context, aim_offset, 0x600);
CHECK_OFFSET(s_firing_position_search_context, flight_origin, 0x60c);
CHECK_OFFSET(s_firing_position_search_context, point, 0x620);
CHECK_OFFSET(s_firing_position_search_context, target_aim_origin, 0x62c);
CHECK_OFFSET(s_firing_position_search_context, visibility_point, 0x638);
CHECK_OFFSET(s_firing_position_search_context, target_root_index, 0x648);
CHECK_OFFSET(s_firing_position_search_context, target_sector_index, 0x64c);
CHECK_OFFSET(s_firing_position_search_context, target_path_point, 0x650);
CHECK_OFFSET(s_firing_position_search_context, target_binding_index, 0x65c);
CHECK_OFFSET(s_firing_position_search_context, target_cluster_index, 0x660);
CHECK_OFFSET(s_firing_position_search_context, prop_ref_index, 0x664);
CHECK_OFFSET(s_firing_position_search_context, area_type_mask, 0x69e);
CHECK_OFFSET(s_firing_position_search_context, flight_point_cache, 0x6a0);

/* Applies a final scoring rule and returns true if the candidate remains valid.
   With no candidate, true means the rule permits an early stop. The rule then adds
   its maximum possible bonus to remaining_score_bonus. False prevents an early stop. */
typedef bool (__stdcall *firing_position_evaluate_proc)(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);

/* One final rule. Each bit of flags selects the search type of that number. A null proc ends the table. */
struct firing_position_post_evaluator
{
	short flags;
	firing_position_evaluate_proc proc;
};

/* The candidates being ranked. firing_position_is_ranked_lower compares two of them by index. */
extern s_firing_position_candidate *g_firing_position_candidate_table;
/* The final rules, which firing_position_finalize_candidate applies in order. */
extern firing_position_post_evaluator g_firing_position_post_evaluator_table[];

/* Returns the bucket index for a firing position in the owner table.
   Four times the reference's low byte selects one of 0x400 buckets. */
long __stdcall firing_position_hash_owner_key(long key);

/* Tests whether both owner table keys name the same position. */
bool __stdcall firing_position_is_same_key(long first_key, long second_key);

/* Applies the first table of rules to the candidate array. */
void __fastcall firing_position_score_candidates(
	long actor_index, short candidate_count, s_firing_position_search_context *context,
	s_firing_position_candidate *positions);

/* Applies the second table to one candidate and returns true if every applicable rule accepts it.
   Returns false at the first rejection. */
bool __fastcall firing_position_finalize_candidate(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);

/* Returns true when the first ranks below the second. Validity comes first, then no flag, then score.
   Both indices refer to g_firing_position_candidate_table. */
bool __stdcall firing_position_is_ranked_lower(long first_index, long second_index, void *unused);

/* Rates the view to the target. In a search of type _firing_position_search_target_or_leader
   without a leader, looks from the actor to the
   candidate instead and counts approaches of at least 6 units as blocked without tracing. */
void __stdcall firing_position_classify_visibility(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *candidate);

#endif
