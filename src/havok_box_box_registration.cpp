// @flags /O2 /GL-
// Havok (third-party physics library): tells the collision dispatcher which functions handle a pair of boxes
// (shape type 6).
#include "havok_agent_table.h"

void *__cdecl havok_box_box_agent_create(long first_side, long second_side, long collision_input, long value);
void __cdecl havok_box_box_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_box_box_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// Boxes have no linear cast of their own; they use the general one that other pairs use too.
// @retail 0x2ef900
void __cdecl havok_box_box_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_box_box_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_box_box_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_box_box_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 6, 6);
}
