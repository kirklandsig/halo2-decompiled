// @flags /O2 /GL-
// Registers the callbacks that the collision dispatcher uses for pairs of convex shapes. The file also holds
// the closest point query of the pair agent, the object that keeps what is known of two shapes between queries.
// The pair agent can reuse the last separation to avoid a new closest point search.
#include "havok_agent_table.h"
#include "havok_shape_type_names.h"
#include "havok_convex_pair.h"
#include "havok_timer_marks.h"
#include "havok_convex_agent_registration.h"
#include "havok_convex_pair_queries.h"
#include "havok_pair_linear_cast.h"

// Registers the convex pair handlers for pairs of convex shapes.
// @retail 0x2eee90
void __cdecl havok_convex_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_convex_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_convex_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_convex_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_convex, _havok_shape_type_convex);
}

// Sends the closest point on the second surface to the collector in world space when the gap is
// below tolerance. The query skips the search while motion cannot close the cached gap.
// A miss can update the separating direction for the next query.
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
		contact.point = havok_convex_transform_point(&second_body->placement->transform, candidate.local_point_b);
		contact.point.m128_f32[3] = candidate.found.distance;
		contact.normal = candidate.normal.value;
		((c_havok_convex_contact_collector *)collector)->add_contact(&contact);
	}
	havok_timer_try_append("lt");
}
