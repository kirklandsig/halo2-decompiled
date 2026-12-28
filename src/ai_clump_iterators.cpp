// @flags /O2 /Gr
/* A clump groups nearby teammates. These walks visit its actors and each actor's
   references to props, the group's shared records of objects and swarms. */

#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "ai_clump_iterators.h"
#include "props.h"

// next_clump_actor_index links clump members. next_actor_index links squad members or unassigned actors.
CHECK_OFFSET(s_actor_view, next_clump_actor_index, 0x80);

// Starts the member walk at the first actor in the clump.
// @retail 0x26bda0
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	iterator->next = clump->first_actor_index;
}

// Returns the next actor of the clump and keeps its index in the iterator, or returns null at the end.
// @retail 0x26bdd0
s_actor_view *clump_actor_iterator_step(s_iterator *iterator)
{
	s_actor_view *actor = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		actor = (s_actor_view *)(g_actors->data + (index & k_record_pool_index_mask) * sizeof(s_actor_view));
		iterator->index = index;
		iterator->next = actor->next_clump_actor_index;
	}

	return actor;
}

// Starts a walk over the actor's prop references at the first one on its list.
// actor_prop_iterator_step gives them one by one.
// @retail 0x26be00
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	iterator->next = actor->first_prop_ref_index;
}

// Returns the actor's next prop reference and keeps its index in the iterator, or returns null at the end.
// @retail 0x26be30
s_prop_datum *actor_prop_iterator_step(s_iterator *iterator)
{
	s_prop_datum *prop_ref = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		prop_ref = (s_prop_datum *)(g_prop_references->data + (index & k_record_pool_index_mask) * sizeof(s_prop_datum));
		iterator->index = index;
		iterator->next = prop_ref->next_index;
	}

	return prop_ref;
}
