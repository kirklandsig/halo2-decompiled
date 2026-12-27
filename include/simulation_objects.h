/* Defines how machines create the same objects, exchange changes and smooth their motion. The simulation
   also assigns units to players or actors, links turrets to mounts and creates entities for game engine globals
   and groups of breakable surfaces.
   An object's entity holds creation data sent once (s_entity_info) and state sent as changes
   (s_entity_data, or s_unit_entity_update for a unit). A machine can receive the entity before it has the object.
   Start with c_object_type_definition, whose methods fill, write, read and apply both for each type of object.
   The functions after the classes link objects to entities and mark their changes for sending. */

#ifndef SIMULATION_OBJECTS_H
#define SIMULATION_OBJECTS_H

#include "simulation_object_state.h"
#include "base_definitions.h"
#include "bitstream.h"
#include "real_math_types.h"
#include "simulation_entity_table.h"
#include "unit_object_type.h"

/* The entities of an object and of its variant children, the objects that its model variant attaches to it, form a chain.
   They are created together. */
enum
{
	k_entity_chain_limit = 4,
	k_entity_subtype_bytes = 0x20,
	k_object_header_type_cluster_and_size_bytes = 5
};

/* The bit of a unit's state_flags that a hit in a region of the body marked as lethal sets. */
enum { _unit_hit_lethal_region_bit = 27 };

/* Whose player counts as the one who controls a unit that has no player of its own, such as a vehicle. */
enum
{
	_control_fallback_driver = 0,
	_control_fallback_gunner = 1
};

/* The fields of a unit's update. Each has a presence bit, which tells the reader whether the field follows. A unit adds
   fourteen of them after the common object fields. The four weapon definitions and four ammunition states can change
   independently. */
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

/* The simulation reads these fields of s_object_common_datum. placement_source is _placement_source_created_in_game for an
   object created during play. The network entity index is NONE until the simulation attaches an entity. */
struct s_object_view
{
	long definition_index;
	byte object_flags_and_gap[8];
	long next_sibling; /* sibling, child and parent links end at NONE */
	long first_child;
	long parent_index;
	byte parent_node_and_ai_flags[sizeof(signed char) + sizeof(byte)];
	short scenario_placement_index; /* NONE without a scenario placement */
	byte garbage_link_and_time[2 * sizeof(long)];
	long emblem_settings;
	byte location_bounds_and_motion[0xaa - 0x28];
	signed char type;
	byte placement_source;
	byte name_and_bsp[sizeof(short) + sizeof(byte)];
	byte map_item_index; /* 0xff for no scenario equipment */
	byte physics_owner_and_lighting[0xd4 - 0xb0];
	long network_entity_index;
	byte smoothing_flags; /* bit 0 lets the displayed pose catch up gradually after a correction */
	byte widgets_constraints_and_vitality[0x10a - 0xd9];
	/* Of the vitality flags, only body_depleted is tested through this view. */
	word : 2;
	word body_depleted : 1;
	word : 13;
};

CHECK_OFFSET(s_object_view, network_entity_index, 0xd4);
CHECK_SIZE(s_object_view, 0x10c);

/* An entry of g_object_headers, as the simulation reads it. The five bytes after flags hold the object type,
   the cluster index and the allocated size in bytes. See s_object_header_datum in object_datum.h. */
struct s_simulation_object_header
{
	byte identifier[sizeof(short)]; /* salt distinguishes successive objects in this slot */
	byte flags;
	byte type_cluster_and_size[k_object_header_type_cluster_and_size_bytes];
	s_object_view *object;
};

/* The creation data of an object in full length. The entity stores the scenario placement (NONE for a new object),
   definition, map item and emblem.
   The remaining bytes depend on the type. Units carry appearance and team (s_unit_entity_state),
   vehicles and generic objects a model variant name, turrets the mount's entity identifier,
   and projectiles the firing player, target, marker and flags.
   Shorter records include s_item_creation_data and s_object_creation_data below, and
   s_projectile_creation_data in item_and_device_entities.h. */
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
			byte emblem_unsent_byte; /* copied with emblem_settings but omitted from creation packets */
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

/* Vehicles, generic objects and turrets add the model variant or the mount. fill_creation_data fills this record from the
   live object. */
struct s_object_creation_data : s_item_creation_data
{
	union
	{
		long variant_name; /* zero for no variant */
		long identifier; /* turret mount entity, or NONE */
	};
};

CHECK_SIZE(s_object_creation_data, 0x14);
CHECK_OFFSET(s_object_creation_data, variant_name, 0x10);
CHECK_OFFSET(s_entity_info, variant_name, 0x10);

/* Creation relevance measures how much the object matters to the players on the receiving machine.
   A positive fixed creation weight skips the distance test. In that case describe_creation reports
   -1 instead of a score based on distance. */
