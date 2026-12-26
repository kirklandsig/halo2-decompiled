/* Each channel tracks which entities one machine knows about and which changes still need delivery.
   The channels share a handle table and keep separate records for packets awaiting acknowledgement. */

#ifndef REPLICATION_ENTITY_CHANNEL_H
#define REPLICATION_ENTITY_CHANNEL_H

#include "base_definitions.h"
#include "bitstream.h"
#include "globals.h"
#include "simulation_entity_identifier.h"
#include <stddef.h>

enum
{
	k_replication_entity_channel_count = 15,       /* one for each other machine */
	k_maximum_replication_chain_length = 4,
	k_replication_packet_channel_count = 3         /* of a packet client: entities, events and controls */
};

/* What one machine knows about an entity (s_handle_entry::state). */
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

/* What keeps a packet from being read (c_replication_entity_channel::v5). */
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

/* A creation or deletion that is under way until the packet is settled. */
struct s_handle_item
{
	long handle;
	long kind;                      /* _replication_entity_message_creation or _deletion */
	s_handle_item *next;

	s_handle_item() : kind(0), next(0) {}
	static void *operator new(size_t size) { return handle_allocate(size); }
};

/* The mask identifies the fields sent for this handle. The link points to a later update. */
struct s_handle_record
{
	long handle;
	dword mask;
	s_handle_record *link;
	s_handle_record *next;

	s_handle_record() : link(0), next(0) {}
	static void *operator new(size_t size) { return handle_allocate(size); }
};

/* Each packet in flight has one node for all its entity operations. */
struct s_handle_node
{
	long handle;
	s_handle_item *items;
	s_handle_record *records;
	s_handle_node *next;
};

/* The owner reads and writes entity data and releases handles through free_entry. */
class c_handle_owner
{
public:
	virtual bool write_creation(long handle, dword mask, long observers, s_bitstream *stream, long reserved_bits, long *released) = 0;
	virtual long read_creation(long handle, void *creation_size, void *update_value, long max_items, long *produced, void *items, s_bitstream *stream) = 0;
	virtual void create(long handle, long creation_size, long update_value, long item_count, void *items) = 0;
	virtual void creation_relevance(long handle, dword mask, long context, real *priority, long *size) = 0;
	virtual void describe_creation() = 0;
	virtual bool write_update(long handle, dword mask, long observers, s_bitstream *stream, long reserved_bits, long *released) = 0;
	virtual long read_update(long handle, void *update_value, long max_items, long *produced, void *items, s_bitstream *stream) = 0;
	virtual void apply_update() = 0;
	virtual void update_relevance(long handle, dword mask, dword time, long context, real *priority, long *size) = 0;
	virtual void deletion_relevance(long handle, long context, real *priority) = 0;
	virtual void remove_from_game(long handle) = 0;
	virtual void on_entity_replaced(long old_handle, long new_handle, long size, void const *data) = 0;
	virtual void free_entry(long handle) = 0;
};

/* The flags of an entity slot (s_handle_peer::flags). */
enum e_replication_slot_flag
{
	_replication_slot_used_flag = 0x1,
	_replication_slot_marked_for_deletion_flag = 0x2,
	_replication_slot_locally_owned_flag = 0x4,
	k_replication_slot_chain_head_bit = 3,
	_replication_slot_chain_head_flag = 1 << k_replication_slot_chain_head_bit,
	_replication_slot_chain_member_flag = 0x10     /* not the head */
};

struct s_handle_peer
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
	word mask;
	dword next_entity_index;
};

class c_replication_entity_channel;

/* All channels share these handles. Each bit in a peer's mask marks a channel
   that still needs to finish deleting the entity. */
struct s_handle_peers
{
	c_handle_owner *owner;
	c_replication_entity_channel *tables[k_replication_entity_channel_count];
	dword table_mask;
	s_handle_peer peers[k_entity_slot_count];
	long next_free;
};

struct s_handle_entry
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
struct s_handle_block_info
{
	long count;
	dword items[k_maximum_replication_chain_length];      /* the handles */
	dword b[k_maximum_replication_chain_length];          /* the sizes of the creation data */
	dword c[k_maximum_replication_chain_length];          /* what the owner keeps for the update */
};

struct s_handle_block_data
{
	void *v[2 * k_replication_payload_capacity];
};

struct s_handle_block
{
	long type;                      /* an e_replication_entity_message */
	long index;
	s_handle_block_info info;
	long count;
	s_handle_block_data data;
};

/* These two fields start each received entity block. */
struct s_replication_entity_request
{
	long kind;
	long handle;
};

class c_replication_entity_channel;

/* Each channel rates its candidates for the same set of observers. */
class c_handle_source
{
public:
	virtual long v0() = 0;
};

class c_replication_entity_channel
{
public:
	c_replication_entity_channel() : is_initialized(0) {}
	~c_replication_entity_channel();
	virtual bool v0();
	virtual long v1(long observers, long max_count, void *entries);
	// The room for the message that ends the packet.
	virtual long v2() { return k_replication_entity_message_bits; }
	virtual void v3(long index, long operation, long observers, long key, long stream, long reserved_bits);
	virtual void v4(long key, s_bitstream *stream);
	virtual long v5(dword key, s_bitstream *stream, long max_blocks, s_handle_block *blocks, long *count_out);
	virtual void v6(s_replication_entity_request *request);
	virtual void v7(void *) {}
	virtual void v8(long handle, bool flag);

	void release_all_entities();
	void mark_entity_changed(long handle, dword mask);

	byte child_index[4];
	byte is_initialized;
	byte can_send;
	byte has_allocation_error;
	byte unknown0b;
	long shift;
	long bit;
	s_handle_peers *table;
	s_handle_node *head;
	s_handle_node *node;
	long unknown20;
	s_handle_entry entries[k_entity_slot_count];
	long first_active_index;
	long acknowledged_creation_count;
	long pending_creation_count;
	long acknowledged_update_count;
	long pending_update_count;
	long completed_deletion_count;
	long pending_deletion_count;
};

c_replication_entity_channel *replication_entity_set_state(c_replication_entity_channel *self, long index, long new_state);

struct s_sender;

/* Subtracts the old four-bit sequence from the new one, adding 16 only for differences of -8 or less. */
bool __fastcall replication_entity_replace_older(
	c_replication_entity_channel *self, long handle, long size, void const *data);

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
void __fastcall replication_event_channel_clear(s_sender *self);

#endif
