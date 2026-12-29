/* Network games send the state of units, multiplayer players and groups of breakable surfaces.
   Each type describes how to create it, what changed and how to apply an update. */

#ifndef UNIT_PLAYER_AND_SURFACE_ENTITIES_H
#define UNIT_PLAYER_AND_SURFACE_ENTITIES_H

#include "base_definitions.h"
#include "simulation_objects.h"
#include "event_definitions.h"
#include "player_team_colors.h"

/* Masks of three groups of fields in s_simulation_unit_state. The numbers of the groups are in simulation_objects.h.
   The live unit also has a separate bit that says whether camouflage is active. */
enum
{
	k_unit_update_weapon_set = 1 << k_unit_weapon_set_field,
	k_unit_update_camouflage = 1 << k_unit_camouflage_field,
	k_unit_update_grenades = 1 << k_unit_grenades_field
};

struct s_game_engine_player_update;

/* The first 12 bytes of a simulation entity, the shared form of a thing in a network game. Players find their slot by id.
   A breakable surface group keeps its number in the entity itself. */
struct s_entity_slot
{
	long id; /* Low 10 bits identify the entry. The top four bits distinguish successive uses. */
	short entity_type; /* e_simulation_entity_type, or NONE for a free slot */
	byte has_game_entity;
	signed char deletion_hold_count; /* Queued events that still need the entity. A positive count delays sending
	   the deletion. */
	long surface_group_index; /* Of a breakable surface group alone. NONE after removal. The group table covers 0 to 7.
	   The original can store numbers outside that range. */
};
CHECK_OFFSET(s_entity_slot, entity_type, 0x4);
CHECK_OFFSET(s_entity_slot, surface_group_index, 0x8);

/* Creation data sent once for a unit. Later changes travel in s_simulation_unit_state. */
struct s_unit_creation_data
{
	long scenario_index; /* Scenario placement, or NONE for a unit created during play without one. */
	long definition_index; /* Tag that defines the unit. */
	byte map_item_index; /* Scenario equipment index, or 0xff for none. */
	byte unknown09[3];
	long emblem_settings;
	s_player_appearance appearance; /* Copied from the controlling player, zeroed without one. */
	short team_index; /* NONE or a four-bit team number. */
};
CHECK_SIZE(s_unit_creation_data, 0x24);
CHECK_OFFSET(s_unit_creation_data, appearance, 0x10);
CHECK_OFFSET(s_unit_creation_data, team_index, 0x20);

/* The simulation calls these definitions through c_simulation_entity_definition in simulation_entity_table.h.
   Sizes are in bytes. The longs called entity, info, state, observers and output_stream hold the addresses of records.
   describe_creation writes text to the caller's buffer: the relevance, which says how much the entity matters to the
   receiving players, or -1 for a type with a fixed priority.
   Each presence bit tells the receiver whether a field follows.
   For players and surface groups, write_update returns true if there is room for all presence bits
   and the caller's reserved_bits. It keeps each requested field only if one extra bit remains
   beyond the remaining presence bits and reserved_bits.
   All three writers add the fields they write to the mask at written_flags.
   A writer can succeed even when no requested field fits. */

/* How a unit is created and kept up to date on other machines. The common object handlers call these methods for
   unit-specific work. */
class c_unit_type : public c_object_type_definition
{
public:
	virtual long get_entity_type();
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_data_size();
	virtual long get_update_field_count();
	virtual long get_creation_update_mask();

