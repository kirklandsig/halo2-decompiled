/* The collision dispatcher selects a handler by the two shape types.
   Each table has 32 entries per row. Multisphere queries use the sphere type for the first index. */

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

/* These four tables are the dispatcher handlers indexed by first and second shape type. */
struct s_havok_dispatch
{
	char prefix[k_dispatch_handler_offset];
	havok_create_handler_proc create[k_dispatch_shape_count][k_dispatch_shape_count];
	havok_query_handler_proc penetration[k_dispatch_shape_count][k_dispatch_shape_count];
	havok_query_handler_proc closest[k_dispatch_shape_count][k_dispatch_shape_count];
	havok_cast_handler_proc linear_cast[k_dispatch_shape_count][k_dispatch_shape_count];
};
CHECK_LAYOUT(sizeof(((s_havok_dispatch *)0)->closest[0]) == 128);

/* Test each sphere separately and use its index as the child key. */
void __cdecl havok_multisphere_query_closest_points(
	s_havok_child_query_body const *multisphere_body, s_havok_child_query_body const *other_body,
	s_havok_dispatch *const *input, void *collector);

/* Pass the address of the dispatcher field at the start of the full cast input.
   Sweep every sphere along the same path. The optional start collector receives initial contacts. */
void __cdecl havok_multisphere_query_linear_cast(
	s_havok_child_query_body const *multisphere_body, s_havok_child_query_body const *other_body,
	s_havok_dispatch *const *input, void *collector, void *start_collector);

/* Stop after the first sphere for which the collector sets early_out. */
void __cdecl havok_multisphere_query_penetrations(
	s_havok_child_query_body const *multisphere_body, s_havok_child_query_body const *other_body,
	s_havok_dispatch *const *input, void *collector);

#endif
