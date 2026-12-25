/* The path search of the AI (src/path.cpp, src/path_search_heap.cpp) and what an actor asks it with:
   settings, from actor_build_path_settings, and a source, from actor_initialize_path_source. */

#ifndef PATH_H
#define PATH_H

#include "base_definitions.h"
#include <string.h>
#include "real_math_types.h"

/* what an actor may cross, jump over, smash or ignore on its way (0x1c bytes) */
struct s_path_settings
{
	long flags;
	long marker_flags;
	long jump_type_mask;
	bool ignores_jump_mask;
	byte unknown0d;
	short max_ignore_priority;
	short max_smash_priority;
	short min_jump_priority;
	short max_jump_priority;
	byte unknown16[2];
	long transition_object_index;
};

/* a point and the cluster it lies in (0x10 bytes) */
struct s_path_point
{
	point3f point;
	short cluster_index;
	short unknown0e;
};

/* The path source occupies 0x50 bytes. A positive link_penalty adds to the cost of links of types
   1, 2, 5 and 6. When distance_limit_valid is set, distance_limit caps the distance traveled to each
   new node before any cost adjustments. */
struct s_path_source
{
	real radius;
	byte can_cross_broken_surfaces;
	byte unknown05[3];
	long object_index;
	long ignored_object_index;
	bool has_point;
	byte unknown11[3];
	s_path_point point;
	long start_node_index;
	union
	{
		byte attractor_settings[0x44 - 0x28];
		/* a point that changes the cost of paths near it (path_source_configure_influence); unknown40 is its
		   weight */
		struct
		{
			bool attractor_valid;
			byte unknown29[3];
			point3f attractor_point;
			long attractor_object_index;
			real attractor_radius;
			real unknown40;
		};
	};
	byte avoids_attractor;
	bool distance_limit_valid;
	byte unknown46[2];
	real distance_limit;
	real link_penalty;
};

/* the part of a character's movement settings that holds the radius of its path source */
struct s_path_radius_block
{
	byte unknown00[4];
	real radius;
};

/* clears a path source and sets what every source has; unknown04 becomes can_cross_broken_surfaces and
   unknown4c link_penalty */
static inline void path_source_initialize(s_path_source *source, real radius, byte unknown04, long object_index, real unknown4c)
{
	memset(source, 0, sizeof(*source));
	source->radius = radius;
	source->can_cross_broken_surfaces = unknown04;
	source->object_index = object_index;
	source->ignored_object_index = NONE;
	source->link_penalty = unknown4c;
}

/* Links that a search must not use (0x1c bytes): up to three entries of 8 bytes in unknown04. Entry i counts
   only while bit i of exclusion_mask is set. */
struct s_path_location
{
	short exclusion_mask;
	short entry_count;
	byte unknown04[0x18];
};

/* A node of the search, seen from its place in the heap on. The whole node (0x44 bytes) starts 0x40 bytes
   earlier. */
struct s_path_node_heap_view
{
	short heap_index;
	byte unknown02[0x42];
};

/* The heap ranks open nodes by cost so far plus estimated distance to the goal, multiplied by ten
   and truncated to an integer. */
struct path_heap_entry
{
	short node;
	short cost;
};

/* all the memory of one search (0x1418c bytes); the heap starts at entry 1 */
struct s_path_search_state
{
	s_path_source source;
	union
	{
		long flags;
		/* the obstacles and searches kept between calls, or NULL (avoidance_build_path_steps) */
		struct s_avoidance_cache *cache;
	};
	byte destination_valid;
	byte unknown55[0x70 - 0x55];
	s_path_location location;
	void *pathfinding;
	short closest_node_index;
	byte unknown92[0xac - 0x92];
	bool forces_obstacle_avoidance;
	byte unknownad;
	short node_count;
	byte unknownb0[0xf0 - 0xb0];
	s_path_node_heap_view nodes[1023];
	byte unknown_pad[4];
	short heap_count;
	path_heap_entry heap[1024];
	byte unknown120b2[0x140b8 - 0x120b2];
	s_path_settings settings;
	byte flight_points[0x14188 - 0x140d4];
	short flight_point_count;
};

void path_search_initialize(s_path_search_state *state, s_path_location const *location, s_path_settings const *settings,
	s_path_source const *source, long flags);

struct s_path_node_position;
struct s_path_result_view;

void __fastcall path_source_assign_origin(
	s_path_source *source, s_path_node_position const *point, long node_index);

/* Sets the attractor. Inside its radius a segment costs up to 1 + weight times its length, so a positive
   weight keeps the path away. The last parameter also makes the attractor an obstacle to steer around. */
void __fastcall path_source_configure_influence(
	s_path_source *source, point3f const *point, real radius, long object_index, real weight,
	bool unknown);

bool __fastcall path_location_has_blocked_edge(long node_index, s_path_location const *location);
bool __fastcall path_find_approach_point(
	s_path_search_state *state, s_path_node_position const *point, long node_index, bool *is_path_start,
	s_path_node_position *out);

/* Smooths the route to the goal or to the closest point strictly inside its radius. */
bool __fastcall path_finalize_actor_route(
	long actor_index, s_path_search_state *state, s_path_result_view *result);

/* If the goal sector is unreachable, the search accepts a point at or inside the radius. Finalizing the
   route requires that fallback point to be strictly inside. */
void __fastcall path_set_destination(
	s_path_search_state *state, s_path_node_position const *point, long node_index, real radius);

/* Runs the search from the start. A failure moves the exclusion mask on: from 0 to 32, which leaves out
   nothing, from 32 back to 0, and any other value to the next one. */
bool __fastcall path_search_run(byte *buffer);

#endif
