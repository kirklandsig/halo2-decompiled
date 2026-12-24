// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair
// of shapes given the other way round.
#include "havok_transform_agent.h"
#include "havok_agent_table.h"

// Creates the agent for a shape pair with a transform shape as the second shape.
// @retail 0x2ed5d0
c_havok_transform_agent *__cdecl havok_transform_agent_create_swapped(c_havok_transform_type_view **other, s_havok_transform_agent_side const *description, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_transform_agent_swapped(other, description, dispatcher, arg_3);
}

struct s_havok_transform_query_side;
struct s_havok_transform_agent_side;
struct s_havok_transform_cast_table;
struct s_havok_transform_factory_table;
class c_havok_transform_agent;
struct s_havok_swapped_cast_query;
class c_havok_typed_shape_view;
class c_havok_transform_type_view;
c_havok_transform_agent *__cdecl havok_transform_agent_create_swapped(c_havok_transform_type_view **other, s_havok_transform_agent_side const *description, s_havok_transform_factory_table **dispatcher, long arg_3);
void __cdecl havok_transform_query_penetrations_swapped(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_transform_query_closest_points_swapped(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_transform_query_linear_cast_swapped(c_havok_typed_shape_view **other, s_havok_transform_query_side const *description, s_havok_swapped_cast_query const *query, void *collector, void *second_collector);
c_havok_transform_agent *__cdecl havok_transform_agent_create(s_havok_transform_agent_side const *description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3);
void __cdecl havok_transform_query_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_transform_query_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_transform_query_linear_cast(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, s_havok_transform_cast_table **dispatcher, long arg_3, long arg_4);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2ed700
void __cdecl havok_transform_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_transform_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_transform_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_transform_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_transform_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, -1, 21);
	handlers.handler[0] = (s_havok_agent_callback)havok_transform_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_transform_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_transform_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_transform_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 21, -1);
}
