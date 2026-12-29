// Routes received packet data and delivery reports to the three replication channels: events, entities and controls.
// Start at read_packet. The second half sets up and empties the entity channel, which tracks the changes still owed to
// one machine.

#include "base_definitions.h"
#include "globals.h"
#include "replication_entity_channel.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_packet_client.h"

// @flags /O2 /Gr

enum { k_maximum_received_blocks = 256 };

/* The methods follow the order in c_view_replicator. Only packet_retired is called through this class.
   It takes is_delivered as a long instead of a bool to match the original's code. */
class c_packet_retired_view
{
public:
	virtual void has_pending_work() = 0;
	virtual void list_candidates() = 0;
	virtual void get_terminator_bits() = 0;
	virtual void write_item() = 0;
	virtual void write_terminator() = 0;
	virtual void read_blocks() = 0;
	virtual void apply_block() = 0;
	virtual void packet_delivered() = 0;
	virtual void packet_retired(long key, long is_delivered) = 0;
};

/* Reads the part of every channel from a packet and then applies them. Returns an e_replication_read_error. After an
   error it reads no further and applies nothing. In the stream's skipping mode a good packet is not applied either.
   Releases the payloads that nobody took over in every case. */
// @retail 0x97d80
long c_replication_packet_client::read_packet(dword *sequence, s_bitstream *stream)
{
	s_replication_receive_block blocks[k_maximum_received_blocks];
	long starts[k_packet_channel_count + 1];
	long error = _replication_read_ok;
	long total = 0;

	// Record the start of each channel in the shared block array.
	for (long channel_index = 0; channel_index < k_packet_channel_count; channel_index++)
	{
		c_view_replicator *child = children[channel_index];
		starts[channel_index] = total;
		if (child != 0 && error == _replication_read_ok)
		{
			long produced = 0;
			error = child->read_blocks(*sequence, stream,
				k_maximum_received_blocks - total, &blocks[total], &produced);
			total += produced;
		}
	}
	starts[k_packet_channel_count] = total;

	// In skipping mode the reads advance the stream without changing the simulation.
	if (error == _replication_read_ok && stream->mode != _bitstream_mode_skipping)
	{
		for (long channel_index = 0; channel_index < k_packet_channel_count; channel_index++)
		{
			c_view_replicator *child = children[channel_index];
			for (long block = starts[channel_index], end_block = starts[channel_index + 1]; block < end_block; block++)
				child->apply_block(&blocks[block]);
		}
	}

	// Applying a block clears the pointers to payloads it takes over. Free everything left, even on a read error.
	for (long block_index = 0; block_index < total; block_index++)
	{
		s_replication_receive_block *block = &blocks[block_index];
		for (long item = 0; item < block->count; item++)
		{
			if (block->items[item].data != 0)
			{
				void *payload = block->items[item].data;
				// The network heap queries each block before release, even though this caller ignores the answer.
				long allocation_info;
				if (!g_network_heap.allocator->allocator->get_info(payload, &allocation_info))
					allocation_info = NONE;
				allocator_globals_release(g_network_heap.allocator, payload);
				block->items[item].data = 0;
			}
		}
	}

	return error;
}

// Reports delivery while an older packet still waits. packet_retired reports the same packet later in send order.
// The game registers this client only for the final report. packet_key holds the packet's sequence number.
// @retail 0x97f00
void c_replication_packet_client::packet_delivered(void *packet_key)
{
	for (long channel_index = 0; channel_index < k_packet_channel_count; channel_index++)
	{
		c_view_replicator *child = children[channel_index];
		if (child != 0)
			child->packet_delivered(packet_key);
	}
}

// Tells each channel that the packet with this key has arrived or is lost.
// @retail 0x97f30
void c_replication_packet_client::packet_retired(long sequence, long was_delivered)
{
	// The full sequence number is read before the channel loop to match the original's code.
	long packet_key = *(volatile long *)&sequence;
	for (long channel_index = 0; channel_index < k_packet_channel_count; channel_index++)
	{
		c_packet_retired_view *child = (c_packet_retired_view *)children[channel_index];
		if (child != 0)
			child->packet_retired(packet_key, was_delivered);
	}
}

