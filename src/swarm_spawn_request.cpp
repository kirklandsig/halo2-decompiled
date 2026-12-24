// @flags /O2 /Gr /arch:SSE
// The request of an effect to spawn the creatures of a swarm, which takes one of the five spawn slots.

#include "base_definitions.h"
#include "globals.h"

struct s_swarm_spawn_slot;
extern s_swarm_spawn_slot *g_swarm_spawn_slots;

// The part of a spawn slot that tells whether it is in use.
struct s_swarm_spawn_slot_count
{
	byte field_0[0x4c];
	short event_delay_ticks;
	byte field_4e[2];
};

void __stdcall swarm_initialize_spawn_slot(long character_index, long delay_ticks, long source_object_index, long node_index,
	real minimum_speed, real maximum_speed, transform4x3f const *matrix, short slot_index);

// Returns the first of the five slots whose delay is not above 0, or NONE.
__forceinline short swarm_find_free_spawn_slot()
{
	short slot_index;
	for (slot_index = 0; slot_index < 5; slot_index++)
	{
		if (((s_swarm_spawn_slot_count *)g_swarm_spawn_slots)[slot_index].event_delay_ticks <= 0)
			return slot_index;
	}
	return NONE;
}

// Uses the first free slot to spawn a swarm at an object node or, without an object, in world space.
// Drops the request if all five slots are in use.
// @retail 0x290250
void __stdcall swarm_request_effect_spawn(long character_index, long delay_ticks, long source_object_index, long node_index,
	real minimum_speed, real maximum_speed, transform4x3f const *matrix)
{
	short slot_index = swarm_find_free_spawn_slot();
	if (slot_index != NONE)
		swarm_initialize_spawn_slot(character_index, delay_ticks, source_object_index, node_index, minimum_speed, maximum_speed, matrix, slot_index);
}
