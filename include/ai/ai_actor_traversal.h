/* Walk all actors in g_actors or just the ones that are awake. */

#ifndef AI_ACTOR_TRAVERSAL_H
#define AI_ACTOR_TRAVERSAL_H

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"

/* Each successful call to actor_iterator_advance stores the actor in actor and its datum index in actor_index. */
struct s_actor_iterator
{
	void *actor;
	s_record_pool_iterator iterator;
	bool active_only;
	long actor_index;
};

/* Starts a walk over all actors. With active_only set, the walk skips sleeping actors.
   Leaves the iterator untouched while AI is off. */
static inline void actor_iterator_initialize(s_actor_iterator *iterator, bool active_only)
{
	if (g_ai_shared_state->active)
	{
		iterator->iterator.data = g_actors;
		iterator->iterator.index = NONE;
		iterator->iterator.datum_index = NONE;
		iterator->active_only = active_only;
	}
}

/* Return the next matching actor and record its index. At the end, clear actor and set actor_index
   to NONE. While AI is inactive, return NULL without changing the iterator. */
void *actor_iterator_advance(s_actor_iterator *iterator);

#endif
