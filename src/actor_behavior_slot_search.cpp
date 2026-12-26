// @flags /O2 /Gr
#include "ai_joint_behaviors.h"

// Set block_or_type to the behavior and entry_index to NONE before the first call.
// Each call advances to the next invitation that has yet to expire.
// @retail 0x26f0c0
s_slot_memory_entry *joint_next_unexpired_invitation(s_slot_entry_iterator *iterator)
{
	s_slot_memory_entry *result = NULL;

	if (iterator->reference.entry_index < k_maximum_joint_invitations)
	{
		if (iterator->reference.entry_index == NONE)
			iterator->reference.entry_index = 0;
		else
			iterator->reference.entry_index++;

		s_actor_view *actor = actor_get(iterator->actor_index);

		for (; iterator->reference.entry_index < k_maximum_joint_invitations; iterator->reference.entry_index++)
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
