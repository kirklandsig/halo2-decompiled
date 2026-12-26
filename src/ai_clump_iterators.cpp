// @flags /O2 /Gr
/* Iterators visit the actors in a clump and each actor's prop references. */

#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "ai_clump_iterators.h"
#include "props.h"

// next_index links clump members. next_actor_index links squad members or unassigned actors.
CHECK_OFFSET(s_actor_view, next_index, 0x80);

// @retail 0x26bda0
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	iterator->next = clump->first_actor_index;
}

// Returns the next actor of the clump and keeps its index in the iterator, or returns null at the end.
// @retail 0x26bdd0
s_actor_view *clump_advance_member_walk(s_iterator *iterator)
{
	s_actor_view *actor = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		actor = (s_actor_view *)(g_actors->data + (index & 0xffff) * sizeof(s_actor_view));
		iterator->index = index;
		iterator->next = actor->next_index;
	}

	return actor;
}

// @retail 0x26be00
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	iterator->next = actor->first_prop_ref_index;
}

// Returns the actor's next prop reference and keeps its index in the iterator, or returns null at the end.
// @retail 0x26be30
s_prop_datum *actor_advance_contact_walk(s_iterator *iterator)
{
	s_prop_datum *node = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		node = (s_prop_datum *)(g_prop_references->data + (index & 0xffff) * sizeof(s_prop_datum));
		iterator->index = index;
		iterator->next = node->next_index;
	}

	return node;
}
