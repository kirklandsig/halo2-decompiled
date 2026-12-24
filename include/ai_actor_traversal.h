/* The walk over all actors (g_actors), or only the active ones. The step is in actors.cpp. While the ai is
   off, the start leaves the iterator unset and the step returns NULL. */

#ifndef AI_ACTOR_TRAVERSAL_H
#define AI_ACTOR_TRAVERSAL_H

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"

struct s_actor_iterator
{
	void *actor;
	s_record_pool_iterator iterator;
	bool active_only;
	long actor_index;
};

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

void *actor_iterator_advance(s_actor_iterator *iterator);

#endif
