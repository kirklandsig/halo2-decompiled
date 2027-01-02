/* Keeps simulation entities in step across a distributed game.
   An entity represents an object or shared state such as the rules of a game.
   All channels share a c_simulation_entity_database with creation data and state for each s_simulation_entity.
   c_simulation_entity_definition supplies the operations for each type.
   The host sends each client the entities it needs, then changes to their state.
   Each client's channel decides which changes to send next.
   A view stands for one remote machine. The observers are the players on that machine, whose positions and aims decide
   what matters there (s_replication_observer_set). Some methods take the address of that set as a long. */

#ifndef SIMULATION_ENTITY_TABLE_H
#define SIMULATION_ENTITY_TABLE_H

#include "base_definitions.h"
#include "simulation_entity_identifier.h"
#include "layout_checks.h"

struct s_bitstream;
struct s_simulation_entity;
struct s_relevance_observers;
struct s_replication_observer_set;

/* An update that waits to be sent to one machine. The database uses it to estimate the update's size and priority for
   the players there. */
struct s_pending_update
{
	dword flags;                    /* One bit per field waiting to be sent. */
	long time;                      /* Last send in milliseconds, zero for an initial update. */
	s_relevance_observers const *observers;
};

/* The receiving channel holds two blocks for a creation (creation data, then full state)
   and one full state block for an update. Omitted fields keep their starting values. */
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

	/* required_for_join returns true if a joining machine needs this entity before synchronization.
	   can_create_for_view checks the type's requirements for this view. The database checks synchronization
	   separately. */
	virtual bool required_for_join(s_simulation_entity *entry) { return false; }
	virtual void unused_has_live_object_slot() {}
	virtual bool can_create_for_view(s_simulation_entity *entry,
		s_replication_observer_set const *observers) { return false; }

	/* Estimate the bits for creation data and the smallest pending update.
	   If allowed, an initial update adds its estimate and a presence bit to creation.
	   describe_creation writes the unscaled relevance score, sometimes -1 for a fixed priority. */
	virtual void estimate_creation_bits(s_simulation_entity *entry,
		s_replication_observer_set const *observers, long *bits) {}
	virtual void describe_creation(s_simulation_entity *entry, long observers, long buffer_size, long buffer) {}
	virtual void estimate_update_bits(s_simulation_entity *entry, s_pending_update const *pending_update, long *bits) {}

	/* Write creation data or read it and return true if the definition accepts it.
	   Some definitions leave the packet bounds check to the caller. */
	virtual void write_creation_data(long creation_size, void *creation_data,
		long observers, s_bitstream *stream) {}
	virtual bool read_creation_data(long creation_size, void *creation_data, s_bitstream *stream) { return false; }

	/* Write eligible requested fields that fit, or read an update into state. A unit can defer its seat assignment
	   until the recipient knows the vehicle. Each field has a presence bit, which tells the reader whether it follows.
	   Writing succeeds if the presence bits fit with reserved_bits left free, even if no fields fit.
	   Object readers check validity and packet bounds. The surface group reader always returns true.
	   Clear the output mask before either call. On success it identifies the fields transferred. */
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

	/* Create or register the entity in the game. A true result marks it present.
	   apply_update and remove_from_game return true on success. The database ignores both results.
	   Removing the association can leave the object in play. */
	virtual bool create_in_game(s_simulation_entity *entry, long creation_size, void *creation_data,
		long update_flags, long state_size, void *state) { return false; }
	virtual bool apply_update(s_simulation_entity *entry, long update_flags, long state_size,
		void *state) { return false; }
	virtual bool remove_from_game(s_simulation_entity *entry) { return false; }

	/* Return true if the new host can keep this entity. The check can change the game state. */
	virtual bool accept_on_host_change(void *entry) { return false; }
};

/* One entity's entry in the database, with its type, its link to the game, its creation data and its state.
   The entry owns the blocks of creation data and state even when the entity has yet to appear in the game. */
struct s_simulation_entity
{
	dword identifier;               /* Slot index and salt, or NONE when free. */
	short entity_type;              /* e_simulation_entity_type, which selects the definition, or NONE when free. */
	byte has_game_entity;           /* Set by local capture or successful creation in the receiving game. */
	signed char deletion_hold_count; /* Event references that delay sending the entity's deletion. */
	long object_index;              /* Also used for a surface group. NONE for game globals or a detached object. */
	long dirty_fields;              /* Marks fields for the host to compare with the game at the next flush. */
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
		struct s_simulation_object_entity_state *object_state;
		struct s_simulation_unit_state *unit_state;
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

	/* The entity definitions come first in s_simulation_definition_registry. definitions[1] stands
	   for the start of the array indexed by entity type. */
	struct s_definition_table
	{
		long count;
		c_simulation_entity_definition *definitions[1];
	} *definitions;
	s_simulation_entity entries[k_entity_slot_count];