// Prepares an entity channel that knows no entity and does not send yet. view_index gives it its bit in the deletion
// masks of the shared table.
// @retail 0x97f60
void replication_entity_channel_initialize(s_replication_entity_table *table, long view_index,
	c_replication_entity_channel *self)
{
	self->table = table;
	long view_bit = 1 << view_index;
	self->sent_packets = 0;
	self->view_index = view_index;
	self->view_bit = view_bit;
	self->open_packet = 0;
	for (long slot = 0; slot < k_entity_slot_count; slot++)
	{
		self->entries[slot].handle = NONE;
		self->entries[slot].dirty_fields = 0;
		self->entries[slot].state = _replication_entity_absent;
		self->entries[slot].next_active_index = NONE;
		self->entries[slot].last_send_time = 0;
		self->entries[slot].was_creation_sent = 0;
	}
	self->first_active_index = NONE;
	self->pending_creation_count = 0;
	self->acknowledged_creation_count = 0;
	self->pending_deletion_count = 0;
	self->completed_deletion_count = 0;
	self->pending_update_count = 0;
	self->acknowledged_update_count = 0;
	self->can_send = false;
	self->has_allocation_error = false;
	self->is_initialized = true;
}

// Makes the channel forget every entity. Treats outstanding packets as lost and drops this channel's claim on each
// deleted entity. The last channel waiting for a deletion releases the handle.
// The reset leaves both deletion counters as they stand after packet loss.
// @retail 0x97fe0
void c_replication_entity_channel::release_all_entities()
{
	while (sent_packets != 0)
		packet_retired(sent_packets->key, false);

	/* One zero serves for _replication_entity_absent and for the flag. */
	long cleared = 0;
	s_replication_channel_entity *entry = entries;
	for (long slot = 0; slot < k_entity_slot_count; slot++, entry++)
	{
		if (entry->state != cleared)
		{
			long handle = entry->handle;
			s_replication_entity_slot *slot_state = &table->slots[handle & k_entity_index_mask];
			word deletion_mask = slot_state->deletion_views;
			if (deletion_mask & (1 << view_index))
			{
				slot_state->deletion_views = deletion_mask & ~(1 << view_index);
				s_replication_entity_table *entities = table;
				if (entities->slots[handle & k_entity_index_mask].deletion_views == 0)
				{
					entities->owner->free_entry(handle);
					byte *slot_flags = &entities->slots[handle & k_entity_index_mask].flags;
					*slot_flags &= (byte)~_replication_slot_used_flag;
				}
			}
			entry->state = (short)cleared;
			entry->handle = NONE;
			entry->next_active_index = NONE;
			entry->was_creation_sent = (word)cleared;
		}
	}

	pending_creation_count = 0;
	acknowledged_creation_count = 0;
	pending_update_count = 0;
	acknowledged_update_count = 0;
	first_active_index = NONE;
}

// Adds fields to those that wait to be sent for an entity, even before its creation. Only a known entity with no
// dirty fields or pending deletion adds to the pending update count. Even an empty mask can raise it.
// @retail 0x980d0
void c_replication_entity_channel::mark_entity_changed(long handle, dword changed_fields)
{
	long index = handle & k_entity_index_mask;
	s_replication_channel_entity *entry = &entries[index];
	if (entry->state == _replication_entity_known)
	{
		if (!((1 << view_index) & table->slots[index].deletion_views) && entry->dirty_fields == 0)
			pending_update_count++;
	}
	entry->dirty_fields |= changed_fields;
}

// Tells whether a creation, update or deletion waits to be sent. Always false while the channel cannot send.
// @retail 0x98120
bool c_replication_entity_channel::has_pending_work()
{
	bool result = false;
	if (can_send)
		result = (pending_deletion_count != 0) | (pending_update_count != 0) | (pending_creation_count != 0);
	return result;
}
