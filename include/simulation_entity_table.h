/* In a distributed game the host sends each machine the entities it needs, then changes to their state.
   The simulation keeps the creation data and current state for each entity. Each channel decides
   which changes to send next for the players on its machine. */

#ifndef SIMULATION_ENTITY_TABLE_H
#define SIMULATION_ENTITY_TABLE_H

#include "base_definitions.h"
#include "simulation_entity_identifier.h"
#include "layout_checks.h"

struct s_bitstream;
struct s_simulation_entity;
struct s_relevance_observers;
struct s_replication_observer_set;

/* The database uses the receiving machine's view to estimate an update's size and priority. */
struct s_update_state
{
	dword flags;                    /* One bit per field waiting to be sent. */
	long time;                      /* Last send in milliseconds, zero for an initial update. */
	s_relevance_observers const *observers;
};

/* The receiving channel holds two blocks for a creation (creation data, then state) and one for an update. */
struct s_update_block
{
	short size;                     /* Bytes, possibly zero for creation data. */
	short type;                     /* _payload_entity_creation or _payload_entity_state */
	void *block;
};
CHECK_SIZE(s_update_block, 8);

/* The database reads just the state pointer from the first block of a received update. */
struct s_update_source
{
	long size_and_type;             /* The two shorts at the start of s_update_block. */
	void *state;
};
CHECK_SIZE(s_update_source, sizeof(s_update_block));
CHECK_OFFSET(s_update_source, state, offsetof(s_update_block, block));

/* The database calls one definition per entity type. The numbered slots keep the places of methods
   it never calls. c_object_type_definition in simulation_objects.h has all 26 by name. The definitions
   for units, players and surfaces are in unit_player_and_surface_entities.h. */
class c_simulation_entity_definition
{
public:
	virtual void slot0() {}
	virtual void slot1() {}

	/* Sizes in memory are in bytes. The field count is the number of update flags, and the mask
	   selects which fields may accompany creation. */
	virtual long get_state_size() { return 0; }
	virtual long get_creation_data_size() { return 0; }
	virtual long get_update_field_count() { return 0; }
	virtual dword get_creation_update_mask() { return 0; }

	/* A joining machine needs some entities before its view is synchronized. */
	virtual bool required_for_join(s_simulation_entity *entry) { return false; }
	virtual void slot7() {}
	virtual bool can_create_for_view(s_simulation_entity *entry,
		s_replication_observer_set const *observers) { return false; }

	/* The channel budgets for creation data and the smallest update separately. */
	virtual void estimate_creation_bits(s_simulation_entity *entry,
		s_replication_observer_set const *observers, long *bits) {}
	virtual void describe_creation(s_simulation_entity *entry, long observers, long buffer_size, long buffer) {}
	virtual void estimate_update_bits(s_simulation_entity *entry, s_update_state const *state, long *bits) {}

	virtual void write_creation_data(long creation_size, void *creation_data,
		long observers, s_bitstream *stream) {}
	virtual bool read_creation_data(long creation_size, void *creation_data, s_bitstream *stream) { return false; }

	/* The rest of the packet needs reserved_bits. Both directions report the fields actually transferred. */
	virtual bool write_update(bool is_creation, dword mask, dword *written_mask, long state_size, void *state,
		long observers, s_bitstream *stream, long reserved_bits) { return false; }
	virtual bool read_update(bool is_creation, dword *read_mask, long state_size, void *state,
		s_bitstream *stream) { return false; }
	virtual void slot16() {}
	virtual void slot17() {}

	/* The host captures creation data once. Both machines use it to build the same starting state. */
	virtual void capture_creation_data(s_simulation_entity *entry, long creation_size, void *creation_data) {}
	virtual bool initialize_state(long creation_size, long creation_address,
		long state_size, void *state) { return false; }

	/* Refresh the requested fields from the game. On success changed_flags selects the fields to send. */
	virtual bool collect_state_changes(void *entry, long *changed_flags,
		long state_size, void *state) { return false; }

	/* Pass the new identifier to the game when the host changes. */
	virtual void on_identifier_changed(void *entry) {}

	virtual bool create_in_game(s_simulation_entity *entry, long creation_size, void *creation_data,
		long update_flags, long state_size, void *state) { return false; }
	virtual bool apply_update(s_simulation_entity *entry, long update_flags, long state_size,
		void *state) { return false; }
	virtual bool remove_from_game(s_simulation_entity *entry) { return false; }

	/* Can the new host keep this entity? */
	virtual bool is_valid(void *entry) { return false; }
};

/* One database slot owns both blocks even when the entity has yet to appear in the game. */
struct s_simulation_entity
{
	dword identifier;               /* Slot index and salt, or NONE when free. */
	short handler_index;            /* Entity type in the definition registry, or NONE when free. */
	byte has_game_entity;           /* Set by local capture or successful creation in the receiving game. */
	signed char pending_event_count; /* Only queued events that delay deletion count. */
	long object_index;              /* Also used for a surface group. NONE for game globals or a detached object. */
	union
	{
		long dirty_fields;           /* Fields the host must compare with the game at the next flush. */
		dword dirty_field_mask;
	};
	long creation_data_size;        /* Bytes, zero if this type needs no creation data. */
	union
	{
		void *creation_data;
		struct s_entity_info *object_creation_data;
		struct s_projectile_state *projectile_creation_data;
	};
	long state_size;                /* Bytes in the full state, including fields omitted from the last update. */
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

/* The distributed world keeps one database for all channels. It serves as their replication owner.
   The first sixteen methods follow the order the channels and the shared slot table use. */
struct c_simulation_entity_database
{
	bool initialized;               /* Set after the first reset marks every slot free. */
	bool busy;                      /* Set during reset. */
	byte unknown06[2];
	long world;                     /* Address of the simulation world. */
	union
	{
		long distribution;          /* The shared slot table starts at the address of the distribution. */
		struct s_replication_entity_table *slot_table;
	};

