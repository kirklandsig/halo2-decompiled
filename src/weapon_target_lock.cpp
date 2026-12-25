// @flags /O2 /arch:SSE /Gr
/* The targets of weapons: what a unit may lock on to, the target a weapon was given, and whether a charged
   shot may home on a target. The file also creates and frees the pool of the device groups. */

#include "weapons.h"
#include "base_definitions.h"
#include "x87_round.h"
#include "real_math_types.h"
#include "globals.h"
#include "data_array.h"
#include <string.h>
#include "weapon_target_lock.h"
#include "object_queries.h"

struct s_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

/* A target marker of a model. Bit 0 of flags allows a lock on; bit 1 lets a charged shot home on the marker
   while the target's shield is up, and bit 4 at any time. */
struct s_entry
{
	byte unknown00[0x14];
	dword flags;
	byte unknown18[4];
};

struct s_entry_tag_data
{
	byte unknown00[0x68];
	long count;
	s_entry *entries;
};

/* An object's definition. entry_tag_index is its model. For a biped, bit 1 of flags lets a charged shot home
   on it while its shield is up, and bit 2 at any time. For a weapon, entries are its triggers. */
struct s_parent_tag_data
{
	byte unknown00[0x38];
	long entry_tag_index;
	byte unknown3c[0x240 - 0x3c];
	dword flags;
	byte unknown244[0x2c8 - 0x244];
	long count;
	byte *entries;
};

/* what a unit aims at: the object and the target marker on its model; value must reach 1 for a lock on */
struct s_slot
{
	long object_index;
	long entry_index;
	byte unknown08[0x14];
	real value;
};

struct s_object
{
	long tag_index;
	byte unknown04[0xa6];
	byte type;
	byte unknownab[0xe8 - 0xab];
	real maximum_shield_vitality;
	byte unknownec[4];
	real shield_vitality;
	byte unknownf4[0x177 - 0xf4];
	byte target_marker_index;
	byte unknown178[0x194 - 0x178];
	long target_object_index;
	byte unknown198[0x1c8 - 0x198];
	s_slot slot;
	byte unknown1e8[0x20c - 0x1e8];
	byte primary_trigger_state;
	byte unknown20d[0x24c - 0x20d];
	long time;
};

struct s_weapon_target_reference
{
	long object_index;
	long entry_index;
};

/* a trigger in a weapon's definition */
struct s_entry_view
{
	byte unknown00[6];
	short behavior;
	byte unknown08[0x10];
	short hold_action;
};

#define OBJECT(index) (((s_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define TAG_DATA(index) (g_tag_instances[(index) & 0xffff].bytes)

// Gets the object and target marker the unit aims at, if that marker allows a lock on.
// @retail 0x1061c0
bool unit_get_lock_on_target(long object_index, long *out_index, byte *out_entry)
{
	s_slot *slot = &((s_object *)OBJECT(object_index))->slot;
	bool result = false;

	*out_index = NONE;
	*out_entry = 0xff;
	if (slot->object_index != NONE && slot->value >= 1.0f)
	{
		long slot_object_index = slot->object_index;
		s_object *slot_object = object_try_get_bounded(slot_object_index, NONE);

		if (slot_object && slot->entry_index != NONE)
		{
			long tag_index = slot_object->tag_index;
			s_parent_tag_data *parent = (s_parent_tag_data *)TAG_DATA(tag_index);

			if (parent->entry_tag_index != NONE)
			{
				s_entry_tag_data *tag = (s_entry_tag_data *)TAG_DATA(parent->entry_tag_index);

				if (slot->entry_index >= 0 && slot->entry_index < tag->count && (tag->entries[slot->entry_index].flags & 1))
				{
					*out_index = slot_object_index;
					result = true;
					*out_entry = (byte)slot->entry_index;
				}
			}
		}
	}
	return result;
}

// Gets the target the weapon was given within the last second, if it still exists.
// @retail 0x106280
bool weapon_get_recent_target(long object_index, long *out_index, byte *out_entry)
{
	s_object *weapon = (s_object *)OBJECT(object_index);
	s_game_time_globals *time = g_game_time_globals;
	long now = time->game_time;
	bool result = false;
	long ticks = real_to_long((real)time->ticks_per_second);
	if (now - weapon->time < ticks)
	{
		long other = weapon->target_object_index;

		if (other != NONE && object_try_get_bounded(other, NONE))
		{
			*out_index = other;
			*out_entry = weapon->target_marker_index;
			result = true;
		}
	}
	return result;
}

// Tells whether a charged shot may home on the target, from the flags of the target and of its marker.
// @retail 0x106320
bool weapon_charged_shot_can_track(s_weapon_target_reference *target)
{
	bool result = false;
	bool positive = false;

	if (target->object_index != NONE)
	{
		s_object *unit = object_try_get(target->object_index, NONE);

		if (unit)
		{
			positive = unit->shield_vitality > 0.0f && unit->maximum_shield_vitality > 0.0f;

			s_parent_tag_data *parent = (s_parent_tag_data *)TAG_DATA(unit->tag_index);
			long one = 1;

			if ((one << unit->type) & 1)
			{
				if ((parent->flags & 2) && positive || (parent->flags & 4))
					result = true;
			}
			if (parent->entry_tag_index != NONE && target->entry_index != NONE)
			{
				s_entry_tag_data *tag = (s_entry_tag_data *)TAG_DATA(parent->entry_tag_index);

				if (target->entry_index < tag->count)
				{
					s_entry *entry = &tag->entries[target->entry_index];

					if ((entry->flags & 2) && positive || (entry->flags & 0x10))
						result = true;
				}
			}
		}
	}
	return result;
}

// Tells whether the first trigger charges when it is held and is charged now. With flag set it need not be
// charged now.
// @retail 0x106400
bool weapon_has_charged_shot(long object_index, bool flag)
{
	s_object *weapon = (s_object *)OBJECT(object_index);
	s_parent_tag_data *parent = (s_parent_tag_data *)TAG_DATA(weapon->tag_index);
	bool result = false;

	if (parent->count > 0)
	{
		s_entry_view *entries = (s_entry_view *)parent->entries;

		if (flag || weapon->primary_trigger_state == _trigger_charged)
		{
			if (entries->behavior == 2 && entries->hold_action == 1)
				result = true;
		}
	}
	return result;
}

// Creates the pool of the device groups, which has room for 1024.
// @retail 0x106460
void device_groups_initialize()
{
	g_device_groups.groups = data_new("device groups", 0x400, 12, 0, g_game_state_allocator);
	g_device_groups.initialized = false;
}

// @retail 0x106490
void device_groups_dispose()
{
	if (g_device_groups.initialized)
	{
		if (g_device_groups.groups)
		{
			data_dispose(g_device_groups.groups);
			g_device_groups.groups = 0;
		}
		g_device_groups.initialized = false;
	}
}
