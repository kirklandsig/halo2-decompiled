// @flags /O2 /GL-
// Havok (third-party physics library): tells the collision dispatcher which functions handle a pair of boxes
// (shape type 6).
#include "havok_agent_table.h"
#include "havok_box_box_registration.h"
#include "havok_box_box_queries.h"
#include "havok_pair_linear_cast.h"

enum e_havok_shape_kind
{
	_havok_shape_kind_box = 6
};

enum e_havok_agent_handler_slot
{
	_havok_agent_handler_create = 0,
	_havok_agent_handler_penetrations = 1,
	_havok_agent_handler_closest_points = 2,
	_havok_agent_handler_linear_cast = 3
};

// Boxes have no linear cast of their own; they use the general one that other pairs use too.
// @retail 0x2ef900
void __cdecl havok_box_box_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_box_box_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_box_box_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_box_box_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_kind_box, _havok_shape_kind_box);
}