	/* Write the estimated creation size of 145 bits through bits. */
	virtual void estimate_creation_bits(long entity, long observers, long *bits);
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long buffer_size, char *buffer);

	/* Estimate the smallest update and write its bit count through the address in bits_address.
	   Add 14 bits to the shared object estimate, one to signal the presence of each unit group.
	   Then lower the estimate for selected groups that take fewer bits.
	   The grenade and camouflage tests use their field numbers, 22 and 23, as masks.
	   The other tests use the bits for their fields. */
	virtual void estimate_update_bits(long entity, long pending_update, long bits_address);

	/* Write the unit's placement, appearance and optional team. */
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	/* Read the creation data and return true if the stream is complete and the object
	   and appearance checks pass. */
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Write the requested groups that fit and return true if the common object update succeeds
	   and there is room for the unit's presence bits and the caller's reserved bits.
	   Success can leave every requested group unwritten. With observers, defer the vehicle and seat
	   until the receiving machine knows the vehicle entity. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	/* Return true for a complete, valid unit update. Mark each group read in read_flags even on failure.
	   A player and an actor cannot both control the unit. Both hands cannot select the same weapon slot.
	   Only the console accepts slots 4 to 6. Applying the update checks that the seat exists. */
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Return true if motion, scale, vitality, aim, battery use, camouflage strength and camouflage
	   fade rate agree at network precision. Clear these fields and the smoothing data in both
	   states even on a mismatch. Leave the camouflage active flag untouched and ignore it in the comparison. */
	virtual bool compare_states(long first_state, long second_state, long unused);

	/* Build the initial unit state and return true if the common object state can be built.
	   Start on foot, unarmed and aiming forward. Use the grenades from the unit definition
	   if the type is valid and the count is nonnegative. */
	virtual bool initialize_state(long data_size, long info, long state_size, s_simulation_object_entity_state *state);

	/* Update the unit's identifier and advance the salt on its vehicle reference.
	   The salt is the four-bit counter that distinguishes successive uses of an entity slot. */
	virtual void on_identifier_changed(s_simulation_entity *entity);

	/* Fill the creation data from the unit and its player. */
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);
	/* Refresh requested groups from the live unit and return the mask of changes.
	   Skip position and orientation while attached. Keep the old controller if both slots are set. */
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	/* Return true for a living unit. A joining machine must receive it before synchronization finishes. */
	virtual bool object_required_for_join(long object_index);
	/* Create the unit and return its object index or NONE. Clear the flags used for placement
	   and strip the starting weapons so updates can supply the inventory. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	/* Apply received groups and record the host's controller and seat assignments.
	   Clear invalid seats. Only distributed clients try to carry out the assignments. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);
	/* Prepare the unit for this machine to become the host and always return true.
	   Clear the controller, vehicle and seat that the old host assigned. */
	virtual bool accept_object(long object_index);
};

/* The game engine tracks a player's respawn, speed and lives separately from the unit being controlled.
   Creation sends a five-bit slot number. Only slots 0 to 15 are valid. */
class c_game_engine_player_entity_definition
{
public:
	virtual long get_entity_type();
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_data_size();
	virtual long get_update_field_count();
	virtual long get_creation_update_mask() { return 0; }
	virtual bool required_for_join(long entity) { return true; }
	virtual bool has_live_object(long entity) { return false; }
	virtual bool can_create_for_view(long entity, long observers) { return true; }

	virtual void estimate_creation_bits(long entity, long observers, long *bits);
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long buffer_size, char *buffer);
	virtual void estimate_update_bits(long entity, long pending_update, long *bits);

	virtual void write_creation_data(long data_size, short const *player_slot, long observers, s_bitstream *stream);
	/* Read the player slot and return true for 0 to 15, even if the stream is short. */
	virtual bool read_creation_data(long data_size, void *creation, s_bitstream *stream);

	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	/* Read the player update and return true if any group is marked present, even on a short read.
	   Replace the flags with the bits for the groups read. */
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);

	/* Return true if the speed multipliers differ by less than one network step.
	   Compare no other fields. Clear the multiplier in both states even on a mismatch. */
	virtual bool compare_states(s_game_engine_player_update *first, s_game_engine_player_update *second, long unused);
	virtual bool always_succeeds(long first, long second, long unused) { return true; }

	/* Write the owning player slot, or 16 if none matches. */
	virtual void capture_creation_data(s_entity_slot *entity, long data_size, short *player_slot);

	/* Ask the current game engine for the player's initial state and always return true. */
	virtual bool initialize_state(long data_size, short *player_slot, long state_size, long state);
	/* Collect changes to the player's state and return true if a player owns the entity.
	   flags_address points to the requested field mask. The game engine replaces that mask with
	   the fields it writes. */
	virtual bool collect_state_changes(s_entity_slot *entity, long flags_address, long state_size, long state);

	/* Refresh the identifier only in the slot that still refers to this entity index. */
	virtual void on_identifier_changed(s_entity_slot *entity);

	/* Replace the identifier for the received player slot and always return true. */
	virtual bool create_in_game(s_entity_slot *entity, long data_size, short *player_slot, long flags, long state_size, long state);
	/* Apply the update to the owning player and return true if the game engine accepts it.
	   Return false if no player owns the entity. */
	virtual bool apply_update(s_entity_slot *entity, long flags, long state_size, long state);
	/* Return true if a player owns this entity and the call clears that player's entity identifier.
	   Return false if no player owns it. */
	virtual bool remove_from_game(s_entity_slot *entity);
	virtual bool accept_on_host_change(long entity) { return true; }

	/* Write update relevance and period to the caller's buffer. */
	virtual void describe_update(long request, dword *update, long buffer_size, char *buffer);
};

