/* Network games send the state of units, multiplayer players and groups of breakable surfaces.
   Each type describes how to create it, what changed and how to apply an update. */

#ifndef UNIT_PLAYER_AND_SURFACE_ENTITIES_H
#define UNIT_PLAYER_AND_SURFACE_ENTITIES_H

#include "base_definitions.h"
#include "simulation_objects.h"
#include "event_definitions.h"
#include "player_team_colors.h"

/* The first three masks select groups in s_unit_entity_update. Camouflage also has a bit on the live unit. */
enum
{
	k_unit_update_weapon_set = 1 << k_unit_weapon_set_field,
	k_unit_update_camouflage = 1 << k_unit_camouflage_field,
	k_unit_update_grenades = 1 << k_unit_grenades_field,
	_unit_camouflage_active_bit = 3,
	k_unit_camouflage_active = 1 << _unit_camouflage_active_bit
};

struct s_game_engine_player_update;

/* The first 12 bytes of a simulation entity. Players find their slot by id.
   A breakable surface group keeps its number in the entity itself. */
struct s_entity_slot
{
	long id; /* Low 10 bits identify the entry. The top four bits distinguish successive uses. */
	short definition_index;
	byte has_game_entity;
	signed char pending_event_count;
	long slot; /* Surface group 0 to 7, or NONE after removal. */
};
CHECK_OFFSET(s_entity_slot, definition_index, 0x4);
CHECK_OFFSET(s_entity_slot, slot, 0x8);

/* Creation data sent once for a unit. Later changes travel in s_unit_entity_update. */
struct s_unit_entity_state
{
	long scenario_index; /* Scenario placement, or NONE for a unit created during play without one. */
	long definition_index;
	byte map_item_index; /* Scenario equipment index, or 0xff for none. */
	byte unknown09[3];
	long emblem_settings;
	s_player_appearance appearance; /* Copied from the controlling player, zeroed without one. */
	short team_index; /* NONE or a four-bit team number. */
};
CHECK_SIZE(s_unit_entity_state, 0x24);
CHECK_OFFSET(s_unit_entity_state, appearance, 0x10);
CHECK_OFFSET(s_unit_entity_state, team_index, 0x20);

/* The slot numbers follow c_simulation_entity_definition in simulation_entity_table.h.
   v0 and v1 give the type and name. v2 and v3 give state and creation sizes in bytes.
   v4 counts update fields and v5 selects those sent at creation. v6 to v8 test whether the
   entity is needed on join, has a live object and can be created for the observers.
   v9 and v11 write bit estimates for creation and the smallest update. v10 describes creation
   relevance in the caller's buffer. v12 writes creation data and v13 checks it on receipt.
   In v14, written_flags is the address of the mask to extend with fields that fit after reserving
   reserved_bits. Success need not mean every requested field fit. v15 reads the fields present. */

/* The simulation uses the common object handlers for the rest of the unit's lifetime. */
class c_unit_type : public c_object_type_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual long v3();
	virtual long v4();
	virtual long v5();

	/* Allow 145 bits for creation. */
	virtual void v9(long entity, long observers, long *bits);
	virtual void v10(s_creation_request *request, long observers, long buffer_size, char *buffer);

	/* Write the estimate through the address in bits. Include 14 unit presence bits. */
	virtual void v11(long entity, long pending_update, long bits);

	/* Send placement, appearance and optional team. Reject invalid data or a short stream. */
	virtual void v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Omits the vehicle and seat until the receiving machine knows the vehicle entity. */
	virtual bool v14(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	/* Set bits through read_flags. Reject invalid fields, conflicting controllers or a truncated update. */
	virtual bool v15(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Compare motion, scale, vitality, aim, battery use and camouflage at network precision.
	   Clear these fields and the smoothing data in both states even on a mismatch. */
	virtual bool v16(long first_state, long second_state, long unused);

	/* Start on foot, unarmed, aiming forward, with the grenades from the unit definition. */
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);

	/* Update the unit's identifier and advance the salt on its vehicle reference. */
	virtual void v21(s_simulation_entity *entity);

	/* Fill the creation data from the unit and its player. */
	virtual void v26(long object_index, long data_size, s_entity_state *state);
	/* Refresh requested groups from the live unit and return the mask of changes. */
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	/* Return true for a living unit. A joining machine must receive it before synchronization finishes. */
	virtual bool v28(long object_index);
	/* Create the unit without weapons for the updates to fill in. Return its object index or NONE. */
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	/* Apply received groups and follow the host's controller and seat assignments. */
	virtual void v31(long object_index, long flags, long state_size, long state);
	/* Clear replicated controller and seat references before reuse. Always succeeds. */
	virtual bool v32(long object_index);
};

