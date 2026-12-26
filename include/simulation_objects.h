/* How machines create the same objects, exchange changes and smooth their motion. The simulation
   also assigns units to players or actors and links turrets to their mounts. */

#ifndef SIMULATION_OBJECTS_H
#define SIMULATION_OBJECTS_H

#include "simulation_object_state.h"
#include "base_definitions.h"
#include "bitstream.h"
#include "real_math_types.h"
#include "simulation_entity_table.h"
#include "unit_object_type.h"

enum
{
	k_entity_chain_limit = 4,
	k_entity_subtype_bytes = 0x20,
	k_object_header_type_and_cluster_bytes = 5
};

enum
{
	_control_fallback_driver = 0,
	_control_fallback_gunner = 1
};

/* A unit adds fourteen presence bits after the common object fields.
   The four weapon definitions and four ammunition states can change independently. */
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

union vector3f;
union point3f;
struct s_object_placement_data;

/* The simulation reads these fields of s_object_common_datum. Objects created during play have
   placement_source 2. The network entity index is NONE until the simulation attaches an entity. */
struct s_object_view
{
	long definition_index;
	byte unknown04[8];
	long next_sibling; /* sibling, child and parent links end at NONE */
	long first_child;
	long parent_index;
	byte parent_node_and_ai_flags[sizeof(signed char) + sizeof(byte)];
	short scenario_placement_index; /* NONE without a scenario placement */
	byte garbage_link_and_time[2 * sizeof(long)];
	long emblem_settings;
	byte unknown28[0xaa - 0x28];
	signed char type;
	byte placement_source;
	byte name_and_bsp[sizeof(short) + sizeof(byte)];
	byte map_item_index; /* 0xff for no scenario equipment */
	byte unknownb0[0xd4 - 0xb0];
	long network_entity_index;
	byte smoothing_flags; /* bit 0 enables the saved pose */
	byte unknownd9[0x10a - 0xd9];
	/* Of the vitality flags, only body_depleted is tested through this view. */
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
struct s_simulation_object_header
{
	byte identifier[sizeof(short)]; /* salt of the object datum */
	byte flags;
	byte type_and_cluster[k_object_header_type_and_cluster_bytes];
	s_object_view *object;
};

/* The entity stores the scenario placement (NONE for a new object), definition, map item and emblem.
   The remaining bytes depend on the type. Vehicles and generic objects carry a model variant name,
   turrets the mount's entity identifier, and projectiles the firing player, target, marker and flags.
   s_item_creation_data and s_projectile_creation_data in item_and_device_entities.h keep only the bytes sent for each type. */
struct s_entity_info
{
	long placement_index;
	long definition_index;
	union
	{
		long map_item_index_word;
		byte map_item_index; /* 0xff for no scenario equipment */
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
		long variant_name; /* zero for no variant */
		long identifier; /* turret mount entity, or NONE */
		byte subtype_data[k_entity_subtype_bytes];
	};
};

CHECK_OFFSET(s_entity_info, emblem_settings, 0xc);
CHECK_OFFSET(s_entity_info, subtype_data, 0x10);
CHECK_OFFSET(s_entity_info, emblem_foreground, 0xc);
CHECK_OFFSET(s_entity_info, emblem_background, 0xd);
CHECK_OFFSET(s_entity_info, emblem_flags, 0xe);

/* Items, weapons and devices send just this part of the creation data. */
struct s_item_creation_data
{
	long placement_index; /* Scenario placement, or NONE to create from the received fields. */
	long definition_index;
	union
	{
		byte map_item_index; /* Scenario equipment index, or 0xff for none. The stream carries the index plus one. */
		long map_item_index_word;
	};
	long emblem_settings;
};
CHECK_SIZE(s_item_creation_data, 0x10);
CHECK_OFFSET(s_item_creation_data, emblem_settings, 0xc);

/* fill_creation_data fills this view of the creation data from the live object. */
struct s_entity_state : s_item_creation_data
{
	union
	{
		long variant_name; /* zero for no variant */
		long identifier; /* turret mount entity, or NONE */
	};
};

CHECK_SIZE(s_entity_state, 0x14);
CHECK_OFFSET(s_entity_state, variant_name, 0x10);
CHECK_OFFSET(s_entity_info, variant_name, 0x10);

/* A positive fixed creation weight skips the distance test. The report shows this value. */
#define k_fixed_creation_relevance -1.0f

/* describe_creation uses definition_index as the entity type number to look up the creation weight. */
struct s_creation_request
{
	long entity_index;
	short definition_index;
	byte unknown06[2];
	long object_index;
};

/* The unit stores a weapon type and ammunition state for each inventory slot. */
struct s_unit_entity_update_weapon
{
	long definition_index; /* NONE for an empty slot */
	short objective_index; /* NONE or 0 to 8 */
	short loaded_round_count;
	short reserve_round_count;
	byte field_a[2];
	real battery_used_fraction;
};

CHECK_SIZE(s_unit_entity_update_weapon, 0x10);
CHECK_OFFSET(s_unit_entity_update_weapon, battery_used_fraction, 0xc);

/* collect_object_changes captures the weapon selection and both grenade counts as packed values. The codec
   reads their individual fields. The next byte records whether camouflage is active.
   The packed view starts at the loadout because a union around the grenade counts alone
   changes the code of the unit decoder. */
struct s_unit_entity_update
{
	byte position[sizeof(point3f)];
	vector3f forward;
	byte remaining_object_state[sizeof(s_entity_data) - sizeof(point3f) - sizeof(vector3f)];
	short controlling_player_index; /* player slot, or NONE */
	short actor_slot_index; /* NONE without a simulation actor */
	long vehicle_entity_index; /* NONE when not riding */
	short seat_index; /* NONE without a seat */
	byte field_9a[2];
	union
	{
		vector3f desired_aim_direction;
		struct
		{
			real desired_aim_x;
			real desired_aim_y;
			real desired_aim_z;
		};
	};
	union
	{
		struct
		{
			short weapon_set_identifier;
			char desired_primary_slot; /* either hand may select NONE */
			char desired_secondary_slot;
			s_unit_entity_update_weapon weapons[k_unit_weapon_slot_count];
			byte grenade_counts[k_unit_grenade_type_count];
			byte has_active_camouflage;
			byte field_ef;
		};
		struct
		{
			long requested_loadout;
			byte weapon_data[k_unit_weapon_slot_count * sizeof(s_unit_entity_update_weapon)];
			short both_grenade_counts;
		};
	};
	real camouflage_strength; /* strength and fade rate each use the range 0 to 1 */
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

/* The simulation calls these methods through the definition for each object type. Sizes are in bytes.
   State, observer and stream addresses also travel as longs. The first 26 entries correspond to
   c_simulation_entity_definition in simulation_entity_table.h. */
class c_object_type_definition
{
public:
	/* The update field count is the number of update bits. The mask selects the fields that can accompany creation. */
	virtual long get_entity_type() { return 0; }
	virtual const char *get_name() { return 0; }
	virtual long get_state_size();
	virtual long get_creation_data_size();
	virtual long get_update_field_count();
	virtual long get_creation_update_mask();

