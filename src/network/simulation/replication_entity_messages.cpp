// @flags /O2 /Ob1 /Gr
// Writes outgoing messages for the entity channel and applies received creations, deletions and updates.
// If a message would use space reserved for the rest of the packet, the writer rewinds the whole message,
// including all members of a chain (a set of linked entities that are created and deleted together).
// The owner is the simulation entity database, which writes an entity's data into a message and applies received data.
// Start at write_item for outgoing messages and at apply_block for received ones, both near the end.

#include "base_definitions.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include <string.h>
#include "simulation_entity_identifier.h"
#include "replication_entity_table.h"

// Remembers the position in the stream, so that what follows can be taken back.
// Keep the checkpoint store and increment separate for the original store order.
static inline void stream_push_position(s_bitstream *stream)
{
	stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
	stream->checkpoint_count++;
}

// Tells whether at least this many bits are left in the stream.
static inline bool stream_has_room(s_bitstream *stream, long bits)
{
	return (stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= bits;
}

/* Writes a creation and returns true if the owner writes all pending fields allowed at creation
   and the complete message leaves the reserved bits free.
   On failure it takes back the whole message and returns false. The other writers below do the same. */
// @retail 0x98620
bool replication_entity_write_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers,
	long reserved_bits)
{
	long handle = self->entries[index].handle;
	long written_fields = 0;
	stream_push_position(stream);
	bitstream_write_number(stream, _replication_entity_message_creation, k_replication_entity_message_bits);
	simulation_write_entity_identifier(handle, stream);
	dword pending_fields = self->entries[index].dirty_fields;
	if (self->table->owner->write_creation(handle, pending_fields, observers, stream, reserved_bits, &written_fields) &&
		(stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= reserved_bits)
	{
		stream->checkpoint_count--;
		replication_entity_record_creation_sent(self, handle);
		if (written_fields)
			replication_entity_record_update_sent(handle, self, written_fields);
		return true;
	}
	stream->bitstream_pop_saved_position(true);
	return false;
}

/* Writes a deletion and returns true if the message fits while leaving the reserved bits free.
   The only data after the message type is the handle of the entity to delete. */
// @retail 0x986d0
bool replication_entity_write_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream,
	long reserved_bits)
{
	bool result = false;
	long handle = self->entries[index].handle;
	stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
	stream->checkpoint_count++;
	bitstream_write_number(stream, _replication_entity_message_deletion, k_replication_entity_message_bits);
	simulation_write_entity_identifier(handle, stream);
	if (stream_has_room(stream, reserved_bits))
	{
		stream->checkpoint_count--;
		replication_entity_record_deletion_sent(self, handle);
		result = true;
	}
	else
		stream->bitstream_pop_saved_position(true);
	return result;
}

// Writes one creation message for the chain and returns true if the owner successfully writes
// every creation and its allowed pending fields and the message leaves the reserved bits free.
// @retail 0x98750
bool replication_entity_write_chain_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers,
	long reserved_bits)
{
	bool result = true;
	long handles[k_maximum_replication_chain_length];
	long count = 0;
	long handle = self->entries[index].handle;
	s_replication_entity_table *entities = self->table;
	while (handle != NONE)
	{
		handles[count] = handle;
		handle = entities->slots[handle & k_entity_index_mask].next_entity_handle;
		count++;
	}

	// The message gives the length less the two members that every chain has. Each member has its own field mask.
	long written_fields[k_maximum_replication_chain_length];
	memset(written_fields, 0, sizeof(written_fields));
	stream_push_position(stream);
	bitstream_write_number(stream, _replication_entity_message_chain_creation, k_replication_entity_message_bits);
	stream_write_checked(stream, count - k_minimum_replication_chain_length, k_replication_chain_length_bits);
	long i;
	for (i = 0; result && i < count; i++)
	{
		handle = handles[i];
		simulation_write_entity_identifier(handle, stream);
		if (result)
		{
			dword pending_fields = self->entries[handle & k_entity_index_mask].dirty_fields;
			s_replication_entity_table *table = self->table;
			if (table->owner->write_creation(handle, pending_fields, observers, stream, reserved_bits, &written_fields[i]))
			{
				result = true;
				continue;
			}
		}
		result = false;
	}

	// Only a complete chain can move into the packet awaiting acknowledgement.
	if (result && stream_has_room(stream, reserved_bits))
	{
		stream->checkpoint_count--;
		for (i = 0; i < count; i++)
		{
			replication_entity_record_creation_sent(self, handles[i]);
			if (written_fields[i])
				replication_entity_record_update_sent(handles[i], self, written_fields[i]);
		}
		return true;
	}
	stream->bitstream_pop_saved_position(true);
	return false;
}

