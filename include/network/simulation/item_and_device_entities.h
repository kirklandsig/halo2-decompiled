/* How a network game keeps items, projectiles, weapons and devices the same on every machine.
   An entity is the simulation's record of one such object. It has creation data, which travels with the
   creation message, and a state, of which later updates send the fields that changed.
   Start with c_item_type, which says how both are written, read and applied to the object. The other
   three classes inherit from it and differ in their fields and rules. The longer methods are in
   simulation_object_entities.cpp, the short ones in simulation_item_events.cpp. */

#ifndef ITEM_AND_DEVICE_ENTITIES_H
#define ITEM_AND_DEVICE_ENTITIES_H

#include "base_definitions.h"
#include "simulation_types.h"
#include "simulation_objects.h"
#include "event_definitions.h"

/* What a projectile adds to the creation data of an item. No later update repeats it.
   The target travels as an entity identifier, which is a slot number and a salt. The salt goes up when
   the slot is used again or the host changes, so an old identifier no longer matches. It starts over
   after 16 values. The entity identifier is the same on every machine. A player's index has a salt too,
   but only the slot is sent. The receiving machine uses the salt of its own player record in that slot,
   if there is one. */
struct s_projectile_creation_fields
{
	long firing_player_index; /* Player slot from 0 to 15 without the salt, or NONE. */
	long target_entity_index; /* Entity identifier with the salt, or NONE. */
	union
	{
		long target_marker_index; /* Index into the model's guidance targets. NONE aims at the body marker. */
		short target_marker_index_low; /* The same index as the short that s_projectile_target takes. */
	};
	byte is_tracer; /* A tracer keeps its contrail. */
	byte has_speed_override; /* The shot skips the usual change from launch speed to terminal speed. */
	byte unknown0e[2];
};
CHECK_SIZE(s_projectile_creation_fields, 0x10);
CHECK_OFFSET(s_projectile_creation_fields, firing_player_index, 0);
CHECK_OFFSET(s_projectile_creation_fields, target_entity_index, 4);
CHECK_OFFSET(s_projectile_creation_fields, target_marker_index, 8);
CHECK_OFFSET(s_projectile_creation_fields, target_marker_index_low, 8);
CHECK_OFFSET(s_projectile_creation_fields, is_tracer, 0xc);
CHECK_OFFSET(s_projectile_creation_fields, has_speed_override, 0xd);

/* A projectile adds its own fields to the creation data of an item. Later projectile updates use
   the same state as an item. */
struct s_projectile_creation_data
{
	s_item_creation_data common;
	s_projectile_creation_fields projectile;
};
CHECK_SIZE(s_projectile_creation_data, 0x20);
CHECK_OFFSET(s_projectile_creation_data, projectile, 0x10);

/* The network rules for items, which are the object kinds equipment and garbage. To the fields that every
   object has, an item adds one: whether its physics is at rest. A method without a comment, here and in
   the classes below, does what the class it inherits from says of it. The first of these is
   c_object_type_definition in simulation_objects.h.

   Many arguments are addresses passed as longs. They point to these records:
     info            s_entity_info, the creation data. Items, weapons and devices have only its first
                     part, s_item_creation_data. Projectiles have s_projectile_creation_data.
     state           s_simulation_item_state for items and projectiles, s_simulation_weapon_state or
                     s_simulation_device_state
     entity          s_simulation_entity
     observers       s_replication_observer_set, the players of the receiving machine
     pending_update  s_pending_update, whose flags tell which fields wait to be sent
     output_stream   s_bitstream
     bits_address    the long that receives an estimate in bits
   Sizes are in bytes.

   Each bit of a flags argument stands for one field (simulation_object_state.h). write_update and
   read_update only add bits to written_flags and read_flags, so the caller zeroes them first. The caller
   also clears the buffer of the stream before writing, because the writer steps over the zero bit of a
   field that it leaves out. is_creation tells whether the update travels with the creation data. */
