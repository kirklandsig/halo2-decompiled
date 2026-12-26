// @flags /O2 /GL-
// Havok (third-party physics library): tells the collision dispatcher which functions handle a pair of boxes
// (shape type 6).
#include "havok_agent_table.h"
#include "havok_shape_type_names.h"
#include "havok_box_box_registration.h"
#include "havok_box_box_queries.h"
#include "havok_pair_linear_cast.h"

// Registers the agent factory, overlap test, closest-point query and linear cast for two boxes.
// The cast sweeps one box along a path using the general routine shared by other shape pairs.
// @retail 0x2ef900
void __cdecl havok_box_box_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_box_box_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_box_box_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_box_box_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_box, _havok_shape_type_box);
}
