/* Havok combines the wrapper's world transform with the child's local transform for collision queries. */

#ifndef HAVOK_TRANSFORM_CHILD_QUERIES_H
#define HAVOK_TRANSFORM_CHILD_QUERIES_H

struct s_havok_transform_query_side;
class c_havok_typed_shape_view;
struct s_havok_transform_cast_table;

/* Without a stored agent, the child and the other shape supply the two type indices for the cast handler. */
void __cdecl havok_transform_query_linear_cast(
	s_havok_transform_query_side const *description, c_havok_typed_shape_view **other,
	s_havok_transform_cast_table **dispatcher, long cast_collector, long start);

/* The closest-point handler depends on the child shape type and the other shape type. */
void __cdecl havok_transform_query_closest_points(void const *a, void const *b, void const *input, void *out);

/* The overlap test uses the child shape type in place of the wrapper type. */
void __cdecl havok_transform_query_penetrations(void const *a, void const *b, void const *input, void *out);

#endif
