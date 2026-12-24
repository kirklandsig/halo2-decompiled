// @flags /O2 /GL-
// Havok (third-party physics library): registering an agent's handlers for
// shape type 0x11 against any shape type, both ways round.
#include "havok_bounding_volume_agents.h"

// Registers the collision routines for a shape inside a bounding volume against any shape, both ways round.
// @retail 0x2e7d10
void __cdecl havok_bounding_volume_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_bounding_volume_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_bounding_volume_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_bounding_volume_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_bounding_volume_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, -1, 0x11);
	handlers.handler[0] = (s_havok_agent_callback)havok_bounding_volume_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_bounding_volume_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_bounding_volume_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_bounding_volume_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 0x11, -1);
}
