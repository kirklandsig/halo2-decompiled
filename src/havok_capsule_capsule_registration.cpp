// @flags /O2 /GL-
// Havok (third-party physics library): registering the handlers for pairs of
// shape types in the handler table.
#include "havok_agent_table.h"

class c_havok_capsule_capsule_agent;
c_havok_capsule_capsule_agent *__cdecl havok_capsule_capsule_agent_create(long arg_0, long arg_1, long arg_2, long value);
void __cdecl havok_capsule_capsule_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_capsule_capsule_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2f42b0
void __cdecl havok_capsule_capsule_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_capsule_capsule_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_capsule_capsule_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_capsule_capsule_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 7, 7);
}
