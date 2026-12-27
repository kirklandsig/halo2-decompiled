/* Network games send creation data and later changes for items, projectiles, weapons and devices.
   Start with c_item_type. It describes how to send an item's movement and rest state and apply them
   on the receiving machine. The projectile, weapon and device classes inherit from it and specify
   which fields and rules change for each type. */

#ifndef ITEM_AND_DEVICE_ENTITIES_H
#define ITEM_AND_DEVICE_ENTITIES_H

#include "base_definitions.h"
#include "simulation_types.h"
#include "simulation_objects.h"
#include "event_definitions.h"

/* The simulation includes these fields only when creating a projectile.
   A salt is the part of an identifier that changes each time a slot is used again, so that an old
   identifier fails lookup. The player is sent as a bare slot, and the receiving machine adds the salt
   that its own player record has. The identifiers of the simulation are the same on every machine. */
struct s_projectile_creation_fields
{
	long firing_player_index; /* Player slot without its salt, or NONE. */
	long target_entity_index; /* Simulation identifier including salt, or NONE. */
	union
	{
		long target_marker_index; /* Index into the model's guidance targets. NONE aims at the body marker. */
		short target_marker_index_low;
	};
	byte is_tracer;
	byte has_speed_override;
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

/* The simulation sends an item's motion and rest state separately. Sizes are in bytes.
   State and stream arguments passed as longs hold addresses. See simulation_object_state.h
   for the state records. Items and projectiles use s_simulation_item_state. Weapons extend
   it with s_simulation_weapon_state. Devices use s_simulation_device_state, which has
   position and group target fields in place of the item's rest flag. */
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

	/* Reads the common creation fields and returns true if the definition is known, any map item
	   is in range and the read fits in the stream. It does not check the scenario placement index. */
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Always returns true because a joining machine must receive the item before synchronization can finish. */
	virtual bool object_required_for_join(long object_index) { return true; }

	/* Returns true so the writer tries nearby positions if rounding moves the item outside the world.
	   This applies even after creation. */
	virtual bool should_keep_position_inside_world() { return true; }

	/* Writes the common creation fields to the stream. */
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);

	/* Builds the initial state and returns true if the definition is an object definition.
	   A new item starts with its rest flag clear. */
	virtual bool initialize_state(long data_size, long info, long state_size, s_entity_data *state);

	/* Creates the object and returns its index or NONE. Consumed updates are cleared from flags. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Applies a received rest change before the common motion update. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);

	/* Writes the requested fields that fit and returns true if there is room for the bits that
	   mark which fields are present. Leaves reserved_bits free. Check written_flags to see
	   which fields were sent. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);

	/* Reads an update into state and returns true if the common fields are valid and the entire read fits
	   in the stream. Records the fields present in read_flags. */
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Copies requested changes from the object into state and returns the changed field mask. */
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_data_size();
	virtual long get_creation_update_mask();

	/* Estimates 101 bits for creation even when the writer omits the placement or emblem. */
	virtual void estimate_creation_bits(long entity, long observers, long *bits);

	/* Fills creation data from the live object. */
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);

	/* Writes a score showing how much the item matters to the players on the receiving machine.
	   These players are the observers. A positive fixed creation weight gives a score of -1
	   in place of the distance test. The buffer holds size bytes. */
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);

	/* Writes an estimate of the smallest pending update in bits through bits_address.
	   Adds one bit to the smallest pending common field. A pending rest change caps
	   the estimate at 12 bits. If only rest changes, the estimate is just one bit. */
	virtual void estimate_update_bits(long entity, long pending_update, long bits_address);
};

/* A projectile uses item motion and rest updates, with its firing player and target sent at creation. */
class c_projectile_type : public c_item_type
{
public:
	/* Always returns false because a joining machine can finish synchronization without receiving the projectile. */
	virtual bool object_required_for_join(long object_index) { return false; }

