// @flags /O2 /GL-
// Havok (third-party physics library): registering the functions that handle a capsule and a triangle, in
// either order, with the collision dispatcher.
#include "havok_agent_table.h"

struct s_havok_transform_agent_side;
struct s_havok_transform_factory_table;
class c_havok_triangle_capsule_agent;
struct s_havok_capsule_query_triangle;
class c_havok_capsule_triangle_agent;
class c_havok_transform_type_view;
c_havok_triangle_capsule_agent *__cdecl havok_triangle_capsule_agent_create(s_havok_capsule_query_triangle const **description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long manager);
void __cdecl havok_triangle_capsule_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_triangle_capsule_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_triangle_capsule_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_capsule_triangle_agent *__cdecl havok_capsule_triangle_agent_create(s_havok_transform_agent_side const *description, s_havok_capsule_query_triangle const **other, s_havok_transform_factory_table **dispatcher, long manager);
void __cdecl havok_capsule_triangle_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_capsule_triangle_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// Shape type 5 is the triangle and 7 the capsule. The handlers create the agent of the pair and look for
// penetrations, for closest points and for hits along a path, in that order.
// @retail 0x2f7a70
void __cdecl havok_capsule_triangle_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_triangle_capsule_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_triangle_capsule_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_triangle_capsule_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_triangle_capsule_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 5, 7);
	handlers.handler[0] = (s_havok_agent_callback)havok_capsule_triangle_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_capsule_triangle_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_capsule_triangle_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 7, 5);
}
