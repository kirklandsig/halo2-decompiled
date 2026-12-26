#ifndef SIMULATION_OBJECTS_H
#define SIMULATION_OBJECTS_H

/* How the objects of the game are kept the same on all machines of a network game: the base class of the
   entity types that stand for objects, the turret and vehicle types, and the records that all of them share.
   The other types are in unit_player_and_surface_entities.h, which also explains the numbered methods, and
   item_and_device_entities.h. */

#include "simulation_object_state.h"
#include "base_definitions.h"
#include "bitstream.h"
#include "real_math_types.h"

enum { k_entity_chain_limit = 4 };

/* The object fields read here. type is the kind of object, from 0 for a biped to 12 for a creature.
   placement_source is 2 for an object that was made during the game. network_entity_index is the object's
   simulation entity, or NONE, and body_depleted is set when the object is dead. */
struct s_object_view
{
	long definition_index;
	byte unknown04[8];
	long next_sibling;
	long first_child;
	long parent_index;
	byte unknown18[2];
	short scenario_placement_index;
	byte unknown1c[8];
	long emblem_settings;
	byte unknown28[0xaa - 0x28];
	signed char type;
	byte placement_source;
	byte unknownac[3];
	byte map_item_index;
	byte unknownb0[0xd4 - 0xb0];
	long network_entity_index;
	byte smoothing_flags;
	byte unknownd9[0x10a - 0xd9];
	word flag0 : 1;
	word flag1 : 1;
	word body_depleted : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word flag9 : 1;
	word flag10 : 1;
	word flag11 : 1;
	word flag12 : 1;
	word flag13 : 1;
	word flag14 : 1;
	word flag15 : 1;
};

/* The first byte of type_and_cluster gives the object type in this object table entry. */
struct s_object_header
{
	byte unknown00[2];
	byte flags;
	byte type_and_cluster[5];
	s_object_view *object;
};

/* The creation data of an entity. placement_index is the object's placement in the scenario, or NONE. From
   +0x10 on it depends on the type. A turret has the identifier of the entity it is mounted on (10 bits of
   index and 4 bits of salt at the top). Vehicles and generic objects send the model variant name there
   as 32 bits from subtype_data. A projectile adds its player, target entity, target node and two flags. */
struct s_entity_info
{
	long placement_index;
	long definition_index;
	union
	{
		long field8;
		byte map_item_index;
	};
	union
	{
		long emblem_settings;
		struct
		{
			byte emblem_foreground;
			byte emblem_background;
			byte emblem_flags;
			byte unknown0f;
		};
	};
	union
	{
		long identifier;
		byte subtype_data[0x20];
	};
};

CHECK_OFFSET(s_entity_info, emblem_settings, 0xc);
CHECK_OFFSET(s_entity_info, emblem_foreground, 0xc);
CHECK_OFFSET(s_entity_info, emblem_background, 0xd);
CHECK_OFFSET(s_entity_info, emblem_flags, 0xe);

#include "simulation_entity_table.h"

/* v26 fills this view of the creation data from the live object. */
struct s_entity_state
{
	long placement_index;
	long definition_index;
	union
	{
		byte map_item_index;
		long field8_long;
	};
	long emblem_settings;
	long variant_or_parent_index;
};

CHECK_SIZE(s_entity_state, 0x14);
CHECK_OFFSET(s_entity_state, variant_or_parent_index, 0x10);

/* v10 uses definition_index as the entity type number to look up the creation weight. */
struct s_creation_request
{
	long entity_index;
	short definition_index;
	byte unknown06[2];
	long object_index;
};

/* The base of the entity types of objects. Its methods handle what all objects have in common, and a type
   overrides those that differ for it. */
class c_object_type_definition
{
public:
	virtual long v0() { return 0; }
	virtual const char *v1() { return 0; }
	virtual long v2();
	virtual long v3();
	virtual long v4();
	virtual long v5();
	virtual bool v6(s_simulation_entity *entity);
	virtual bool v7(s_simulation_entity *entity);
	virtual bool v8(long entity, long observers);
	virtual void v9(long entity, long observers, long *bits);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer) {}
	virtual void v11(long entity, long pending_update, long bits);
	virtual void v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);
	virtual bool v16(long first_state, long second_state, long unused);
	virtual bool v17(long unused_first, long unused_second, long unused_third);
	virtual void v18(s_simulation_entity *entity, long data_size, s_entity_state *state);
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);
	virtual bool v20(s_simulation_entity *entity, long *flags, long state_size, long state);
	virtual void v21(s_simulation_entity *entity);
	virtual bool v22(s_simulation_entity *entity, long data_size, s_entity_info *info, long flags, long state_size, long state);
	virtual bool v23(s_simulation_entity *entity, long flags, long state_size, long state);
	virtual bool v24(s_simulation_entity *entity);
	virtual bool v25(s_simulation_entity *entity);
	virtual void v26(long object_index, long data_size, s_entity_state *state);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual bool v28(long object_index);
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool v30(long object_index);
	virtual void v31(long object_index, long flags, long state_size, long state);
	virtual bool v32(long object_index);
	virtual bool v33();
	virtual bool v34(long state_size, s_entity_data *source, long *block);
	virtual void v35(long state_size, s_entity_data *state, long *block);
};

