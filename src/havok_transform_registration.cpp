// @flags /O2 /GL- /GX
// Registers collision handlers for transform shapes on either side of a shape pair
// and creates the swapped transform agent.

#include "havok_shape_type_names.h"
#include "havok_transform_agent.h"
#include "havok_agent_table.h"
#include "havok_transform_registration.h"
#include "havok_transform_swapped_queries.h"
#include "havok_transform_swapped_cast.h"
#include "havok_transform_child_queries.h"

// Creates an agent that swaps the bodies before querying the transformed child.
// @retail 0x2ed5d0
c_havok_transform_agent *__cdecl havok_transform_agent_create_swapped(
	c_havok_transform_type_view **other, s_havok_transform_agent_side const *description,
	s_havok_transform_factory_table **dispatcher, long contact_manager)
{
	return new c_havok_transform_agent_swapped(other, description, dispatcher, contact_manager);
}

// Registers swapped handlers when the transform shape comes second, then ordinary handlers when it comes first.
// Kind 21 selects the transform shape. The wildcard -1 matches kinds 1 through 31.
// Both registrations match a pair of transform shapes. The second gives that pair the ordinary handlers.
// @retail 0x2ed700
void __cdecl havok_transform_agent_register(s_havok_collision_dispatcher *table)
{
	// The table stores all four signatures as generic callbacks.
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_transform_agent_create_swapped;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_transform_query_penetrations_swapped;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_transform_query_closest_points_swapped;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_transform_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_all, _havok_shape_type_transform);
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_transform_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_transform_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_transform_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_transform_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_transform, _havok_shape_type_all);
}
