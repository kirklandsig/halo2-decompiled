/* Defines how machines create the same objects, exchange changes and smooth their motion.
   An object's network entity holds creation data captured once and state sent as changes.
   Creation records share the first fields of s_entity_info. State starts with s_simulation_object_entity_state.
   A machine can receive the entity before it has the object.
   Start with c_object_type_definition for the methods that capture, write, read and apply both.
   The functions after the classes link objects to entities, mark changes for sending and smooth motion.
   Others give units their players and actor slots, and create the entities of the game rules and
   breakable surfaces. */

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
	/* The host can create a chain of up to four entities together for an object and eligible
	   children attached by its model variant. */
	k_entity_chain_limit = 4,

	/* Space in s_entity_info for what each type adds to the common creation data. */
	k_entity_subtype_bytes = 0x20,

	/* The size in bytes of the part of an object header that s_simulation_object_header leaves unnamed. */
	k_object_header_type_cluster_and_size_bytes = 5
};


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

/* The simulation reads these fields of s_object_common_datum.
   placement_source is _placement_source_created_in_game (object_base_type.h) if the object got its
   placement identifier at run time.
   replication_entity_index is the identifier of the object's entity. It is NONE until the
   simulation attaches one. */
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
	long replication_entity_index;
	byte smoothing_flags; /* bit 0 lets the displayed pose catch up gradually after a correction */
	byte widgets_constraints_and_vitality[0x10a - 0xd9];
	/* Of the vitality flags, only body_depleted is tested through this view. */
	word : 2;
	word body_depleted : 1;
	word : 13;
};

CHECK_OFFSET(s_object_view, replication_entity_index, 0xd4);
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

/* The creation data of an object, from which another machine creates its own copy. The records of all types start with
   the scenario placement (NONE without one), definition, map item and emblem. Item records end there. The rest depends
   on the type.
   Vehicles and generic objects add a model variant name, turrets the entity of their mount,
   units appearance and team, and projectiles firing player, target, marker and flags.
   The entity allocates only the bytes its type needs. The shorter records include s_item_creation_data and
   s_object_creation_data below, s_unit_creation_data in unit_player_and_surface_entities.h and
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
		long mount_entity_index; /* entity identifier of the object a turret is mounted on, or NONE */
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
		long mount_entity_index; /* entity identifier of the object a turret is mounted on, or NONE */
	};
};

CHECK_SIZE(s_object_creation_data, 0x14);
CHECK_OFFSET(s_object_creation_data, variant_name, 0x10);
CHECK_OFFSET(s_entity_info, variant_name, 0x10);

/* Creation relevance measures how much the object matters to the players on the receiving machine.
   A positive fixed creation priority skips the distance test. In that case describe_creation reports
   -1 instead of a score based on distance. */
#define k_fixed_creation_relevance -1.0f

/* The entity whose creation or update is to be rated or described. These are the first fields of s_simulation_entity, and
   callers pass that record. entity_type selects the entry of g_network_configuration.creation_settings. */
struct s_entity_relevance_request
{
	long entity_index;
	short entity_type; /* e_simulation_entity_type */
	byte has_game_entity;
	signed char deletion_hold_count; /* queued events that delay deletion */
	long object_index;
};

/* The unit stores a weapon type and ammunition state for each inventory slot. */
struct s_simulation_unit_weapon_state
{
	long definition_index; /* NONE for an empty slot */
	short objective_index; /* NONE or 0 to 8 */
	short loaded_round_count;
	short reserve_round_count;
	byte pad_0a[2];
	real battery_used_fraction;
};

CHECK_SIZE(s_simulation_unit_weapon_state, 0x10);
CHECK_OFFSET(s_simulation_unit_weapon_state, battery_used_fraction, 0xc);

/* A unit's saved state starts with s_simulation_object_entity_state. The stream splits the packed weapon
   selection into a version and two hand slots but keeps both grenade counts together.
   The packed view starts at the weapon selection because a union around the grenade counts alone
   changes the code of the unit decoder. */
