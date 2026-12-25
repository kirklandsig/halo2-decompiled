/* Closest point queries and linear casts use the tree to limit detailed tests to nearby children. */

#ifndef HAVOK_TREE_DISTANCE_AND_CAST_H
#define HAVOK_TREE_DISTANCE_AND_CAST_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* The search box covers the first shape's entire path in the tree's frame. Only children that pass the
   filter take part in the cast. */
void __cdecl havok_tree_query_linear_cast(
	void const *a_, void const *b_, void const *input_, void *collector, void *second_collector);

/* A direct query expands the first shape's bounds by the query tolerance in the tree's frame. It requests
   a child shape only after the key passes the filter. */
void __cdecl havok_tree_query_closest_points(
	s_havok_child_query_body const *a, s_havok_child_query_body const *b,
	s_havok_distance_query_input const *input, void *collector);

#endif
