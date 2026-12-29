/* The renderer searches a geometry's visibility tree for the pieces that a sphere or a volume bounded by planes
   may touch. Start with physlib_tree_collect_in_planes and physlib_tree_collect_in_sphere. The types after them serve
   the walks of the tree, which record a branch wholly inside the volume by its first and last leaf. */

#ifndef PHYSLIB_TREE_VISIBILITY_H
#define PHYSLIB_TREE_VISIBILITY_H

#include <xmmintrin.h>
#include "real_math_types.h"
#include "physlib_growable_array.h"
#include "physlib_tree_commands.h"

enum { k_physlib_maximum_plane_groups = 8 };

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
void __cdecl physlib_tree_collect_in_planes(void *tree_data, s_visibility_plane_query const *query,
	s_visibility_query_list *leaf_indices, s_visibility_query_list *enclosed_ranges);

/* Collects the leaves that the sphere may touch. The walk appends individual leaf indices to leaf_indices.
   For each fully enclosed branch it appends the first and last leaf indices, both inclusive, to
   enclosed_ranges. Pass the center in the geometry's coordinates and the radius in the fourth component.
   The renderer does not scale the radius. The function doubles both itself. */
void __cdecl physlib_tree_collect_in_sphere(
	void *visibility_tree, s_visibility_sphere_query const *query, s_visibility_query_list *leaf_indices,
	s_visibility_query_list *enclosed_ranges);

/* The part of a walk's state that physlib_tree_append_first_leaf and physlib_tree_append_last_leaf use.
   offset is the base that each leaf adds to its own offset to get its index. Commands of the tree set the values.
   The fields are the offset and value slots at the start of s_physlib_tree_walk_state. */
struct s_physlib_tree_position
{
	long offset;
	long values[PHYSLIB_TREE_VALUE_SLOTS];
};

/* A list of leaf indices that grows as a walk appends to it. */
PHYSLIB_GROWABLE_ARRAY(s_physlib_tree_leaf_indices, long);

/* Records a branch that lies wholly inside the query by the indices of its first and last leaf.
   commands points to the first command of the branch. Each function appends one index to the list,
   or nothing if its walk ends at a stop command. */
class c_physlib_tree_node_collector
{
public:
	s_physlib_tree_leaf_indices *indices;

	void physlib_tree_append_last_leaf(s_physlib_tree_position const *position, unsigned char const *commands);
	void physlib_tree_append_first_leaf(s_physlib_tree_position const *position, unsigned char const *commands);
};

#endif