struct s_simulation_unit_state
{
	byte position[sizeof(point3f)];
	vector3f forward;
	byte remaining_object_state[sizeof(s_simulation_object_entity_state) - sizeof(point3f) - sizeof(vector3f)];
	short controlling_player_index; /* player slot, or NONE */
	short actor_slot_index; /* slot in the simulation world for the controls of an AI unit, or NONE */
	long vehicle_entity_index; /* Capture needs a seat and a locally owned vehicle entity, else NONE. */
	short seat_index; /* NONE whenever vehicle_entity_index is NONE */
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
			short weapon_selection_version; /* The unit's inventory version. It advances when its weapons change. */
			char desired_primary_slot; /* either hand may select NONE */
			char desired_secondary_slot;
			s_simulation_unit_weapon_state weapons[k_unit_weapon_slot_count];
			byte grenade_counts[k_unit_grenade_type_count];
			byte has_active_camouflage;
			byte pad_ef;
		};
		struct
		{
			long desired_weapon_set; /* the version and both slots, as in s_unit_record */
			byte weapon_data[k_unit_weapon_slot_count * sizeof(s_simulation_unit_weapon_state)];
			short both_grenade_counts;
		};
	};
	real camouflage_strength; /* strength and fade rate each use the range 0 to 1 */
	real camouflage_fade_rate;
};
CHECK_SIZE(s_simulation_unit_state, 0xf8);
CHECK_OFFSET(s_simulation_unit_state, controlling_player_index, 0x90);
CHECK_OFFSET(s_simulation_unit_state, desired_aim_direction, 0x9c);
CHECK_OFFSET(s_simulation_unit_state, desired_weapon_set, 0xa8);
CHECK_OFFSET(s_simulation_unit_state, weapon_selection_version, 0xa8);
CHECK_OFFSET(s_simulation_unit_state, weapons, 0xac);
CHECK_OFFSET(s_simulation_unit_state, grenade_counts, 0xec);
CHECK_OFFSET(s_simulation_unit_state, both_grenade_counts, 0xec);
CHECK_OFFSET(s_simulation_unit_state, has_active_camouflage, 0xee);
CHECK_OFFSET(s_simulation_unit_state, camouflage_strength, 0xf0);
CHECK_OFFSET(s_simulation_unit_state, camouflage_fade_rate, 0xf4);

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

	/* Returns true if the entity has an object index and the game has created or captured the object. */
	virtual bool has_live_object(s_simulation_entity *entity);

	/* Returns true if creation can be sent to the receiving machine now. The base always allows it.
	   A projectile with a target entity waits until that machine knows it.
	   observers points to the s_replication_observer_set for the receiving machine's players. */
	virtual bool can_create_for_view(long entity, long observers);

	/* Estimates what the creation data takes in a packet. */
	virtual void estimate_creation_bits(long entity, long observers, long *bits);

	/* Describes the relevance of the creation in the supplied buffer. The base leaves the buffer untouched. */
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer) {}

	/* Estimates the smallest pending update in bits. pending_update points to
	   s_pending_update and bits to the result. */
	virtual void estimate_update_bits(long entity, long pending_update, long bits);

	/* Write or read this type's creation record. The base reader returns true if the
	   definition is known, any map item is valid and the read fits. It skips the
	   scenario placement check. Other types can check additional fields. */
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Writes an update and returns true if all presence bits fit with reserved_bits left free.
	   Adds sent fields to written_flags. Even on success it can omit fields for lack of
	   space or a vehicle unknown to the receiver. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size,
		long state, long observers, long output_stream, long reserved_bits);

	/* Reads an update and returns true if the values pass their checks and the read fits in the stream.
	   The reader adds present fields to read_flags. */
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* The base returns true if pose, scale, velocities and vitality match within network
	   tolerances. It clears these values and smoothing in both states even on a mismatch.
	   It ignores smoothing and leaves death and recharge flags for the caller. */
	virtual bool compare_states(long first_state, long second_state, long unused);

	/* Always returns true. Nothing in the game's source calls this. */
	virtual bool always_succeeds(long unused_first, long unused_second, long unused_third);

	/* Captures the creation data from the live object. */
	virtual void capture_creation_data(s_simulation_entity *entity, long data_size, s_object_creation_data *creation_data);

	/* Builds the initial state from the creation data and returns true if the definition is an object tag. */
	virtual bool initialize_state(long data_size, long info, long state_size, s_simulation_object_entity_state *state);

	/* Updates the saved state and returns true if the entity has an object, even if no fields change.
	   On success the flags of the fields to send replace the requested flags. */
	virtual bool collect_state_changes(s_simulation_entity *entity, long *flags, long state_size, long state);

	/* Copies the new identifier to the object when the database advances its salts.
	   The salt is the part of an identifier that distinguishes successive uses of the same slot. */
	virtual void on_identifier_changed(s_simulation_entity *entity);

	/* Returns true if it creates or finds the received entity's object and links the two.
	   It applies the remaining fields as an update. It fails if creation fails or the object awaits deletion. */
	virtual bool create_in_game(s_simulation_entity *entity, long data_size, s_entity_info *info,
		long flags, long state_size, long state);
	/* Returns true if the entity has an object index. The object can ignore the update. */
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

	/* Returns true if the join must wait for this object. The base exempts only objects
	   with a depleted body and placement source _placement_source_created_in_game. */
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
	virtual bool get_smoothing(long state_size, s_simulation_object_entity_state *source, long *block);

	/* Copies local smoothing state from block into the entity. Devices discard it. */
	virtual void set_smoothing(long state_size, s_simulation_object_entity_state *state, long *block);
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
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer);
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);
	virtual void on_identifier_changed(s_simulation_entity *entity);
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool keeps_object(long object_index);
};