#define k_fixed_creation_relevance -1.0f

/* The entity whose relevance is reported or rated: the first fields of s_simulation_entity. entity_type selects the
   weights in g_network_configuration.creation_weights. */
struct s_creation_request
{
	long entity_index;
	short entity_type; /* e_simulation_entity_type */
	byte has_game_entity;
	signed char pending_event_count; /* queued events that delay deletion */
	long object_index;
};

/* The unit stores a weapon type and ammunition state for each inventory slot. */
struct s_unit_entity_update_weapon
{
	long definition_index; /* NONE for an empty slot */
	short objective_index; /* NONE or 0 to 8 */
	short loaded_round_count;
	short reserve_round_count;
	byte pad_0a[2];
	real battery_used_fraction;
};

CHECK_SIZE(s_unit_entity_update_weapon, 0x10);
CHECK_OFFSET(s_unit_entity_update_weapon, battery_used_fraction, 0xc);

/* The state of a unit's entity, which a machine keeps between updates. It starts with the state of any object
   (s_entity_data). collect_object_changes captures the weapon selection and both grenade counts as packed values. The codec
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
	byte pad_9a[2];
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
			byte pad_ef;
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

/* What the simulation does with the entities of one type of object. This base has what most types share, and each type
   overrides the rest. The simulation calls these methods through the definition for each object type. Sizes are in bytes.
   State, observer and stream addresses also travel as longs. The first 26 entries correspond to
   c_simulation_entity_definition in simulation_entity_table.h. */
class c_object_type_definition
{
public:
	/* Identify the entity type by number and name and give the sizes of its state and creation data.
	   Concrete object types supply their own number and name. The base returns zero and a null name.
	   Zero is a placeholder here, although it names Slayer globals in the entity table.
	   The update field count gives the number of presence bits, one per field that can follow.
	   The mask selects the fields that can accompany creation. */
	virtual long get_entity_type() { return 0; }
	virtual const char *get_name() { return 0; }
	virtual long get_state_size();
	virtual long get_creation_data_size();
	virtual long get_update_field_count();
	virtual long get_creation_update_mask();

	/* Returns true if a joining machine must receive the object before synchronization can finish.
	   Returns false without an object index. Otherwise object_required_for_join decides. */
	virtual bool required_for_join(s_simulation_entity *entity);

	/* Returns true if the entity has an object index and creation in the game has succeeded. */
	virtual bool has_live_object(s_simulation_entity *entity);

	/* Returns true if creation can be sent now to the receiving machine.
	   The observers are its players. The base waits for no other entity. */
	virtual bool can_create_for_view(long entity, long observers);

	/* Estimates what the creation data takes in a packet. */
	virtual void estimate_creation_bits(long entity, long observers, long *bits);

	/* Describes the relevance of the creation in the supplied buffer. The base leaves the buffer untouched. */
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer) {}

	/* Estimates the smallest pending update. bits is the address of the result. */
	virtual void estimate_update_bits(long entity, long pending_update, long bits);

	/* Write the creation data or read it and return true if the definition is known, any map item
	   is valid and the whole read fits. The reader does not check the scenario placement index.
	   The data includes the model variant or the mount for a turret. */
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Writes an update and returns true if all presence bits fit with reserved_bits left free.
	   Even on success the writer can omit requested fields that do not fit. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size,
		long state, long observers, long output_stream, long reserved_bits);

	/* Reads an update and returns true if the values pass their checks and the read fits in the stream.
	   The reader adds present fields to read_flags. */
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Returns true if pose, scale, velocities and vitality match at network precision.
	   Clears these fields and the smoothing block in both states even on a mismatch.
	   Smoothing does not enter the comparison. */
	virtual bool compare_states(long first_state, long second_state, long unused);

	/* Always returns true. Nothing in the game's source calls this. */
	virtual bool always_succeeds(long unused_first, long unused_second, long unused_third);

	/* Captures the creation data from the live object. */
	virtual void capture_creation_data(s_simulation_entity *entity, long data_size, s_object_creation_data *creation_data);

	/* Builds the initial state from the creation data and returns true if the definition is an object tag. */
	virtual bool initialize_state(long data_size, long info, long state_size, s_entity_data *state);

	/* Updates the saved state and returns true if the entity has an object, even if no fields change.
	   On success the flags of the fields to send replace the requested flags. */
	virtual bool collect_state_changes(s_simulation_entity *entity, long *flags, long state_size, long state);

	/* Copies the new identifier to the object when the database advances its salts.
	   The salt is the part of an identifier that distinguishes successive uses of the same slot. */
	virtual void on_identifier_changed(s_simulation_entity *link);

	/* Returns true if it creates or finds the received entity's object and links the two.
	   It applies the remaining fields as an update. It fails if creation fails or the object awaits deletion. */
	virtual bool create_in_game(s_simulation_entity *entity, long data_size, s_entity_info *info,
		long flags, long state_size, long state);
	/* Returns true if the entity has an object here and the update is applied to it. */
	virtual bool apply_update(s_simulation_entity *entity, long flags, long state_size, long state);

	/* Removes the link and returns true if the entity had an object.
	   Requests deletion unless keeps_object says the object stays in play. */
	virtual bool remove_from_game(s_simulation_entity *entity);

	/* Returns true if this machine can keep the entity when it becomes the host.
	   The entity must have an object and accept_object must accept it. */
	virtual bool accept_on_host_change(s_simulation_entity *entity);

	/* The entity methods above call these methods to work with the live object, choose how to encode
	   positions and read or write the entity's local smoothing state. */

	/* Fills the creation data from the live object. */
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);

	/* Updates the saved state from the object and returns a mask of the requested fields to send.
	   The base selects fields that changed. An empty weapon can send unchanged ammunition data. */
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);

	/* Returns true if a joining machine must receive the object before synchronization can finish.
	   The base lets a join finish without dead objects created during play. */
	virtual bool object_required_for_join(long object_index);

	/* Creates or finds the object. Returns its index or NONE and clears the flags consumed by placement. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state_address);

	/* Returns true if the object stays in the game when its entity goes. The base lets it be deleted. */
	virtual bool keeps_object(long object_index);

	/* Applies the received fields in flags to the object. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);

	/* Prepares an object for the new host and returns true if the host can keep it.
	   The base accepts the object unchanged. */
	virtual bool accept_object(long object_index);

	/* Returns true if the position writer should try to keep rounded positions inside the world
	   after creation. The default is false. */
	virtual bool should_keep_position_inside_world();

	/* Returns true if it copies the entity's local smoothing state into block.
	   Types without smoothing can return false. */
	virtual bool get_smoothing(long state_size, s_entity_data *source, long *block);

	/* Copies the local smoothing state from block into the entity's state. */
	virtual void set_smoothing(long state_size, s_entity_data *state, long *block);
};

