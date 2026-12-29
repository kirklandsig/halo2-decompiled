/* These queries take a transform shape first and need no stored agent. The transform shape wraps one child.
   Each query combines the wrapper's world transform with the child's local transform, then looks up a handler
   for the child and the other shape. Each body starts with its shape pointer and each input with its dispatcher
   pointer. */

#ifndef PHYSLIB_TRANSFORM_CHILD_QUERIES_H
#define PHYSLIB_TRANSFORM_CHILD_QUERIES_H

struct s_physlib_transform_query_side;
class c_physlib_typed_shape_view;
struct s_physlib_transform_cast_table;

/* Sweeps the transformed child against the other shape without a stored agent.
   The child and opposing shape types select the cast handler.
   The first word of cast_input points to the dispatcher. The handler receives the whole input.
   Both collector arguments hold addresses. A null start_collector skips initial contacts. */
void __cdecl physlib_transform_query_linear_cast(
	s_physlib_transform_query_side const *transform_body, c_physlib_typed_shape_view **other_body,
	s_physlib_transform_cast_table **cast_input, long cast_collector, long start_collector);

/* Reports closest points between the transformed child and the other shape.
   Their shape types select the handler without a stored agent. */
void __cdecl physlib_transform_query_closest_points(
	void const *transform_body, void const *other_body, void const *input, void *collector);

/* Reports overlaps between the transformed child and the other shape without a stored agent.
   The dispatcher uses the child's type in place of the wrapper's type to select the handler. */
void __cdecl physlib_transform_query_penetrations(
	void const *transform_body, void const *other_body, void const *input, void *collector);

#endif
