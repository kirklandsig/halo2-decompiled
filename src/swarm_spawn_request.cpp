// @flags /O2 /Gr /arch:SSE
// Effects share a fixed pool of swarm spawn slots.

#include "base_definitions.h"
#include "swarm.h"
#include "swarm_spawn_request.h"
#include "swarm_spawn_slot_setup.h"

// The slot's count holds the effect's active duration in ticks. A nonpositive count permits reuse.
__forceinline short swarm_find_free_spawn_slot()
{
	short slot_index;
	for (slot_index = 0; slot_index < k_maximum_swarm_spawn_slots; slot_index++)
	{
		if (g_swarm_spawn_slots[slot_index].event_delay_ticks <= 0)
			return slot_index;
	}
	return NONE;
}

// Uses the first free slot to spawn a swarm at an object node or, without an object, in world space.
// Drops the request if all five slots are in use.
// @retail 0x290250
void __stdcall swarm_request_effect_spawn(long character_index, long event_duration_ticks, long source_object_index, long node_index,
	real minimum_speed, real maximum_speed, transform4x3f const *matrix)
{
	short slot_index = swarm_find_free_spawn_slot();
	if (slot_index != NONE)
		swarm_initialize_spawn_slot(character_index, event_duration_ticks, source_object_index, node_index,
			minimum_speed, maximum_speed, matrix, slot_index);
}
