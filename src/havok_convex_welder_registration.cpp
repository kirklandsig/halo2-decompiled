// @flags /O2 /GL-
// Havok registers convex welding queries for shape types 1 and 20 in both orders.

#include "havok_agent_table.h"
#include "havok_convex_welder_registration.h"
#include "havok_convex_welder_factory.h"
#include "havok_wrapper_child_queries.h"
#include "havok_wrapper_proximity_filter.h"
#include "havok_welder_casts.h"
#include "havok_reversed_welder_factory.h"
#include "havok_welder_reverse_overlaps.h"
#include "havok_welder_reverse_queries.h"

struct s_havok_child_query_body;
class c_havok_convex_welder;
class c_havok_reversed_convex_welder;

// The dispatcher uses the reversed callbacks when the wrapper around the tree comes first.
// @retail 0x2faac0
void __cdecl havok_convex_welder_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_convex_welder_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_welder_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_welder_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_welder_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 1, 20);
	handlers.handler[0] = (s_havok_agent_callback)havok_reversed_convex_welder_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_welder_reverse_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_welder_reverse_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_welder_reverse_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 20, 1);
}
