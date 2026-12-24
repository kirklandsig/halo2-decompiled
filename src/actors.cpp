// @flags /O2 /Gr
/* ACTORS.CPP: the actor functions built without SSE code (the rest are in
   src/actors_sse.cpp): an actor flag its unit mirrors, and the actor
   iterator (12 callers, among them the props code's prop_tracking_reclaim_inactive) */

#include "base_definitions.h"
#include "ai_actor.h"
#include "squads.h"
#include "ai_actor_traversal.h"

/* sets the actor's flag at +0x225; a unit actor (not a swarm) mirrors it in
   its unit's flags (+0x134 bit 0x20) and clears its flag at +0x226 */
// @retail 0x1e4650
void actor_set_aggressive_pursuit(long actor_index, bool value)
{
	s_actor_datum *actor = actor_datum_get(actor_index);

	if (value != actor->is_aggressive_pursuit)
	{
		actor->is_aggressive_pursuit = value;
		if (!actor->swarm)
		{
			s_ai_object *unit = ai_object_get(actor->unit_index);
			dword *flags = &unit->unit_flags;
			if (value)
				*flags |= 0x20;
			else
				*flags &= ~0x20;
			actor->has_triggered_pursuit = false;
		}
	}
}

/* the next datum of the iterator's data array, kept in the iterator */
static inline bool actor_data_iterator_next(s_actor_iterator *iterator)
{
	byte *datum = data_iterator_next_inlined(&iterator->iterator);

	iterator->actor = datum;
	return datum != 0;
}

/* the next actor (only active ones if the iterator asks for them) */
// @retail 0x1e46c0
void *actor_iterator_advance(s_actor_iterator *iterator)
{
	void *result = NULL;

	if (g_ai_shared_state->active)
	{
		while (actor_data_iterator_next(iterator))
		{
			s_actor_datum *actor = (s_actor_datum *)iterator->actor;

			if (!iterator->active_only || actor->active)
			{
				result = actor;
				break;
			}
		}
		iterator->actor_index = iterator->iterator.datum_index;
	}
	return result;
}
