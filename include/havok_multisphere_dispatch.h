// The collision dispatcher selects a handler by the two shape types.
// Each table has 32 entries per row. Multisphere queries use the sphere type for the first index.

#ifndef HAVOK_MULTISPHERE_DISPATCH_H
#define HAVOK_MULTISPHERE_DISPATCH_H
#include "havok_multisphere_query.h"

struct s_havok_dispatch;
typedef c_havok_child_agent *(__cdecl *havok_create_handler_proc)(s_havok_child_query_body const *, s_havok_child_query_body const *, s_havok_dispatch *const *, void *);
typedef void (__cdecl *havok_query_handler_proc)(s_havok_child_query_body const *, s_havok_child_query_body const *, s_havok_dispatch *const *, void *);
typedef void (__cdecl *havok_cast_handler_proc)(s_havok_child_query_body const *, s_havok_child_query_body const *, s_havok_dispatch *const *, void *, void *);
struct s_havok_dispatch
{
	char prefix[0x18c];
	havok_create_handler_proc create[32][32];
	havok_query_handler_proc penetration[32][32];
	havok_query_handler_proc closest[32][32];
	havok_cast_handler_proc linear_cast[32][32];
};
typedef char assert_havok_table_row_size[(sizeof(((s_havok_dispatch *)0)->closest[0]) == 128) ? 1 : -1];

void __cdecl havok_multisphere_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector);
void __cdecl havok_multisphere_query_linear_cast(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector, void *start_collector);
void __cdecl havok_multisphere_query_penetrations(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector);
#endif
