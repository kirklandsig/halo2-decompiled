// @flags /O2 /Ob1 /arch:SSE /Gr
// The step of the garbage collection that deletes swarms. g_object_garbage_collection_table has it among the
// steps for a critical shortage of object memory.

#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "data_array.h"
#include "data_iterator.h"
#include "swarm_garbage_collection.h"
#include "actor_lifecycle.h"
#include "object_attachment.h"
#include "swarm.h"

// A walk over all swarms. It finds none while the AI is inactive.
struct s_swarm_datum_walk
{
	s_data_datum_iterator iterator;
	long swarm_handle;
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
PRIVATE __forceinline s_swarm *swarm_datum_walk_next(s_swarm_datum_walk *walk, bool ai_active)
{
	s_swarm *swarm = NULL;

	if (ai_active)
	{
		if (data_datum_iterator_next_inlined(&walk->iterator))
			swarm = (s_swarm *)walk->iterator.datum;
		walk->swarm_handle = walk->iterator.datum_index;
	}
	return swarm;
}

// Removes swarms without actors and those whose actors are asleep with a recorded deactivation time.
// Removes those actors too. Returns the sum of the selected swarms' creature counts.
// @retail 0x1c8560
long __stdcall garbage_delete_swarms(long level, void *buffer, long size, bool *again, void *unused, long unused_size)
{
	long deleted_creature_count = 0;
	s_swarm_datum_walk swarms;
	s_swarm *swarm;

	swarm_datum_walk_new(&swarms);
	while ((swarm = swarm_datum_walk_next(&swarms, g_ai_shared_state->active)) != NULL)
	{
		long swarm_actor_index = swarm->actor_index;
		if (swarm_actor_index != NONE)
		{
			s_actor_view *actor = actor_get(swarm_actor_index);
			if (actor->is_awake || actor->deactivation_time == NONE)
				continue;
		}
		deleted_creature_count += swarm->creature_count;
		if (swarm_actor_index != NONE)
		{
			// Read the actor again and save its links before removing it.
			// Save both indices before removing the actor, which unlinks its unit or swarm.
			s_actor_view *swarm_actor = actor_get(swarm_actor_index);
			long own_unit_index = swarm_actor->unit_index;
			long actor_swarm_handle = swarm_actor->swarm_index;
			actor_remove_and_adjust_drops(swarm_actor_index);
			if (own_unit_index != NONE)
			{
				object_prepare_for_freeing(own_unit_index, true);
				object_free_with_children(own_unit_index, true);
			}
			else if (actor_swarm_handle != NONE)
				swarm_delete(actor_swarm_handle);
		}
		else
			swarm_delete(swarms.swarm_handle);
	}
	*again = false;
	return deleted_creature_count;
}
