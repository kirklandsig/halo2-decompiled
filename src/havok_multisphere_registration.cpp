// @flags /O2 /GL-
// The collision dispatcher selects an agent by the two shape types. A multisphere can appear
// on either side of the pair.

#include "havok_agent_table.h"
#include "havok_shape_type_names.h"
#include "havok_multisphere_agents.h"
#include "havok_agent_queries.h"
#include "havok_multisphere_registration.h"

enum
{
	_agent_callback_create = 0,
	_agent_callback_penetrations = 1,
	_agent_callback_closest_points = 2,
	_agent_callback_linear_cast = 3
};

// Registers multisphere collision agents and queries for either body order.
// The second registration gives two multispheres the ordinary handlers in place of the swapped ones.
// @retail 0x2e9030
void __cdecl havok_multisphere_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_agent_callback_create] = (s_havok_agent_callback)havok_multisphere_agent_create_swapped;
	handlers.handler[_agent_callback_penetrations] = (s_havok_agent_callback)havok_multisphere_query_penetrations_swapped;
	handlers.handler[_agent_callback_closest_points] = (s_havok_agent_callback)havok_multisphere_query_closest_points_swapped;
	handlers.handler[_agent_callback_linear_cast] = (s_havok_agent_callback)havok_multisphere_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_all, _havok_shape_type_multisphere);
	handlers.handler[_agent_callback_create] = (s_havok_agent_callback)havok_multisphere_agent_create;
	handlers.handler[_agent_callback_penetrations] = (s_havok_agent_callback)havok_multisphere_query_penetrations;
	handlers.handler[_agent_callback_closest_points] = (s_havok_agent_callback)havok_multisphere_query_closest_points;
	handlers.handler[_agent_callback_linear_cast] = (s_havok_agent_callback)havok_multisphere_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_multisphere, _havok_shape_type_all);
}
