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

	if (iterator->reference.entry_index < 4)
	{
		if (iterator->reference.entry_index == NONE)
			iterator->reference.entry_index = 0;
		else
			iterator->reference.entry_index++;

		s_actor_view *actor = actor_get(iterator->actor_index);

		for (; iterator->reference.entry_index < 4; iterator->reference.entry_index++)
		{
			s_slot_memory_entry *entry = &actor->memory[iterator->reference.entry_index];
			if (entry->type == iterator->reference.block_or_type && entry->time > g_game_time_globals->game_time)
			{
				result = entry;
				break;
			}
		}
	}

	return result;
}
