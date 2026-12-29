/* Tracks which entities one other machine knows about and which changes still need delivery.
   An entity is a thing the machines share, such as a unit. Start at c_replication_entity_channel
   for one machine's state and at c_replication_entity_owner for the calls to the simulation database.
   A handle combines a table slot with a sequence number that distinguishes successive occupants.
   A view is this machine's connection to one other machine. Each view has one entity channel.
   The channels share the table and keep separate records for packets awaiting acknowledgment.
   This header also defines heap allocation helpers and declares the event channel cleanup function. */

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

/* What one other machine knows about an entity (s_replication_channel_entity::state). A deletion that is ready to be
   sent has no state of its own. The entity is then known, and the channel's bit in
   s_replication_entity_slot::deletion_views is set. */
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
	_replication_entity_message_end,               /* no more entity messages in this packet */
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
	_replication_read_failed = 2,                  /* allocation failure or an update for an unknown handle */
	_replication_read_bad_data = 3                 /* also covers failure to allocate an update's state */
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

/* Allocates size bytes from a heap. On failure compacts the heap and tries once more. Counts only successful
   allocations and returns NULL if both attempts fail. */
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

/* Gives a block back to a heap. The allocator gets even a null block, but only a real one reduces the count. */
inline void allocator_globals_release(s_allocator_globals *globals, void *block)
{
	globals->allocator->release(block, NONE);
	if (block != 0)
		globals->count--;
}

/* Allocates size bytes from the network heap, for packet records, received data and queued events. Returns NULL if
   there is no room. Does the same as network_heap_allocate (network_heap.h), but the compiler expands it in the
   caller. Both stand to match the original's code. */
inline void *network_heap_allocate_inline(long size)
{
	return allocator_globals_allocate(g_network_heap.allocator, size);
}

/* A creation or deletion that a packet carries. The packet keeps one for each affected entity until delivery or loss. */
struct s_replication_sent_operation
{
	long handle;
	long kind;                      /* _replication_entity_message_creation or _deletion */
	s_replication_sent_operation *next;

	s_replication_sent_operation() : kind(0), next(0) {}
	static void *operator new(size_t size) { return network_heap_allocate_inline(size); }
};

/* An update that a packet carries. Its mask of sent fields lets the channel send them again if the packet is lost. */
struct s_replication_sent_update
{
	long handle;
	dword fields;
	s_replication_sent_update *later;  /* next outstanding update of this entity */
	s_replication_sent_update *next;   /* next update in this packet */

	s_replication_sent_update() : later(0), next(0) {}
	static void *operator new(size_t size) { return network_heap_allocate_inline(size); }
};

/* One entry in the channel's list of packets awaiting delivery reports. */
struct s_replication_sent_packet
{
	long key;                    /* the packet sequence, shared by all its items */
	s_replication_sent_operation *operations;
	s_replication_sent_update *updates;
	s_replication_sent_packet *next;
};

/* The channel calls the simulation database through these slots. The observers argument points to the
   other machine's s_replication_observer_set. It gives the positions and aims of that machine's players
   so the database can rate changes for them. Field masks select parts of the state.
   handler_index is the type of an entity, an e_simulation_entity_type. It selects the handler, the definition that
   writes, reads and applies the data of entities of that type. */
class c_replication_entity_owner
{
public:
	/* Writes the type and creation data and returns true if it also writes all requested initial fields
	   allowed by the entity type. A partial initial update fails. */
	virtual bool write_creation(long handle, dword mask, long observers, s_bitstream *stream,
		long reserved_bits, long *written_fields) = 0;

	/* Reads a creation. Appends two items at *produced, sets the type and initial field mask and returns a read status.
	   The caller supplies room for both items, even when the creation data is empty. */
	virtual long read_creation(long handle, void *entity_type, void *update_mask, long max_items,
		long *produced, void *items, s_bitstream *stream) = 0;

	/* Creates a received entity. Takes ownership of the two blocks and clears their entries in the packet. */
	virtual void create(long handle, long entity_type, long update_mask, long item_count, void *items) = 0;

	/* Estimates the priority and bit cost of a creation, both zero if the view cannot receive it. */
	virtual void creation_relevance(long handle, dword mask, long observers, real *priority, long *bits) = 0;

	/* Describes the priority of creating an entity for this view in a text buffer.
	   The channel never calls this database method. */
	virtual void describe_creation() = 0;

	/* Writes fields selected by mask and returns true if the writer succeeds and writes at least one field.
	   written_fields identifies the fields actually written. */
	virtual bool write_update(long handle, dword mask, long observers, s_bitstream *stream,
		long reserved_bits, long *written_fields) = 0;