/* Vehicles use the common object format and report their own creation relevance.
   empty_method does nothing, and nothing in the game's source calls it. It only adds a virtual method. */
class c_vehicle_type : public c_object_type_definition
{
public:
	virtual long get_entity_type();
	virtual const char *get_name();
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer);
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
   The caller clears the state first. A usable placement supplies the pose and the model
   supplies damage defaults. The pose defaults to the origin and default axes, scale to one. */
bool simulation_object_build_initial_state(s_entity_info const *info, s_simulation_object_state *state,
	c_object_type_definition const *object_definition);

/* Reads an update and returns true if the values pass their checks and the read fits.
   Present fields replace saved values and add their bits to read_flags even after a failed
   check. Failure leaves earlier writes to both outputs in place.
   A zero joint count leaves both joint masks untouched. */
bool simulation_object_read_update(dword *read_flags, long state_address, s_bitstream *stream,
	c_object_type_definition const *definition);

/* Returns the identifier of the locally owned entity for the object, or NONE. */
long simulation_object_get_owned_entity(long object_index);

/* Copies requested changes into the saved state and returns their mask. Attached objects skip
   only position and orientation checks. Region and joint counts must match the saved counts.
   Joint damage accumulates until reset, but any difference in either joint mask counts. */
long simulation_object_collect_changes(long object_index, long flags, long state_pointer,
	c_object_type_definition const *definition);

/* Applies selected fields to the live object. Attached objects skip motion corrections.
   Region damage requires the object's region count to match. Joint damage requires the model's joint count to match. */
void simulation_object_apply_state(c_object_type_definition const *definition, long mask,
	long object_index, long state_address);

/* Writes the definition, optional scenario placement, map item and optional emblem. */
void __stdcall simulation_object_write_creation(s_entity_info const *info, s_bitstream *stream,
	c_object_type_definition const *definition);

/* Reads the common creation fields and returns true if the definition is known, any map item is valid
   and the read fits in the stream. */
bool simulation_object_read_creation(s_entity_info *info, s_bitstream *stream,
	c_object_type_definition const *definition);

/* Writes an update and returns true if all presence bits fit with reserved_bits left free.
   Adds sent fields to written_flags. The fit test counts the current presence bit twice,
   so even an exact fit can be omitted. On creation or with keep_inside_world, the writer
   seeks an interior point if rounding moves one outside the world. */
bool simulation_object_write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_address, long stream_address, bool keep_inside_world, long reserved_bits);

/* Returns true if pose, scale, velocities and vitality match within network tolerances.
   Encoded positions may differ by one step per axis. Clears these values and smoothing
   in both states even on a mismatch. The remaining fields stay available for further comparison. */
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

/* Returns true on a client (_simulation_distributed_client) for any object linked to a simulation entity. */
bool __fastcall simulation_object_is_client_copy(long object_index);

/* Marks fields for comparison and possible sending on entities the distributed host owns. */
void __fastcall simulation_object_mark_changed(long object_index, dword mask);

/* Stops smoothing the motion of an object, so that it is shown where it is. */
void __fastcall simulation_object_clear_smoothing(long object_index);

