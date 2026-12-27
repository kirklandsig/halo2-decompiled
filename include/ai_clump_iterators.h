/* Walk the actors of a clump, or one actor's references to the clump's props.
   A clump is a group of nearby actors on the same team. Its props are shared records of known
   objects or swarms. Each actor has its own list of references, which can include unnoticed props. */

#ifndef AI_CLUMP_ITERATORS_H
#define AI_CLUMP_ITERATORS_H

#include "slot_handler.h"

struct s_actor_view;
struct s_iterator;
struct s_prop_datum; /* One actor's reference to a prop. */

/* Returns the next actor of the clump and keeps its index in the iterator, or returns NULL at the end.
   clump_actor_iterator_begin in ai_clumps.h starts the walk. */
s_actor_view *__fastcall clump_advance_member_walk(s_iterator *iterator);

/* Starts a walk over the prop references of an actor. actor_advance_contact_walk gives them one by one. */
void __fastcall actor_prop_iterator_begin(long actor_index, s_iterator *iterator);

/* Returns the actor's next prop reference and keeps its index in the iterator, or returns NULL at the end. */
s_prop_datum *__fastcall actor_advance_contact_walk(s_iterator *iterator);

// Returns the actor whose index is in next and moves both indices on, or returns NULL at the end of the clump.
// Start with next at the clump's first_actor_index. clump_next_member in slot_handler.h does the same with an
// iterator record. The two indices are separate here to match the original's code.
static inline s_actor_view *actor_search_next_clump_member(long &next, long &current)
{
	s_actor_view *member = NULL;
	if (next != NONE)
	{
		member = actor_get(next);
		current = next;
		next = member->next_clump_actor_index;
	}
	return member;
}

#endif
