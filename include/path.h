/* Defines how an actor searches for a route through sectors (patches of navigable surface),
   saves links to avoid on a retry and turns the route into steps it can follow.
   A search without a goal lets the caller estimate distances to several targets.
   See path_estimate_distance in actor_shared_records.h.
   A search node records one way into a sector. Several nodes can lead into the same sector. */

#ifndef PATH_H
#define PATH_H

#include "base_definitions.h"
#include <string.h>
#include "real_math_types.h"
#include "path_point_positions.h"
#include "firing_position_approaches.h"

enum
{
	k_path_search_maximum_nodes = 1024,
	k_path_heap_root = 1,
	k_path_saved_link_count = 3,
	k_last_path_exclusion_mask = 32, /* Bit 5 is above all saved link bits and the avoidance bit, so this mask excludes nothing. */
	k_path_saved_link_size = 8
};

/* Jump surfaces with this bit skip the feasibility test between different coordinate frames. */
enum { k_skip_jump_feasibility_flag = 1 };

/* The climb types a character can use, bits of s_path_settings::marker_flags. */
#define k_climb_marker_0_flag 0x400
#define k_climb_marker_1_flag 0x800
#define k_climb_marker_2_flag 0x1000

/* actor_build_path_settings combines character, style and vehicle limits for one search. */
struct s_path_settings
{
	long flags; /* Each bit allows a surface type or a move over an obstacle. */
	long marker_flags; /* Movement markers the character can use. */
	long jump_type_mask; /* One bit per allowed jump height class. */
	bool skips_jump_mask_overlap_test; /* The trajectory test still uses jump_type_mask. */
	byte unknown0d;
	short max_ignore_priority;
	short max_smash_priority;
	short min_jump_priority;
	short max_jump_priority;
	byte unknown16[2];
	long transition_object_index; /* Object of a recent special move attempt, or NONE. */
};

/* The actor supplies its starting point and clearance radius in world units. A positive link_penalty
   adds to the cost of jumps, vertical moves, climbs and perch jumps. The optional distance limit
   checks unadjusted travel distance at sector entries only. */
struct s_path_source
{
	real radius;
	byte can_cross_broken_surfaces;
	byte unknown05[3];
	long object_index; /* Object the search starts from, or NONE. Obstacle collection skips it. */
	long ignored_object_index; /* A second object to skip when collecting obstacles, or NONE. */
	bool has_point; /* Set when the caller supplies an origin. */
	byte unknown11[3];
	s_path_node_position point;
	long start_sector_index; /* Sector containing point, or NONE for a flying actor. */
	union
	{
		byte repeller_settings[0x44 - 0x28];
		/* A positive weight raises costs for samples inside the repeller's radius. */
		struct
		{
			bool repeller_valid;
			byte unknown29[3];
			point3f repeller_point;
			long repeller_object_index;
			real repeller_radius;
			real repeller_weight;
		};
	};
	byte avoids_repeller;
	bool distance_limit_valid;
	byte unknown46[2];
	real distance_limit;
	real link_penalty;
};

/* The movement flags and clearance radius at the start of the character's movement settings. */
struct s_path_radius_block
{
	dword flags;
	real radius;
};
CHECK_OFFSET(s_path_radius_block, flags, 0);

// An ordinary crossing saves the edge index with type NONE. A special move saves
// the surface index and its type so the actor can reconstruct the transition.
struct s_path_link_target
{
	short type;
	short unknown02;
	long index;
};

CHECK_SIZE(s_path_link_target, k_path_saved_link_size);

/* The actor saves up to three links for retries. Bit i excludes link i. The bit after the links
   lets avoidance retry without destructible obstacles in the blocking group. */
#pragma pack(push, 2)
struct s_path_location
{
	short exclusion_mask;
	short entry_count;
	s_path_link_target saved_links[k_path_saved_link_count];
};
#pragma pack(pop)
CHECK_OFFSET(s_path_location, saved_links, 0x4);

/* Gives access to the heap_index of each search node. The array starts at the first node's heap_index,
   0x40 bytes into the node. Each entry spans 0x44 bytes, the size of a whole node, so the next entry
   starts at the next node's heap_index. */
struct s_path_node_heap_view
{
	short heap_index; /* NONE when the node is off the heap. */
	byte unknown02[0x42];
};

/* The heap ranks open nodes by cost so far plus estimated distance to the goal, if any.
   It multiplies the total by ten and truncates it to an integer. */
struct path_heap_entry
{
	short node;
	short cost;
};

