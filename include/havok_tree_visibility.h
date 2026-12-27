/* The renderer searches the visibility tree with a sphere or a set of planes. */

#ifndef HAVOK_TREE_VISIBILITY_H
#define HAVOK_TREE_VISIBILITY_H

#include <xmmintrin.h>
#include "real_math_types.h"
#include "havok_growable_array.h"

enum { k_havok_maximum_plane_groups = 8 };

struct s_visibility_sphere_query;
struct s_visibility_query_list;

/* Up to 32 outward-facing planes in the geometry tree's coordinates. The renderer keeps each normal and
   negates the plane's distance for the tree. An interior point satisfies dot(normal, point) + d < 0. */
struct s_visibility_plane_query
{
	long count;
	plane3f const *planes;
};

/* Collects the leaves that the volume bounded by the planes may touch. Appends individual leaf
   indices to leaf_indices and pairs of first and last leaf indices, both inclusive, to
   enclosed_ranges for branches entirely inside the planes. Both counts are numbers of indices. */
void __cdecl havok_tree_collect_in_planes(void *tree_data, s_visibility_plane_query const *query,
	s_visibility_query_list *leaf_indices, s_visibility_query_list *enclosed_ranges);

/* Collects the leaves that the sphere may touch. The walk appends individual leaf indices to leaf_indices.
   For each fully enclosed branch it appends the first and last leaf indices, both inclusive, to
   enclosed_ranges. Pass the center in the geometry's coordinates and the original radius in the fourth
   component. */
void __cdecl havok_tree_collect_in_sphere(
	void *visibility_tree, s_visibility_sphere_query const *query, s_visibility_query_list *leaf_indices,
	s_visibility_query_list *enclosed_ranges);

/* A fully enclosed branch contributes its first and last leaf offsets.
   havok_tree_append_first_leaf and havok_tree_append_last_leaf use only the offset and
   value slots at the start of s_havok_tree_walk_state. */
struct s_havok_tree_position
{
	long offset;
#if GAME_BUILD /* A command can name each of four slots. The console has room for the first alone. */
	long values[4];
#else
	long values[1];
#endif
};

HAVOK_GROWABLE_ARRAY(s_havok_tree_leaf_offsets, long);

class c_havok_tree_node_collector
{
public:
	s_havok_tree_leaf_offsets *offsets;

	void havok_tree_append_last_leaf(s_havok_tree_position const *position, unsigned char const *commands);
	void havok_tree_append_first_leaf(s_havok_tree_position const *position, unsigned char const *commands);
};

#endif