	/* Decodes a separate copy of the state and returns a read status. On success it appends one
	   state block at *produced. The caller must leave room for it. The reader ignores max_items. */
	virtual long read_update(long handle, void *update_mask, long max_items, long *produced,
		void *items, s_bitstream *stream) = 0;

	/* Stores the received state and applies only the fields in update_mask to the game. */
	virtual void apply_update(long handle, long update_mask, long item_count, void *items) = 0;

	/* Estimates the priority of an update and its least cost in bits. The priority can grow with the time since
	   last_send_time (milliseconds). Both are zero until the other machine is synchronized. */
	virtual void update_relevance(long handle, dword mask, dword last_send_time, long observers,
		real *priority, long *bits) = 0;

	/* Estimates the priority of a deletion. It is zero while an event holds the entity. */
	virtual void deletion_relevance(long handle, long observers, real *priority) = 0;

	/* Takes the entity out of the game. Its entry stays until all views have finished with it. */
	virtual void remove_from_game(long handle) = 0;

	/* Reports that a new entity takes the slot of an older one, before the older one is released. The simulation
	   database takes no action. */
	virtual void on_entity_replaced(long old_handle, long new_handle, long entity_type, void const *payloads) = 0;

	/* Releases the entry's creation data and state. */
	virtual void free_entry(long handle) = 0;
};

/* One slot of the shared table, for one entity at a time. The table keeps the slot until every view owed a deletion
   acknowledges it or leaves the game. */
struct s_replication_entity_slot
{
	union
	{
		byte flags;
		struct
		{
			byte is_used : 1;
			byte is_marked_for_deletion : 1;
			byte is_locally_owned : 1;
			byte is_chain_head : 1;
			byte is_chain_member : 1;  /* excludes the head */
			byte : 3;
		};
	};
	byte sequence;  /* four-bit sequence number (salt) in the handle */
	word deletion_views;  /* one bit per channel still responsible for deletion */
	dword next_entity_handle;  /* full handle of the next member, or NONE at the tail */
};

class c_replication_entity_channel;
class c_replication_event_channel;

/* The entities that the machines of a game share, and the entity channel of each machine's view. */
struct s_replication_entity_table
{
	c_replication_entity_owner *owner;
	c_replication_entity_channel *channels[k_replication_entity_channel_count];
	dword channel_mask;  /* one bit per attached channel */
	s_replication_entity_slot slots[k_entity_slot_count];
	long free_search_start;  /* first slot to search, possibly occupied */
};

/* Each channel keeps one entry per slot to track what the other machine knows. */
struct s_replication_channel_entity
{
	long handle;  /* NONE when absent */
	dword dirty_fields;  /* fields waiting to be sent */
	word state;                     /* an e_replication_entity_state */
	short next_active_index;  /* next slot in the active list, which holds all entities that are not absent, or NONE */
	dword last_send_time;     /* network milliseconds at the last update, initially zero */
	word was_creation_sent;   /* bit zero stays set across retries until the entity becomes absent */
	word unused;  /* The channel skips this word even on reset. Its original purpose is unknown. */
};

/* One received message names one entity or the members of one chain, in order. */
struct s_replication_entity_block_info
{
	long count;  /* number of handles */
	dword handles[k_maximum_replication_chain_length];
	dword entity_type_list[k_maximum_replication_chain_length];  /* e_simulation_entity_type of each, for a creation only */
	dword update_masks[k_maximum_replication_chain_length];
};

/* Creations supply two items per member, updates one state and deletions none. */
struct s_replication_entity_block_data
{
	s_update_block payloads[k_replication_payload_capacity];
};
CHECK_SIZE(s_replication_entity_block_data, 0x40);

/* The packet client's s_replication_receive_block as the entity channel fills it. The client
   applies the blocks only after all channels have read the packet successfully. */
struct s_replication_entity_block
{
	long type;                      /* an e_replication_entity_message */
	long first_handle;  /* head for a chain */
	s_replication_entity_block_info info;
	long count;  /* number of payloads in data */
	s_replication_entity_block_data data;
};
CHECK_SIZE(s_replication_entity_block, 0x80);

/* One machine's view keeps this channel. The packet client calls its methods through c_view_replicator. */
class c_replication_entity_channel
{
public:
	c_replication_entity_channel() : is_initialized(0) {}
	~c_replication_entity_channel();

	/* Returns true if a creation, update or deletion waits to be sent. Always false while sending is off. */
	virtual bool has_pending_work();

	/* Writes up to max_count entries of s_replication_update_candidate with positive priority.
	   Returns the count, zero if sending is off. Chain creation and deletion take the highest member
	   priority unless a nonpositive one blocks the chain. Members receive updates independently. */
	virtual long list_candidates(long observers, long max_count, void *output);