class c_item_type : public c_object_type_definition
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_item;
	}
	virtual long get_update_field_count()
	{
		return k_object_update_field_count + k_item_extra_field_count;
	}

	/* Reads the common creation fields and returns true if the definition is known, any map item is in
	   range and the read fits in the stream. The map item is an entry in the scenario's equipment list.
	   The scenario placement, the object's entry in the level, is not checked. place_object fails if it
	   is out of range. */
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Always returns true, so joining a distributed game waits for every item that has an object. In such a
	   game the host decides what happens and sends entities to the other machines. The new machine has
	   to acknowledge the packet that carries the creation. While entity sending is off, the join does
	   not wait for items. */
	virtual bool object_required_for_join(long object_index) { return true; }

	/* Returns true so that later updates are corrected like the creation: if rounding moves the item
	   outside the world, the position writer tries the rounded positions next to it. */
	virtual bool should_keep_position_inside_world() { return true; }

	/* Writes the common creation fields: definition, any scenario placement, map item and any emblem. */
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);

	/* Builds the state that an item starts with and returns true if the definition is an object definition.
	   Every machine builds the same one, so only what differs from it has to be sent. The rest flag
	   starts clear. */
	virtual bool initialize_state(long data_size, long info, long state_size, s_simulation_object_entity_state *state);

	/* Creates the item's object and returns its index or NONE. Without a scenario placement the object gets
	   the received position, orientation, scale and velocities. Their bits leave flags even if creation fails.
	   With a placement the object is created as the level places it, and flags stays as it is for the
	   caller to apply. If the placement's earlier object has an entity, its deletion is requested first,
	   so a failure can leave no object at all. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Applies the received fields to the object: first whether it is at rest, then the common fields.
	   Position, orientation and velocities are ignored while the object is attached to another.
	   If the joint counts match, broken or loosened joints wake the object, even if the rest flag has
	   just put it to rest. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);

	/* Writes the requested fields that fit and adds their bits to written_flags. Returns true if the
	   presence bits, one per field to say whether it follows, fit with reserved_bits left free. That can
	   be so even if no field fits. The test for room counts the presence bit of the current field twice,
	   so a field that would just fit is left out. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);

	/* Reads an update into state and adds the bits of the fields it finds to read_flags. Returns true if the
	   common fields are valid and the entire read fits in the stream. A failed read can still change both. */
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Copies the requested fields that changed from the object into state and returns their mask.
	   Position and orientation are skipped while the object is attached to another. The masks of broken and
	   loosened joints, one bit per joint, never lose a bit in state. If the joint counts match, the joints
	   count as changed whenever the saved masks differ from the object's own masks. */
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_data_size();
	virtual long get_creation_update_mask();

	/* Writes the estimated size of the creation data to bits. It is 101 bits for every item, also for one
	   without a scenario placement or emblem. */
	virtual void estimate_creation_bits(long entity, long observers, long *bits);

	/* Fills the creation data from the live object. Despite the type of creation_data, the record is an
	   s_item_creation_data, or an s_projectile_creation_data for a projectile. */
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);

	/* Writes a line of text to buffer, which holds size bytes. The line gives the relevance of the creation,
	   a score from 0 to 1 for how much the item matters to the players of the receiving machine. If the
	   network settings give items a fixed creation priority above zero, it says -1, though the creation is
	   then sent with that priority. The database asks for this line in describe_creation.
	   The replication channel never calls that database method. */
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer);

	/* Writes the estimated size in bits of the smallest pending update to bits_address.
	   The estimate for the common fields already has their ten presence bits. An item adds one for the
	   rest flag. A pending rest flag lowers the result to at most 12. If no common field is pending, the
	   common estimate is zero and the result is 1, whether or not the rest flag is pending. */
	virtual void estimate_update_bits(long entity, long pending_update, long bits_address);
};

/* The network rules for projectiles. Their updates have the fields of an item, and their creation data
   adds the firing player, the target and two flags. */
