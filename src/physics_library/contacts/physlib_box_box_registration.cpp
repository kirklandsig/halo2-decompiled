// @flags /O2 /GL-
// Tells the collision dispatcher which functions handle a pair of boxes (shape type 6).
#include "physlib_agent_table.h"
#include "physlib_shape_type_names.h"
#include "physlib_box_box_registration.h"
#include "physlib_box_box_queries.h"
#include "physlib_pair_linear_cast.h"

// Registers the agent factory, overlap test, closest-point query and linear cast for two boxes.
// The cast sweeps one box along a path using the general routine shared by other shape pairs.
// @retail 0x2ef900
void __cdecl physlib_box_box_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_box_box_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_box_box_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_box_box_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_box, _physlib_shape_type_box);
}
