// @flags /O2 /GL-
// The collision dispatcher selects an agent by the two shape types. A multisphere can appear
// on either side of the pair.

#include "physlib_agent_table.h"
#include "physlib_shape_type_names.h"
#include "physlib_multisphere_agents.h"
#include "physlib_agent_queries.h"
#include "physlib_multisphere_registration.h"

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
void __cdecl physlib_multisphere_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_agent_callback_create] = (s_physlib_agent_callback)physlib_multisphere_agent_create_swapped;
	handlers.handler[_agent_callback_penetrations] = (s_physlib_agent_callback)physlib_multisphere_query_penetrations_swapped;
	handlers.handler[_agent_callback_closest_points] = (s_physlib_agent_callback)physlib_multisphere_query_closest_points_swapped;
	handlers.handler[_agent_callback_linear_cast] =
		(s_physlib_agent_callback)physlib_multisphere_query_linear_cast_swapped;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_all, _physlib_shape_type_multisphere);
	handlers.handler[_agent_callback_create] = (s_physlib_agent_callback)physlib_multisphere_agent_create;
	handlers.handler[_agent_callback_penetrations] = (s_physlib_agent_callback)physlib_multisphere_query_penetrations;
	handlers.handler[_agent_callback_closest_points] =
		(s_physlib_agent_callback)physlib_multisphere_query_closest_points;
	handlers.handler[_agent_callback_linear_cast] = (s_physlib_agent_callback)physlib_multisphere_query_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_multisphere, _physlib_shape_type_all);
}
