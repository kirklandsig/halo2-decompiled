// @flags /O2 /Gr
// Walks an actor's invitations to joint behaviors, which several actors carry out together.
// The slots in the file's name are the actor's places for invitations, not the slots of its running behaviors.
#include "ai_joint_behaviors.h"

// Returns the actor's next unexpired invitation to a particular joint behavior, or NULL when none remains.
// Set actor_index, put the behavior type in reference.block_or_type and start reference.entry_index at NONE.
// When it finds one, reference.entry_index is that invitation's index in the actor's list. Pass this index to
// joint_accept_invitation or joint_decline. An invitation no longer counts on its expiration tick.
// @retail 0x26f0c0
s_joint_invitation *joint_next_unexpired_invitation(s_slot_entry_iterator *iterator)
{
	s_joint_invitation *result = NULL;

	if (iterator->reference.entry_index < k_maximum_joint_invitations)
	{
		if (iterator->reference.entry_index == NONE)
			iterator->reference.entry_index = 0;
		else
			iterator->reference.entry_index++;

		s_actor_view *actor = actor_get(iterator->actor_index);

		for (; iterator->reference.entry_index < k_maximum_joint_invitations; iterator->reference.entry_index++)
		{
			s_joint_invitation *entry = &actor->joint_invitations[iterator->reference.entry_index];
			if (entry->type == iterator->reference.block_or_type && entry->expiration_time > g_game_time_globals->game_time)
			{
				result = entry;
				break;
			}
		}
	}

	return result;
}
