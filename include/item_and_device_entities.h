#ifndef ITEM_AND_DEVICE_ENTITIES_H
#define ITEM_AND_DEVICE_ENTITIES_H

/* How items, projectiles, weapons and devices are kept the same on all machines of a network game: one
   definition class for each. The base class is in simulation_objects.h; the events sent beside these
   entities are in event_definitions.h. What the numbered methods do is explained in unit_player_and_surface_entities.h. */

#include "base_definitions.h"
#include "simulation_types.h"
#include "simulation_objects.h"
#include "event_definitions.h"

/* The fields a projectile adds to the common creation data. The player is an index without its salt, and the target is
   given by its simulation entity. */
struct s_projectile_creation_fields
{
	long firing_player_index;
	long target_entity_index;
	union
	{
		long target_node_index;
		short target_node_index_low;
	};
	byte is_tracer;
	byte has_speed_override;
	byte unknown0e[2];
};
CHECK_SIZE(s_projectile_creation_fields, 0x10);
CHECK_OFFSET(s_projectile_creation_fields, firing_player_index, 0);
CHECK_OFFSET(s_projectile_creation_fields, target_entity_index, 4);
CHECK_OFFSET(s_projectile_creation_fields, target_node_index, 8);
CHECK_OFFSET(s_projectile_creation_fields, target_node_index_low, 8);
CHECK_OFFSET(s_projectile_creation_fields, is_tracer, 0xc);
CHECK_OFFSET(s_projectile_creation_fields, has_speed_override, 0xd);

struct s_projectile_state
{
	long placement_index;
	long definition_index;
	byte map_item_index;
	long emblem_settings;
	s_projectile_creation_fields projectile;
};
CHECK_SIZE(s_projectile_state, 0x20);
CHECK_OFFSET(s_projectile_state, projectile, 0x10);

/* When an entity is removed, v30 returns true to keep its object. A true result from v33 asks the update
   writer to keep the decoded position inside the world even after creation. v34 reads the smoothed motion
   kept with the state and returns false if unavailable. v35 stores it. */

/* an item: the common state of an object, and whether it is at rest (vtable at 0x451f68). The other three
   types keep many of its methods. */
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
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);
	virtual bool v28(long object_index) { return true; }
	virtual bool v33() { return true; }
	virtual void v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual void v31(long object_index, long flags, long state_size, long state);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual const char *v1();
	virtual long v2();
	virtual long v3();
	virtual long v5();
	virtual void v9(long entity, long observers, long *bits);
	virtual void v26(long object_index, long data_size, s_entity_state *state);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);
	virtual void v11(long entity, long pending_update, long bits);
};

/* a projectile. Its creation data also has the player who fired it, its target with a node of the target,
   and whether it is a tracer and has its speed overridden. It is not created on a machine that does not know
   the target yet (v8). v30 raises its end action to at least 2 and still lets it be deleted
   (entries 23 to 58 of the original's table at 0x4521b4). */
class c_projectile_type : public c_item_type
{
public:
	virtual bool v28(long object_index) { return false; }
	virtual void v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream);
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual void v31(long object_index, long flags, long state_size, long state);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);
	virtual bool v8(long entity, long observers);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual long v0();
	virtual const char *v1();
	virtual long v3();
	virtual void v9(long entity, long observers, long *bits);
	virtual void v21(s_simulation_entity *entity);
	virtual void v26(long object_index, long data_size, s_entity_state *state);
	virtual bool v30(long object_index);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);
};

/* A weapon adds multiplayer flags, an objective slot, ammunition counts and battery use to the item state
   (entries 36 to 71 of the original's table at 0x4524d8). */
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
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool v13(long data_size, s_entity_info *info, s_bitstream *stream);
	virtual bool v16(long first_state, long second_state, long unused);
	virtual void v31(long object_index, long flags, long state_size, long state);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual const char *v1();
	virtual long v2();
	virtual long v5();
	virtual void v26(long object_index, long data_size, s_entity_state *state);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);
	virtual void v11(long entity, long pending_update, long bits);
};

/* a device: its position and the target of its position group, both 0 to 1, take the place of the item's
   rest flag. It keeps no smoothed motion (vtable at 0x452848). */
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
	virtual bool v33() { return false; }
	virtual void v35(long state_size, s_entity_data *state, long *block) {}
	virtual bool v19(long data_size, long info, long state_size, s_entity_data *state);
	virtual long v29(long data_size, s_entity_info *info, long *flags, long state_size, long state);
	virtual bool v16(long first_state, long second_state, long unused);
	virtual void v31(long object_index, long flags, long state_size, long state);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream);
	virtual long v27(long object_index, long requested_flags, long state_size, long state);
	virtual const char *v1();
	virtual long v2();
	virtual long v5();
	virtual bool v34(long state_size, s_entity_data *source, long *block);
	virtual void v10(s_creation_request *request, long observers, long size, char *buffer);
	virtual void v11(long entity, long pending_update, long bits);
};

#endif