/* The game engine tracks a player's respawn, speed and lives separately from the unit being controlled.
   Creation sends a five-bit slot number. Only slots 0 to 15 are valid. */
class c_game_engine_player_entity_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual long v3();
	virtual long v4();
	virtual long v5() { return 0; }
	virtual bool v6(long entity) { return true; }
	virtual bool has_live_object(long entity) { return false; }
	virtual bool v8(long entity, long observers) { return true; }

	virtual void v9(long entity, long observers, long *bits);
	virtual void v10(s_creation_request *request, long observers, long buffer_size, char *buffer);
	virtual void v11(long entity, long pending_update, long *bits);

	virtual void v12(long data_size, short const *player_slot, long observers, s_bitstream *stream);
	virtual bool v13(long data_size, void *creation, s_bitstream *stream);

	virtual bool v14(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	/* Replace the flags with the groups read. Return false for an empty update. */
	virtual bool v15(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);

	/* Compare only the speed multiplier and clear it in both states even on a mismatch. */
	virtual bool v16(s_game_engine_player_update *first, s_game_engine_player_update *second, long unused);
	virtual bool v17(long first, long second, long unused) { return true; }

	/* Write the owning player slot, or 16 if none matches. */
	virtual void v18(s_entity_slot *entity, long data_size, short *slot);

	/* Ask the current game engine for the player's initial state. */
	virtual bool v19(long data_size, short *creation, long state_size, long state);
	/* flags is the address of the requested field mask. The game engine replaces it with the
	   fields written. Return false without an owning player. */
	virtual bool v20(s_entity_slot *entity, long flags, long state_size, long state);

	/* Refresh the identifier only in the slot that still refers to this entity index. */
	virtual void v21(s_entity_slot *entity);

	/* Replace the identifier for the received player slot. */
	virtual bool v22(s_entity_slot *entity, long data_size, short *slot, long flags, long state_size, long state);
	/* Return whether the owning player's game engine accepted the update. */
	virtual bool v23(s_entity_slot *entity, long flags, long state_size, long state);
	/* Remove the player's entity identifier. Return false if no player owns it. */
	virtual bool v24(s_entity_slot *entity);
	virtual bool v25(long entity) { return true; }

	/* Write update relevance and period to the caller's buffer. */
	virtual void v26(long request, dword *update, long buffer_size, char *buffer);
};

/* Each group sends one mask of up to 32 surfaces. A set bit means broken. */
class c_breakable_surface_group_entity_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual long v3() { return sizeof(short); }
	virtual long v4() { return 1; }
	virtual long v5() { return 1; }
	virtual bool v6(long entity) { return true; }
	virtual bool has_live_object(long entity) { return false; }
	virtual bool v8(long entity, long observers) { return true; }

	virtual void v9(long entity, long observers, long *bits);
	virtual void v10(s_creation_request *request, long observers, long buffer_size, char *buffer);
	virtual void v11(long entity, long pending_update, long *bits);

	virtual void v12(long data_size, void const *creation, long observers, s_bitstream *stream);
	/* Reject an incomplete group number or NONE. */
	virtual bool v13(long data_size, short *group_index, s_bitstream *stream);

	virtual bool v14(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	/* Read a mask only when present. Even an empty update returns true. */
	virtual bool v15(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);

	virtual bool v16(long first, long second, long unused) { return true; }
	virtual bool v17(long first, long second, long unused) { return true; }

	/* Copy the group number into the creation data. */
	virtual void v18(s_entity_slot *entity, long data_size, short *slot);

	/* Start with every surface intact. */
	virtual bool v19(long data_size, long creation, long state_size, long *state);
	/* Rebuild the mask only when requested. The update bit stays set even if nothing changed. */
	virtual bool v20(s_entity_slot *entity, dword *flags, long state_size, dword *mask);

	/* Refresh the stored identifier if the entity index still matches. */
	virtual void v21(s_entity_slot *entity);

	/* Remember the group number and apply the initial mask if supplied. */
	virtual bool v22(s_entity_slot *entity, long data_size, short *slot, long flags, long state_size, long state);
	/* Break the indicated surfaces silently if breaking is enabled. Clear bits never repair surfaces. */
	virtual bool v23(s_entity_slot *entity, long flags, long state_size, long state);
	/* Reset the entity's group number to NONE. */
	virtual bool v24(s_entity_slot *entity);
	/* Register the new identifier for groups 0 to 7. Other numbers have no effect and still return true. */
	virtual bool v25(s_entity_slot *entity);

	/* Write update relevance and period to the caller's buffer. */
	virtual void v26(long request, dword *update, long buffer_size, char *buffer);
};

#endif