	/* Write the type and creation data. Return true if no initial update is needed
	   or all requested fields allowed at creation are written successfully.
	   Both writers report the fields written and pass reserved_bits to the state writer.
	   The caller checks that reserved_bits remain free. */
	virtual bool write_creation(dword identifier, dword flags, long observers, s_bitstream *stream,
		long reserved_bits, dword *written_mask);

	/* Read the creation data and build the entity's full state, including any initial update.
	   Both readers return an e_replication_read_error and append at *block_count on success.
	   The caller must leave room for two blocks here and one for read_update. Neither checks block_capacity. */
	virtual long read_creation(long identifier, long *entity_type_out, dword *mask_out,
		long block_capacity, long *block_count, s_update_block *blocks, s_bitstream *stream);

	/* Take the received blocks, clear the caller's list and try to create the entity in the game. */
	virtual void create(dword identifier, long entity_type, long update_flags, long block_count,
		s_update_block *blocks);

	/* Estimate priority and bits, both zero if this view cannot receive the entity yet. */
	virtual void creation_relevance(dword identifier, dword flags, s_replication_observer_set const *observers,
		real *relevance, long *bits);

	/* Ask the entity type to describe its creation relevance in the supplied text buffer.
	   A type with a positive fixed priority can report -1 here. */
	virtual void describe_creation(dword identifier, long observers, long buffer_size, long buffer);

	/* Write the requested fields that fit and return true if the write succeeds for at least one field.
	   An ordinary update can send a subset of the requested fields. Sending none returns false. */
	virtual bool write_update(dword identifier, dword flags, long observers, s_bitstream *stream,
		long reserved_bits, dword *written_mask);

	/* Decode into a copy of the current state. In skip mode, rebuild the starting state from creation
	   data instead. A stale identifier or a failed allocation counts as bad data here. */
	virtual long read_update(dword identifier, long *updated_flags_out, long block_capacity, long *block_count,
		s_update_block *blocks, s_bitstream *stream);

	/* Copy the first block's full state and pass it and the received field mask to the game.
	   On PC skip both steps if the identifier or state size no longer matches. */
	virtual void apply_update(dword identifier, long update_flags, long block_count, s_update_block const *blocks);

	/* Estimate the minimum bits and priority of an update. Last send time is in milliseconds.
	   Both outputs are zero for a client view marked unsynchronized. */
	virtual void update_relevance(dword identifier, dword flags, long last_send_time,
		s_replication_observer_set const *observers, real *relevance, long *bits);

	/* Give the priority for sending the entity's deletion. It is 0.85 unless a queued event
	   still needs the entity and holds the priority at zero. */
	virtual void deletion_relevance(dword identifier, long observers, real *relevance);

	/* If present, request removal and clear the presence flag and dirty fields even on failure.
	   The blocks stay in the table until free_entry. */
	virtual void remove_from_game(dword identifier);
	virtual void on_entity_replaced(long old_handle, long new_handle, long entity_type, long payloads) {}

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

	/* Take ownership of both blocks and set the object index to NONE. Sizes are in bytes.
	   Object entities get a local object index later. Surface groups get a group number.
	   Entries for shared game state can keep NONE. */
	void fill_entry(dword identifier, long entity_type, long creation_size, long creation_address,
		long state_size, long state_address);

	/* Free both blocks and mark the slot empty. Supply the current identifier.
	   Only its slot bits are used. Nothing checks that the salt is current. */
	void release_entity_blocks(dword identifier);

	/* Return true if the requested block is ready. Both functions supply the cleared block and its
	   size in bytes through the output arguments. Zero creation bytes succeed with a null pointer. */
	bool allocate_creation_data(long entity_type, long *size, void **creation_data);
	bool allocate_state(long entity_type, long *size, void **state);

	/* Empty the entity table. The first reset initializes empty slots. Later resets free all occupied slots. */
	void reset_entries();

	/* Capture creation data and build the initial state. Even on failure, mark the entity
	   present and all fields dirty. */
	void capture_from_game(dword identifier);
};
CHECK_SIZE(c_simulation_entity_database, 0x8014);

/* Each frame while the simulation runs, the host checks marked fields against the game.
   Each definition can request unchanged fields too. The host clears the marks on
   occupied entries even if it skips the comparison or the comparison fails. */
void __fastcall entry_table_flush_updates(c_simulation_entity_database *table);

/* Reserves a local slot with cleared creation data and state. Returns the identifier or NONE on failure. */
long __fastcall entity_table_new_entity(c_simulation_entity_database *table, long entity_type);

/* Returns true and writes the identifiers only if the whole chain gets its blocks and slots.
   The two to four entities in a chain are created and deleted together. On failure the data and state
   blocks are freed, but replication_table_create_chain leaves any slots it already reserved in use. */
bool __fastcall entity_table_new_entities(
	long *identifiers, c_simulation_entity_database *table, long count, long const *entity_type_list);

#endif