class c_projectile_type : public c_item_type
{
public:
	/* Always returns false, so a joining machine does not have to wait for projectiles. */
	virtual bool object_required_for_join(long object_index) { return false; }

	/* Writes the common creation fields, then the firing player and the target if there are any.
	   A target can have a guidance marker, the place on its model to aim at. The tracer and speed override
	   flags always follow. */
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);

	/* Creates the projectile and returns its index or NONE. The player in the firing player's slot, if any,
	   becomes the owner and supplies the unit and team. The target is set only if its entity has an object
	   on this machine. A new projectile is a tracer and has no speed override, so only a clear is_tracer
	   and a set has_speed_override change anything. Creation from a scenario placement always fails,
	   because a scenario cannot place projectiles. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Applies the received common fields, then whether the projectile is at rest. An item gets the two in
	   the opposite order. So the rest flag stands even if broken or loosened joints have just woken the
	   projectile. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Returns true if the creation can be sent to the receiving machine now. If the creation data names a
	   target, it waits until that machine knows the target's entity. An entity that this machine owns is
	   known once its creation is confirmed and as long as it is not marked for deletion. For one that
	   another machine owns, the same identifier is enough. */
	virtual bool can_create_for_view(long entity, long observers);
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	virtual long get_entity_type();
	virtual const char *get_name();
	virtual long get_creation_data_size();

	/* Writes the estimated size of the creation data to bits. It is 105 bits, and more with a firing player,
	   a target or a guidance marker. */
	virtual void estimate_creation_bits(long entity, long observers, long *bits);

	/* Copies the entity's new identifier to the object, if there is one. A new host raises the salt of every
	   entity by one, so the target identifier in the creation data, if any, gets the next salt too. */
	virtual void on_identifier_changed(s_simulation_entity *entity);
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);

	/* Returns false, so the caller requests deletion of the projectile when its entity goes. First raises the
	   projectile's pending action to removal, the strongest one. */
	virtual bool keeps_object(long object_index);
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer);

	/* Reads the projectile's creation data and returns true if the definition is known,
	   any map item and firing player are in range and the entire read fits in the stream.
	   Scenario placement, target and guidance marker are not checked. The console later looks up any marker
	   index but NONE in the target's model, even past the end of its list. The port aims such a shot at
	   the body marker. */
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);
};

/* The network rules for weapons. To the fields of an item, a weapon adds its ammunition: the loaded and
   reserve rounds of its first magazine and how much of its battery is used.
   An objective weapon is one that a multiplayer game is about: a flag, a bomb or a ball. It also sends
   four multiplayer flags and its objective slot. The flags are bits 8 to 11 of the weapon's status, and
   the code does not show what they mean. The slot is NONE until game_engine_register_objective adds the
   weapon to the match. For a flag or bomb it is the team from 0 to 7, or 8 for neutral. For a ball it is
   the ball's number, for the flag of a territory the territory's number. */
