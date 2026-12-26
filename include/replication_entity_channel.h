/* Each channel tracks which entities one machine knows about and which changes still need delivery.
   The channels share a handle table and keep separate records for packets awaiting acknowledgement. */

#ifndef REPLICATION_ENTITY_CHANNEL_H
#define REPLICATION_ENTITY_CHANNEL_H

#include "base_definitions.h"
#include "bitstream.h"
#include "globals.h"
#include "simulation_entity_identifier.h"
#include "simulation_entity_table.h"
#include <stddef.h>

enum
{
	k_replication_entity_channel_count = 15,       /* one for each other machine */
	k_minimum_replication_chain_length = 2,
	k_maximum_replication_chain_length = 4
};

/* What one machine knows about an entity (s_replication_channel_entity::state). */
enum e_replication_entity_state
{
	_replication_entity_absent,
	_replication_entity_awaits_creation,
	_replication_entity_creation_sent,
	_replication_entity_known,
	_replication_entity_deletion_sent
};

/* The messages of the entity channel. Each starts with its number, in three bits. A chain is a set of linked
   entities that are created and deleted together. */
enum e_replication_entity_message
{
	_replication_entity_message_end,               /* no more messages in this packet */
	_replication_entity_message_creation,
	_replication_entity_message_deletion,
	_replication_entity_message_chain_creation,
	_replication_entity_message_chain_deletion,
	_replication_entity_message_update,

	k_replication_entity_message_count,
	k_replication_entity_message_bits = 3,
	k_replication_chain_length_bits = 2            /* the length less two */
};

/* What keeps a packet from being read (c_view_replicator::read_blocks). */
enum e_replication_read_error
{
	_replication_read_ok = 0,
	_replication_read_failed = 2,                  /* out of memory, or an update of an entity it does not know */
	_replication_read_bad_data = 3
};

/* A failed allocation gets one more attempt after the network heap is compacted. */
inline void *allocator_globals_allocate(s_allocator_globals *globals, long size)
{
	void *block = globals->allocator->allocate(size, 0, 0);
	if (block == 0)
	{
		globals->allocator->compact(0);
		block = globals->allocator->allocate(size, 0, 0);
	}
	if (block != 0)
		globals->count++;
	return block;
}

inline void allocator_globals_release(s_allocator_globals *globals, void *block)
{
	globals->allocator->release(block, NONE);
	if (block != 0)
		globals->count--;
}

inline void *handle_allocate(long size)
{
	return allocator_globals_allocate(g_network_heap.allocator, size);
}

/* A creation or deletion that a packet carried. It is under way until the packet is known to have arrived or to be
   lost. */
struct s_replication_sent_operation
{
	long handle;
	long kind;                      /* _replication_entity_message_creation or _deletion */
	s_replication_sent_operation *next;

	s_replication_sent_operation() : kind(0), next(0) {}
	static void *operator new(size_t size) { return handle_allocate(size); }
};

/* The fields of an entity that a packet carried. later is the next update of the same entity that is under way. */
struct s_replication_sent_update
{
	long handle;
	dword fields;
	s_replication_sent_update *later;
	s_replication_sent_update *next;

	s_replication_sent_update() : later(0), next(0) {}
	static void *operator new(size_t size) { return handle_allocate(size); }
};

/* What the entity channel put into a packet that is under way. key is the packet's sequence number. */
struct s_replication_sent_packet
{
	long key;                    /* the packet sequence, shared by all its items */
	s_replication_sent_operation *operations;
	s_replication_sent_update *updates;
	s_replication_sent_packet *next;
};

/* The owner reads and writes entity data and releases handles through free_entry. */
class c_replication_entity_owner
{
public:
	virtual bool write_creation(long handle, dword mask, long observers, s_bitstream *stream, long reserved_bits, long *written_fields) = 0;
	virtual long read_creation(long handle, void *handler_index, void *update_mask, long max_items, long *produced, void *items, s_bitstream *stream) = 0;
	virtual void create(long handle, long handler_index, long update_mask, long item_count, void *items) = 0;
	virtual void creation_relevance(long handle, dword mask, long context, real *priority, long *size) = 0;
	virtual void describe_creation() = 0;
	virtual bool write_update(long handle, dword mask, long observers, s_bitstream *stream, long reserved_bits, long *written_fields) = 0;
	virtual long read_update(long handle, void *update_mask, long max_items, long *produced, void *items, s_bitstream *stream) = 0;
	virtual void apply_update(long handle, long update_mask, long item_count, void *items) = 0;
	virtual void update_relevance(long handle, dword mask, dword time, long context, real *priority, long *size) = 0;
	virtual void deletion_relevance(long handle, long context, real *priority) = 0;
	virtual void remove_from_game(long handle) = 0;
	virtual void on_entity_replaced(long old_handle, long new_handle, long handler_index, void const *payloads) = 0;
	virtual void free_entry(long handle) = 0;
};

/* The flags of an entity slot (s_replication_entity_slot::flags). */
enum e_replication_slot_flag
{
	_replication_slot_used_flag = 0x1,
	k_replication_slot_marked_for_deletion_bit = 1,
	_replication_slot_marked_for_deletion_flag = 1 << k_replication_slot_marked_for_deletion_bit,
	_replication_slot_locally_owned_flag = 0x4,
	k_replication_slot_chain_head_bit = 3,
	_replication_slot_chain_head_flag = 1 << k_replication_slot_chain_head_bit,
	_replication_slot_chain_member_flag = 0x10     /* not the head */
};

