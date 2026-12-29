// @flags /O2 /GL-
// Tells the collision dispatcher which functions handle a shape inside a bounding volume.
#include "physlib_bounding_volume_agents.h"
#include "physlib_shape_type_names.h"
#include "physlib_bounding_volume_registration.h"

// Registers the bounding volume handlers against every shape type in both orders.
// Both registrations cover a pair of bounding volumes, so installing the swapped handlers first
// leaves that pair using the ordinary handlers.
// @retail 0x2e7d10
void __cdecl physlib_bounding_volume_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] =
		(s_physlib_agent_callback)physlib_bounding_volume_agent_create_swapped;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_bounding_volume_query_penetrations_swapped;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_bounding_volume_query_closest_points_swapped;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_bounding_volume_query_linear_cast_swapped;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_all, _physlib_shape_type_bounding_volume);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_bounding_volume_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_bounding_volume_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_bounding_volume_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_bounding_volume_query_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_bounding_volume, _physlib_shape_type_all);
}