class c_weapon_type : public c_item_type
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_weapon;
	}
	virtual long get_update_field_count()
	{
		return k_object_update_field_count + k_item_extra_field_count + k_weapon_extra_field_count;
	}

	/* Builds the initial weapon state and returns true if the definition is an object definition.
	   On success, the objective slot starts at NONE. */
	virtual bool initialize_state(long data_size, long info, long state_size, s_simulation_object_entity_state *state);
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Returns true if motion, scale, vitality of body and shield, and battery use are equal at the precision
	   of the network. Positions may differ by one encoding step, the smallest difference that is sent, on
	   each axis. The battery use has to differ by less than one step. The rest flag, the rounds and the
	   objective fields are not compared. Clears the compared fields and the smoothing data, the motion
	   shown while a correction blends out, in both states even if they differ. Nothing in the game's
	   source calls this. */
	virtual bool compare_states(long first_state, long second_state, long unused);

	/* Applies the fields of an item in the same order, then the objective fields, then the ammunition.
	   The objective fields count only for objective weapons. A slot change requests removal of any old
	   registration. A new slot other than NONE requests registration. An ammunition update always sets
	   battery use. It sets both round counts only if the weapon has a magazine and neither exceeds the
	   limit of the first. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);

	/* Writes the requested fields that fit: those of an item, then the multiplayer flags, the objective slot
	   and the ammunition. The two round counts and the battery use are one field. The result, written_flags
	   and the test for room are as in c_item_type. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);

	/* Reads a weapon update and returns true if the item update is valid, the entire read
	   fits in the stream and any objective slot is NONE or a number from 0 to 8. */
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Copies the requested fields that changed from the object into state and returns their mask.
	   The ammunition of an empty weapon counts as changed every time it is requested. Empty means that the
	   battery is used up or that the first magazine can hold rounds but has none loaded and none in reserve. */
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_update_mask();
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer);

	/* Writes the estimated size in bits of the smallest pending update to bits_address: the estimate for an
	   item and three more presence bits. A pending weapon field lowers the result to at most 18 for the
	   multiplayer flags, 19 for the objective slot and 40 for the ammunition. If no common field is
	   pending, the result is 4. */
	virtual void estimate_update_bits(long entity, long pending_update, long bits_address);
};

/* The network rules for devices, which are the object kinds machine and control, such as doors and
   switches. A device is no item, but it has the same creation data. In place of the rest flag its state
   has two fractions from 0 to 1, sent independently. The device position tells how far the device has
   moved through its range. The group target is the position that its position group asks for. Such a
   group is one or more devices that share a target. Neither fraction is the position in the world.
   A device keeps no smoothed motion. */
class c_device_type : public c_item_type
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_device;
	}
	virtual long get_update_field_count()
	{
		return k_object_update_field_count + k_device_extra_field_count;
	}

	/* Returns false, so later updates send the rounded position as it is. At creation the writer still tries
	   nearby positions if rounding moves the device outside the world. */
	virtual bool should_keep_position_inside_world() { return false; }

	/* Does nothing, because a device has no smoothed motion to keep. */
	virtual void set_smoothing(long state_size, s_simulation_object_entity_state *state, long *block) {}

	/* Builds the initial device state and returns true if the definition is an object definition.
	   Device position and group target start at zero. */
	virtual bool initialize_state(long data_size, long info, long state_size, s_simulation_object_entity_state *state);

	/* Creates the device as an item is created and returns its index or NONE. Then sets the received device
	   position and moves the whole group to the received target at once, which replaces that position.
	   Clears both bits in flags so the caller does not apply the fields again, even if a value was ignored.
	   If creation fails, both bits stay. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Returns true if motion, scale, vitality, device position and group target are equal at the precision
	   of the network. World positions may differ by one encoding step on each axis. Each of the two
	   fractions has to differ by less than one step of its 14-bit encoding. Clears the compared fields and
	   the smoothing data in both states even if they differ.
	   Nothing in the game's source calls this. */
	virtual bool compare_states(long first_state, long second_state, long unused);

	/* Applies the received common fields as for an item, then the device position and the group target.
	   A device position stops the device and becomes the value of its group. A group target is a request,
	   which the group can refuse. Values outside 0 to 1 are ignored, and so is a target for a device
	   without a group. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);

	/* Writes the requested fields that fit: the common ones, then the device position and the group target
	   as 14-bit fractions. The result, written_flags and the test for room are as in c_item_type. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_update_mask();

	/* Returns false and leaves block untouched, because a device has no smoothed motion. */
	virtual bool get_smoothing(long state_size, s_simulation_object_entity_state *source, long *block);
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer);

	/* Writes the estimated size in bits of the smallest pending update to bits_address: the common estimate
	   and two more presence bits. A pending device position or group target lowers the result to at most
	   26. If no common field is pending, the result is 2. */
	virtual void estimate_update_bits(long entity, long pending_update, long bits_address);
};

#endif
