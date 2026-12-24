// @flags /O2 /GL-
// Havok (third-party physics library): registering the handlers for pairs of
// shape types in the handler table, and the convex pair's contact query.
#include "havok_agent_table.h"
#include "havok_convex_pair.h"
#include "havok_timer_marks.h"

void *__cdecl havok_convex_agent_create(long arg_0, long arg_1, long arg_2, long value);
void __cdecl havok_convex_query_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_convex_query_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2eee90
void __cdecl havok_convex_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_convex_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_convex_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_convex_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 1, 1);
}

// the contact of the pair's two convex shapes, passed on when within the
// tolerance; skipped while the shapes' motion since the last query cannot
// have used up the distance they were apart, and a miss may keep the
// separating direction for next time
// @retail 0x2eeed0
void c_havok_convex_pair_agent::havok_convex_cached_closest_points(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input_, void *collector)
{
	havok_timer_try_append("LtGsk");
	s_havok_convex_contact_candidate kept;
	if (havok_convex_query_cached_contact(this, a, b, input_, &kept).value)
	{
		s_havok_convex_closest_contact contact;
		contact.a = a;
		contact.b = b;
		contact.point = havok_convex_transform_point(&b->placement->transform, kept.local_point);
		contact.point.m128_f32[3] = kept.found.distance;
		contact.normal = kept.normal.value;
		((c_havok_convex_contact_collector *)collector)->add_contact(&contact);
	}
	havok_timer_try_append("lt");
}
