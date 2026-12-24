// @flags /O2 /GL-
// Havok (third-party physics library): registering the functions that handle a pair of two capsules with
// the collision dispatcher.
#include "havok_agent_table.h"

class c_havok_capsule_capsule_agent;
c_havok_capsule_capsule_agent *__cdecl havok_capsule_capsule_agent_create(long first_side, long second_side, long input, long value);
void __cdecl havok_capsule_capsule_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_capsule_capsule_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// Shape type 7 is the capsule. The handlers create the agent of the pair and look for penetrations, for
// closest points and for hits along a path, in that order.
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
