#ifndef SIMULATION_ENTITY_TABLE_H
#define SIMULATION_ENTITY_TABLE_H

#include "base_definitions.h"

struct s_bitstream;
struct s_entry;
struct s_relevance_observers;

/* what an entity's update was last sent with (as src/simulation_relevance.cpp
   defines it) */
struct s_update_state
{
	dword flags;
	long time;
	s_relevance_observers const *observers;
};

/* the observers an update is weighed for, as this code sees them */
struct s_update_observers
{
	byte unknown00[4];
	bool none;
};

/* a block an update carries: the creation data (type 0xc) or the state
   (type 0xd) of an entity */
struct s_update_block
{
	short size;
	short type;
	void *block;
};

/* the entity definitions, as this code calls them */
class c_entry_handler
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual long get_state_size() { return 0; }
	virtual long get_data_size() { return 0; }
	virtual long get_bit_count() { return 0; }
	virtual dword get_update_mask() { return 0; }
	virtual bool v6(s_entry *entry) { return false; }
	virtual void slot7() {}
	virtual bool v8(s_entry *entry, s_update_observers const *observers) { return false; }
	virtual void v9(s_entry *entry, s_update_observers const *observers, long *bits) {}
	virtual void v10(s_entry *entry, long a, long b, long c) {}
	virtual void v11(s_entry *entry, s_update_state const *state, long *bits) {}
	virtual void v12(long data_size, void *data, long a, s_bitstream *stream) {}
	virtual bool v13(long data_size, void *data, s_bitstream *stream) { return false; }
	virtual bool v14(bool writing, dword mask, dword *written_mask, long state_size, void *state, long a, s_bitstream *stream, long b) { return false; }
	virtual bool v15(bool reading, dword *read_mask, long state_size, void *state, s_bitstream *stream) { return false; }
	virtual void slot16() {}
	virtual void slot17() {}
	virtual void v18(s_entry *entry, long data_size, void *data) {}
	virtual bool save(long, long, long, void *) { return false; }
	virtual bool load(void *entry, long *out, long size, void *buffer) { return false; }
	virtual void advance(void *entry) {}
	virtual bool v22(s_entry *entry, long data_size, void *data, long count, long state_size, void *state) { return false; }
	virtual bool v23(s_entry *entry, long a, long state_size, void *state) { return false; }
	virtual bool v24(s_entry *entry) { return false; }
	virtual bool is_valid(void *entry) { return false; }
};

struct s_entry
{
	dword identifier;
	short handler_index;
	byte has_game_entity;
	signed char pending_event_count;
	long object_index;
	long dirty_fields;
	long data_size;
	void *data;
	long state_size;
	void *state;
};

/* an update's state, as v12 of the replication interface reads it */
struct s_update_source
{
	long unknown00;
	void *state;
};

/* the simulation entity table (vtable g_simulation_entity_stub_table, 16 slots, stored by
   network_memory_initialize and network_memory_dispose). The five entries ahead of it (0x450d4c..0x450d5c) are
   slots 3 to 7 of the link connection's own client (c_link_connection_own_client,
   include/simulation_event_dispatch_and_controls.h), and the three after it (0x450da0..0x450da8)
   are slots 0 to 2 of the world's watcher (c_lifecycle_watcher,
   include/network_lifecycle.h, vtable 0x450da0) */
struct c_entry_table
{
	virtual bool write_creation(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask);
	virtual long read_creation(long a, long *handler_index_out, dword *mask_out, long b, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void create(dword identifier, long handler_index, long a, long count, s_update_block *blocks);
	virtual void creation_relevance(dword identifier, dword flags, s_update_observers const *observers, real *relevance, long *bits);
	virtual void v9(dword identifier, long a, long b, long c);
	virtual bool write_update(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask);
	virtual long read_update(dword identifier, long *size_out, long a, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void apply_update(dword identifier, long a, long b, s_update_source const *source);
	virtual void update_relevance(dword identifier, dword flags, long time, s_update_observers const *observers, real *relevance, long *bits);
	virtual void deletion_relevance(dword identifier, long a, real *relevance);
	virtual void v15(dword identifier);
	virtual void slot16(long, long, long, long) {}
	virtual void v17(dword identifier);
	virtual bool is_entity_valid(dword identifier);
	virtual void advance_identifiers();
	virtual dword get_initial_update_mask(dword identifier);
	bool initialized;
	bool busy;
	byte unknown06[2];
	long world;
	long distribution;
	struct { long count; c_entry_handler *handlers[1]; } *handlers;
	s_entry entries[1024];

	void fill_entry(dword identifier, long handler_index, long a, long b, long c, long d);
	void release_entity_blocks(dword identifier);
	bool allocate_creation_data(long handler_index, long *size, void **data);
	bool allocate_state(long handler_index, long *size, void **data);
	void reset_entries();
	void capture_from_game(dword identifier);
};

#endif
