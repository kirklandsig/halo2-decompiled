// @flags /O2 /GL-
// Registers the callbacks that the collision dispatcher uses for pairs of convex shapes. The file also holds
// the closest point query of the pair agent, the object that keeps what is known of two shapes between queries.
// The pair agent can reuse the last separation to avoid a new closest point search.
#include "physlib_agent_table.h"
#include "physlib_shape_type_names.h"
#include "physlib_convex_pair.h"
#include "physlib_timer_marks.h"
#include "physlib_convex_agent_registration.h"
#include "physlib_convex_pair_queries.h"
#include "physlib_pair_linear_cast.h"

// Registers the convex pair handlers for pairs of convex shapes.
// @retail 0x2eee90
void __cdecl physlib_convex_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_convex_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_convex_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_convex_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_convex, _physlib_shape_type_convex);
}

// Sends the closest point on the second surface to the collector in world space when the gap is
// below tolerance. The query skips the search while motion cannot close the cached gap.
// A miss can update the separating direction for the next query.
// @retail 0x2eeed0
void c_physlib_convex_pair_agent::physlib_convex_cached_closest_points(s_physlib_convex_query_body const *first_body,
	s_physlib_convex_query_body const *second_body, void const *input, void *collector)
{
	physlib_timer_try_append("LtGsk");
	s_physlib_convex_contact_candidate candidate;
	if (physlib_convex_query_cached_contact(this, first_body, second_body, input, &candidate).value)
	{
		s_physlib_convex_closest_contact contact;
		contact.first_body = first_body;
		contact.second_body = second_body;
		contact.point = physlib_convex_transform_point(&second_body->placement->transform, candidate.local_point_b);
		contact.point.m128_f32[3] = candidate.found.distance;
		contact.normal = candidate.normal.value;
		((c_physlib_convex_contact_collector *)collector)->add_contact(&contact);
	}
	physlib_timer_try_append("lt");
}
