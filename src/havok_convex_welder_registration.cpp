// @flags /O2 /GL-
// Havok (third-party physics library): registering the handlers for pairs of
// shape types in the handler table.
#include "havok_agent_table.h"

struct s_havok_child_query_body;
class c_havok_convex_welder;
class c_havok_reversed_convex_welder;
struct s_havok_distance_query_input;
c_havok_convex_welder *__cdecl havok_convex_welder_create(long arg_0, long arg_1, long arg_2, long value);
void __cdecl havok_welder_query_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_welder_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);
void __cdecl havok_welder_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_reversed_convex_welder *__cdecl havok_reversed_convex_welder_create(long arg_0, long arg_1, long arg_2, long value);
void __cdecl havok_welder_reverse_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_welder_reverse_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value);
void __cdecl havok_welder_reverse_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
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