/* A turret is a vehicle attached to another object, its mount. The mount's creation brings the turret along, so the
   turret's own entity takes the first unclaimed child of the mount with the right definition.
   When the turret's identifier changes, the turret also advances the salt in its saved copy of the mount's identifier.
   Removing the entity leaves a mounted turret in place. */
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
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);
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

/* Each flag selects a field that waits to be sent. */
struct s_object_update_flags
{
	dword flags;

	/* Writes the estimated bit count for the smallest pending common field to result_pointer.
	   The estimate includes ten presence bits. It writes zero if no common field is pending.
	   It ignores the definition. */
	void object_minimum_update_bits(long *result_pointer, c_object_type_definition const *definition) const;
};

/* Builds the initial state and returns true if the definition is an object tag.
   The caller clears the state first. The definition and any valid scenario placement supply
   the pose and damage defaults. */
bool simulation_object_build_initial_state(s_entity_info const *info, s_simulation_object_state *state,
	c_object_type_definition const *object_definition);

/* Reads an update and returns true if the values pass their checks and the read fits in the stream.
   Present fields replace those in the existing state and their bits are added to read_flags.
   Earlier writes remain in place on failure. */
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

/* Reads the common creation fields and returns true if the definition is known, any map item is valid
   and the read fits in the stream. */
bool simulation_object_read_creation(s_entity_info *info, s_bitstream *stream,
	c_object_type_definition const *definition);

/* Writes an object update and returns true if all presence bits fit with reserved_bits left free.
   Each requested field that fits follows its presence bit and adds its flag to written_flags.
   Success can leave requested fields unwritten. Creation also enables the search for an interior position. */
bool simulation_object_write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_address, long stream_address, bool keep_inside_world, long reserved_bits);

/* Returns true if position, orientation, scale, velocities and vitality match at network precision.
   Clears these fields and smoothing in both states even on a mismatch.
   The caller can then compare the remaining fields. */
bool simulation_object_states_match(long first_address, long second_address,
	c_object_type_definition const *definition);

/* Returns true if it fills the new object's s_object_placement_data and clears the position, orientation,
   scale and velocity flags it uses. For a scenario placement it returns false without changing either output. */
bool simulation_object_fill_placement(void *placement, s_entity_info *info, long *flags, long state_address,
	c_object_type_definition const *definition);

/* Creates the object of a scenario placement anew. Before checking the palette, requests deletion of the old object if it
   has an entity. The entity survives. Returns the new object index or NONE if the placement or definition fails to match
   or creation fails. */
long __stdcall simulation_object_create_from_scenario(s_entity_info *info);

/* Returns the entity for an identifier, or null if the identifier is stale.
   The caller must exclude NONE because a free slot also has that identifier. */
