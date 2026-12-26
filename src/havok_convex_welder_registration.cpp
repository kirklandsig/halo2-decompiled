// @flags /O2 /GL-
// Havok registers welding queries between a convex shape and a wrapped tree in both orders.

#include "havok_agent_table.h"
#include "havok_convex_welder_registration.h"
#include "havok_convex_welder_factory.h"
#include "havok_wrapper_child_queries.h"
#include "havok_wrapper_proximity_filter.h"
#include "havok_welder_casts.h"
#include "havok_reversed_welder_factory.h"
#include "havok_welder_reverse_overlaps.h"
#include "havok_welder_reverse_queries.h"

enum e_havok_shape_kind
{
	_havok_shape_kind_convex = 1,
	_havok_shape_kind_wrapper = 20
};

enum e_havok_agent_handler_slot
{
	_havok_agent_handler_create = 0,
	_havok_agent_handler_penetrations = 1,
	_havok_agent_handler_closest_points = 2,
	_havok_agent_handler_linear_cast = 3
};

struct s_havok_child_query_body;
class c_havok_convex_welder;
class c_havok_reversed_convex_welder;

// The dispatcher uses the reversed callbacks when the wrapper around the tree comes first.
// @retail 0x2faac0
void __cdecl havok_convex_welder_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_convex_welder_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_welder_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_welder_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_welder_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_kind_convex, _havok_shape_kind_wrapper);

	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_reversed_convex_welder_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_welder_reverse_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_welder_reverse_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_welder_reverse_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_kind_wrapper, _havok_shape_kind_convex);
}
