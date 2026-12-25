/* Visibility queries test tree node boxes against a sphere or a volume bounded by planes. */

#ifndef HAVOK_TREE_VISIBILITY_H
#define HAVOK_TREE_VISIBILITY_H

struct s_visibility_sphere_query;
struct s_visibility_query_list;

/* The box test adds opposite corners to get twice the box centre. To use the same scale, the walk takes
   the sphere's doubled centre relative to the tree origin and its diameter. */
void __cdecl havok_tree_collect_in_sphere(
	void *data, s_visibility_sphere_query const *query, s_visibility_query_list *leaf_indices,
	s_visibility_query_list *enclosed_ranges);

#endif