/* The entity of a group of up to 32 breakable surfaces. Its state is one mask, in which a set bit
   marks a broken surface.
   Update flag bit 0 requests the mask, even at creation. */
class c_breakable_surface_group_entity_definition
{
public:
	virtual long get_entity_type();
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_data_size() { return sizeof(short); }
	virtual long get_update_field_count() { return 1; }
	virtual long get_creation_update_mask() { return 1; }
	virtual bool required_for_join(long entity) { return true; }
	virtual bool has_live_object(long entity) { return false; }
	virtual bool can_create_for_view(long entity, long observers) { return true; }

	virtual void estimate_creation_bits(long entity, long observers, long *bits);
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long buffer_size, char *buffer);
	virtual void estimate_update_bits(long entity, long pending_update, long *bits);

	virtual void write_creation_data(long data_size, void const *creation, long observers, s_bitstream *stream);
	/* Read the group number and return true if it is complete and passes the group number check.
	   The original rejects NONE. The PC version accepts only groups 0 through 7. */
	virtual bool read_creation_data(long data_size, short *group_index, s_bitstream *stream);

	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	/* Read the mask if present and always return true, even for an empty update. */
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);

	virtual bool compare_states(long first, long second, long unused) { return true; }
	virtual bool always_succeeds(long first, long second, long unused) { return true; }

	/* Copy the group number into the creation data. */
	virtual void capture_creation_data(s_entity_slot *entity, long data_size, short *group_index);

	/* Set the initial mask to zero for an intact group and always return true. */
	virtual bool initialize_state(long data_size, long creation, long state_size, long *state);
	/* Update assigned surface bits on request and always return true.
	   Leave unused bits and the update flag unchanged. */
	virtual bool collect_state_changes(s_entity_slot *entity, dword *flags, long state_size, dword *mask);

	/* Refresh the stored identifier if the entity index still matches. */
	virtual void on_identifier_changed(s_entity_slot *entity);

	/* Store the group number and always return true. Apply the initial mask if supplied. */
	virtual bool create_in_game(s_entity_slot *entity, long data_size, short *group_index, long flags, long state_size, long state);
	/* Break the indicated surfaces silently if breaking is enabled and always return true.
	   Clear bits never repair surfaces. */
	virtual bool apply_update(s_entity_slot *entity, long flags, long state_size, long state);
	/* Reset the entity's group number to NONE and always return true. */
	virtual bool remove_from_game(s_entity_slot *entity);
	/* Always return true so a new host can keep the surface group.
	   The host calls c_simulation_entity_definition::accept_on_host_change for every entity type.
	   This call also records the entity's identifier for groups 0 to 7.
	   Other group numbers have no effect. */
	virtual bool accept_on_host_change(s_entity_slot *entity);

	/* Write update relevance and period to the caller's buffer. */
	virtual void describe_update(long request, dword *update, long buffer_size, char *buffer);
};

#endif
