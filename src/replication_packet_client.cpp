// Routes received packet data and delivery reports to the three replication channels.
// Each entity channel tracks the changes still owed to one machine.

#include "base_definitions.h"
#include "globals.h"
#include "replication_entity_channel.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_packet_client.h"

// @flags /O2 /Gr

struct c_child;

struct s_block_item
{
	c_child *object;
	long unknown04;
};

struct s_block
{
	byte unknown00[0x3c];
	long count;
	long unknown40;
	s_block_item items[7];
	long unknown7c;
};

struct c_child
{
	virtual void v0(long, long) {}
	virtual bool v1(c_child *, long *) { return false; }
	virtual void v2() {}
	virtual void v3() {}
	virtual void v4() {}
	virtual long v5(dword, void *, long, s_block *, long *) { return 0; }
	virtual void v6(s_block *) {}
	virtual void v7(void *) {}
	virtual void v8(long, long) {}
};

struct s_request
{
	byte unknown00[0xc];
	long type;                      /* the mode of the stream, an e_bitstream_mode */
};

enum { k_maximum_received_blocks = 256 };

/* Reads the blocks of all channels before applying any of them. They are not applied after a read error or when
   the stream is only being skipped. All paths release the temporary payloads. */
// @retail 0x97d80
long c_replication_packet_client::v5(dword *source, s_request *request)
{
	s_block blocks[k_maximum_received_blocks];
	long starts[k_replication_packet_channel_count + 1];
	long error = 0;
	long total = 0;

	for (long i = 0; i < k_replication_packet_channel_count; i++)
	{
		c_child *child = ((c_child **)children)[i];
		starts[i] = total;
		if (child != 0 && error == 0)
		{
			long produced = 0;
			error = child->v5(*source, request, k_maximum_received_blocks - total, &blocks[total], &produced);
			total += produced;
		}
	}
	starts[k_replication_packet_channel_count] = total;

	if (error == 0 && request->type != _bitstream_mode_skipping)
	{
		for (long i = 0; i < k_replication_packet_channel_count; i++)
		{
			c_child *object = ((c_child **)children)[i];
			for (long j = starts[i], end_block = starts[i + 1]; j < end_block; j++)
				object->v6(&blocks[j]);
		}
	}

	for (long k = 0; k < total; k++)
	{
		s_block *block = &blocks[k];
		for (long j = 0; j < block->count; j++)
		{
			if (block->items[j].object != 0)
			{
				c_child *object = block->items[j].object;
				long result;
				if (!g_network_heap.allocator->allocator->get_info(object, &result))
					result = NONE;
				allocator_globals_release(g_network_heap.allocator, object);
				block->items[j].object = 0;
			}
		}
	}

	return error;
}

// Passes the packet key to each channel for acknowledgement.
// @retail 0x97f00
void c_replication_packet_client::v6(void *a)
{
	for (long i = 0; i < k_replication_packet_channel_count; i++)
	{
		c_child *child = (c_child *)children[i];
		if (child != 0)
			child->v7(a);
	}
}

// Reports the packet key and delivery result to each channel.
// @retail 0x97f30
void c_replication_packet_client::v7(long a, long b)
{
	long packet_key = *(volatile long *)&a;
	for (long i = 0; i < k_replication_packet_channel_count; i++)
	{
		c_child *child = (c_child *)children[i];
		if (child != 0)
			child->v8(packet_key, b);
	}
}

// Assigns the channel its bit in the shared deletion mask and clears its entity slots.
// @retail 0x97f60
void replication_entity_channel_initialize(s_handle_peers *t, long a, c_replication_entity_channel *self)
{
	self->table = t;
	long channel_bit = 1 << a;
	self->head = 0;
	self->shift = a;
	self->bit = channel_bit;
	self->node = 0;
	for (long i = 0; i < k_entity_slot_count; i++)
	{
		self->entries[i].handle = NONE;
		self->entries[i].dirty_fields = 0;
		self->entries[i].state = _replication_entity_absent;
		self->entries[i].next_active_index = NONE;
		self->entries[i].last_send_time = 0;
		self->entries[i].was_creation_sent = 0;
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

	long cleared = 0;
	s_handle_entry *entry = entries;
	for (long i = 0; i < k_entity_slot_count; i++, entry++)
	{
		if (entry->state != cleared)
		{
			long handle = entry->handle;
			s_handle_peer *item = &table->peers[handle & k_entity_index_mask];
			word mask = item->mask;
			if (mask & (1 << shift))
			{
				item->mask = mask & ~(1 << shift);
				s_handle_peers *t = table;
				if (t->peers[handle & k_entity_index_mask].mask == 0)
				{
					t->owner->free_entry(handle);
					byte *peer_flags = &t->peers[handle & k_entity_index_mask].flags;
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
