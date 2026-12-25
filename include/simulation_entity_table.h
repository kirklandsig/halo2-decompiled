#ifndef SIMULATION_ENTITY_TABLE_H
#define SIMULATION_ENTITY_TABLE_H

/* The table of simulation entities: for each entity of a distributed network game its type, its creation
   data and its state, and how the replication code reads, writes and rates them. */

#include "base_definitions.h"

struct s_bitstream;
struct s_simulation_entity;
struct s_relevance_observers;

/* What the size and the priority of an entity's update depend on: the parts of the state that wait to be
   sent, the time of the last send in milliseconds and the observers on the other machine. */
struct s_update_state
{
	dword flags;
	long time;
	s_relevance_observers const *observers;
};

/* The observers on the other machine, as far as this code reads them. none is true while the view of that
   machine is not synchronized. Updates then have zero priority, and creations require approval from
   the entity definition (v6). */
struct s_update_observers
{
	byte unknown00[4];
	bool none;
};

/* A block that was read from a packet: the creation data (type 0xc) or the state (type 0xd) of an entity. */
struct s_update_block
{
	short size;
	short type;
	void *block;
};

/* The definition of an entity type, as this code calls it. unit_player_and_surface_entities.h explains the functions by
   their number: get_state_size is v2, get_data_size (the creation data) v3, get_bit_count v4 (the number of
   update flags), get_update_mask v5, build_creation_state v19, collect_state_changes v20, advance v21 and is_valid v25. */
class c_simulation_entity_definition
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual long get_state_size() { return 0; }
	virtual long get_data_size() { return 0; }
	virtual long get_bit_count() { return 0; }
	virtual dword get_update_mask() { return 0; }
	virtual bool v6(s_simulation_entity *entry) { return false; }
	virtual void slot7() {}
	virtual bool v8(s_simulation_entity *entry, s_update_observers const *observers) { return false; }
	virtual void v9(s_simulation_entity *entry, s_update_observers const *observers, long *bits) {}
	virtual void v10(s_simulation_entity *entry, long a, long b, long c) {}
	virtual void v11(s_simulation_entity *entry, s_update_state const *state, long *bits) {}
	virtual void v12(long data_size, void *data, long a, s_bitstream *stream) {}
	virtual bool v13(long data_size, void *data, s_bitstream *stream) { return false; }
	virtual bool v14(bool writing, dword mask, dword *written_mask, long state_size, void *state, long a, s_bitstream *stream, long b) { return false; }
	virtual bool v15(bool reading, dword *read_mask, long state_size, void *state, s_bitstream *stream) { return false; }
	virtual void slot16() {}
	virtual void slot17() {}
	virtual void v18(s_simulation_entity *entry, long data_size, void *data) {}
	virtual bool build_creation_state(long, long, long, void *) { return false; }
	virtual bool collect_state_changes(void *entry, long *out, long size, void *buffer) { return false; }
	virtual void advance(void *entry) {}
	virtual bool v22(s_simulation_entity *entry, long data_size, void *data, long count, long state_size, void *state) { return false; }
	virtual bool v23(s_simulation_entity *entry, long a, long state_size, void *state) { return false; }
	virtual bool v24(s_simulation_entity *entry) { return false; }
	virtual bool is_valid(void *entry) { return false; }
};

/* Each entry takes 0x20 bytes. A free slot has identifier NONE. The has_game_entity flag says whether
   the entity exists in the game. Only queued events that delay deletion contribute to pending_event_count.
   The bits in dirty_fields select fields to compare with the game. The data pointer holds creation data. */
struct s_simulation_entity
{
	dword identifier;
	short handler_index;
	byte has_game_entity;
	signed char pending_event_count;
	long object_index;
	long dirty_fields;
	long data_size;
	union
	{
		void *data;
		struct s_entity_info *object_creation_data;
		struct s_projectile_entity_info *projectile_creation_data;
	};
	long state_size;
	union
	{
		void *state;
		struct s_entity_data *object_state;
		struct s_unit_entity_data *unit_state;
	};
};

/* The block with the state of a received update, as apply_update reads it. */
struct s_update_source
{
	long unknown00;
	void *state;
};

/* The replication owner calls the first sixteen methods in this order. The first reset sets up empty
   entries before initialized is set, and busy stays set during each reset. */
struct c_simulation_entity_database
{
	virtual bool write_creation(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask);
	virtual long read_creation(long a, long *handler_index_out, dword *mask_out, long b, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void create(dword identifier, long handler_index, long a, long count, s_update_block *blocks);
	virtual void creation_relevance(dword identifier, dword flags, s_update_observers const *observers, real *relevance, long *bits);
	virtual void describe_creation(dword identifier, long a, long b, long c);
	virtual bool write_update(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask);
	virtual long read_update(dword identifier, long *updated_flags_out, long a, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void apply_update(dword identifier, long a, long b, s_update_source const *source);
	virtual void update_relevance(dword identifier, dword flags, long time, s_update_observers const *observers, real *relevance, long *bits);
	virtual void deletion_relevance(dword identifier, long a, real *relevance);
	virtual void remove_from_game(dword identifier);
	virtual void on_entity_replaced(long, long, long, long) {}
	virtual void free_entry(dword identifier);
	virtual bool is_entity_valid(dword identifier);
	virtual void advance_identifiers();
	virtual dword get_initial_update_mask(dword identifier);
	bool initialized;
	bool busy;
	byte unknown06[2];
	long world;
	long distribution;
	struct { long count; c_simulation_entity_definition *handlers[1]; } *handlers;
	s_simulation_entity entries[1024];

	void fill_entry(dword identifier, long handler_index, long a, long b, long c, long d);
	void release_entity_blocks(dword identifier);
	bool allocate_creation_data(long handler_index, long *size, void **data);
	bool allocate_state(long handler_index, long *size, void **data);
	void reset_entries();
	void capture_from_game(dword identifier);
};

/* Brings the state of every changed entity up to date with the game and marks what really changed to be
   sent. The host does this once a frame. */
void __fastcall entry_table_flush_updates(c_simulation_entity_database *table);

long __fastcall entity_table_new_entity(c_simulation_entity_database *table, long handler_index);

/* Fills up to four entries only after the whole chain has handles. On failure the data and state blocks
   are freed, but replication_table_create_chain leaves any slots it already reserved in use. */
bool __fastcall entity_table_new_entities(
	long *identifiers, c_simulation_entity_database *table, long count, long const *handler_indices);

#endif