/* Writes one deletion message for the chain and returns true if it fits while leaving the reserved bits free.
   It names every member from head to tail because the receiver must find the same chain in the same order. */
// @retail 0x988f0
bool replication_entity_write_chain_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream,
	long reserved_bits)
{
	bool written = false;
	long handles[k_maximum_replication_chain_length];
	long count = 0;
	s_replication_entity_table *entities = self->table;
	long handle = self->entries[index].handle;
	while (handle != NONE)
	{
		handles[count] = handle;
		handle = entities->slots[handle & k_entity_index_mask].next_entity_handle;
		count++;
	}
	stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
	stream->checkpoint_count++;
	bitstream_write_number(stream, _replication_entity_message_chain_deletion, k_replication_entity_message_bits);
	stream_write_checked(stream, count - k_minimum_replication_chain_length, k_replication_chain_length_bits);
	long i;
	for (i = 0; i < count; i++)
		simulation_write_entity_identifier(handles[i], stream);
	if (stream_has_room(stream, reserved_bits))
	{
		stream->checkpoint_count--;
		for (i = 0; i < count; i++)
			replication_entity_record_deletion_sent(self, handles[i]);
		written = true;
	}
	else
		stream->bitstream_pop_saved_position(true);
	return written;
}

/* Writes an entity update and returns true if the owner writes at least one field successfully
   and the reserved bits remain free. Records only the fields the owner actually writes. */
