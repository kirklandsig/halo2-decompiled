/* Network games send creation data and later changes for items, projectiles, weapons and devices.
   Each type tells the simulation which fields to send and how to apply them on the receiving machine. */

#ifndef ITEM_AND_DEVICE_ENTITIES_H
#define ITEM_AND_DEVICE_ENTITIES_H

#include "base_definitions.h"
#include "simulation_types.h"
#include "simulation_objects.h"
#include "event_definitions.h"

/* The simulation includes these fields only when creating a projectile. */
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

/* Items, weapons and devices send just the common fields of s_entity_info.
   A projectile follows these with its own fields in subtype_data. */
struct s_simple_state
{
	long placement_index; /* Scenario placement, or NONE to create from the received fields. */
	long definition_index;
	byte map_item_index; /* Scenario equipment index, or 0xff for none. The stream carries the index plus one. */
	long emblem_settings;
};
CHECK_SIZE(s_simple_state, 0x10);
CHECK_OFFSET(s_simple_state, emblem_settings, 0xc);

/* Later projectile updates use the same state as an item. */
struct s_projectile_state
{
	s_simple_state common;
	s_projectile_creation_fields projectile;
};
CHECK_SIZE(s_projectile_state, 0x20);
CHECK_OFFSET(s_projectile_state, projectile, 0x10);

/* The simulation sends an item's motion and rest state separately. The same method numbers apply to
   all four types. Sizes are in bytes. State, stream and flag outputs passed as longs hold addresses.
   v0 and v1 give the type and name. v2 and v3 give state and creation sizes. v4 counts update fields
   and v5 selects those sent at creation. */
class c_item_type : public c_object_type_definition
{
public:
	virtual long v0()
	{
		return _simulation_entity_item;
	}
	virtual long v4()
	{
		return k_object_update_field_count + k_item_extra_field_count;
	}

	/* Reads the common creation fields. Returns false for invalid data or a stream overrun. */
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);

	/* A joining machine must receive the item before synchronization can finish. */
	virtual bool v28(long object_index) { return true; }

	/* Even after creation, try nearby positions if rounding would move the object outside the world. */
	virtual bool v33() { return true; }

	/* Writes the common creation fields to the stream. */
	virtual void v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream);

	/* Builds the initial state from creation data. A new item starts in motion. */
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);

	/* Creates the object and returns its index or NONE. Consumed updates are cleared from flags. */
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Applies a received rest change before the common motion update. */
	virtual void v31(long object_index, long flags, long state_size, long state);

	/* Writes requested fields that fit, leaving reserved_bits free. Reports the fields sent in written_flags. */
	virtual bool v14(long is_creation, long requested_flags, long written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);

	/* Reads an update into state and records its fields in read_flags. Fails on an invalid or incomplete
	   update. */
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);

	/* Copies requested changes from the object into state and returns the changed field mask. */
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual const char *v1();
	virtual long v2();
	virtual long v3();
	virtual long v5();

	/* Estimates 101 bits for creation even when the writer omits the placement or emblem. */
	virtual void v9(long entity, long observers, long *bits);

	/* Fills creation data from the live object. */
	virtual void v26(long object_index, long data_size, s_entity_state *state);

	/* Describes creation relevance for these observers in a buffer of size bytes. */
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);

	/* Writes the smallest pending update cost through bits. */
	virtual void v11(long entity, long pending_update, long bits);
};

/* A projectile uses item motion and rest updates, with its firing player and target sent at creation. */
class c_projectile_type : public c_item_type
{
public:
	/* A joining machine can finish synchronization without receiving the projectile. */
	virtual bool v28(long object_index) { return false; }

	/* Writes the optional firing player and target. Only a target can have a guidance marker.
	   The tracer and speed override flags always follow. */
	virtual void v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream);

	/* Without a scenario placement, a known firing player supplies the owner, unit and team.
	   Sets the target only if its entity has a local object. */
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Projectiles apply motion before rest. */
	virtual void v31(long object_index, long flags, long state_size, long state);
	virtual bool v14(long is_creation, long requested_flags, long written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);

	/* Waits to send a targeted projectile until the peer knows the target entity. */
	virtual bool v8(long entity, long observers);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual long v0();
	virtual const char *v1();
	virtual long v3();

	/* Counts the optional player, target and node only when present. */
	virtual void v9(long entity, long observers, long *bits);

	/* Updates the object's identifier and advances the salt of any target identifier. */
	virtual void v21(s_simulation_entity *entity);
	virtual void v26(long object_index, long data_size, s_entity_state *state);

	/* Requests at least the delete action and returns false so the caller can delete the projectile. */
	virtual bool v30(long object_index);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);

	/* Checks the firing player range and stream bounds when reading the creation fields. */
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);
};

/* Objective weapons also send four multiplayer flags and a slot from 0 to 8, or NONE if unregistered.
   When ammunition is requested, v27 reports an empty weapon even if its counts and battery use are unchanged. */
class c_weapon_type : public c_item_type
{
public:
	virtual long v0()
	{
		return _simulation_entity_weapon;
	}
	virtual long v4()
	{
		return k_object_update_field_count + k_item_extra_field_count + k_weapon_extra_field_count;
	}

	/* Builds the initial item state with objective slot NONE. */
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);

	/* Checks motion and battery use to network precision and clears the compared values in both states. */
	virtual bool v16(long first_state, long second_state, long unused);

	/* Updates objective registration. Applies both round counts only if the first magazine can hold them. */
	virtual void v31(long object_index, long flags, long state_size, long state);

	/* Sends the two round counts and battery use together. */
	virtual bool v14(long is_creation, long requested_flags, long written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual const char *v1();
	virtual long v2();
	virtual long v5();
	virtual void v26(long object_index, long data_size, s_entity_state *state);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);
	virtual void v11(long entity, long pending_update, long bits);
};

/* A device sends its position and group target independently as fractions from 0 to 1. It keeps no smoothed motion. */
class c_device_type : public c_item_type
{
public:
	virtual long v0()
	{
		return _simulation_entity_device;
	}
	virtual long v4()
	{
		return k_object_update_field_count + k_device_extra_field_count;
	}

	/* Only at creation does the writer try to correct rounding that moves a device outside the world. */
	virtual bool v33() { return false; }

	/* Discards smoothed motion. */
	virtual void v35(long state_size, s_entity_data *state, long *block) {}

	/* Builds the common state with both position values at zero. */
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);

	/* Applies position fields at creation and clears their flags to avoid applying them twice. */
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);

	/* Checks motion and both positions to network precision and clears the compared values in both states. */
	virtual bool v16(long first_state, long second_state, long unused);

	/* Applies motion, then any received position and group target. */
	virtual void v31(long object_index, long flags, long state_size, long state);

	/* Sends each position as a separate 14-bit fraction. */
	virtual bool v14(long is_creation, long requested_flags, long written_flags,
		long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual const char *v1();
	virtual long v2();
	virtual long v5();

	/* Returns false and leaves the motion block untouched. */
	virtual bool v34(long state_size, s_entity_data *source, long *block);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);
	virtual void v11(long entity, long pending_update, long bits);
};

#endif