/* Starts smoothing from position if the object has a live entity with smoothing state. */
void __fastcall simulation_object_smooth_from_position(long object_index, vector3f const *position);

/* Starts smoothing from the supplied axes for a live distributed entity with smoothing state. */
void __fastcall simulation_object_smooth_from_orientation(
	long object_index, vector3f const *forward, vector3f const *up);

/* Frees the unit's actor slot, if any, and requests deactivation on release.
   An actor slot (s_simulation_world_actor in simulation_view_records.h) holds the controls that the AI
   gives a unit. The simulation world has 16.
   An actor or player keeps the unit active unless its body is depleted.
   The distributed host marks the control change on entities it owns. */
void __fastcall simulation_unit_release_actor_slot(long unit_index);

/* Removes the controlling player, saves this unit as the player's previous unit and updates who counts as dead.
   The unit must have a player. */
void __fastcall simulation_unit_remove_player(long unit_index);

/* Marks the ammunition of a carried weapon as changed, on the distributed host only. The change belongs to the owner's
   entity, in the field of the weapon's inventory slot. */
void __fastcall simulation_weapon_mark_ammunition_changed(long weapon_index);

/* Returns true if it finds a player controlling the unit in a distributed game.
   It tries the unit's own player first. fallback_seat selects whose player to try next,
   the driver's (_control_fallback_driver) or the gunner's (_control_fallback_gunner).
   If supplied, player_out receives the player index on success or NONE on failure. */
bool __fastcall simulation_unit_get_controlling_player(long unit_index, long fallback_seat, long *player_out);

/* Returns true on a distributed client if the object is a unit controlled by a player with a local user index.
   The fallback seat works as in simulation_unit_get_controlling_player. */
bool __fastcall simulation_unit_is_local_on_client(long object_index, long fallback_seat);

/* Returns true if a network correction must skip steering a biped. This applies during a death animation,
   when _unit_hit_lethal_region_bit is set or when the body is depleted and biped_is_airborne returns false.
   An immediate position correction is still allowed. */
bool __fastcall biped_skips_steering(long object_index);

/* Adjusts the saved positions used to measure acceleration for the vehicle and its riders before a network correction.
   A position correction can still count toward the acceleration that throws riders out of their seats.
   Smoothing affects the animation sample only. */
void __fastcall vehicle_discount_correction(
	long vehicle_index, point3f const *incoming_position, vector3f const *velocity);

/* Returns whether this machine may create the object itself. Rejects a missing tag. Distributed clients also leave
   creation of replicated types to the host. */
bool __fastcall simulation_object_can_create_here(s_object_placement_data *placement);

/* Detaches the object from its entity and clears its smoothing flags. Only a locally owned entity outside a chain
   or at its head queues deletion. At the head, deletion covers the whole chain. */
void __fastcall simulation_object_release_entity(long object_index);

/* Creates and announces the engine's globals entity, if any, on the distributed host. */
void __fastcall game_engine_globals_create_entity();

/* Creates and announces the entity for a group of up to 32 breakable surfaces on the distributed host.
   group_index is the network slot of any of these surfaces divided by 32. */
void __fastcall breakable_surface_group_create_entity(long group_index);

/* Creates and announces up to four entities together for the object and eligible variant
   children on the distributed host. Allocation succeeds or fails for the whole chain. */
void __stdcall simulation_object_create_entities(long object_index);

/* Blends the saved pose that an object is shown in toward its current one, before physics. Stops when both blends finish,
   the saved state is unavailable or the object has a parent. */
void __fastcall simulation_object_update_smoothing(long object_index);

/* Returns true if it assigns the host's actor slot and requests activation. The caller
   must supply a valid index, never NONE. A player or occupied slot prevents assignment.
   A unit with a depleted body stays inactive. */
bool __fastcall simulation_unit_assign_actor_slot(long unit_index, long actor_slot_index);

/* Gives the unit of a new actor the first free actor slot on the distributed host. Even if none is free, the host asks to
   activate the unit and tries to create its entities. A unit with a depleted body stays inactive. */
void __fastcall simulation_unit_begin_actor(long unit_index);

/* Returns true if it puts the player in control of the unit and runs the player's spawn routine.
   It frees the unit's actor slot before handing over control. It returns false if the player has left
   the game or already has a unit. */
bool __fastcall simulation_unit_set_player(long unit_index, long player_index);

#endif
