/* Defines the records and methods that keep simulation entities in step across a distributed game.
   An entity stands for an object or for shared state such as the rules of a multiplayer game.
   Start with s_simulation_entity for one entity's creation data and current state.
   Then see c_simulation_entity_database for the table shared by all channels and
   c_simulation_entity_definition for the operations that depend on the entity type.
   The host sends each machine the entities it needs, then changes to their state.
   Each machine has a channel that decides which changes to send next to the players there. */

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

/* One piece of an entity's data as it was read from a packet. The receiving channel holds two blocks for
   a creation (creation data, then state) and one for an update. */
struct s_update_block
{
	short size;                     /* Bytes, possibly zero for creation data. */
	short type;                     /* _payload_entity_creation or _payload_entity_state */
	void *block;
};
CHECK_SIZE(s_update_block, 8);

/* The database calls one definition per entity type. The five methods with names that end in _slot are never
   called here. They keep the places of the methods of that name in c_object_type_definition in
   simulation_objects.h, which has the signatures of all 26. The definitions for units, players and surfaces
   are in unit_player_and_surface_entities.h. */
class c_simulation_entity_definition
{
public:
	virtual void unused_get_entity_type_slot() {}
	virtual void unused_get_name_slot() {}

	/* Return the sizes of the state and creation data in memory, the number of update fields
	   and the mask of fields that may accompany creation. Sizes are in bytes.
	   Each update field has one flag. */
	virtual long get_state_size() { return 0; }
	virtual long get_creation_data_size() { return 0; }
	virtual long get_update_field_count() { return 0; }
	virtual dword get_creation_update_mask() { return 0; }

	/* Returns true if a joining machine needs this entity before its view is synchronized.
	   can_create_for_view checks whether this particular view can receive it. */
	virtual bool required_for_join(s_simulation_entity *entry) { return false; }
	virtual void unused_has_live_object_slot() {}
	virtual bool can_create_for_view(s_simulation_entity *entry,
		s_replication_observer_set const *observers) { return false; }

	/* Estimate the bits needed for creation data and for the smallest pending update.
	   If the type allows an initial update, the database adds its estimated size and
	   a presence bit to the creation estimate. describe_creation writes a description
	   of the creation priority into the supplied text buffer. */
	virtual void estimate_creation_bits(s_simulation_entity *entry,
		s_replication_observer_set const *observers, long *bits) {}
	virtual void describe_creation(s_simulation_entity *entry, long observers, long buffer_size, long buffer) {}
	virtual void estimate_update_bits(s_simulation_entity *entry, s_update_state const *state, long *bits) {}

	virtual void write_creation_data(long creation_size, void *creation_data,
		long observers, s_bitstream *stream) {}
	virtual bool read_creation_data(long creation_size, void *creation_data, s_bitstream *stream) { return false; }

	/* Write an update and return true if it fits with reserved_bits left for the rest of the packet.
	   The writer can omit requested fields even on success. Read an update and return true if
	   the entity type accepts it. Object readers check that the data is valid and the read fits
	   in the packet. The surface group reader always returns true. Both directions report
	   the fields actually transferred. */
	virtual bool write_update(bool is_creation, dword mask, dword *written_mask, long state_size, void *state,
		long observers, s_bitstream *stream, long reserved_bits) { return false; }
	virtual bool read_update(bool is_creation, dword *read_mask, long state_size, void *state,
		s_bitstream *stream) { return false; }
	virtual void unused_compare_states_slot() {}
	virtual void unused_always_succeeds_slot() {}

	/* Capture the entity's creation data from the game once on the host.
	   initialize_state returns true if it builds the starting state from that data.
	   Both machines use it to build the same starting state. */
	virtual void capture_creation_data(s_simulation_entity *entry, long creation_size, void *creation_data) {}
	virtual bool initialize_state(long creation_size, long creation_address,
		long state_size, void *state) { return false; }

	/* Return true if the comparison with the game succeeds.
	   On entry changed_flags selects the fields to refresh. On success it selects the fields
	   to send, which can include fields the definition asks to repeat. */
	virtual bool collect_state_changes(void *entry, long *changed_flags,
		long state_size, void *state) { return false; }

	/* Pass the new identifier to the game when the host changes. */
	virtual void on_identifier_changed(void *entry) {}

	virtual bool create_in_game(s_simulation_entity *entry, long creation_size, void *creation_data,
		long update_flags, long state_size, void *state) { return false; }
	virtual bool apply_update(s_simulation_entity *entry, long update_flags, long state_size,
		void *state) { return false; }
	virtual bool remove_from_game(s_simulation_entity *entry) { return false; }

	/* Return true if the new host can keep this entity. The check can change the game state. */
	virtual bool accept_on_host_change(void *entry) { return false; }
};

/* One database slot owns both blocks even when the entity has yet to appear in the game. */
struct s_simulation_entity
{
	dword identifier;               /* Slot index and salt, or NONE when free. */
	short handler_index;            /* Entity type in the definition registry, or NONE when free. */
	byte has_game_entity;           /* Set by local capture or successful creation in the receiving game. */
	signed char pending_event_count; /* Only queued events that delay deletion count. */
	long object_index;              /* Also used for a surface group. NONE for game globals or a detached object. */
	long dirty_fields;           /* Fields the host must compare with the game at the next flush. */
	long creation_data_size;        /* Bytes, zero if this type needs no creation data. */
	union
	{
		void *creation_data;
		struct s_entity_info *object_creation_data;
		struct s_projectile_creation_data *projectile_creation_data;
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

/* The distributed world keeps one database for all channels. The channels and the slot table that they share know
   it as their owner (c_replication_entity_owner). They ask it to rate and write what goes out, to read and apply
   what comes in, and to make, check and free entities. The virtual methods stand in the order of that
   interface. The last three are for the slot table alone. */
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