/* An entity's slot. sequence counts the entities that had it and is the salt of the handle. deletion_views has a bit for
   each channel that still has to delete the entity on its machine. */
struct s_replication_entity_slot
{
	union
	{
		byte flags;
		struct
		{
			byte flag0 : 1;
			byte is_marked_for_deletion : 1;
			byte is_locally_owned : 1;
			byte flag3 : 5;
		};
	};
	byte sequence;
	word deletion_views;
	dword next_entity_index;
};

class c_replication_entity_channel;
class c_replication_event_channel;

/* The entities that the machines of a game share, and the entity channel of each machine's view. */
struct s_replication_entity_table
{
	c_replication_entity_owner *owner;
	c_replication_entity_channel *channels[k_replication_entity_channel_count];
	dword channel_mask;
	s_replication_entity_slot slots[k_entity_slot_count];
	long next_free;
};

/* What a channel keeps of an entity: how much of it the other machine knows. */
struct s_replication_channel_entity
{
	long handle;
	dword dirty_fields;
	word state;                     /* an e_replication_entity_state */
	short next_active_index;
	dword last_send_time;
	word was_creation_sent;
	word unknown12;
};

/* The entity channel uses the same 128-byte receive block as the event and control channels. */
struct s_replication_entity_block_info
{
	long count;
	dword handles[k_maximum_replication_chain_length];
	dword handler_indices[k_maximum_replication_chain_length];
	dword update_masks[k_maximum_replication_chain_length];
};

struct s_replication_entity_block_data
{
	s_update_block payloads[k_replication_payload_capacity];
};
CHECK_SIZE(s_replication_entity_block_data, 0x40);

struct s_replication_entity_block
{
	long type;                      /* an e_replication_entity_message */
	long first_handle;
	s_replication_entity_block_info info;
	long count;
	s_replication_entity_block_data data;
};
CHECK_SIZE(s_replication_entity_block, 0x80);

/* The channel of the entities. Its functions stand in the same order as those of c_view_replicator, through which the
   packet client calls them. pending counts what waits to be sent; completed and acknowledged what has arrived. */
class c_replication_entity_channel
{
public:
	c_replication_entity_channel() : is_initialized(0) {}
	~c_replication_entity_channel();
	virtual bool has_pending_work();
	virtual long list_candidates(long observers, long max_count, void *entries);
	// The room for the message that ends the packet.
	virtual long get_terminator_bits() { return k_replication_entity_message_bits; }
	virtual void write_item(long index, long operation, long observers, long key, long stream, long reserved_bits);
	virtual void write_terminator(long key, s_bitstream *stream);
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks, s_replication_entity_block *blocks, long *count_out);
	virtual void apply_block(s_replication_entity_block *block);
	virtual void packet_delivered(void *) {}
	virtual void packet_retired(long key, bool is_delivered);

	void release_all_entities();
	void mark_entity_changed(long handle, dword mask);

	byte child_index[4];
	byte is_initialized;
	byte can_send;
	byte has_allocation_error;
	byte unknown0b;
	long view_index;                /* the number of the view, its bit in the masks of the slots */
	long view_bit;
	s_replication_entity_table *table;
	s_replication_sent_packet *sent_packets;
	s_replication_sent_packet *open_packet;      /* the one that is being written */
	long unknown20;
	s_replication_channel_entity entries[k_entity_slot_count];
	long first_active_index;
	long acknowledged_creation_count;
	long pending_creation_count;
	long acknowledged_update_count;
	long pending_update_count;
	long completed_deletion_count;
	long pending_deletion_count;
};

c_replication_entity_channel *replication_entity_set_state(c_replication_entity_channel *self, long handle, long new_state);

/* Subtracts the old four-bit sequence from the new one, adding 16 only for differences of -8 or less. */
bool __fastcall replication_entity_replace_older(
	c_replication_entity_channel *self, long handle, long handler_index, void const *payloads);

/* Finds the next creation that is pending or awaiting acknowledgement. NONE starts the scan and also
   signals that no such handle remains. */
long __fastcall replication_entity_next_uncreated(long handle, c_replication_entity_channel *self);

/* Queues the deletion of an entity for the other machine, or drops it if its creation was never sent. */
void __fastcall replication_entity_queue_deletion(c_replication_entity_channel *self, long handle);

/* Keeps the creation in flight until the packet is acknowledged or lost. */
void __fastcall replication_entity_record_creation_sent(c_replication_entity_channel *self, long handle);

/* Keeps the deletion in flight so the slot stays occupied until delivery. */
void __fastcall replication_entity_record_deletion_sent(c_replication_entity_channel *self, long handle);

/* Moves the sent fields out of the pending mask and records them for recovery if the packet is lost. */
void __fastcall replication_entity_record_update_sent(
	long handle, c_replication_entity_channel *self, dword mask);

/* Forgets the packets sent to a machine and takes it off every event, freeing events nobody else waits
   for. */
void __fastcall replication_event_channel_clear(c_replication_event_channel *self);

#endif
