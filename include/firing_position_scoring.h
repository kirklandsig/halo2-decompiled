/* What the search for a firing position works on: the candidates with their measurements and scores, and the
   search itself with its rules and limits. */

#ifndef FIRING_POSITION_SCORING_H
#define FIRING_POSITION_SCORING_H

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* A firing position, which starts with its point. s_firing_position_definition_view explains the flags. */
struct s_firing_position_source_record
{
	point3f position;
	short output_index;
	union
	{
		struct
		{
			byte flags;
			byte unknown0f;
		};
		short usage_flags;
	};
	short area_index;
	short cluster_index;
	long sector_index;
};
CHECK_OFFSET(s_firing_position_source_record, position, 0);
CHECK_OFFSET(s_firing_position_source_record, output_index, 0xc);

/* The candidate stores these measurements after its visibility rating. */
struct s_firing_position_geometry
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

/* A firing position that a search considers (0x78 bytes).
   For target visibility, rating 0 means clear and 1 means partial. On a blocked line at least 1 unit long,
   a hit less than 1 unit from the source gives 2. Otherwise a hit less than 4 units from the target
   gives 3 in retreat and cover tests. Other blocked lines and invisible clusters give 4.
   When the actor is searching in type 5 without following a leader, it rates the view from the actor
   to the candidate instead.
   approach_length is the length of the actor's way there, target_path_distance that of the way from the
   target, and path_clearance how near the actor's way comes to the target or to what it has to avoid. All
   are the largest real until they are measured.
   target_path_direction is the direction in which the way from the target starts, direct_target_direction
   that of the straight line from the target.
   A candidate that breaks a rule is flagged. Unless the search allows it, this invalidates the candidate.
   Among valid candidates, the search tests unflagged ones first.
   cover_side is 0 for no cover, else the side of the corner. cover_point and cover_normal are relative to the
   object that the position is on, if any. */
struct s_firing_position_candidate
{
	s_firing_position_source_record *definition;
	s_reference reference;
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
	bool skips_landing;
	bool has_on_foot_bonus;
	byte is_in_search_area;
	short cover_side;
	byte unknown5e[2];
	point3f cover_point;
	vector3f cover_normal;
};

/* A firing position search uses the same bytes as s_firing_position_request.
   The scoring rules use one bit per search type. Types 0 to 3 are combat, retreat, cover and inspection.
   Type 4 seeks a position in the squad's area, 5 searches or follows a leader, 6 avoids a hazard,
   7 repositions the actor and 8 finds a position after a search.
   minimum_travel_distance and travel_score_range set the minimum and upper distances for travel scoring. The actual travel limit
   defaults to travel_score_range. minimum_target_distance and preferred_target_distance set the minimum and preferred distances to the target.
   These fields share storage with the search settings.
   spheres are places to keep away from.
   firing_line_count counts lines of fire from other actors in the group (type 0) and nonhostile players
   (type 1). Type 2 is a line to stay away from, but firing_position_search_prepare never adds one.
   When can_stop is true, remaining_score_bonus bounds what the final rules can add. The search stops
   when the next candidate cannot beat the best score even with that bonus. */
struct s_firing_position_search_context
{
	byte type;
	byte unknown01[3];
	union
	{
		struct
		{
			bool checks_visited_areas;
			byte unknown05[3];
			long search_prop_ref_index;
			byte unknown0c[4];
			bool allows_visible_points;
			bool is_following_leader;
			byte unknown12[2];
			bool allows_flagged_positions;
			byte unknown15[3];
			real travel_score_range;
		};
		struct
		{
			byte unknown04_[4];
			real minimum_travel_distance;
			real minimum_target_distance;
			real preferred_target_distance;
			byte unknown14_[4];
		};
	};
	byte unknown1c[0x51 - 0x1c];
	bool checks_hazard_clearance;
	byte unknown52[2];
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
	void *cover_markers;
	byte unknown68[0x70 - 0x68];
	long sphere_count;
	struct
	{
		real radius;
		point3f center;
	} spheres[0x20];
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
	} lines[0x20];
	// firing_position_search_prepare writes the first byte and copies the offset from the weapon.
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
	byte flight_origin[0x618 - 0x60c];
	bool has_point;
	byte unknown619[3];
	real target_distance;
	byte unknown620[0x24];
	bool allows_blocked_views;
	byte unknown645[0x65c - 0x645];
	short target_output_index;
	byte unknown65e[0x668 - 0x65e];
	bool has_preferred_direction;
	byte unknown669[3];
	vector3f preferred_direction;
	real character_minimum_range;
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
	short preferred_flags;
	byte unknown69c[0x6a0 - 0x69c];
	long flight_point_cache;
};
CHECK_OFFSET(s_firing_position_search_context, has_weapon_aim_offset, 0x5fc);
CHECK_OFFSET(s_firing_position_search_context, aim_offset, 0x600);
CHECK_OFFSET(s_firing_position_search_context, flight_origin, 0x60c);

/* With a candidate, a rule returns whether it remains valid. Without one, the rule adds
   its maximum bonus to remaining_score_bonus or returns false to prevent an early stop. */
typedef bool (__stdcall *firing_position_evaluate_proc)(long, s_firing_position_search_context *, s_firing_position_candidate *);

struct firing_position_post_evaluator
{
	short flags;
	firing_position_evaluate_proc proc;
};

/* Hashes a reference for g_firing_position_owners: four times its low byte, which fits the 0x400 buckets. */
long __stdcall firing_position_hash_owner_key(long key);

bool __stdcall firing_position_is_same_key(long first_key, long second_key);

/* Applies the first table of rules to the candidate array. */
void __fastcall firing_position_score_candidates(
	long actor_index, short candidate_count, s_firing_position_search_context *context, s_firing_position_candidate *positions);

/* Applies the second table to one candidate until a rule rejects it. */
bool __fastcall firing_position_finalize_candidate(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);

/* Valid candidates come first, then unflagged ones, then higher scores.
   Both indices refer to g_firing_position_candidate_table. */
bool __stdcall firing_position_is_ranked_lower(long first_index, long second_index, void *unused);

/* Rates the view from the candidate to the target. */
void __stdcall firing_position_classify_visibility(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *candidate);

extern s_firing_position_candidate *g_firing_position_candidate_table;
extern firing_position_post_evaluator g_firing_position_post_evaluator_table[];

#endif
