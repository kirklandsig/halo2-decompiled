// @flags /O2 /GL- /GX
// The collision dispatcher handles both orders of a convex shape (type 1) and a multiray shape (type 12).
#include "physlib_multiray_agents.h"
#include "physlib_shape_type_names.h"
#include "physlib_agent_table.h"
#include "physlib_multiray_convex_registration.h"
#include "game_subsystem_callbacks.h"
#include "physlib_multiray_convex_queries.h"
#include "physlib_multiray_convex_creation.h"
#include "physlib_pair_linear_cast.h"

// Creates the agent for a convex body paired with a multiray body, in that order.
// @retail 0x2f9660
c_physlib_multiray_convex_agent *__cdecl physlib_convex_multiray_agent_create(c_physlib_shape_type_view **convex_body, s_physlib_multiray_body const *multiray_body, s_physlib_transform_factory_table **dispatcher, long contact_manager)
{
	return new c_physlib_convex_multiray_agent(convex_body, multiray_body, dispatcher, contact_manager);
}

// Registers both body orders. The table stores all four callback signatures as s_physlib_agent_callback.
// Both orders leave the penetration query empty. Only the convex-first order needs to reverse the cast.
// @retail 0x2f96d0
void __cdecl physlib_multiray_convex_agent_register(s_physlib_collision_dispatcher *dispatcher)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_convex_multiray_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)callback_empty;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_convex_multiray_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] =
		(s_physlib_agent_callback)physlib_convex_multiray_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_convex, _physlib_shape_type_multiray);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_multiray_convex_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)callback_empty;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_multiray_convex_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_multiray, _physlib_shape_type_convex);
}
