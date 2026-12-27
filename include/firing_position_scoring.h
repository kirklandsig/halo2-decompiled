/* Defines the records and rules for rating firing positions by travel, cover, visibility and
   the needs of the current search. Start with s_firing_position_candidate for one position
   and s_firing_position_search_context for the rules the search requests.
   firing_position_score_candidates scores the list before sorting.
   firing_position_finalize_candidate tests one position after sorting.
   The owner table also uses the hash and key comparison declared here. */

#ifndef FIRING_POSITION_SCORING_H
#define FIRING_POSITION_SCORING_H

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "actor_firing_position_request.h"

/* Scoring reads the part of s_firing_position_definition_view before the facing angles.
   It tests the low byte of the flags separately and reads the pair as a signed short. */
struct s_firing_position_source_record
{
	point3f position;
	short binding_index; /* Path node for the position, or NONE for world coordinates. */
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

/* The search measures paths to the candidate from both the actor and the target.
   Distances are in world units. Unmeasured path lengths and clearance start at FLT_MAX.
   For combat and inspection, cover scoring can move the world position to a peek point
   after the search has measured the paths. */
struct s_firing_position_geometry
{
	point3f position;
	real approach_length; /* Length of the route from the actor. */
	vector3f initial_travel_direction;
	real target_path_distance; /* Length of the route from the target. */
	/* Ground routes record the closest sampled distance to the point the route tries
	   to avoid (the target or hazard acting as a repeller), or zero without one.
	   Flight uses the distance from the target point to the straight approach segment. */
	real path_clearance;
	real target_distance_squared;
	/* Initial heading along the route from the target. Flight and searches that request
	   a direction without a target route use the straight bearing from the target.
	   When a target route is requested, flight measures only points within 20 units. */
	vector3f target_path_direction;
	vector3f direct_target_direction; /* Straight from the target to the position. */
};

/* The search and the scorer use two views of the same candidate. The search stores a path
   point pointer in s_firing_position_candidate_view. Scoring reads the first 0x18 bytes
   of the position definition through that pointer and treats is_in_search_area as a byte.
   The search tries valid, unflagged positions first. A flag disqualifies a position unless
   the request allows it. */
struct s_firing_position_candidate
{
	s_firing_position_source_record *definition;
	s_reference reference;
	/* 0 means clear. 1 means the center trace and a side trace disagree about whether
	   the view is clear. A blocked line shorter than one unit gives 4.
	   On longer lines, including lines exactly one unit long, a hit less than one unit
	   from the source gives 2. Otherwise retreat and cover give 3 for a hit less than
	   four units from the target. Other blocked lines and invisible clusters give 4. */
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
	bool is_perch;
	bool skips_landing; /* Set for scenario positions without the standing flag, including some perches. */
	/* Worth 4 points outside a vehicle. Preferred areas qualify. The single-position
	   suitability test gives this bonus to every scenario position. */
	bool has_on_foot_bonus;
	byte is_in_search_area;
	short cover_side; /* 0 none, 1 right, 2 left, 3 center */
	byte unknown5e[2];
	/* Both are relative to the supporting object, if any. */
	point3f cover_point;
	vector3f cover_normal;
};

/* The scoring rules read and update the actor's s_firing_position_request through this view.
   Each rule selects search types by bit. Types 0 to 3 are combat, retreat, cover and inspection.
   Type 4 seeks a position in the squad's area, 5 searches or follows a leader, 6 avoids a hazard,
   7 repositions the actor and 8 finds a position after a search. */
struct s_firing_position_search_context
{
	enum
	{
		k_maximum_firing_lines = 0x20
	};

