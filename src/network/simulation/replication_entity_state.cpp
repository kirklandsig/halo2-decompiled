// @flags /O2 /Gr
// Tracks which entities a machine knows and counts the changes waiting to be sent.

#include "replication_entity_channel.h"

// Changes an entity's state on this channel, updates the active list and counts of pending work, and returns self.
// Does nothing if the state is unchanged. Only absent entities are off the list. For a known entity, a pending
// deletion takes precedence over dirty fields.
// @retail 0x99690
c_replication_entity_channel *replication_entity_set_state(c_replication_entity_channel *self, long handle, long new_state)
{
	long index = handle & k_entity_index_mask;
	short old_state = (short)self->entries[index].state;

	if (new_state == old_state)
		return self;
	s_replication_entity_slot *slot = &self->table->slots[index];

	// Remove this entity from the old count before counting it in the new state.
	if (old_state == _replication_entity_awaits_creation)
		self->pending_creation_count--;
	else if (old_state == _replication_entity_known)
	{
		if (slot->deletion_views & (1 << self->view_index))
			self->pending_deletion_count--;
		else if (self->entries[index].dirty_fields)
			self->pending_update_count--;
	}

	if (new_state == _replication_entity_awaits_creation)
		self->pending_creation_count++;
	else if (new_state == _replication_entity_known)
	{
		if (slot->deletion_views & (1 << self->view_index))
			self->pending_deletion_count++;
		else if (self->entries[index].dirty_fields)
			self->pending_update_count++;
	}

	// Unlink a departing slot, or put a newly active slot at the front.
	if (new_state == _replication_entity_absent)
	{
		self->entries[index].handle = NONE;
		if (self->first_active_index == index)
		{
			self->first_active_index = self->entries[index].next_active_index;
		}
		else
		{
			// The list has no back links. Find the slot that points here.
			long previous = 0;
			do
			{
				if (self->entries[previous].next_active_index == index)
				{
					self->entries[previous].next_active_index = self->entries[index].next_active_index;
					break;
				}
				previous++;
			}
			while (previous < k_entity_slot_count);
		}
		self->entries[index].next_active_index = (short)NONE;
		self->entries[index].was_creation_sent = 0;
	}
	else if (self->entries[index].state == _replication_entity_absent)
	{
		self->entries[index].handle = handle;
		self->entries[index].dirty_fields = 0;
		self->entries[index].last_send_time = 0;
		self->entries[index].next_active_index = (short)self->first_active_index;
		self->first_active_index = index;
	}
	self->entries[index].state = (short)new_state;
	return self;
}
