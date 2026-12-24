// @flags /O2 /GL-
// Havok (third-party physics library): registering the handlers for pairs of
// shape types in the handler table.
#include "havok_agent_table.h"

struct s_havok_transform_agent_side;
struct s_havok_transform_factory_table;
class c_havok_triangle_sphere_agent;
struct s_havok_sphere_query_triangle;
class c_havok_sphere_triangle_agent;
class c_havok_transform_type_view;
c_havok_triangle_sphere_agent *__cdecl havok_triangle_sphere_agent_create(s_havok_sphere_query_triangle const **description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3);
void __cdecl havok_triangle_sphere_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_triangle_sphere_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_triangle_sphere_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_sphere_triangle_agent *__cdecl havok_sphere_triangle_agent_create(s_havok_transform_agent_side const *description, s_havok_sphere_query_triangle const **other, s_havok_transform_factory_table **dispatcher, long arg_3);
void __cdecl havok_sphere_triangle_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_sphere_triangle_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2f1ab0
void __cdecl havok_sphere_triangle_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_triangle_sphere_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_triangle_sphere_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_triangle_sphere_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_triangle_sphere_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 5, 4);
	handlers.handler[0] = (s_havok_agent_callback)havok_sphere_triangle_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_sphere_triangle_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_sphere_triangle_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 4, 5);
}
