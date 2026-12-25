#ifndef SIMULATION_ENTITY_TABLE_H
#define SIMULATION_ENTITY_TABLE_H

/* The table of simulation entities: for each entity of a distributed network game its type, its creation
   data and its state, and how the replication code reads, writes and rates them. */

#include "base_definitions.h"
#include "simulation_entity_identifier.h"
#include "layout_checks.h"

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

// Before synchronization only creations required for the join can be sent.
struct s_update_observers
{
	byte unknown00[4];
	bool unsynchronized;
};

// Creation delivers two blocks in order, creation data then state. An update delivers just the state.
struct s_update_block
{
	short size;
	short type;
	void *block;
};

// The database calls these slots on the concrete definitions in unit_player_and_surface_entities.h.
// The unused slots keep the numbering of the entity interface.
class c_simulation_entity_definition
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual long get_state_size() { return 0; }
	virtual long get_data_size() { return 0; }
	virtual long get_bit_count() { return 0; }
	virtual dword get_update_mask() { return 0; }
	virtual bool required_for_join(s_simulation_entity *entry) { return false; }
	virtual void slot7() {}
	virtual bool can_create_for_view(s_simulation_entity *entry, s_update_observers const *observers) { return false; }
	virtual void estimate_creation_bits(s_simulation_entity *entry, s_update_observers const *observers, long *bits) {}
	virtual void describe_creation(s_simulation_entity *entry, long observers, long buffer_size, long buffer) {}
	virtual void estimate_update_bits(s_simulation_entity *entry, s_update_state const *state, long *bits) {}
	virtual void write_creation_data(long creation_size, void *creation_data, long observers, s_bitstream *stream) {}
	virtual bool read_creation_data(long creation_size, void *creation_data, s_bitstream *stream) { return false; }
	virtual bool write_update(bool is_creation, dword mask, dword *written_mask, long state_size, void *state, long observers, s_bitstream *stream, long reserved_bits) { return false; }
	virtual bool read_update(bool is_creation, dword *read_mask, long state_size, void *state, s_bitstream *stream) { return false; }
	virtual void slot16() {}
	virtual void slot17() {}
	virtual void capture_creation_data(s_simulation_entity *entry, long creation_size, void *creation_data) {}
	virtual bool build_creation_state(long creation_size, long creation_address, long state_size, void *state) { return false; }
	virtual bool collect_state_changes(void *entry, long *changed_flags, long size, void *buffer) { return false; }
	virtual void advance(void *entry) {}
	virtual bool create_in_game(s_simulation_entity *entry, long creation_size, void *creation_data, long update_flags, long state_size, void *state) { return false; }
	virtual bool apply_update(s_simulation_entity *entry, long update_flags, long state_size, void *state) { return false; }
	virtual bool remove_from_game(s_simulation_entity *entry) { return false; }
	virtual bool is_valid(void *entry) { return false; }
};

/* Each entry takes 0x20 bytes. A free slot has identifier NONE. The has_game_entity flag says whether
   the entity exists in the game. Only queued events that delay deletion contribute to pending_event_count.
   The bits in dirty_fields select fields to compare with the game. The creation data and state blocks belong to this entry. */
struct s_simulation_entity
{
	dword identifier;
	short handler_index;
	byte has_game_entity;
	signed char pending_event_count;
	long object_index;
	union { long dirty_fields; dword dirty_field_mask; };
	long creation_data_size;
	union
	{
		void *creation_data;
		struct s_entity_info *object_creation_data;
		struct s_projectile_state *projectile_creation_data;
	};
	long state_size;
	union
	{
		void *state;
		struct s_entity_data *object_state;
		struct s_unit_entity_update *unit_state;
	};
};

CHECK_SIZE(s_simulation_entity, 0x20);
CHECK_OFFSET(s_simulation_entity, has_game_entity, 6);
CHECK_OFFSET(s_simulation_entity, object_index, 8);
CHECK_OFFSET(s_simulation_entity, dirty_fields, 0xc);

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
	virtual bool write_creation(dword identifier, dword flags, long observers, s_bitstream *stream, long reserved_bits, dword *written_mask);
	virtual long read_creation(long identifier, long *handler_index_out, dword *mask_out, long block_capacity, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void create(dword identifier, long handler_index, long update_flags, long count, s_update_block *blocks);
	virtual void creation_relevance(dword identifier, dword flags, s_update_observers const *observers, real *relevance, long *bits);
	virtual void describe_creation(dword identifier, long observers, long buffer_size, long buffer);
	virtual bool write_update(dword identifier, dword flags, long observers, s_bitstream *stream, long reserved_bits, dword *written_mask);
	virtual long read_update(dword identifier, long *updated_flags_out, long block_capacity, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void apply_update(dword identifier, long update_flags, long block_count, s_update_source const *source);
	virtual void update_relevance(dword identifier, dword flags, long time, s_update_observers const *observers, real *relevance, long *bits);
	virtual void deletion_relevance(dword identifier, long observers, real *relevance);
	virtual void remove_from_game(dword identifier);
	virtual void on_entity_replaced(long old_handle, long new_handle, long size, long data_address) {}
	virtual void free_entry(dword identifier);
	virtual bool is_entity_valid(dword identifier);
	virtual void advance_identifiers();
	virtual dword get_initial_update_mask(dword identifier);
	bool initialized;
	bool busy;
	byte unknown06[2];
	long world;
	union { long distribution; struct s_handle_peers *handle_table; };
	struct { long count; c_simulation_entity_definition *handlers[1]; } *handlers;
	s_simulation_entity entries[1 << k_entity_index_bits];

	void fill_entry(dword identifier, long handler_index, long creation_size, long creation_address, long state_size, long state_address);
	void release_entity_blocks(dword identifier);
	bool allocate_creation_data(long handler_index, long *size, void **creation_data);
	bool allocate_state(long handler_index, long *size, void **state);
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