	/* Returns the bits that the end marker takes, even in an empty packet. */
	virtual long get_terminator_bits() { return k_replication_entity_message_bits; }

	/* Writes the message for a candidate (operation, for the entity in slot index) and records it in the packet.
	   Rewinds the whole message if it would use reserved bits. The key is the packet sequence and stream points to
	   the channel's bitstream. */
	virtual void write_item(long index, long operation, long observers, long key, long stream, long reserved_bits);

	/* Ends the message list and closes the current packet. */
	virtual void write_terminator(long key, s_bitstream *stream);

	/* Reads entity messages into blocks through the end marker. Returns an e_replication_read_error and reports complete blocks
	   even on error. An update must name the current occupant of a known slot. */
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks,
		s_replication_entity_block *blocks, long *count_out);

	/* Applies one complete message. A stale deletion is ignored. A chain creation can displace old
	   occupants even if a different member prevents the new chain from being created. */
	virtual void apply_block(s_replication_entity_block *block);

	/* Does nothing. An early acknowledgement waits until the packet retires. */
	virtual void packet_delivered(void *packet_key) {}

	/* Acknowledges the packet or queues lost changes again. A pending deletion supersedes a lost
	   creation. Fields in later outstanding packets need no retry.
	   The last view to confirm a deletion frees the slot. An unknown key does nothing. */
	virtual void packet_retired(long key, bool is_delivered);

	/* Makes the channel forget every entity. Treats outstanding packets as lost and removes this view from deletion
	   masks. Clears the active list and the creation and update counts, but leaves both deletion counts as they
	   stand after those losses. */
	void release_all_entities();

	/* Adds fields to those that wait to be sent. Counts a new update only for a known entity with no pending
	   update or deletion. */
	void mark_entity_changed(long handle, dword mask);

	long child_index;  /* the packet client writes _packet_channel_entities here */
	byte is_initialized;
	byte can_send;
	byte has_allocation_error;  /* stops writing items and makes subsequent reads fail */
	byte unused0b;  /* Initialization and reset leave this untouched. Its original purpose is unknown. */
	long view_index;  /* slot in the world's table of remote machines */
	long view_bit;    /* this view's bit in deletion_views */
	s_replication_entity_table *table;
	s_replication_sent_packet *sent_packets;  /* oldest first */
	s_replication_sent_packet *open_packet;   /* receives items until write_terminator */
	long unused20;  /* Initialization and reset leave this untouched. Its original purpose is unknown. */
	s_replication_channel_entity entries[k_entity_slot_count];
	long first_active_index;  /* NONE for an empty list */

	/* Pending counts cover work waiting to be sent. Acknowledgements count delivered changes. */
	long acknowledged_creation_count;
	long pending_creation_count;
	long acknowledged_update_count;
	long pending_update_count;
	long completed_deletion_count;  /* includes entities dropped before their first creation went out */
	long pending_deletion_count;
};

/* Changes the record of what the other machine knows about an entity, an e_replication_entity_state, and updates the
   active list and pending counts. Returns self, unchanged if the state is the same. A pending deletion takes
   precedence over an update. */
c_replication_entity_channel *replication_entity_set_state(
	c_replication_entity_channel *self, long handle, long new_state);

/* Makes room for a received entity in its slot and returns whether the slot is free now. An occupied slot gives way
   only for some differences in sequence: the new minus the old, with 16 added for differences of -8 or less, must be
   -7 through -4 or 0 through 3. Replacing one member releases its entire chain. */
bool __fastcall replication_entity_replace_older(
	c_replication_entity_channel *self, long handle, long entity_type, void const *payloads);

/* Finds the next creation that is pending or awaiting acknowledgement. NONE starts the scan and also
   signals that no such handle remains. */
long __fastcall replication_entity_next_uncreated(long handle, c_replication_entity_channel *self);

/* Queues the deletion of an entity for the other machine, or drops it if its creation was never sent. */
void __fastcall replication_entity_queue_deletion(c_replication_entity_channel *self, long handle);

/* Records in the open packet that it carries this entity's creation. The entity then counts as sent until the packet
   is acknowledged or lost. */
void __fastcall replication_entity_record_creation_sent(c_replication_entity_channel *self, long handle);

/* Records in the open packet that it carries this entity's deletion. The slot stays occupied until delivery. */
void __fastcall replication_entity_record_deletion_sent(c_replication_entity_channel *self, long handle);

/* Moves the sent fields out of the pending mask and records them for recovery if the packet is lost. */
void __fastcall replication_entity_record_update_sent(
	long handle, c_replication_entity_channel *self, dword fields);

/* Forgets the packets sent to a machine and takes it off every event, freeing events nobody else waits
   for. */
void __fastcall replication_event_channel_clear(c_replication_event_channel *self);

#endif
