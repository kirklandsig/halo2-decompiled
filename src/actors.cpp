// @flags /O2 /Gr
/* A unit mirrors its actor's aggressive pursuit flag. The shared actor iterator can visit
   all actors or just the active ones. */

#include "base_definitions.h"
#include "ai_actor.h"
#include "squads.h"
#include "ai_actor_traversal.h"
#include "actors.h"

#define k_unit_aggressive_pursuit_flag 0x20

/* Turns aggressive pursuit on or off. For an actor with a unit (not a swarm), the unit's aggressive pursuit
   flag mirrors it, and each change clears has_triggered_pursuit. */
// @retail 0x1e4650
void actor_set_aggressive_pursuit(long actor_index, bool enabled)
{
	s_actor_datum *actor = actor_datum_get(actor_index);

	if (enabled != actor->is_aggressive_pursuit)
	{
		actor->is_aggressive_pursuit = enabled;
		if (!actor->swarm)
		{
			s_ai_object *unit = ai_object_get(actor->unit_index);
			dword *flags = &unit->unit_flags;
			if (enabled)
				*flags |= k_unit_aggressive_pursuit_flag;
			else
				*flags &= ~k_unit_aggressive_pursuit_flag;
			actor->has_triggered_pursuit = false;
		}
	}
}

/* Stores the next record in the iterator and returns false at the end. */
static inline bool actor_data_iterator_next(s_actor_iterator *iterator)
{
	byte *datum = data_iterator_next_inlined(&iterator->iterator);

	iterator->actor = datum;
	return datum != NULL;
}

/* Returns the next actor, passing over the ones that are not active if the iterator asks for that, or NULL
   at the end and while the ai is off. */
// @retail 0x1e46c0
void *actor_iterator_advance(s_actor_iterator *iterator)
{
	void *result = NULL;

	if (g_ai_shared_state->active)
	{
		while (actor_data_iterator_next(iterator))
		{
			s_actor_datum *actor = (s_actor_datum *)iterator->actor;

			if (!iterator->active_only || actor->is_awake)
			{
				result = actor;
				break;
			}
		}
		iterator->actor_index = iterator->iterator.datum_index;
	}
	return result;
}
