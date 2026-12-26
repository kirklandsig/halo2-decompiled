/* The visibility tree finds individual leaves and whole ranges of geometry inside a sphere. */

#ifndef HAVOK_TREE_VISIBILITY_H
#define HAVOK_TREE_VISIBILITY_H

struct s_visibility_sphere_query;
struct s_visibility_query_list;

/* Pass the centre and radius in world coordinates. The walk doubles them internally.
   It appends individual hits to leaf_indices and fully enclosed runs to enclosed_ranges. */
void __cdecl havok_tree_collect_in_sphere(
	void *visibility_tree, s_visibility_sphere_query const *query, s_visibility_query_list *leaf_indices,
	s_visibility_query_list *enclosed_ranges);

#endif
