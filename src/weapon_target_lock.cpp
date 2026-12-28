// @flags /O2 /arch:SSE /Gr
/* These functions find the targets a unit can lock on to and the last target a weapon was given.
   They also test whether holding the first trigger charges the weapon and whether a charged shot
   can home on a target. A marker is a point on the target model that the weapon can aim at. */

#include "weapons.h"
#include "base_definitions.h"
#include "x87_round.h"
#include "real_math_types.h"
#include "globals.h"
#include "tag_links.h"
#include "weapon_target_lock.h"
#include "object_queries.h"
#include "object_kinds.h"
#include "unit_record.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "weapon_definition.h"

enum
{
	k_biped_tracks_with_shield = 2,
	k_biped_tracks_always = 4,
	k_no_target_marker = 0xff
};

#define k_full_lock_strength 1.0f
#define TAG_DATA(index) (g_tag_instances[(index) & k_tag_index_mask].bytes)

CHECK_OFFSET(s_biped_definition, biped.lock_on_data.flags, 0x240);
CHECK_OFFSET(s_weapon_definition, trigger_count, 0x2c8);
CHECK_OFFSET(s_weapon_definition, triggers, 0x2cc);

// Returns true and writes the object and marker if the unit can lock on to them.
// The aim assist score for the weapon in the primary hand must reach full strength.
// The model target marker must also allow locking on.
// Failure clears both indices.
// @retail 0x1061c0
bool unit_get_lock_on_target(long unit_index, long *out_object_index, byte *out_marker_index)
{
	s_unit_aim_target *aim = &UNIT_RECORD_AT(unit_index)->aim_target;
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
					(model->targets[aim->target_marker_index].lock_on_flags & k_model_target_allows_lock_flag))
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

// Returns true and writes the stored object and marker if the object still exists and the target
// is less than a second old. Failure leaves the outputs untouched.
// @retail 0x106280
bool weapon_get_recent_target(long weapon_index, long *out_object_index, byte *out_marker_index)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(weapon_index);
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

// Tells whether a charged shot can home on the target. A biped or any object's model target marker
// can allow homing unconditionally or only while shields remain.
// @retail 0x106320
bool weapon_charged_shot_can_track(s_weapon_target_reference *target)
{
	bool result = false;
	bool shielded = false;

	if (target->target_object_index != NONE)
	{
		s_object_common_datum *target_object = (s_object_common_datum *)object_try_get(target->target_object_index, NONE);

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
			if (definition->model_tag_index != NONE && target->target_marker_index != NONE)
			{
				s_model_tag_view *model = (s_model_tag_view *)TAG_DATA(definition->model_tag_index);

				if (target->target_marker_index < model->target_count)
				{
					s_model_target *marker = &model->targets[target->target_marker_index];

					if (((marker->lock_on_flags & k_model_target_tracks_with_shield_flag) && shielded) ||
						(marker->lock_on_flags & k_model_target_tracks_always_flag))
						result = true;
				}
			}
		}
	}
	return result;
}

// Returns true if the first trigger uses press-and-hold behavior, charges on a hold
// and is fully charged now. With ignore_charge_state set, it need not be charged.
// The separate _trigger_behavior_charge behavior never qualifies.
// @retail 0x106400
bool weapon_charges_on_hold(long weapon_index, bool ignore_charge_state)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(weapon_index);
	s_weapon_definition *definition = (s_weapon_definition *)TAG_DATA(weapon->definition_index);
	bool result = false;

	if (definition->trigger_count > 0)
	{
		s_weapon_trigger_definition *trigger = definition->triggers;

		if (ignore_charge_state || weapon->primary_trigger_state == _trigger_charged)
		{
			if (trigger->behavior == _trigger_behavior_press_and_hold && trigger->hold_action == _trigger_action_charge)
				result = true;
		}
	}
	return result;
}
