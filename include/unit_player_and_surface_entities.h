#ifndef UNIT_PLAYER_AND_SURFACE_ENTITIES_H
#define UNIT_PLAYER_AND_SURFACE_ENTITIES_H

/* How units, multiplayer players and groups of breakable surfaces are kept the same on all machines of a
   network game: one definition class for each, and the records they read and write. The base class of the
   unit type is in simulation_objects.h; the events sent beside the entities are in event_definitions.h. */

#include "base_definitions.h"
#include "simulation_objects.h"
#include "event_definitions.h"
#include "player_team_colors.h"

/* an entity as the player and breakable surface definitions see it. The identifier has a 10-bit index and,
   in its top four bits, a salt. A breakable surface group keeps its number (0 to 7) in slot. */
struct s_entity_slot
{
	long id;
	byte definition_index[4];
	long slot;
};

// The sender collects the same unit fields that the update codec reads.
enum
{
	k_unit_update_weapon_set = 1 << k_unit_weapon_set_field,
	k_unit_update_camouflage = 1 << k_unit_camouflage_field,
	k_unit_update_grenades = 1 << k_unit_grenades_field,
	_unit_camouflage_active_bit = 3,
	k_unit_camouflage_active = 1 << _unit_camouflage_active_bit
};

struct s_game_engine_player_update;

/* what another machine needs to create a unit (its creation data, 0x24 bytes). scenario_index is the unit's
   placement in the scenario, or NONE; team_index is -1 or fits in four bits. */
struct s_unit_entity_state
{
	long scenario_index;
	long definition_index;
	byte map_item_index;
	byte unknown09[3];
	long emblem_settings;
	s_player_appearance appearance;
	short team_index;
};
CHECK_SIZE(s_unit_entity_state, 0x24);
CHECK_OFFSET(s_unit_entity_state, appearance, 0x10);
CHECK_OFFSET(s_unit_entity_state, team_index, 0x20);

/* What the numbered methods do, in all three classes:
   v0 the number of the entity type; v1 its name; v2 the size of its state; v3 the size of its creation data;
   v4 the number of update flags; v5 the update flags that may go with a creation;
   v6 whether it is created for a machine without observers; v7 whether the entity has a live object;
   v8 whether it can be created for the given observers now;
   v9 and v11 estimate the bits for creation and the smallest update. v10 describes creation relevance.
   v12 and v13 write and read the creation data. v14 and v15 write and read an update.
   v16 compares selected fields at network precision and clears them in both states. For players it checks
   only speed. For breakable surfaces it always returns true.
   v18 fills the creation data from the game; v19 makes the first state from the creation data;
   v20 brings the state up to date with the game and gives the flags of what changed;
   v21 passes on the entity's new identifier; v22 creates the thing in the game from received data;
   v23 applies a received update and v24 removes the entity from the game.
   v25 calls v32 for an existing unit, records the identifier for a surface group in slots 0 to 7,
   and simply returns true for a player.
   For players and surface groups v26 describes update relevance and period. In the unit type
   v26 fills the creation data, v27 collects the changes, v28 answers v6 (no if the unit's body is depleted),
   v29 creates the unit, v31 applies an update, and v32 forgets the player, actor, vehicle and seat last
   received. */

/* the unit object type (vtable at 0x451b18) */
class c_unit_type : public c_object_type_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual long v3();
	virtual long v4();
	virtual long v5();
	virtual void v9(long entity, long observers, long *bits);
	virtual void v10(s_creation_request *request, long observers, long buffer_size, char *buffer);
	virtual void v11(long entity, long pending_update, long bits);
	virtual void v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);
	virtual bool v16(long first_state, long second_state, long unused);
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);
	virtual void v21(s_simulation_entity *entity);
	virtual void v26(long object_index, long data_size, s_entity_state *state);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual bool v28(long object_index);
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual void v31(long object_index, long flags, long state_size, long state);
	virtual bool v32(long object_index);
};

/* a player of a multiplayer game: respawn time, speed, lives left and the like. The creation data is the
   player's number, 0 to 15 (vtable at 0x4514e8). */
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
	virtual bool v7(long entity) { return false; }
	virtual bool v8(long entity, long observers) { return true; }
	virtual void v9(long entity, long observers, long *bits);
	virtual void v10(s_creation_request *request, long observers, long buffer_size, char *buffer);
	virtual void v11(long entity, long pending_update, long *bits);
	virtual void v12(long data_size, void const *creation, long observers, s_bitstream *stream);
	virtual bool v13(long data_size, void *creation, s_bitstream *stream);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual bool v16(s_game_engine_player_update *first, s_game_engine_player_update *second, long unused);
	virtual bool v17(long first, long second, long unused) { return true; }
	virtual void v18(s_entity_slot *entity, long data_size, short *slot);
	virtual bool v19(long data_size, short *creation, long state_size, long state);
	virtual bool v20(s_entity_slot *entity, long flags, long state_size, long state);
	virtual void v21(s_entity_slot *entity);
	virtual bool v22(s_entity_slot *entity, long data_size, short *slot, long flags, long state_size, long state);
	virtual bool v23(s_entity_slot *entity, long flags, long state_size, long state);
	virtual bool v24(s_entity_slot *entity);
	virtual bool v25(long entity) { return true; }
	virtual void v26(long request, dword *update, long buffer_size, char *buffer);
};

/* a group of up to 32 breakable surfaces: its state is a mask with one bit for each surface that is
   broken (vtable at 0x4517a8) */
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
	virtual bool v7(long entity) { return false; }
	virtual bool v8(long entity, long observers) { return true; }
	virtual void v9(long entity, long observers, long *bits);
	virtual void v10(s_creation_request *request, long observers, long buffer_size, char *buffer);
	virtual void v11(long entity, long pending_update, long *bits);
	virtual void v12(long data_size, void const *creation, long observers, s_bitstream *stream);
	virtual bool v13(long data_size, void *creation, s_bitstream *stream);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual bool v16(long first, long second, long unused) { return true; }
	virtual bool v17(long first, long second, long unused) { return true; }
	virtual void v18(s_entity_slot *entity, long data_size, short *slot);
	virtual bool v19(long data_size, long creation, long state_size, long *state);
	virtual bool v20(s_entity_slot *entity, dword *flags, long state_size, dword *mask);
	virtual void v21(s_entity_slot *entity);
	virtual bool v22(s_entity_slot *entity, long data_size, short *slot, long flags, long state_size, long state);
	virtual bool v23(s_entity_slot *entity, long flags, long state_size, long state);
	virtual bool v24(s_entity_slot *entity);
	virtual bool v25(s_entity_slot *entity);
	virtual void v26(long request, dword *update, long buffer_size, char *buffer);
};

#endif
