// @flags /O2 /Gr
// Tracks which entities a slot knows and counts the changes waiting to be sent.

#include "replication_entity_channel.h"

// An absent entity has no place in the active list, so entering or leaving that state removes or adds the slot there.
// A pending deletion takes precedence over dirty fields when counting work for a known entity.
// @retail 0x99690
c_replication_entity_channel *replication_entity_set_state(c_replication_entity_channel *self, long handle, long new_state)
{
	long i = handle & k_entity_index_mask;
	short old_state = (short)self->entries[i].state;

	if (new_state == old_state)
		return self;
	s_replication_entity_slot *slot = &self->table->slots[i];

	if (old_state == _replication_entity_awaits_creation)
		self->pending_creation_count--;
	else if (old_state == _replication_entity_known)
	{
		if (slot->deletion_views & (1 << self->view_index))
			self->pending_deletion_count--;
		else if (self->entries[i].dirty_fields)
			self->pending_update_count--;
	}

	if (new_state == _replication_entity_awaits_creation)
		self->pending_creation_count++;
	else if (new_state == _replication_entity_known)
	{
		if (slot->deletion_views & (1 << self->view_index))
			self->pending_deletion_count++;
		else if (self->entries[i].dirty_fields)
			self->pending_update_count++;
	}

	if (new_state == _replication_entity_absent)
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
			while (j < k_entity_slot_count);
		}
		self->entries[i].next_active_index = (short)NONE;
		self->entries[i].was_creation_sent = 0;
	}
	else if (self->entries[i].state == _replication_entity_absent)
	{
		self->entries[i].handle = handle;
		self->entries[i].dirty_fields = 0;
		self->entries[i].last_send_time = 0;
		self->entries[i].next_active_index = (short)self->first_active_index;
		self->first_active_index = i;
	}
	self->entries[i].state = (short)new_state;
	return self;
}