/* v29 finds the turret among the children of its mount. v30 keeps the turret as long as it is mounted.
   The turret vtable is at 0x452788. */
class c_turret_entity_definition : public c_object_type_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual void v9(long entity, long observers, long *bits);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);
	virtual void v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);
	virtual void v21(s_simulation_entity *entity);
	virtual void v26(long object_index, long data_size, s_entity_state *state);
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool v30(long object_index);
};

/* Vehicles share the base creation and update formats. The vehicle vtable is at 0x4520f0. */
class c_vehicle_type : public c_object_type_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);
	virtual void v36(long a, long b, long c, long d) {}
};

// The state, flags and stream addresses travel as longs.
bool simulation_object_build_initial_state(s_entity_info const *info, s_simulation_object_state *state, c_object_type_definition const *definition);
bool simulation_object_read_update(long flags_address, long state_address, s_bitstream *stream, c_object_type_definition const *definition);
/* Each flag marks a pending field. object_minimum_update_bits estimates the smallest pending common
   field in bits, including ten presence bits, or returns zero through result_pointer if none is pending.
   It ignores the definition. */
struct s_object_update_flags
{
	dword flags;
	void object_minimum_update_bits(long *result_pointer, c_object_type_definition const *definition) const;
};
long simulation_object_get_owned_entity(long index);
long simulation_object_collect_changes(long object_index, long flags, long state_pointer, c_object_type_definition const *definition);
void simulation_object_state_take_over(c_object_type_definition const *definition, long a, long b, long c);
struct s_relevance_observers;
void __stdcall simulation_object_write_creation(s_entity_info const *info, s_bitstream *stream, c_object_type_definition const *definition);
bool simulation_object_read_creation(s_entity_info *info, s_bitstream *stream, c_object_type_definition const *definition);
bool simulation_object_write_update(long is_creation, long requested_flags, long written_flags_address,
	long state_address, long stream_address, bool keep_inside_world, long reserved_bits);
bool simulation_object_states_match(long first_address, long second_address, c_object_type_definition const *definition);
bool simulation_object_fill_placement(void *placement, s_entity_info *info, long *flags, long state_address, c_object_type_definition const *definition);
long __stdcall simulation_object_create_from_scenario(s_entity_info *info);

struct s_simulation_entity;
struct c_simulation_entity_database;
union vector3f;
union point3f;
struct s_object_placement_data;

/* Finds the entity that an index stands for, or null when the index is stale: the entry then holds another
   entity. */
s_simulation_entity *__fastcall simulation_entity_try_get(c_simulation_entity_database *table, long entity_index);

// Returns the entity if another machine owns it, or NONE.
long __fastcall simulation_object_get_received_entity(long index);

/* Returns true on a client (mode 4) for any object linked to a simulation entity. */
bool __fastcall simulation_object_is_client_copy(long index);

/* The host records pending changes for entities it owns. */
void __fastcall simulation_object_mark_changed(long index, dword mask);

/* Stops smoothing the motion of an object, so that it is shown where it is. */
void __fastcall simulation_object_clear_smoothing(long index);

/* Starts smoothing the movement of an object from the given position. */
void __fastcall simulation_object_smooth_from_position(long index, vector3f const *position);

/* Starts smoothing the turn from the supplied axes. */
void __fastcall simulation_object_smooth_from_orientation(
	long index, vector3f const *forward, vector3f const *up);

/* Frees the simulation actor slot of a unit, so that the unit is no longer active, and marks the change
   for sending. */
void __fastcall simulation_unit_release_actor_slot(long index);

/* Takes the player off a unit, keeps the unit as the player's previous one and updates who counts as dead. */
void __fastcall simulation_unit_remove_player(long index);

void __fastcall simulation_weapon_mark_ammunition_changed(long index);

enum
{
	_control_fallback_driver = 0,
	_control_fallback_gunner = 1
};

/* Gets the player who controls a biped or vehicle in a network game: its own or, when it has none, that of
   its driver (which is 0) or gunner (which is 1). False when there is no player. */
bool __fastcall simulation_unit_get_controlling_player(long index, long fallback_seat, long *player_out);

/* Tells whether this machine is a client and one of its own players controls the unit. fallback_seat is as in
   simulation_unit_get_controlling_player. */
bool __fastcall simulation_unit_is_local_on_client(long index, long fallback_seat);

/* Tells whether a biped moves in a way that the host's corrections must not steer: it is dead and not in
   the air, plays an animation of dying, or was hit on a lethal region (bit 27 of its state flags). */
