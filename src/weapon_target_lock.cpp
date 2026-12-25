// @flags /O2 /arch:SSE /Gr
/* Weapon locks, charged shot tracking and the lifetime of the device group pool. */

#include "weapons.h"
#include "base_definitions.h"
#include "x87_round.h"
#include "real_math_types.h"
#include "globals.h"
#include "data_array.h"
#include "weapon_target_lock.h"
#include "object_queries.h"
#include "object_kinds.h"
#include "unit_record.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "weapon_definition.h"

enum
{
	k_marker_allows_lock = 1,
	k_marker_tracks_with_shield = 2,
	k_marker_tracks_always = 0x10,
	k_biped_tracks_with_shield = 2,
	k_biped_tracks_always = 4,
	k_no_target_marker = 0xff,
	_trigger_behavior_press_and_hold = 2,
	_trigger_hold_charge = 1,
	k_device_group_capacity = 0x400
};

#define k_full_lock_strength 1.0f
#define TAG_DATA(index) (g_tag_instances[(index) & 0xffff].bytes)

CHECK_OFFSET(s_biped_definition, biped.lock_on_data.flags, 0x240);
CHECK_OFFSET(s_weapon_definition, trigger_count, 0x2c8);
CHECK_OFFSET(s_weapon_definition, triggers, 0x2cc);

struct s_weapon_target_reference
{
	long object_index;
	long entry_index; // Index in the model's target array.
};
CHECK_SIZE(s_weapon_target_reference, 8);

// The first trigger decides whether holding the button charges a shot.
struct s_charge_trigger_view
{
	byte unknown00[6];
	short behavior;
	byte unknown08[0x10];
	short hold_action;
};
CHECK_OFFSET(s_charge_trigger_view, hold_action, 0x18);
CHECK_SIZE(s_charge_trigger_view, 0x1a);

// Gets the object and target marker the unit aims at, if that marker allows a lock on.
// @retail 0x1061c0
bool unit_get_lock_on_target(long object_index, long *out_object_index, byte *out_marker_index)
{
	s_unit_state_tail *aim = &UNIT_RECORD_AT(object_index)->aim_target;
	bool result = false;

	*out_object_index = NONE;
	*out_marker_index = k_no_target_marker;
	if (aim->target_object_index != NONE && aim->primary_aim_strength >= k_full_lock_strength)
	{
		long target_index = aim->target_object_index;
		s_object_common_datum *target = (s_object_common_datum *)object_try_get_bounded(target_index, NONE);

		if (target && aim->target_marker_index != NONE)
		{
			long tag_index = target->definition_index;
			s_object_definition *definition = (s_object_definition *)TAG_DATA(tag_index);

			if (definition->model_tag_index != NONE)
			{
				s_model_tag_view *model = (s_model_tag_view *)TAG_DATA(definition->model_tag_index);

				if (aim->target_marker_index >= 0 && aim->target_marker_index < model->target_count &&
					(model->targets[aim->target_marker_index].lock_on_flags & k_marker_allows_lock))
				{
					*out_object_index = target_index;
					result = true;
					*out_marker_index = (byte)aim->target_marker_index;
				}
			}
		}
	}
	return result;
}

// Gets the target the weapon was given within the last second, if it still exists.
// @retail 0x106280
bool weapon_get_recent_target(long object_index, long *out_object_index, byte *out_marker_index)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(object_index);
	s_game_time_globals *time = g_game_time_globals;
	long now = time->game_time;
	bool result = false;
	long ticks_per_second = real_to_long((real)time->ticks_per_second);
	if (now - weapon->last_target_time < ticks_per_second)
	{
		long target_index = weapon->target_object_index;

		if (target_index != NONE && object_try_get_bounded(target_index, NONE))
		{
			*out_object_index = target_index;
			*out_marker_index = weapon->target_marker_byte;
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
	bool shielded = false;

	if (target->object_index != NONE)
	{
		s_object_common_datum *target_object = (s_object_common_datum *)object_try_get(target->object_index, NONE);

		if (target_object)
		{
			shielded = target_object->shield_vitality > 0.0f &&
				target_object->maximum_shield_vitality > 0.0f;

			s_object_definition *definition = (s_object_definition *)TAG_DATA(target_object->definition_index);
			long type_bit = 1;

			if ((type_bit << target_object->object_type) & k_object_biped_flag)
			{
				if (((((s_biped_definition *)definition)->biped.lock_on_data.flags & k_biped_tracks_with_shield) &&
					shielded) || (((s_biped_definition *)definition)->biped.lock_on_data.flags & k_biped_tracks_always))
					result = true;
			}
			if (definition->model_tag_index != NONE && target->entry_index != NONE)
			{
				s_model_tag_view *model = (s_model_tag_view *)TAG_DATA(definition->model_tag_index);

				if (target->entry_index < model->target_count)
				{
					s_model_target *marker = &model->targets[target->entry_index];

					if (((marker->lock_on_flags & k_marker_tracks_with_shield) && shielded) ||
						(marker->lock_on_flags & k_marker_tracks_always))
						result = true;
				}
			}
		}
	}
	return result;
}

// Test the first trigger's hold action and, unless asked to skip it, the current charge.
// @retail 0x106400
bool weapon_has_charged_shot(long object_index, bool ignore_charge_state)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(object_index);
	s_weapon_definition *definition = (s_weapon_definition *)TAG_DATA(weapon->definition_index);
	bool result = false;

	if (definition->trigger_count > 0)
	{
		s_charge_trigger_view *trigger = (s_charge_trigger_view *)definition->triggers;

		if (ignore_charge_state || weapon->primary_trigger_state == _trigger_charged)
		{
			if (trigger->behavior == _trigger_behavior_press_and_hold && trigger->hold_action == _trigger_hold_charge)
				result = true;
		}
	}
	return result;
}

// Device groups in devices.cpp keep both the current and the requested setting.
struct s_device_group_record
{
	short identifier;
	word flags;
	real value;
	real desired_value;
};
CHECK_SIZE(s_device_group_record, 0xc);

// @retail 0x106460
void device_groups_initialize()
{
	g_device_groups.groups = data_new("device groups", k_device_group_capacity,
		sizeof(s_device_group_record), 0, g_game_state_allocator);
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
			g_device_groups.groups = NULL;
		}
		g_device_groups.initialized = false;
	}
}
