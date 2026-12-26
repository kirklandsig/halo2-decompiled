/* The renderer uses the visibility tree to find geometry subparts whose boxes touch a sphere. */

#ifndef HAVOK_TREE_VISIBILITY_H
#define HAVOK_TREE_VISIBILITY_H

struct s_visibility_sphere_query;
struct s_visibility_query_list;

/* Pass the centre in the geometry's coordinates and the original radius in the fourth component.
   The walk appends individual leaf indices to leaf_indices. For each fully enclosed branch it appends
   the first and last leaf indices, both inclusive, to enclosed_ranges. */
void __cdecl havok_tree_collect_in_sphere(
	void *visibility_tree, s_visibility_sphere_query const *query, s_visibility_query_list *leaf_indices,
	s_visibility_query_list *enclosed_ranges);

#endif
