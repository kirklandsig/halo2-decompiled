/* Walk the actors of a clump or the props of an actor. */

#ifndef AI_CLUMP_ITERATORS_H
#define AI_CLUMP_ITERATORS_H

#include "slot_handler.h"

struct s_actor_view;
struct s_iterator;
struct s_prop_datum;

/* Start with clump_actor_iterator_begin in ai_clumps.h. Return the next member and record its index,
   or return NULL at the end. */
s_actor_view *__fastcall clump_advance_member_walk(s_iterator *iterator);

/* Starts a walk over the prop references of an actor. */
void __fastcall actor_prop_iterator_begin(long actor_index, s_iterator *iterator);

/* Returns the actor's next prop reference and keeps its index in the iterator, or returns NULL at the end. */
s_prop_datum *__fastcall actor_advance_contact_walk(s_iterator *iterator);

// The current and next actor indices are passed separately to match the original's code.
// clump_next_member takes an iterator record.
static inline s_actor_view *actor_search_next_clump_member(long &next, long &current)
{
	s_actor_view *member = NULL;
	if (next != NONE)
	{
		member = actor_get(next);
		current = next;
		next = member->next_index;
	}
	return member;
}

#endif
