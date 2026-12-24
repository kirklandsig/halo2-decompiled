// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include "globals.h"

struct s_swarm_spawn_slot;
extern s_swarm_spawn_slot *g_swarm_spawn_slots;

struct s_swarm_spawn_slot_count
{
	byte field_0[0x4c];
	short event_delay_ticks;
	byte field_4e[2];
};

void __stdcall swarm_initialize_spawn_slot(long arg_0, long arg_1, long arg_2, long arg_3,
	real arg_4, real arg_5, transform4x3f const *arg_6, short arg_7);

__forceinline short swarm_find_free_spawn_slot()
{
	short local_0;
	for (local_0 = 0; local_0 < 5; local_0++)
	{
		if (((s_swarm_spawn_slot_count *)g_swarm_spawn_slots)[local_0].event_delay_ticks <= 0)
			return local_0;
	}
	return NONE;
}

// Starts an effect-driven swarm spawn in the first free slot if one is available.
// @retail 0x290250
void __stdcall swarm_request_effect_spawn(long arg_0, long arg_1, long arg_2, long arg_3,
	real arg_4, real arg_5, transform4x3f const *arg_6)
{
	short local_0 = swarm_find_free_spawn_slot();
	if (local_0 != NONE)
		swarm_initialize_spawn_slot(arg_0, arg_1, arg_2, arg_3, arg_4, arg_5, arg_6, local_0);
}
