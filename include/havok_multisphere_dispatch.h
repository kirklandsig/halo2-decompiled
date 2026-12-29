/* The collision dispatcher selects a handler by the two shape types.
   Each table has 32 entries per row. Multisphere queries use the sphere type for the first index.
   The handlers and queries receive input through the dispatcher pointer, the first field of
   s_havok_collision_input in havok_multisphere_agents.h. */

#ifndef HAVOK_MULTISPHERE_DISPATCH_H
#define HAVOK_MULTISPHERE_DISPATCH_H
#include "havok_multisphere_query.h"
#include "layout_checks.h"
#include "havok_dispatcher_views.h"

struct s_havok_dispatch;

typedef c_havok_child_agent *(__cdecl *havok_create_handler_proc)(
	s_havok_child_query_body const *first_body, s_havok_child_query_body const *second_body,
	s_havok_dispatch *const *input, void *contact_manager);
typedef void (__cdecl *havok_query_handler_proc)(
	s_havok_child_query_body const *first_body, s_havok_child_query_body const *second_body,
	s_havok_dispatch *const *input, void *collector);
typedef void (__cdecl *havok_cast_handler_proc)(
	s_havok_child_query_body const *first_body, s_havok_child_query_body const *second_body,
	s_havok_dispatch *const *input, void *collector, void *start_collector);

/* A view of s_havok_collision_dispatcher in havok_agent_table.h with typed handlers.
   The first and second shape types index each table. */
struct s_havok_dispatch
{
	char prefix[k_dispatch_handler_offset];
	havok_create_handler_proc create[k_dispatch_shape_count][k_dispatch_shape_count];
	havok_query_handler_proc penetration[k_dispatch_shape_count][k_dispatch_shape_count];
	havok_query_handler_proc closest[k_dispatch_shape_count][k_dispatch_shape_count];
	havok_cast_handler_proc linear_cast[k_dispatch_shape_count][k_dispatch_shape_count];
};
CHECK_LAYOUT(sizeof(((s_havok_dispatch *)0)->closest[0]) == 128);

/* Finds the closest points between the multisphere and the other body.
   Each sphere is tested separately with its index as the child key. */
void __cdecl havok_multisphere_query_closest_points(
	s_havok_transform_agent_side const *multisphere_body, s_havok_child_query_body const *other_body,
	s_havok_dispatch *const *input, void *collector);

/* Sweeps every sphere along the same path against the other body.
   The caller supplies the full s_havok_linear_cast_query through the address of header.dispatcher.
   The optional start collector receives initial contacts. */
void __cdecl havok_multisphere_query_linear_cast(
	s_havok_transform_agent_side const *multisphere_body, s_havok_child_query_body const *other_body,
	s_havok_dispatch *const *input, void *collector, void *start_collector);

/* Tests the spheres for overlap with the other body.
   The query stops at the first sphere for which the collector sets early_out. */
void __cdecl havok_multisphere_query_penetrations(
	s_havok_transform_agent_side const *multisphere_body, s_havok_child_query_body const *other_body,
	s_havok_dispatch *const *input, void *collector);

#endif
