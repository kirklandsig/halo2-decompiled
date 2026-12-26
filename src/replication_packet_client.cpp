// Routes received packet data and delivery reports to the three replication channels.
// Each entity channel tracks the changes still owed to one machine.

#include "base_definitions.h"
#include "globals.h"
#include "replication_entity_channel.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_packet_client.h"

// @flags /O2 /Gr

// This view passes the delivery result as a long. c_view_replicator takes a bool.
struct c_packet_channel
{
	virtual bool has_pending_changes() = 0;
	virtual long list_candidates(long observers, long capacity, void *entries) = 0;
	virtual long terminator_bits() = 0;
	virtual void write_candidate(s_replication_event_node *node, long operation, long observers, long key,
		s_bitstream *stream, long reserved_bits) = 0;
	virtual void end_channel(long key, s_replication_stream_cursor *stream) = 0;
	virtual long read_blocks(dword key, s_bitstream *stream, long capacity,
		s_replication_receive_block *blocks, long *count) = 0;
	virtual void apply_block(s_replication_receive_block *block) = 0;
	virtual void acknowledge_packet(void *packet_key) = 0;
	virtual void report_delivery(long packet_key, long was_delivered) = 0;
};

enum { k_maximum_received_blocks = 256 };

/* The packet reader shares its signature with the connection client. The request is the input stream.
   Read all channels before applying any changes, then release the payloads even on an error. */
// @retail 0x97d80
long c_replication_packet_client::v5(dword *sequence, s_request *request)
{
	s_replication_receive_block blocks[k_maximum_received_blocks];
	long starts[k_replication_packet_channel_count + 1];
	long error = _replication_read_ok;
	long total = 0;

	// Record the start of each channel in the shared block array.
	for (long channel_index = 0; channel_index < k_replication_packet_channel_count; channel_index++)
	{
		c_packet_channel *child = ((c_packet_channel **)children)[channel_index];
		starts[channel_index] = total;
		if (child != 0 && error == _replication_read_ok)
		{
			long produced = 0;
			error = child->read_blocks(*sequence, (s_bitstream *)request,
				k_maximum_received_blocks - total, &blocks[total], &produced);
			total += produced;
		}
	}
	starts[k_replication_packet_channel_count] = total;

	// Apply only a complete packet, in channel order.
	if (error == _replication_read_ok && ((s_bitstream *)request)->mode != _bitstream_mode_skipping)
	{
		for (long channel_index = 0; channel_index < k_replication_packet_channel_count; channel_index++)
		{
			c_packet_channel *child = ((c_packet_channel **)children)[channel_index];
			for (long block = starts[channel_index], end_block = starts[channel_index + 1]; block < end_block; block++)
				child->apply_block(&blocks[block]);
		}
	}

	// Each channel can leave allocated payloads behind even on a failed read.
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

// Passes the packet key to each channel for acknowledgement.
// @retail 0x97f00
void c_replication_packet_client::acknowledge_packet(void *packet_key)
{
	for (long channel_index = 0; channel_index < k_replication_packet_channel_count; channel_index++)
	{
		c_packet_channel *child = (c_packet_channel *)children[channel_index];
		if (child != 0)
			child->acknowledge_packet(packet_key);
	}
}

// Reports the packet key and delivery result to each channel.
// @retail 0x97f30
void c_replication_packet_client::report_delivery(long sequence, long was_delivered)
{
	// Keep the full argument load before walking the channels.
	long packet_key = *(volatile long *)&sequence;
	for (long channel_index = 0; channel_index < k_replication_packet_channel_count; channel_index++)
	{
		c_packet_channel *child = (c_packet_channel *)children[channel_index];
		if (child != 0)
			child->report_delivery(packet_key, was_delivered);
	}
}

// Assigns the channel its bit in the shared deletion mask and clears its entity slots.
// @retail 0x97f60
void replication_entity_channel_initialize(s_handle_peers *peers, long channel_index, c_replication_entity_channel *self)
{
	self->table = peers;
	long channel_bit = 1 << channel_index;
	self->head = 0;
	self->shift = channel_index;
	self->bit = channel_bit;
	self->node = 0;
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

// Treats outstanding packets as lost and drops this channel's claim on each deleted entity.
// The last channel waiting for a deletion releases the handle.
// The reset leaves both deletion counters as they stand after packet loss.
// @retail 0x97fe0
void c_replication_entity_channel::release_all_entities()
{
	while (head != 0)
		v8(head->handle, false);

	long cleared = _replication_entity_absent;
	s_handle_entry *entry = entries;
	for (long slot = 0; slot < k_entity_slot_count; slot++, entry++)
	{
		if (entry->state != cleared)
		{
			long handle = entry->handle;
			s_handle_peer *peer = &table->peers[handle & k_entity_index_mask];
			word mask = peer->mask;
			if (mask & (1 << shift))
			{
				peer->mask = mask & ~(1 << shift);
				s_handle_peers *peer_table = table;
				if (peer_table->peers[handle & k_entity_index_mask].mask == 0)
				{
					peer_table->owner->free_entry(handle);
					byte *peer_flags = &peer_table->peers[handle & k_entity_index_mask].flags;
					*peer_flags &= (byte)~_replication_slot_used_flag;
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

// Counts a new pending update only if the known entity has no earlier changes or pending deletion.
// @retail 0x980d0
void c_replication_entity_channel::mark_entity_changed(long handle, dword mask)
{
	long index = handle & k_entity_index_mask;
	s_handle_entry *entry = &entries[index];
	if (entry->state == _replication_entity_known)
	{
		if (!((1 << shift) & table->peers[index].mask) && entry->dirty_fields == 0)
			pending_update_count++;
	}
	entry->dirty_fields |= mask;
}

// Reports pending work only while the channel can send.
// @retail 0x98120
bool c_replication_entity_channel::v0()
{
	bool result = false;
	if (can_send)
		result = (pending_deletion_count != 0) | (pending_update_count != 0) | (pending_creation_count != 0);
	return result;
}
