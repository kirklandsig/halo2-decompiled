// @flags /O2 /Gr
/* ACTOR_BEHAVIOR_SLOT_SEARCH.CPP: iterating the entries of an actor's slot memory
   (actor +0x194) of one type that have not expired */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"

// Returns the next unexpired invitation of the requested behavior type, or null when none remain.
// @retail 0x26f0c0
s_slot_memory_entry *joint_next_unexpired_invitation(s_slot_entry_iterator *iterator)
{
	s_slot_memory_entry *result = NULL;

	if (iterator->reference.unknown0 < 4)
	{
		if (iterator->reference.unknown0 == NONE)
			iterator->reference.unknown0 = 0;
		else
			iterator->reference.unknown0++;

		s_actor_view *actor = actor_get(iterator->actor_index);

		for (; iterator->reference.unknown0 < 4; iterator->reference.unknown0++)
		{
			s_slot_memory_entry *entry = &actor->memory[iterator->reference.unknown0];
			if (entry->type == iterator->reference.unknown2 && entry->time > g_game_time_globals->game_time)
			{
				result = entry;
				break;
			}
		}
	}

	return result;
}
