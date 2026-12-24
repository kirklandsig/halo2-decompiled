// @flags /O2 /Gr
// Tracks which entities a peer knows and counts the changes waiting to be sent.
// States 0 through 4 mean absent, awaiting creation, creation sent, known and deletion sent.

#include "replication_entity_channel.h"

// The index is a full handle. Entering or leaving state zero removes or adds the slot in the active list.
// A pending deletion takes precedence over dirty fields when counting work for a known entity.
// @retail 0x99690
c_replication_entity_channel *replication_entity_set_state(c_replication_entity_channel *self, long index, long new_state)
{
	long i = index & 0x3ff;
	short old_state = (short)self->entries[i].state;

	if (new_state == old_state)
		return self;
	s_handle_peer *peer = &self->table->peers[i];

	if (old_state == 1)
		self->pending_creation_count--;
	else if (old_state == 3)
	{
		if (peer->mask & (1 << self->shift))
			self->pending_deletion_count--;
		else if (self->entries[i].dirty_fields)
			self->pending_update_count--;
	}

	if (new_state == 1)
		self->pending_creation_count++;
	else if (new_state == 3)
	{
		if (peer->mask & (1 << self->shift))
			self->pending_deletion_count++;
		else if (self->entries[i].dirty_fields)
			self->pending_update_count++;
	}

	if (new_state == 0)
	{
		self->entries[i].handle = NONE;
		if (self->first_active_index == i)
		{
			self->first_active_index = self->entries[i].next_active_index;
		}
		else
		{
			long j = 0;
			do
			{
				if (self->entries[j].next_active_index == i)
				{
					self->entries[j].next_active_index = self->entries[i].next_active_index;
					break;
				}
				j++;
			}
			while (j < 0x400);
		}
		self->entries[i].next_active_index = (short)NONE;
		self->entries[i].was_creation_sent = 0;
	}
	else if (self->entries[i].state == 0)
	{
		self->entries[i].handle = index;
		self->entries[i].dirty_fields = 0;
		self->entries[i].last_send_time = 0;
		self->entries[i].next_active_index = (short)self->first_active_index;
		self->first_active_index = i;
	}
	self->entries[i].state = (short)new_state;
	return self;
}
