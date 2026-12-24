// @flags /O2 /GL- /GX
// Havok (third-party physics library): makes a new object for a pair of
// shapes given the other way round, whose second holds a number of parts.
#include "havok_multiray_agents.h"
#include "havok_agent_table.h"

// Creates the agent of a convex shape and a multiray shape, in that order.
// @retail 0x2f9660
c_havok_multiray_convex_agent *__cdecl havok_convex_multiray_agent_create(c_havok_transform_type_view **other, s_havok_multiray_body const *description, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_convex_multiray_agent(other, description, dispatcher, arg_3);
}

struct s_havok_transform_factory_table;
struct s_havok_multiray_body;
class c_havok_transform_agent_base;
class c_havok_transform_type_view;
c_havok_multiray_convex_agent *__cdecl havok_convex_multiray_agent_create(c_havok_transform_type_view **other, s_havok_multiray_body const *description, s_havok_transform_factory_table **dispatcher, long arg_3);
void callback_empty();
void __cdecl havok_convex_multiray_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_convex_multiray_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_multiray_convex_agent *__cdecl havok_multiray_convex_agent_create(s_havok_multiray_body const *description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3);
void __cdecl havok_multiray_convex_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2f96d0
void __cdecl havok_multiray_convex_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_convex_multiray_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)callback_empty;
	handlers.handler[2] = (s_havok_agent_callback)havok_convex_multiray_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_convex_multiray_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 1, 12);
	handlers.handler[0] = (s_havok_agent_callback)havok_multiray_convex_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)callback_empty;
	handlers.handler[2] = (s_havok_agent_callback)havok_multiray_convex_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 12, 1);
}