/* Holds one sector search. The heap starts at entry 1. Once the search starts, heap_count
   names the next free entry, so an empty heap has heap_count 1.
   path.cpp reads the destination, closest point and full nodes through s_path_destination_view,
   s_path_closest_view and s_path_lookup_view. */
struct s_path_search_state
{
	s_path_source source;
	union
	{
		long avoidance_cache_address;
		/* the obstacles and searches kept between calls, or NULL (avoidance_build_path_steps) */
		struct s_avoidance_cache *cache;
	};
	byte destination_valid;
	byte destination_storage[0x6c - 0x55];
	real destination_radius;
	s_path_location location;
	struct s_pathfinding_data *pathfinding; /* Current structure's sector data, or NULL. */
	short closest_node_index; /* NONE until a candidate is found. */
	byte closest_storage[0xac - 0x92];
	bool forces_obstacle_avoidance;
	byte unknownad;
	short node_count;
	byte first_node_prefix[0xf0 - 0xb0];
	s_path_node_heap_view nodes[k_path_search_maximum_nodes - 1];
	/* The shifted view ends here. As in the original, nodes[1023].heap_index reaches this short. */
	short last_node_heap_index;
	short unknown110ae;
	short heap_count;
	path_heap_entry heap[k_path_search_maximum_nodes];
	byte heap_tail_and_hash[0x140b8 - 0x120b2];
	s_path_settings settings;
	s_flight_point_list flight_point_cache;
};
CHECK_OFFSET(s_path_search_state, flight_point_cache, 0x140d4);
CHECK_OFFSET(s_path_search_state, flight_point_cache.point_count, 0x14188);

struct s_path_result_view;

/* Clears the path source and sets its common traversal parameters. */
static inline void path_source_initialize(s_path_source *source, real radius,
	byte can_cross_broken_surfaces, long object_index, real link_penalty)
{
	memset(source, 0, sizeof(*source));
	source->radius = radius;
	source->can_cross_broken_surfaces = can_cross_broken_surfaces;
	source->object_index = object_index;
	source->ignored_object_index = NONE;
	source->link_penalty = link_penalty;
}

/* Reset the search. NULL location excludes no links and NULL settings allow ordinary edges only.
   Pass zero for no avoidance cache. */
void path_search_initialize(s_path_search_state *state, s_path_location const *location,
	s_path_settings const *settings, s_path_source const *source, long avoidance_cache_address);

/* Set the start point and the index of its sector. */
void __fastcall path_source_assign_origin(
	s_path_source *source, s_path_node_position const *point, long sector_index);

/* Sets a repeller, a point routes tend to avoid. The search multiplies each segment's length
   by a factor that falls from 1 + weight at the center to 1 at the radius before adding link penalties.
   avoids_repeller also makes the point an obstacle that an ordinary detour retry can ignore. */
void __fastcall path_source_set_repeller(
	s_path_source *source, point3f const *point, real radius, long object_index, real weight,
	bool avoids_repeller);

/* Returns true if this attempt excludes the saved link for the ordinary edge. */
bool __fastcall path_location_has_blocked_edge(long edge_index, s_path_location const *location);

/* Finds where the last straight stretch of the route to a target begins. Walks back along the route from
   the target's sector as long as the points share the target's binding and the horizontal line from the
   target to them is clear. is_path_start tells whether the walk came back to the route's start.
   Returns false and leaves both outputs untouched if the search found no way into the sector. */
bool __fastcall path_find_approach_point(
	s_path_search_state *state, s_path_node_position const *target_point, long sector_index, bool *is_path_start,
	s_path_node_position *approach_point_out);

/* Builds steps from a finished search and returns true for a usable route, even a partial one.
   With actor_index NONE, builds the route without an actor. */
bool __fastcall path_finalize_actor_route(
	long actor_index, s_path_search_state *state, s_path_result_view *result);

/* Sets the goal point, its sector (sector_index) and the radius for accepting a nearby point.
   If the search misses the goal sector, it accepts a fallback at or inside the radius.
   Only a positive radius lets a nearer entry replace the start as the fallback.
   path_finalize_actor_route requires the fallback to be strictly inside the radius. */
void __fastcall path_set_destination(
	s_path_search_state *state, s_path_node_position const *point, long sector_index, real radius);

/* Runs the search in buffer (an s_path_search_state). Returns true if the search starts without a goal
   or gets within the goal radius. Taking a goal sector node off the heap counts as zero distance.
   A search without a goal leaves costs for later queries.
   Failure changes the exclusion mask from 0 to 32, from 32 to 0 or otherwise by one. */
bool __fastcall path_search_run(byte *buffer);

#endif
