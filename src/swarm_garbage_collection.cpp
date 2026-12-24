#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "data_array.h"
#include "data_iterator.h"
// @flags /O2 /Ob1 /arch:SSE /Gr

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
void __stdcall swarm_delete(long arg_0);

/* walks the swarms of g_swarms, only while the ai is active */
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

/* the next swarm while the ai is active, or NULL */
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

// Removes eligible swarms in one pass and returns the combined count of their creatures.
// @retail 0x1c8560
long __stdcall garbage_delete_swarms(long arg_0, void *arg_1, long arg_2, bool *arg_3, void *arg_4, long arg_5)
{
	long local_0 = 0;
	s_swarm_datum_walk swarms;
	s_swarm_collection_record *swarm;

	swarm_datum_walk_new(&swarms);
	while ((swarm = swarm_datum_walk_next(&swarms, g_ai_shared_state->active)) != NULL)
	{
		long local_7 = swarm->actor_index;
		if (local_7 != NONE)
		{
			s_actor_view *actor = actor_get(local_7);
			if (actor->receives_updates || *(long *)((byte *)actor + 0x10) == NONE)
				continue;
		}
		local_0 += swarm->creature_count;
		if (local_7 != NONE)
		{
			s_actor_view *local_4 = actor_get(local_7);
			long local_5 = local_4->unit_index;
			long local_6 = *(long *)((byte *)local_4 + 0x1c);
			actor_remove_and_adjust_drops(local_7);
			if (local_5 != NONE)
			{
				object_prepare_for_freeing(local_5, true);
				object_free_with_children(local_5, true);
			}
			else if (local_6 != NONE)
				swarm_delete(local_6);
		}
		else
			swarm_delete(swarms.walk_datum);
	}
	*arg_3 = false;
	return local_0;
}