	/* Asks object_required_for_join whether a joining machine must receive the object before synchronization. */
	virtual bool required_for_join(s_simulation_entity *entity);

	/* Requires both an object index and successful creation in the game. */
	virtual bool has_live_object(s_simulation_entity *entity);

	/* The base allows creation without waiting for other entities. */
	virtual bool can_create_for_view(long entity, long observers);
	virtual void estimate_creation_bits(long entity, long observers, long *bits);

	/* Describes the relevance of the creation in the supplied buffer. The base leaves the buffer untouched. */
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer) {}

	/* Estimates the smallest pending update. bits is the address of the result. */
	virtual void estimate_update_bits(long entity, long pending_update, long bits);

	/* Creation data includes the model variant or the mount for a turret. */
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Write only fields that fit before reserved_bits. Success can leave requested fields unwritten.
	   The reader adds present fields to read_flags and rejects invalid values and stream overflow. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size,
		long state, long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Compares at network precision and clears the compared fields in both states. */
	virtual bool compare_states(long first_state, long second_state, long unused);
	virtual bool always_succeeds(long unused_first, long unused_second, long unused_third);

	/* The creation data comes from the live object, the first state from the creation data. */
	virtual void capture_creation_data(s_simulation_entity *entity, long data_size, s_entity_state *state);
	virtual bool initialize_state(long data_size, long info, long state_size, s_entity_data *state);

	/* Replaces the requested flags with the fields to send if the entity has an object. */
	virtual bool collect_state_changes(s_simulation_entity *entity, long *flags, long state_size, long state);

	/* Copies the new identifier to the object when the database advances its salts. */
	virtual void on_identifier_changed(s_simulation_entity *link);

	/* Links the new object and applies the remaining fields as an update. Fails if creation fails or the
	   object awaits deletion. */
	virtual bool create_in_game(s_simulation_entity *entity, long data_size, s_entity_info *info,
		long flags, long state_size, long state);
	/* Applies an update only while the object exists. */
	virtual bool apply_update(s_simulation_entity *entity, long flags, long state_size, long state);