// @retail 0x989f0
bool replication_entity_write_update(c_replication_entity_channel *self, long index, s_bitstream *stream, long observers,
	long reserved_bits)
{
	long start_bit = stream->bit_position;
	long handle = self->entries[index].handle;
	long written_fields = 0;
	stream->checkpoints[stream->checkpoint_count] = start_bit;
	stream->checkpoint_count++;
	bitstream_write_number(stream, _replication_entity_message_update, k_replication_entity_message_bits);
	simulation_write_entity_identifier(handle, stream);
	// The dirty field mask is read after writing the entity identifier to match the original's code.
	dword pending_fields = *(volatile dword *)&self->entries[index].dirty_fields;
	if (self->table->owner->write_update(handle, pending_fields, observers, stream, reserved_bits, &written_fields) &&
		(stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= reserved_bits)
	{
		stream->checkpoint_count--;
		replication_entity_record_update_sent(handle, self, written_fields);
		return true;
	}
	stream->bitstream_pop_saved_position(true);
	return false;
}

// Empties a new packet record and returns it. Without a record it returns 0.
static __forceinline s_replication_sent_packet *replication_packet_entities_clear(s_replication_sent_packet *packet)
{
	if (packet)
	{
		packet->key = NONE;
		packet->operations = 0;
		packet->updates = 0;
		packet->next = 0;
		return packet;
	}
	return 0;
}

// Writes the message for one candidate, a change that list_candidates offered, into the packet and records it there
// if it fits. operation is an e_replication_entity_message. The first call for a packet
// also adds the packet's record to sent_packets, which remembers what it carried until delivery or loss.
// @retail 0x984d0
void c_replication_entity_channel::write_item(long index, long operation, long observers, long key, long stream, long reserved_bits)
{
	if (open_packet == 0)
	{
		// Keep the allocator retry inline here so the packet setup retains its load order.
		s_allocator_globals *globals = g_network_heap.allocator;
		s_replication_sent_packet *block = (s_replication_sent_packet *)globals->allocator->allocate(sizeof(s_replication_sent_packet), 0, 0);
		if (block == 0)
		{
			globals->allocator->compact(0);
			block = (s_replication_sent_packet *)globals->allocator->allocate(sizeof(s_replication_sent_packet), 0, 0);
		}
		if (block != 0)
		{
			globals->count++;
		}
		block = replication_packet_entities_clear(block);
		open_packet = block;
		if (open_packet != 0)
		{
			open_packet->key = key;
			open_packet->operations = 0;
			open_packet->updates = 0;
			open_packet->next = 0;
			s_replication_sent_packet **link = &sent_packets;
			while (*link != 0)
				link = &(*link)->next;
			*link = open_packet;
		}
		else
			has_allocation_error = true;
	}

	// The candidate carries a slot index. Each writer sends its full handle.
	if (!has_allocation_error)
	{
		switch (operation)
		{
		case _replication_entity_message_creation:
			replication_entity_write_creation(this, (s_bitstream *)stream, index, observers, reserved_bits);
			break;
		case _replication_entity_message_deletion:
			replication_entity_write_deletion(this, index, (s_bitstream *)stream, reserved_bits);
			break;
		case _replication_entity_message_chain_creation:
			replication_entity_write_chain_creation(this, (s_bitstream *)stream, index, observers, reserved_bits);
			break;
		case _replication_entity_message_chain_deletion:
			replication_entity_write_chain_deletion(this, index, (s_bitstream *)stream, reserved_bits);
			break;
		case _replication_entity_message_update:
			replication_entity_write_update(this, index, (s_bitstream *)stream, observers, reserved_bits);
			break;
		default:
			__assume(0);
		}
	}
}

// Ends the entity messages of a packet. Clearing open_packet starts a fresh record on the next packet.
// @retail 0x98aa0
void c_replication_entity_channel::write_terminator(long key, s_bitstream *stream)
{
	bitstream_write_number(stream, _replication_entity_message_end, k_replication_entity_message_bits);
	open_packet = 0;
}

// Applies a received message. A creation can displace old occupants even if another
// member of the chain prevents the new creation. Accepted creations take ownership of their payloads.
// The console applies an update without another check. read_blocks took it with the full handle of a known entity,
// but an earlier block of the same packet can still remove or replace that entity.
// The port skips the update if the identifier or state size no longer matches.
// @retail 0x98fb0
void c_replication_entity_channel::apply_block(s_replication_entity_block *block)
{
	long entity_handle = block->first_handle;
	long slot = entity_handle & k_entity_index_mask;
	switch (block->type)
	{
	case _replication_entity_message_creation:
	case _replication_entity_message_chain_creation:
	{
		// Check every slot, even after a conflict rules out this chain.
		// Each member occupies two consecutive payload items, creation data followed by state.
		bool may_create = true;
		for (long validation_index = 0; validation_index < block->info.count; validation_index++)
		{
			if (!replication_entity_replace_older(this, block->info.handles[validation_index],
				block->info.entity_type_list[validation_index],
				&block->data.payloads[validation_index * k_items_per_creation]))
				may_create = false;
		}
		if (!may_create)
			return;

		// A single entity takes its slot here. replication_table_add_chain installs all the linked slots.
		if (block->info.count == 1)
		{
			long item_count = block->count;
			long update_mask = block->info.update_masks[0];
			long entity_type = block->info.entity_type_list[0];
			s_replication_entity_table *entities = table;
			entities->slots[slot].flags = _replication_slot_used_flag;
			entities->slots[slot].sequence = (byte)((dword)entity_handle >> k_entity_salt_shift);
			entities->slots[slot].deletion_views = 0;
			entities->owner->create(entity_handle, entity_type, update_mask, item_count, &block->data);
		}
		else
		{
			// The chain takes one creation record per pair of payloads.
			replication_table_add_chain(table, block->info.count, (long const *)block->info.handles,
				(long const *)block->info.entity_type_list, (long const *)block->info.update_masks,
				(s_replication_entity_creation *)&block->data);
		}
		for (long member_index = 0; member_index < block->info.count; member_index++)
			replication_entity_set_state(this, block->info.handles[member_index], _replication_entity_known);
		break;
	}
	case _replication_entity_message_deletion:
	case _replication_entity_message_chain_deletion:
	{
		// Reject stale deletions. For a chain, every handle must still match in order.
		if (entries[slot].state != _replication_entity_absent && entries[slot].handle == entity_handle &&
			entries[slot].state == _replication_entity_known)
		{
			if (block->type == _replication_entity_message_deletion)
			{
				if (!(table->slots[slot].flags & (_replication_slot_chain_head_flag | _replication_slot_chain_member_flag)))
				{
					replication_entity_set_state(this, entity_handle, _replication_entity_absent);
					replication_table_release(table, entity_handle);
				}
			}
			else if (table->slots[slot].flags & _replication_slot_chain_head_flag)
			{
				long chain[k_maximum_replication_chain_length];
				long chain_count = replication_table_get_chain(table, entity_handle, chain);
				__assume(chain_count <= k_maximum_replication_chain_length);
				if (block->info.count == chain_count &&
					memcmp(block->info.handles, chain, block->info.count * sizeof(long)) == 0)
				{
					for (long member_index = 0; member_index < block->info.count; member_index++)
						replication_entity_set_state(this, block->info.handles[member_index], _replication_entity_absent);
					replication_table_release_chain(table, block->info.count, (long const *)block->info.handles);
				}
			}
		}
		break;
	}
	case _replication_entity_message_update:
	{
		s_replication_entity_table *entities = table;
		entities->owner->apply_update(entity_handle, block->info.update_masks[0], block->count, &block->data);
		break;
	}
	default:
		__assume(0);
	}
}
