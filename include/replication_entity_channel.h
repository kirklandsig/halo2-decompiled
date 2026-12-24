/* REPLICATION_ENTITY_CHANNEL.H: the handle table class of the vtable at 0x450cd0 and the
   aggregate of three of them (vtable 0x450cf4). This is the one declaration of
   the handle table: replication_packet_client.cpp (init, release, mask), replication_entity_messages.cpp
   (v3, v4, v6) and replication_entity_channel.cpp (the rest) all define its members. */

#ifndef REPLICATION_ENTITY_CHANNEL_H
#define REPLICATION_ENTITY_CHANNEL_H

#include "base_definitions.h"
#include "bitstream.h"
#include "globals.h"
#include <stddef.h>

/* the allocation retail inlines into every place that makes a node, item or
   record (network_heap_allocate, built /Ob1, is the out-of-line copy) */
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

/* the matching release: hands the block back and uncounts it */
inline void allocator_globals_release(s_allocator_globals *globals, void *block)
{
	globals->allocator->release(block, NONE);
	if (block != 0)
		globals->count--;
}

/* the same allocation from the shared allocator globals */
inline void *handle_allocate(long size)
{
	return allocator_globals_allocate(g_network_heap.allocator, size);
}

/* a 12-byte item of a node: a handle and what is pending for it (1 or 2) */
struct s_handle_item
{
	long handle;
	long kind;
	s_handle_item *next;

	s_handle_item() : kind(0), next(0) {}
	static void *operator new(size_t size) { return handle_allocate(size); }
};

/* a 16-byte record of a node: x08 links the record that supersedes it */
struct s_handle_record
{
	long handle;
	dword mask;
	s_handle_record *link;
	s_handle_record *next;

	s_handle_record() : link(0), next(0) {}
	static void *operator new(size_t size) { return handle_allocate(size); }
};

/* a 16-byte node: one per message in flight */
struct s_handle_node
{
	long handle;
	s_handle_item *items;
	s_handle_record *records;
	s_handle_node *next;
};

/* the owner of the peers table; slot 12 releases a handle */
class c_handle_owner
{
public:
	virtual bool v0(long handle, dword a2, long a3, s_bitstream *stream, long a5, long *released) = 0;
	virtual long v1(long handle, void *a2, void *a3, long a4, long *produced, void *a6, s_bitstream *stream) = 0;
	virtual void v2(long handle, long a2, long a3, long a4, void *a5) = 0;
	virtual void v3(long handle, dword mask, long context, real *priority, long *size) = 0;
	virtual void v4() = 0;
	virtual bool v5(long handle, dword a2, long a3, s_bitstream *stream, long a5, long *released) = 0;
	virtual long v6(long handle, void *a2, long a3, long *produced, void *a5, s_bitstream *stream) = 0;
	virtual void v7() = 0;
	virtual void v8(long handle, dword mask, dword time, long context, real *priority, long *size) = 0;
	virtual void v9(long handle, long context, real *priority) = 0;
	virtual void v10(long handle) = 0;
	virtual void v11(long old_handle, long new_handle, long size, void const *data) = 0;
	virtual void v12(long handle) = 0;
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

/* the replicated handles and the (up to 15) tables that send them
   (replication_entity_table.cpp manages it) */
struct s_handle_peers
{
	c_handle_owner *owner;
	c_replication_entity_channel *tables[15];
	dword table_mask;
	s_handle_peer peers[1024];
	long next_free;
};

struct s_handle_entry
{
	long handle;
	dword dirty_fields;
	word state;
	short next_active_index;
	dword last_send_time;
	word was_creation_sent;
	word unknown12;
};

/* a block of v5 (the same 0x80 bytes as s_replication_receive_block in simulation_event_dispatch_and_controls.h) */
struct s_handle_block_info
{
	long count;
	dword items[4];
	dword b[4];
	dword c[4];
};

struct s_handle_block_data
{
	void *v[16];
};

struct s_handle_block
{
	long type;
	long index;
	s_handle_block_info info;
	long count;
	s_handle_block_data data;
};

/* a request v6 is asked about */
struct s_replication_entity_request
{
	long kind;
	long handle;
};

class c_replication_entity_channel;

/* the object whose v0 gives the value every child is asked about */
class c_handle_source
{
public:
	virtual long v0() = 0;
};

/* the vtable at 0x450cd0 (9 slots): v3 is 0x984d0, v4 0x98aa0, v5 0x98cf0,
   v6 0x98fb0, v8 0x992d0 */
class c_replication_entity_channel
{
public:
	c_replication_entity_channel() : is_initialized(0) {}
	~c_replication_entity_channel();
	virtual bool v0();
	virtual long v1(long a1, long max_count, void *entries);
	// Trivial folded default; canonical 0x9a280 is marked in src/game_engine_defaults.cpp.
	virtual long v2() { return 3; }
	virtual void v3(long a1, long a2, long a3, long a4, long a5, long a6);
	virtual void v4(long a1, s_bitstream *stream);
	virtual long v5(dword a1, s_bitstream *stream, long max_blocks, s_handle_block *blocks, long *count_out);
	virtual void v6(s_replication_entity_request *a1);
	// Trivial folded default; canonical callback_ignore_argument is marked in src/game_engine_defaults.cpp.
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
	s_handle_node *node;	/* 0x1c */
	long unknown20;
	s_handle_entry entries[1024];
	long first_active_index;
	long acknowledged_creation_count;
	long pending_creation_count;
	long acknowledged_update_count;
	long pending_update_count;
	long completed_deletion_count;
	long pending_deletion_count;
};

c_replication_entity_channel *replication_entity_set_state(c_replication_entity_channel *self, long index, long new_state);

#endif
