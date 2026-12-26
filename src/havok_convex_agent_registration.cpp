// @flags /O2 /GL-
// The dispatcher uses these callbacks for pairs of convex shapes. The pair agent can reuse
// the last separation to avoid a new closest point search.
#include "havok_agent_table.h"
#include "havok_convex_pair.h"
#include "havok_timer_marks.h"
#include "havok_convex_agent_registration.h"
#include "havok_convex_pair_queries.h"
#include "havok_pair_linear_cast.h"

enum e_havok_agent_handler_slot
{
	_havok_agent_handler_create = 0,
	_havok_agent_handler_penetrations = 1,
	_havok_agent_handler_closest_points = 2,
	_havok_agent_handler_linear_cast = 3
};

enum e_havok_shape_kind
{
	_havok_shape_kind_convex = 1
};

// Registers the convex pair handlers for pairs of convex shapes.
// @retail 0x2eee90
void __cdecl havok_convex_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_convex_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_convex_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_convex_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_kind_convex, _havok_shape_kind_convex);
}

// The cached query skips the search while motion cannot close the gap. A miss can update the
// separating direction for the next query. Contacts within tolerance go to the collector in world space.
// @retail 0x2eeed0
void c_havok_convex_pair_agent::havok_convex_cached_closest_points(s_havok_convex_query_body const *first_body,
	s_havok_convex_query_body const *second_body, void const *input, void *collector)
{
	havok_timer_try_append("LtGsk");
	s_havok_convex_contact_candidate candidate;
	if (havok_convex_query_cached_contact(this, first_body, second_body, input, &candidate).value)
	{
		s_havok_convex_closest_contact contact;
		contact.first_body = first_body;
		contact.second_body = second_body;
		contact.point = havok_convex_transform_point(&second_body->placement->transform, candidate.local_point);
		contact.point.m128_f32[3] = candidate.found.distance;
		contact.normal = candidate.normal.value;
		((c_havok_convex_contact_collector *)collector)->add_contact(&contact);
	}
	havok_timer_try_append("lt");
}
