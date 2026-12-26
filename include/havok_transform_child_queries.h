/* Havok combines the wrapper's world transform with the child's local transform for collision queries. */

#ifndef HAVOK_TRANSFORM_CHILD_QUERIES_H
#define HAVOK_TRANSFORM_CHILD_QUERIES_H

struct s_havok_transform_query_side;
class c_havok_typed_shape_view;
struct s_havok_transform_cast_table;

/* The child and opposing shape types select the cast handler. dispatcher points to the full cast input,
   which begins with the dispatcher pointer. Pass zero for start_collector to skip initial contacts. */
void __cdecl havok_transform_query_linear_cast(
	s_havok_transform_query_side const *wrapped_body, c_havok_typed_shape_view **other_body,
	s_havok_transform_cast_table **dispatcher, long cast_collector, long start_collector);

/* The closest-point handler depends on the child shape type and the other shape type. */
void __cdecl havok_transform_query_closest_points(
	void const *wrapped_body, void const *other_body, void const *input, void *collector);

/* The overlap test uses the child shape type in place of the wrapper type. */
void __cdecl havok_transform_query_penetrations(
	void const *wrapped_body, void const *other_body, void const *input, void *collector);

#endif