	/* Writes the optional firing player and target. Only a target can have a guidance marker.
	   The tracer and speed override flags always follow. */
	virtual void write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream);

	/* Creates the projectile and returns its object index or NONE. Without a scenario placement, a known
	   firing player supplies the owner, unit and team. Sets the target only if its entity has a local
	   object. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Applies the received motion to the projectile before any change to its rest state. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);

	/* Returns true if the projectile has no target entity or the peer already knows that entity. */
	virtual bool can_create_for_view(long entity, long observers);
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	virtual long get_entity_type();
	virtual const char *get_name();
	virtual long get_creation_data_size();

	/* Estimates the bits that creation takes. Counts the optional firing player, target and guidance
	   marker only when present. */
	virtual void estimate_creation_bits(long entity, long observers, long *bits);

	/* Updates the object's identifier and advances the salt of any target identifier. */
	virtual void on_identifier_changed(s_simulation_entity *entity);
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);

	/* Requests at least the delete action and returns false so the caller can delete the projectile. */
	virtual bool keeps_object(long object_index);
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);

	/* Reads the projectile's creation data and returns true if the definition is known,
	   any map item and firing player are in range and the entire read fits in the stream.
	   It does not check the scenario placement index. */
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);
};

/* Objective weapons also send four multiplayer flags and a slot from 0 to 8, or NONE if unregistered.
   When ammunition is requested, collect_object_changes reports an empty weapon even if its counts and battery
   use are unchanged. */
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
	virtual bool initialize_state(long data_size, long info, long state_size, s_entity_data *state);
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream);

	/* True if motion, scale, vitality and battery use are equal at the precision of the network. Clears
	   these fields and the smoothing data in both states, even if they differ. */
	virtual bool compare_states(long first_state, long second_state, long unused);

	/* Applies the received item state, objective registration and ammunition changes in that order.
	   An ammunition update always sets battery use. It sets both round counts only if the first
	   magazine exists and can hold them. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);

	/* Writes a weapon update and returns true if the bits that mark which fields are present
	   fit with reserved_bits left over. Check written_flags for the fields sent.
	   The two round counts and battery use travel together. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);

	/* Reads a weapon update and returns true if the item update is valid, the entire read
	   fits in the stream and any objective slot is NONE or a number from 0 to 8. */
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_update_mask();
	virtual void fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data);
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);
	virtual void estimate_update_bits(long entity, long pending_update, long bits_address);
};

/* A device sends two fractions from 0 to 1 independently. One tells how far the device has moved
   through its range. The other is the position its group asks it to reach. These are separate from
   the object's world coordinates. A device keeps no smoothed motion. */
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

	/* Returns false so later updates leave the rounded position alone. The writer still tries
	   to correct rounding that moves a device outside the world at creation. */
	virtual bool should_keep_position_inside_world() { return false; }

	/* Discards smoothed motion. */
	virtual void set_smoothing(long state_size, s_entity_data *state, long *block) {}

	/* Builds the initial device state and returns true if the definition is an object definition.
	   Both position values start at zero. */
	virtual bool initialize_state(long data_size, long info, long state_size, s_entity_data *state);

	/* Creates the device and returns its object index or NONE. Applies the received position
	   fields immediately and clears their flags to avoid applying them twice. */
	virtual long place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* True if motion, scale, vitality, position and group target are equal at the precision of the network.
	   Clears these fields and the smoothing data in both states, even if they differ. */
	virtual bool compare_states(long first_state, long second_state, long unused);

	/* Applies motion, then any received position and group target. */
	virtual void apply_fields_to_object(long object_index, long flags, long state_size, long state);

	/* Writes a device update and returns true if the bits that mark which fields are present
	   fit with reserved_bits left over. Check written_flags for the fields sent.
	   Each position is a separate 14-bit fraction. */
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream);
	virtual long collect_object_changes(long object_index, long requested_flags, long state_size, long state);
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_creation_update_mask();

	/* Returns false and leaves the motion block untouched. */
	virtual bool get_smoothing(long state_size, s_entity_data *source, long *block);
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);
	virtual void estimate_update_bits(long entity, long pending_update, long bits_address);
};

#endif
