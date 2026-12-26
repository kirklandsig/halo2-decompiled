// @flags /O2 /GL-
// Havok (third-party physics library): tells the collision dispatcher which functions handle a shape inside a
// bounding volume.
#include "havok_bounding_volume_agents.h"
#include "havok_bounding_volume_registration.h"

enum e_havok_shape_type
{
	_havok_shape_type_all = -1,
	_havok_shape_type_bounding_volume = 0x11
};

enum e_havok_agent_handler
{
	_havok_agent_handler_create = 0,
	_havok_agent_handler_penetrations,
	_havok_agent_handler_closest_points,
	_havok_agent_handler_linear_cast
};

// Install the swapped handlers first. Both registrations cover a pair of bounding volumes,
// so the second registration leaves that pair using the ordinary handlers.
// @retail 0x2e7d10
void __cdecl havok_bounding_volume_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_bounding_volume_agent_create_swapped;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_bounding_volume_query_penetrations_swapped;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_bounding_volume_query_closest_points_swapped;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_bounding_volume_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_all, _havok_shape_type_bounding_volume);
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_bounding_volume_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_bounding_volume_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_bounding_volume_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_bounding_volume_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_bounding_volume, _havok_shape_type_all);
}
