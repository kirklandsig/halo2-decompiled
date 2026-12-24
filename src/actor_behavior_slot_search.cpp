// @flags /O2 /Gr
/* Walks the invitations to joint behaviors (ai_joint_behaviors.cpp) that an actor holds. It has room for
   four, and each names a behavior type, a joint and the game time at which it expires. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"

// Returns the next unexpired invitation of the requested behavior type, or null when none remain. The caller
// sets block_or_type to the type and entry_index to NONE; entry_index is then the index of the invitation.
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