	/* The entity definitions come first in s_simulation_definition_registry. handlers[1] stands
	   for the start of the array indexed by entity type. */
	struct s_entity_handlers
	{
		long count;
		c_simulation_entity_definition *handlers[1];
	} *handlers;
	s_simulation_entity entries[k_entity_slot_count];

	/* Write the type, creation data and all requested fields allowed at creation. A partial update fails.
	   Both writers leave reserved_bits for the rest of the packet and report the mask they wrote. */
	virtual bool write_creation(dword identifier, dword flags, long observers, s_bitstream *stream,
		long reserved_bits, dword *written_mask);

	/* Both readers return an e_replication_read_error and append at *block_count on success.
	   The caller must leave room for two blocks here and one for read_update. Neither checks block_capacity. */
	virtual long read_creation(long identifier, long *handler_index_out, dword *mask_out,
		long block_capacity, long *block_count, s_update_block *blocks, s_bitstream *stream);

	/* Take the received blocks, clear the caller's list and try to create the entity in the game. */
	virtual void create(dword identifier, long handler_index, long update_flags, long block_count,
		s_update_block *blocks);

	/* Estimate priority and bits, both zero if this view cannot receive the entity yet. */
	virtual void creation_relevance(dword identifier, dword flags, s_replication_observer_set const *observers,
		real *relevance, long *bits);

	/* Ask the entity type to describe its priority in the supplied text buffer. */
	virtual void describe_creation(dword identifier, long observers, long buffer_size, long buffer);

	/* An ordinary update can send a subset of the requested fields. Sending none returns false. */
	virtual bool write_update(dword identifier, dword flags, long observers, s_bitstream *stream,
		long reserved_bits, dword *written_mask);

	/* Decode into a copy of the current state. In skip mode, rebuild the starting state from creation
	   data instead. A stale identifier or a failed allocation counts as bad data here. */
	virtual long read_update(dword identifier, long *updated_flags_out, long block_capacity, long *block_count,
		s_update_block *blocks, s_bitstream *stream);

	/* Copy the full state from the first block but apply only the received fields to the game. */
	virtual void apply_update(dword identifier, long update_flags, long block_count, s_update_source const *source);

	/* Estimate priority and minimum bits using the last send time in milliseconds. Both outputs are zero
	   until the other machine is synchronized. */
	virtual void update_relevance(dword identifier, dword flags, long last_send_time,
		s_replication_observer_set const *observers, real *relevance, long *bits);

	/* Deletion has priority 0.85 unless a queued event holds it at zero. */
	virtual void deletion_relevance(dword identifier, long observers, real *relevance);

	/* Remove the entity if present. Its blocks stay in the table until free_entry. */
	virtual void remove_from_game(dword identifier);
	virtual void on_entity_replaced(long old_handle, long new_handle, long handler_index, long payloads) {}
	virtual void free_entry(dword identifier);

	/* A new host checks which entities it can keep, then advances the salt of every occupied slot. */
	virtual bool is_entity_valid(dword identifier);
	virtual void advance_identifiers();

	/* Fields a new sender needs beyond the state implied by creation, or zero if the comparison fails. */
	virtual dword get_initial_update_mask(dword identifier);

	/* Take ownership of both blocks. Sizes are in bytes. The caller supplies the object index later. */
	void fill_entry(dword identifier, long handler_index, long creation_size, long creation_address,
		long state_size, long state_address);

	/* Free both blocks and mark the slot empty. Only the slot bits of identifier are checked. */
	void release_entity_blocks(dword identifier);

	/* Both return cleared blocks and byte counts. Zero creation bytes succeed with a null pointer. */
	bool allocate_creation_data(long handler_index, long *size, void **creation_data);
	bool allocate_state(long handler_index, long *size, void **state);

	/* The first reset initializes empty slots. Later resets free all occupied slots. */
	void reset_entries();

	/* Capture the local entity and mark every field for comparison with the initial state. */
	void capture_from_game(dword identifier);
};
CHECK_SIZE(c_simulation_entity_database, 0x8014);

/* Once a frame the host checks dirty fields against the game, queues the fields each definition requests
   and clears the dirty masks. A definition can ask to repeat a field even when its value is unchanged. */
void __fastcall entry_table_flush_updates(c_simulation_entity_database *table);

/* Reserves a local slot with cleared creation data and state. Returns the identifier or NONE on failure. */
long __fastcall entity_table_new_entity(c_simulation_entity_database *table, long handler_index);

/* Fills two to four entries only after the whole chain has handles. On failure the data and state blocks
   are freed, but replication_table_create_chain leaves any slots it already reserved in use. */
bool __fastcall entity_table_new_entities(
	long *identifiers, c_simulation_entity_database *table, long count, long const *handler_indices);

#endif