bool __fastcall biped_is_moving_freely(long index);

/* Adjusts the positions used to measure ride acceleration for the vehicle and its riders. */
void __fastcall vehicle_discount_correction(
	long index, point3f const *incoming_position, vector3f const *velocity);

bool __fastcall simulation_object_can_create_here(s_object_placement_data *placement);

/* Ends the simulation entity of an object and clears the link between them. */
void __fastcall simulation_object_release_entity(long index);

/* Creates and announces the simulation entity for the globals of the current game engine. */
void __fastcall game_engine_globals_create_entity();

/* Creates and announces the simulation entity (type 8) for a group of 32 breakable surfaces, on the host
   only. */
void __fastcall breakable_surface_group_create_entity(long slot);

/* The host creates and announces up to four entities for the object and its variant children together. */
void __stdcall simulation_object_create_entities(long index);

/* Before physics, awake objects blend their saved position and axes toward the current ones. Smoothing
   stops when both blends finish, the saved state is unavailable or the object has a parent. */
void __fastcall simulation_object_update_smoothing(long index);

/* Gives a unit without a player the simulation actor slot that the host named, if that slot is free. */
bool __fastcall simulation_unit_assign_actor_slot(long unit_index, long index);

/* Gives the unit of a new actor a simulation actor slot and creates its entities, on the host only. */
void __fastcall simulation_unit_begin_actor(long index);

/* Puts a player in control of a unit, whose actor slot is freed first. False if the player has left the
   game or has a unit already. */
bool __fastcall simulation_unit_set_player(long unit_index, long player_index);

// A unit adds fourteen presence bits after the common object fields.
// The four weapon definitions and four ammunition states can change independently.
enum
{
	k_unit_weapon_set_bits = 5,
	k_unit_weapon_slot_bits = 3,
	k_unit_control_field = k_object_update_field_count,
	k_unit_vehicle_field = 11,
	k_unit_aim_field = 12,
	k_unit_weapon_set_field = 13,
	k_unit_first_weapon_type_field = 14,
	k_unit_first_weapon_state_field = 18,
	k_unit_grenades_field = 22,
	k_unit_camouflage_field = 23,
	k_unit_extra_field_count = 14,
	k_unit_extra_fields_mask = 0xfffc00,
	k_unit_control_flag = 1 << k_unit_control_field,
	k_unit_vehicle_flag = 1 << k_unit_vehicle_field,
	k_unit_aim_flag = 1 << k_unit_aim_field
};

struct s_unit_entity_update_weapon
{
	long definition_index;
	short objective_index;
	short loaded_round_count;
	short reserve_round_count;
	byte field_a[2];
	real battery_used_fraction;
};

CHECK_SIZE(s_unit_entity_update_weapon, 0x10);
CHECK_OFFSET(s_unit_entity_update_weapon, battery_used_fraction, 0xc);

/* v27 captures the weapon selection and both grenade counts as packed values. The codec
   reads their individual fields. The next byte records whether camouflage is active.
   The packed view starts at the loadout because a union around the grenade counts alone
   changes the code of the unit decoder. */
struct s_unit_entity_update
{
	byte field_0[0xc];
	vector3f forward;
	byte field_18[0x90 - 0x18];
	short controlling_player_index;
	short actor_slot_index;
	long vehicle_entity_index;
	short seat_index;
	byte field_9a[2];
	union
	{
		vector3f desired_aim_direction;
		struct { real desired_aim_x, desired_aim_y, desired_aim_z; };
	};
	union
	{
		struct
		{
			short weapon_set_identifier;
			char desired_primary_slot;
			char desired_secondary_slot;
			s_unit_entity_update_weapon weapons[4];
			byte grenade_counts[2];
			byte has_active_camouflage;
			byte field_ef;
		};
		struct
		{
			long requested_loadout;
			byte weapon_data[0x40];
			short both_grenade_counts;
		};
	};
	real camouflage_strength;
	real camouflage_fade_rate;
};
CHECK_SIZE(s_unit_entity_update, 0xf8);
CHECK_OFFSET(s_unit_entity_update, controlling_player_index, 0x90);
CHECK_OFFSET(s_unit_entity_update, desired_aim_direction, 0x9c);
CHECK_OFFSET(s_unit_entity_update, requested_loadout, 0xa8);
CHECK_OFFSET(s_unit_entity_update, weapon_set_identifier, 0xa8);
CHECK_OFFSET(s_unit_entity_update, weapons, 0xac);
CHECK_OFFSET(s_unit_entity_update, grenade_counts, 0xec);
CHECK_OFFSET(s_unit_entity_update, both_grenade_counts, 0xec);
CHECK_OFFSET(s_unit_entity_update, has_active_camouflage, 0xee);
CHECK_OFFSET(s_unit_entity_update, camouflage_strength, 0xf0);
CHECK_OFFSET(s_unit_entity_update, camouflage_fade_rate, 0xf4);

#endif
