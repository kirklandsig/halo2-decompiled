// @flags /O2 /GL- /GX
// Registers the collision handlers for transform shapes on either side of a shape pair and creates the agent
// for a pair with the transform shape second. An agent handles the collisions of one pair of shapes.

#include "physlib_shape_type_names.h"
#include "physlib_transform_agent.h"
#include "physlib_agent_table.h"
#include "physlib_transform_registration.h"
#include "physlib_transform_swapped_queries.h"
#include "physlib_transform_swapped_cast.h"
#include "physlib_transform_child_queries.h"

// Returns a new agent for a pair with the transform shape second. It swaps the bodies before it queries the
// transformed child.
// @retail 0x2ed5d0
c_physlib_transform_agent *__cdecl physlib_transform_agent_create_swapped(
	c_physlib_shape_type_view **other_body, s_physlib_transform_agent_side const *transform_body,
	s_physlib_transform_factory_table **collision_input, long contact_manager)
{
	return new c_physlib_transform_agent_swapped(other_body, transform_body, collision_input, contact_manager);
}

// Registers swapped handlers when the transform shape comes second, then ordinary handlers when it comes first.
// _physlib_shape_type_transform (21) selects the transform shape.
// The wildcard _physlib_shape_type_all (-1) matches types 1 through 31.
// Both registrations match a pair of transform shapes. The second gives that pair the ordinary handlers.
// @retail 0x2ed700
void __cdecl physlib_transform_agent_register(s_physlib_collision_dispatcher *table)
{
	// The table stores all four signatures as generic callbacks.
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_transform_agent_create_swapped;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_transform_query_penetrations_swapped;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_transform_query_closest_points_swapped;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_transform_query_linear_cast_swapped;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_all, _physlib_shape_type_transform);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_transform_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_transform_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_transform_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] =
		(s_physlib_agent_callback)physlib_transform_query_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_transform, _physlib_shape_type_all);
}
