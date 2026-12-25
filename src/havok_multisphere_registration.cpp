// @flags /O2 /GL-
// The collision dispatcher selects an agent by the two shape types. A multisphere can appear
// on either side of the pair.

#include "havok_agent_table.h"
#include "havok_multisphere_agents.h"
#include "havok_agent_queries.h"
#include "havok_multisphere_registration.h"

// Type 9 selects a multisphere. The wildcard -1 covers types 1 through 31 on the other side.
// The second registration gives two multispheres the ordinary handlers in place of the swapped ones.
// @retail 0x2e9030
void __cdecl havok_multisphere_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_multisphere_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_multisphere_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_multisphere_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_multisphere_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, -1, 9);
	handlers.handler[0] = (s_havok_agent_callback)havok_multisphere_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_multisphere_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_multisphere_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_multisphere_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 9, -1);
}