	/* Write the entity's creation and return true if every requested field allowed at creation is written
	   successfully. The type and creation data come first. A partial initial update fails.
	   Both writers report the mask they wrote and pass reserved_bits to the state writer.
	   The caller checks that the rest of the packet still has that much room. */
	virtual bool write_creation(dword identifier, dword flags, long observers, s_bitstream *stream,
		long reserved_bits, dword *written_mask);

	/* Read the creation data and build the entity's full state, including any initial update.
	   Both readers return an e_replication_read_error and append at *block_count on success.
	   The caller must leave room for two blocks here and one for read_update. Neither checks block_capacity. */
	virtual long read_creation(long identifier, long *handler_index_out, dword *mask_out,
		long block_capacity, long *block_count, s_update_block *blocks, s_bitstream *stream);

	/* Take the received blocks, clear the caller's list and try to create the entity in the game. */
	virtual void create(dword identifier, long handler_index, long update_flags, long block_count,
		s_update_block *blocks);

	/* Estimate priority and bits, both zero if this view cannot receive the entity yet. */
	virtual void creation_relevance(dword identifier, dword flags, s_replication_observer_set const *observers,
		real *relevance, long *bits);

	/* Ask the entity type to describe its creation relevance in the supplied text buffer.
	   A type with a positive fixed weight can report -1 here. */
	virtual void describe_creation(dword identifier, long observers, long buffer_size, long buffer);

	/* Write the requested fields that fit and return true if the write succeeds for at least one field.
	   An ordinary update can send a subset of the requested fields. Sending none returns false. */
	virtual bool write_update(dword identifier, dword flags, long observers, s_bitstream *stream,
		long reserved_bits, dword *written_mask);

	/* Decode into a copy of the current state. In skip mode, rebuild the starting state from creation
	   data instead. A stale identifier or a failed allocation counts as bad data here. */
	virtual long read_update(dword identifier, long *updated_flags_out, long block_capacity, long *block_count,
		s_update_block *blocks, s_bitstream *stream);

	/* Copy the full state from the first block and ask the definition to update the game.
	   Give it the full state and a mask of the received fields. The PC version first checks
	   that the block still fits the entity. */
	virtual void apply_update(dword identifier, long update_flags, long block_count, s_update_block const *blocks);

	/* Estimate priority and minimum bits using the last send time in milliseconds. Both outputs are zero
	   until the other machine is synchronized. */
	virtual void update_relevance(dword identifier, dword flags, long last_send_time,
		s_replication_observer_set const *observers, real *relevance, long *bits);

	/* Give the priority for sending the entity's deletion. It is 0.85 unless a queued event
	   still needs the entity and holds the priority at zero. */
	virtual void deletion_relevance(dword identifier, long observers, real *relevance);

	/* Remove the entity if present. Its blocks stay in the table until free_entry. */
	virtual void remove_from_game(dword identifier);
	virtual void on_entity_replaced(long old_handle, long new_handle, long handler_index, long payloads) {}

	/* Frees both blocks and empties the entry, once no channel needs the entity. */
	virtual void free_entry(dword identifier);

	/* Return true if the new host can keep this entity.
	   After checking the entities, the new host calls advance_identifiers to advance the salt
	   of every occupied slot. The salt distinguishes successive occupants of a slot. */
	virtual bool is_entity_valid(dword identifier);
	virtual void advance_identifiers();

	/* Return the mask of fields a new sender needs to send with or after creation.
	   The definition compares the game with the state implied by creation and can request
	   unchanged fields too. Return zero if the comparison fails. */
	virtual dword get_initial_update_mask(dword identifier);

	/* Take ownership of both blocks. Sizes are in bytes. The caller supplies the object index later. */
	void fill_entry(dword identifier, long handler_index, long creation_size, long creation_address,
		long state_size, long state_address);

	/* Free both blocks and mark the slot empty. Only the slot bits of identifier are checked. */
	void release_entity_blocks(dword identifier);

	/* Return true if the requested block is ready. Both functions supply the cleared block and its
	   size in bytes through the output arguments. Zero creation bytes succeed with a null pointer. */
	bool allocate_creation_data(long handler_index, long *size, void **creation_data);
	bool allocate_state(long handler_index, long *size, void **state);

	/* Empty the entity table. The first reset initializes empty slots. Later resets free all occupied slots. */
	void reset_entries();

	/* Capture the local entity and mark every field for comparison with the initial state. */
	void capture_from_game(dword identifier);
};
CHECK_SIZE(c_simulation_entity_database, 0x8014);

/* Queue the fields each entity definition requests and clear the dirty masks.
   Once a frame the host checks dirty fields, those that may have changed, against the game.
   A definition can ask to repeat a field even when its value is unchanged. */
void __fastcall entry_table_flush_updates(c_simulation_entity_database *table);

/* Reserves a local slot with cleared creation data and state. Returns the identifier or NONE on failure. */
long __fastcall entity_table_new_entity(c_simulation_entity_database *table, long handler_index);

/* Returns true and writes the identifiers only if the whole chain gets its blocks and slots.
   The two to four entities in a chain are created and deleted together. On failure the data and state
   blocks are freed, but replication_table_create_chain leaves any slots it already reserved in use. */
bool __fastcall entity_table_new_entities(
	long *identifiers, c_simulation_entity_database *table, long count, long const *handler_indices);

#endif