	byte type; /* Low byte of the short in s_firing_position_request and s_firing_position_search. */
	byte unknown01[3];
	/* Retreat and repositioning use the same distance settings.
	   These share storage with the settings for seeking a lost target. */
	union
	{
		struct
		{
			bool checks_visited_areas;
			byte unknown05[3];
			/* A prop is an object the actor tracks. This reference identifies the prop
			   whose previously searched areas the scorer checks. NONE skips the check. */
			long search_prop_ref_index;
			byte last_detection_time[4]; /* Game ticks when looking for a lost target. */
			bool allows_visible_points;
			bool is_following_leader;
			byte unknown12[2];
			bool allows_flagged_positions;
			byte unknown15[3]; /* Starts with allows_random_fallback. */
			real travel_score_range; /* Default travel limit in world units. */
		};
		struct
		{
			byte unknown04_[4];
			/* The travel bonus rises from the minimum to twice that distance.
			   If travel_score_range extends farther, the bonus reaches 8 and fades to zero
			   at travel_score_range. Otherwise it drops to zero at twice the minimum. */
			real minimum_travel_distance;
			real minimum_target_distance;
			real preferred_target_distance;
			byte unknown14_[4];
		};
	};
	byte unknown1c[0x51 - 0x1c]; /* Travel limit, explicit point and repeller settings in the request. */
	bool checks_hazard_clearance;
	byte retreat_and_target_path_flags[2];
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
	/* With any spheres, a position outside them all earns 10 points. Inside, the bonus falls
	   toward zero at the center, using the smallest distance as a fraction of the sphere's radius. */
	long sphere_count;
	s_firing_position_exclusion_sphere spheres[k_maximum_firing_position_exclusion_spheres];
	/* Lines of fire from other actors in the group (type 0) and nonhostile players (type 1)
	   count toward firing_line_count. Type 2 marks a line to avoid. Search preparation adds none. */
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
	/* The search copies the weapon offset when it can use it to predict the aim origin. */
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
	byte target_points[0x24]; /* point, target_aim_origin and visibility_point in the request */
	bool allows_blocked_views;
	byte unknown645[3];
	long target_root_index;
	long target_sector_index;
	point3f target_path_point;
	short target_binding_index; /* Object node the target point is relative to, or NONE for world space. */
	byte unknown65e[2];
	short target_cluster_index;
	byte unknown662[2];
	/* The actor's reference to the target or threat chosen during search preparation.
	   An explicit target point gives NONE. */
	long prop_ref_index;
	bool has_preferred_direction;
	byte unknown669[3];
	vector3f preferred_direction;
	real character_minimum_range;
	/* When can_stop is true, the search stops if the best score so far is at least the next
	   candidate's score plus the most the final rules can still add. */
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
CHECK_OFFSET(s_firing_position_search_context, cover_markers, 0x64);
CHECK_OFFSET(s_firing_position_search_context, has_weapon_aim_offset, 0x5fc);
CHECK_OFFSET(s_firing_position_search_context, aim_offset, 0x600);
CHECK_OFFSET(s_firing_position_search_context, flight_origin, 0x60c);
CHECK_OFFSET(s_firing_position_search_context, target_root_index, 0x648);
CHECK_OFFSET(s_firing_position_search_context, target_sector_index, 0x64c);
CHECK_OFFSET(s_firing_position_search_context, target_path_point, 0x650);
CHECK_OFFSET(s_firing_position_search_context, target_binding_index, 0x65c);
CHECK_OFFSET(s_firing_position_search_context, target_cluster_index, 0x660);
CHECK_OFFSET(s_firing_position_search_context, prop_ref_index, 0x664);
CHECK_OFFSET(s_firing_position_search_context, area_type_mask, 0x69e);

/* Applies a final scoring rule and returns true if the candidate remains valid.
   With no candidate, true means the rule permits an early stop. The rule then adds
   its maximum possible bonus to remaining_score_bonus. False prevents an early stop. */
typedef bool (__stdcall *firing_position_evaluate_proc)(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);

/* One final rule. flags selects search types and a null proc ends the table. */
struct firing_position_post_evaluator
{
	short flags;
	firing_position_evaluate_proc proc;
};

extern s_firing_position_candidate *g_firing_position_candidate_table;
extern firing_position_post_evaluator g_firing_position_post_evaluator_table[];

/* Returns the bucket index for a firing position in the owner table.
   Four times the reference's low byte selects one of 0x400 buckets. */
long __stdcall firing_position_hash_owner_key(long key);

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

/* Rates the view to the target. In a type 5 search without a leader, looks from the actor to the
   candidate instead and counts approaches of at least 6 units as blocked without tracing. */
void __stdcall firing_position_classify_visibility(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *candidate);

#endif