	/* Removes the link and deletes the object unless keeps_object says that it stays. */
	virtual bool remove_from_game(s_simulation_entity *entity);

	/* Checks an existing object with accept_object. */
	virtual bool is_valid(s_simulation_entity *entity);

	/* The methods from here on take the object itself. The entity's methods above call them. */
	virtual void fill_creation_data(long object_index, long data_size, s_entity_state *state);
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);

	/* The base lets a join finish without dead objects created during play. */
	virtual bool object_required_for_join(long object_index);

	/* Returns an object index or NONE and clears the flags consumed by placement. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Whether the object stays in the game when its entity goes. The base lets it be deleted. */
	virtual bool keeps_object(long object_index);
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);

	/* Prepares an object that this machine takes over as the new host. */
	virtual bool accept_object(long object_index);

	/* Whether to try to keep rounded positions inside the world after creation. The default is false. */
	virtual bool should_keep_position_inside_world();

	/* Copy the local smoothing state out of the entity and back into it. */
	virtual bool get_smoothing(long state_size, s_entity_data *source, long *block);
	virtual void set_smoothing(long state_size, s_entity_data *state, long *block);
};

/* A turret takes the first unclaimed child of the mount with the right definition. Advancing the
   entity identifier advances the mount's salt too. Removing the entity leaves a mounted turret in place. */
class c_turret_entity_definition : public c_object_type_definition
{
public:
	virtual long get_entity_type();
	virtual const char *get_name();
	virtual void estimate_creation_bits(long entity, long observers, long *bits);
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);
	virtual void on_identifier_changed(s_simulation_entity *entity);
	virtual void fill_creation_data(long object_index, long data_size, s_entity_state *state);
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool keeps_object(long object_index);
};

/* Vehicles use the common object format and report their own creation relevance. */
class c_vehicle_type : public c_object_type_definition
{
public:
	virtual long get_entity_type();
	virtual const char *get_name();
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);
	virtual void empty_method(long unused_first, long unused_second, long unused_third, long unused_fourth) {}
};

/* Each flag marks a pending field. object_minimum_update_bits estimates the smallest pending common
   field in bits, including ten presence bits, or returns zero through result_pointer if none is pending.
   It ignores the definition. */
struct s_object_update_flags
{
	dword flags;
	void object_minimum_update_bits(long *result_pointer, c_object_type_definition const *definition) const;
};

/* Sets pose and damage defaults from the definition and any valid scenario placement. Returns false
   for an invalid object tag. The caller clears the state first. */
bool simulation_object_build_initial_state(s_entity_info const *info, s_simulation_object_state *state,
	c_object_type_definition const *object_definition);

/* Reads present fields into the existing state and adds their bits to the mask in read_flags.
   Returns false on invalid values or overflow. Earlier writes remain in place. */
bool simulation_object_read_update(dword *read_flags, long state_address, s_bitstream *stream,
	c_object_type_definition const *definition);

/* Returns the identifier of the locally owned entity for the object, or NONE. */
long simulation_object_get_owned_entity(long object_index);

/* Copies changes selected by flags into the saved state and returns the changed mask. Attached objects
   skip only the position and orientation checks. Joint damage accumulates until the state is reset. */
long simulation_object_collect_changes(long object_index, long flags, long state_pointer,
	c_object_type_definition const *definition);

/* Applies the selected fields to the live object. Attached objects skip motion corrections. Region and
   joint counts must match the model before their damage is applied. */
void simulation_object_state_take_over(c_object_type_definition const *definition, long mask,
	long object_index, long state_address);

/* Writes the definition, optional scenario placement, map item and optional emblem. */
void __stdcall simulation_object_write_creation(s_entity_info const *info, s_bitstream *stream,
	c_object_type_definition const *definition);

/* Reads the common creation fields. Rejects a missing definition, an invalid map item or stream overflow. */
bool simulation_object_read_creation(s_entity_info *info, s_bitstream *stream,
	c_object_type_definition const *definition);

/* Returns false if the presence bits and reserved bits do not fit. Adds each field that fits to the
   mask in written_flags. Creation also enables the search for an interior position. */
bool simulation_object_write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_address, long stream_address, bool keep_inside_world, long reserved_bits);

/* Compares pose, velocities and vitality at network precision. Clears these fields and smoothing in
   both states even on a mismatch. The caller can then compare the remaining fields. */
bool simulation_object_states_match(long first_address, long second_address,
	c_object_type_definition const *definition);

