/* Closest point queries and linear casts use the tree to limit detailed tests to nearby children. */

#ifndef PHYSLIB_TREE_DISTANCE_AND_CAST_H
#define PHYSLIB_TREE_DISTANCE_AND_CAST_H

struct s_physlib_child_query_body;
struct s_physlib_distance_query_input;

/* Casts the first shape against the tree's children and reports hits to collector.
   The search box covers the entire path in the tree's frame. Only children that pass the filter
   take part in the cast. The optional start_collector receives initial contacts.
   Both bodies are s_physlib_child_query_body records (physlib_wrapped_shape_queries.h).
   Both queries start with an s_physlib_distance_query_input containing the dispatcher, filter and tolerance,
   as in s_physlib_contact_query_input (physlib_query_transform.h). In cast_input the cast settings pointer
   and the displacement follow these fields. */
void __cdecl physlib_tree_query_linear_cast(
	void const *other_body, void const *tree_body, void const *cast_input, void *collector, void *start_collector);

/* Reports closest points between the first shape and nearby children directly to the collector.
   The query expands the first shape's bounds by the query tolerance in the tree's frame.
   It requests a child shape only after the key passes the filter. */
void __cdecl physlib_tree_query_closest_points(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *tree_body,
	s_physlib_distance_query_input const *input, void *collector);

#endif