s_simulation_entity *__fastcall simulation_entity_try_get(c_simulation_entity_database *table, long entity_index);

/* Returns the object's entity identifier if another machine owns it, or NONE. */
long __fastcall simulation_object_get_received_entity(long object_index);

/* Returns true on a client (mode 4) for any object linked to a simulation entity. */
bool __fastcall simulation_object_is_client_copy(long object_index);

/* Marks fields of the object's entity as changed, so that the host that owns it compares and sends them. */
void __fastcall simulation_object_mark_changed(long object_index, dword mask);

/* Stops smoothing the motion of an object, so that it is shown where it is. */
void __fastcall simulation_object_clear_smoothing(long object_index);

/* Starts smoothing from position if the object has a live entity with smoothing state. */
void __fastcall simulation_object_smooth_from_position(long object_index, vector3f const *position);

/* Starts smoothing from the supplied axes if the entity has smoothing state. */
void __fastcall simulation_object_smooth_from_orientation(
	long object_index, vector3f const *forward, vector3f const *up);

/* Frees the unit's simulation actor slot, asks to deactivate the unit and marks the change for sending.
   A unit with a depleted body stays inactive. Otherwise an actor or player keeps it active. */
void __fastcall simulation_unit_release_actor_slot(long unit_index);

/* Takes the player off a unit, keeps the unit as the player's previous one and updates who counts as dead. */
void __fastcall simulation_unit_remove_player(long unit_index);

/* Marks the ammunition of a carried weapon as changed, on the distributed host only. The change belongs to the owner's
   entity, in the field of the weapon's inventory slot. */
void __fastcall simulation_weapon_mark_ammunition_changed(long weapon_index);

/* Returns true if it finds a player controlling the unit in a distributed game.
   It tries the unit's own player first. fallback_seat selects whose player to try next,
   the driver's (_control_fallback_driver) or the gunner's (_control_fallback_gunner).
   If supplied, player_out receives the player index on success or NONE on failure. */
bool __fastcall simulation_unit_get_controlling_player(long unit_index, long fallback_seat, long *player_out);

/* Returns true on a distributed client if the object is a unit under local player control. The lookup
   replaces the unit index with the player index. The fallback seat works as in simulation_unit_get_controlling_player. */
bool __fastcall simulation_unit_is_local_on_client(long object_index, long fallback_seat);

/* Returns true for a biped that a network correction must not steer: one that plays a death animation, that was hit in a
   lethal region (_unit_hit_lethal_region_bit) or whose body is depleted while biped_is_airborne returns false. An immediate position
   correction is still allowed. */
bool __fastcall biped_skips_steering(long object_index);

/* Keeps a network correction of a vehicle from counting as acceleration of the ride, which can throw riders out of their
   seats. Moves the positions from which that acceleration is measured, for the vehicle and its riders. */
void __fastcall vehicle_discount_correction(
	long vehicle_index, point3f const *incoming_position, vector3f const *velocity);

/* Returns whether this machine may create the object itself. Rejects a missing tag. Distributed clients also leave
   creation of replicated types to the host. */
bool __fastcall simulation_object_can_create_here(s_object_placement_data *placement);

/* Detaches the object from its entity and clears its smoothing flags. Only a locally owned entity outside a chain
   or at its head queues deletion. At the head, deletion covers the whole chain. */
void __fastcall simulation_object_release_entity(long object_index);

/* Creates and announces the simulation entity for the globals of the current game engine. */
void __fastcall game_engine_globals_create_entity();

/* Creates and announces the simulation entity (type 8) for a group of 32 breakable surfaces, on the host
   only. */
void __fastcall breakable_surface_group_create_entity(long slot);

/* Creates and announces up to four entities for the object and its variant children together.
   Only the distributed host does this. */
void __stdcall simulation_object_create_entities(long object_index);

/* Blends the saved pose that an object is shown in toward its current one, before physics. Stops when both blends finish,
   the saved state is unavailable or the object has a parent. */
void __fastcall simulation_object_update_smoothing(long object_index);

/* Returns true if it assigns the actor slot named by the host, even if the unit stays inactive.
   It returns false if the unit has a player or the slot is occupied.
   After assignment it asks to activate the unit. A unit with a depleted body stays inactive. */
bool __fastcall simulation_unit_assign_actor_slot(long unit_index, long actor_slot_index);

/* Gives the unit of a new actor the first free actor slot on the distributed host. Even if none is free, the host asks to
   activate the unit and tries to create its entities. A unit with a depleted body stays inactive. */
void __fastcall simulation_unit_begin_actor(long unit_index);

/* Returns true if it puts the player in control of the unit and runs the player's spawn routine.
   It frees the unit's actor slot before handing over control. It returns false if the player has left
   the game or already has a unit. */
bool __fastcall simulation_unit_set_player(long unit_index, long player_index);

#endif