/* Fills an s_object_placement_data and clears the pose and velocity flags it used. Returns false
   without changing either output for a scenario placement. */
bool simulation_object_fill_placement(void *placement, s_entity_info *info, long *flags, long state_address,
	c_object_type_definition const *definition);

/* Before checking the palette, requests deletion of the old object if it has an entity. The entity
   survives. Returns the new object index or NONE if the placement or definition fails to match
   or creation fails. */
long __stdcall simulation_object_create_from_scenario(s_entity_info *info);

/* Returns the entity in this slot, or null if the identifier is stale. */
s_simulation_entity *__fastcall simulation_entity_try_get(c_simulation_entity_database *table, long entity_index);

/* Returns the entity if another machine owns it, or NONE. */
long __fastcall simulation_object_get_received_entity(long object_index);

/* Returns true on a client (mode 4) for any object linked to a simulation entity. */
bool __fastcall simulation_object_is_client_copy(long object_index);

/* The host records pending changes for entities it owns. */
void __fastcall simulation_object_mark_changed(long object_index, dword mask);

/* Stops smoothing the motion of an object, so that it is shown where it is. */
void __fastcall simulation_object_clear_smoothing(long object_index);

/* Starts smoothing from position if the object has a live entity with smoothing state. */
void __fastcall simulation_object_smooth_from_position(long object_index, vector3f const *position);

/* Starts smoothing from the supplied axes if the entity has smoothing state. */
void __fastcall simulation_object_smooth_from_orientation(
	long object_index, vector3f const *forward, vector3f const *up);

/* Frees the simulation actor slot of a unit, so that the unit is no longer active, and marks the change
   for sending. */
void __fastcall simulation_unit_release_actor_slot(long unit_index);

/* Takes the player off a unit, keeps the unit as the player's previous one and updates who counts as dead. */
void __fastcall simulation_unit_remove_player(long unit_index);

/* On the distributed host, marks the ammunition of a carried weapon in its owner's inventory slot. */
void __fastcall simulation_weapon_mark_ammunition_changed(long weapon_index);

/* In a distributed game, tries the unit's own player, then the selected driver or gunner. Returns
   false on failure and writes NONE if player_out was supplied. */
bool __fastcall simulation_unit_get_controlling_player(long unit_index, long fallback_seat, long *player_out);

/* Returns true on a client if a local player controls the unit. The lookup replaces the unit index
   with the player index and uses the same fallback seat as simulation_unit_get_controlling_player. */
bool __fastcall simulation_unit_is_local_on_client(long unit_or_player_index, long fallback_seat);

/* Returns true for a biped that is dead and grounded, playing a death animation or hit in a lethal
   region (state bit 27). This suppresses steering but still allows an immediate position correction. */
bool __fastcall biped_skips_steering(long object_index);

/* Adjusts the positions used to measure ride acceleration for the vehicle and its riders. */
void __fastcall vehicle_discount_correction(
	long vehicle_index, point3f const *incoming_position, vector3f const *velocity);

/* Rejects a missing tag. Distributed clients also leave creation of replicated types to the host. */
bool __fastcall simulation_object_can_create_here(s_object_placement_data *placement);

/* Detaches the object and clears its smoothing flags. Only a locally owned entity outside a chain
   or at its head queues deletion. At the head, deletion covers the whole chain. */
void __fastcall simulation_object_release_entity(long object_index);

/* Creates and announces the simulation entity for the globals of the current game engine. */
void __fastcall game_engine_globals_create_entity();

/* Creates and announces the simulation entity (type 8) for a group of 32 breakable surfaces, on the host
   only. */
void __fastcall breakable_surface_group_create_entity(long slot);

/* The host creates and announces up to four entities for the object and its variant children together. */
void __stdcall simulation_object_create_entities(long object_index);

/* Before physics, blends the saved pose toward the current one. Stops when both blends finish,
   the saved state is unavailable or the object has a parent. */
void __fastcall simulation_object_update_smoothing(long object_index);

/* Returns false if the unit has a player or the requested actor slot is occupied. Otherwise assigns
   the slot and activates the unit. */
bool __fastcall simulation_unit_assign_actor_slot(long unit_index, long actor_slot_index);

/* The distributed host takes the first free actor slot. Even if none is free, it activates the unit
   and tries to create its entities. */
void __fastcall simulation_unit_begin_actor(long unit_index);

/* Puts a player in control of a unit, whose actor slot is freed first. False if the player has left the
   game or has a unit already. */
bool __fastcall simulation_unit_set_player(long unit_index, long player_index);

#endif
