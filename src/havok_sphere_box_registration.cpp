// @flags /O2 /GL-
// Havok (third-party physics library): registering the handlers for pairs of
// shape types in the handler table.
#include "havok_agent_table.h"

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;
class c_havok_sphere_box_agent;
class c_havok_box_sphere_agent;
c_havok_box_sphere_agent *__cdecl havok_box_sphere_agent_create(long arg_0, long arg_1, long arg_2, long value);
void __cdecl havok_box_sphere_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, long value);
void __cdecl havok_box_sphere_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_box_sphere_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_sphere_box_agent *__cdecl havok_sphere_box_agent_create(long arg_0, long arg_1, long arg_2, long value);
void __cdecl havok_sphere_box_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, c_havok_sphere_box_overlap_collector *collector);
void __cdecl havok_sphere_box_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2f2800
void __cdecl havok_sphere_box_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_box_sphere_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_box_sphere_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_box_sphere_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_box_sphere_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 6, 4);
	handlers.handler[0] = (s_havok_agent_callback)havok_sphere_box_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_sphere_box_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_sphere_box_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 4, 6);
}
