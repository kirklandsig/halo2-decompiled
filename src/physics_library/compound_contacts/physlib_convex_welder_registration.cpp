// @flags /O2 /GL-
// The physics library registers contact welding between a convex shape and a wrapped tree in both body orders. Welding
// discards edge and vertex contacts hidden by other contacts on the tree's child shapes.

#include "physlib_shape_type_names.h"
#include "physlib_agent_table.h"
#include "physlib_convex_welder_registration.h"
#include "physlib_convex_welder_factory.h"
#include "physlib_wrapper_child_queries.h"
#include "physlib_wrapper_proximity_filter.h"
#include "physlib_welder_casts.h"
#include "physlib_reversed_welder_factory.h"
#include "physlib_welder_reverse_overlaps.h"
#include "physlib_welder_reverse_queries.h"

struct s_physlib_child_query_body;
class c_physlib_convex_welder;
class c_physlib_reversed_convex_welder;

// Registers a welding agent factory and penetration, closest point and sweep queries for each body order.
// An agent is the object that keeps what is known of a pair of shapes from one step to the next.
// The dispatcher uses the reversed callbacks when the wrapper around the tree comes first.
// @retail 0x2faac0
void __cdecl physlib_convex_welder_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_convex_welder_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_welder_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_welder_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_welder_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_convex, _physlib_shape_type_child_wrapper);

	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_reversed_convex_welder_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_welder_reverse_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_welder_reverse_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_welder_reverse_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_child_wrapper, _physlib_shape_type_convex);
}
