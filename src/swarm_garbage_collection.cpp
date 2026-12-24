// @flags /O2 /Ob1 /arch:SSE /Gr
// The step of the garbage collection that deletes swarms. g_object_garbage_collection_table has it among the
// steps for a critical shortage of object memory.

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "data_array.h"
#include "data_iterator.h"

// The swarm. swarm.h has it as s_swarm.
struct s_swarm_collection_record
{
	short field_0;
	byte field_2[2];
	long actor_index;
	byte field_8[0xc];
	short creature_count;
};

extern s_record_pool *g_swarms;
void actor_remove_and_adjust_drops(long actor_index);
void __stdcall object_prepare_for_freeing(long object_index, bool unused);
void __stdcall object_free_with_children(long object_index, bool detach);
void __stdcall swarm_delete(long swarm_handle);

// A walk over all swarms. It finds none while the ai is not active.
struct s_swarm_datum_walk
{
	s_data_datum_iterator iterator;
	long walk_datum;
};

static inline void swarm_datum_walk_new(s_swarm_datum_walk *walk)
{
	if (g_ai_shared_state->active)
	{
		walk->iterator.data = g_swarms;
		walk->iterator.index = NONE;
		walk->iterator.datum_index = NONE;
	}
}

// Returns the next swarm, or NULL at the end.
PRIVATE __forceinline s_swarm_collection_record *swarm_datum_walk_next(s_swarm_datum_walk *walk, bool active)
{
	s_swarm_collection_record *swarm = NULL;

	if (active)
	{
		if (data_datum_iterator_next_inlined(&walk->iterator))
			swarm = (s_swarm_collection_record *)walk->iterator.datum;
		walk->walk_datum = walk->iterator.datum_index;
	}
	return swarm;
}

// In one pass, removes swarms without actors and those whose actors no longer receive updates and
// have a recorded deactivation time (offset 0x10, initially NONE). It removes those actors too.
// Returns the sum of the selected swarms' creature counts, even if it exceeds maximum.
// @retail 0x1c8560
long __stdcall garbage_delete_swarms(long level, void *buffer, long size, bool *again, void *unused, long maximum)
{
	long deleted_creature_count = 0;
	s_swarm_datum_walk swarms;
	s_swarm_collection_record *swarm;

	swarm_datum_walk_new(&swarms);
	while ((swarm = swarm_datum_walk_next(&swarms, g_ai_shared_state->active)) != NULL)
	{
		long swarm_actor_index = swarm->actor_index;
		if (swarm_actor_index != NONE)
		{
			s_actor_view *actor = actor_get(swarm_actor_index);
			if (actor->receives_updates || *(long *)((byte *)actor + 0x10) == NONE)
				continue;
		}
		deleted_creature_count += swarm->creature_count;
		if (swarm_actor_index != NONE)
		{
			s_actor_view *swarm_actor = actor_get(swarm_actor_index);
			long actor_unit_index = swarm_actor->unit_index;
			long actor_swarm_handle = *(long *)((byte *)swarm_actor + 0x1c);
			actor_remove_and_adjust_drops(swarm_actor_index);
			if (actor_unit_index != NONE)
			{
				object_prepare_for_freeing(actor_unit_index, true);
				object_free_with_children(actor_unit_index, true);
			}
			else if (actor_swarm_handle != NONE)
				swarm_delete(actor_swarm_handle);
		}
		else
			swarm_delete(swarms.walk_datum);
	}
	*again = false;
	return deleted_creature_count;
}

