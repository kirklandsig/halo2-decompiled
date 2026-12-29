// @flags /O2 /arch:SSE /Gr
// The Juggernaut taunts with a melee flurry after taking enough damage (0x79).
// The Sentinel chooses a weapon for its target between bursts (0x7b).

#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "actor_behavior.h"
#include "props.h"
#include "object_markers.h"
#include "actor_behavior_taunt.h"
#include "character_tag_accessors.h"
#include "unit_animation_layers.h"
#include "unit_requests.h"
#include "actor_threat_assessment.h"
#include "actor_behavior_command_script.h"
#include "actor_targeting.h"
#include "unit_animation_control.h"

enum
{
	_weapon_slot_first = 0,
	_weapon_slot_second = 1,
	_weapon_slot_third = 2,
	k_no_weapon_slot = 0xff,
	_marker_first_weapon_slot = 0xb000683,
	_marker_third_weapon_slot = 0xf000684,
	_marker_second_weapon_slot = 0xe000685,
	k_blast_enemy_threshold = 3
};

#define k_first_slot_range_scale 1.5f
#define k_blast_enemy_radius 2.5f
#define k_blast_friendly_radius 3.f
#define k_default_taunt_threshold 0.35f
#define k_default_taunt_seconds 5.f

struct s_taunt_slot
{
	s_slot_header header;
	short remaining_ticks;
	byte unknown0e[sizeof(s_slot) - 0xe];
};

// Nonpositive damage thresholds or durations select the defaults.
struct s_character_taunt_settings
{
	byte unknown0[4];
	real threshold;
	real duration_seconds;
};

CHECK_SIZE(s_taunt_slot, sizeof(s_slot));
CHECK_OFFSET(s_character_taunt_settings, duration_seconds, 8);

short g_actor_behavior_taunt_done = NONE;
short g_actor_behavior_taunt_continue = k_actor_result_continue;

short __stdcall actor_behavior_taunt_priority(long actor_index);
short __stdcall actor_behavior_taunt_evaluate(long actor_index, s_slot *slot, bool candidate_slot);
bool __stdcall actor_behavior_taunt_start(long actor_index, s_slot *slot);

// The mask NONE is -1, so every bit is set and the taunt can run in any alert and movement state.
s_slot_action_handler g_actor_behavior_taunt =
{
	{
		_behavior_taunt, _slot_action, NONE, k_initial_decision_stamp, 0,
		actor_behavior_taunt_priority, actor_behavior_taunt_evaluate, actor_behavior_taunt_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, slot_proc_nothing
};

short g_actor_behavior_choose_weapon_done = NONE;
short __stdcall actor_behavior_choose_weapon_trigger(long actor_index, s_slot *slot);
s_slot_trigger_handler g_actor_behavior_choose_weapon =
{
	_behavior_choose_weapon, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
	actor_behavior_choose_weapon_trigger
};

// Chooses which of three weapon slots the unit uses against its target.
// Slot one is for a strong target below slot two's minimum horizontal range. If already selected,
// it stays eligible below 1.5 times that range. Without slot three, slot one also serves any target
// whose full distance is below slot two's minimum range. Without slot two, neither test limits distance.
// Otherwise slot two is for a strong target or suppressive fire from its minimum horizontal range on.
// It also replaces an unavailable slot three.
// Otherwise the unit chooses slot three if available, unless a cluster of enemies clear of allies calls for slot two.
// If no slot qualifies, the choice stays unchanged.
// A target is strong if it rides in a vehicle or its character has high base strength.
// Leaves the choice alone during a burst. Returns NONE even when it selects a weapon.
// @retail 0x257320
short __stdcall actor_behavior_choose_weapon_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->current_target_prop_ref_index != NONE && actor->firing_state != _actor_firing_burst)
	{
		s_unit_record *unit = (s_unit_record *)object_get(actor->unit_index);
		s_prop_ref *target = prop_ref_get(actor->current_target_prop_ref_index);
		s_actor_object_observation *target_state = prop_observation_get_from_ref(target);
		s_character_weapon_settings *first_settings = NULL;
		s_character_weapon_settings *third_settings = NULL;
		s_character_weapon_settings *second_settings = NULL;
		short current_slot = unit->primary_weapon_slot;
		bool is_strong_target = target_state->vehicle_index != NONE || prop_has_strong_actor(actor->current_target_prop_ref_index);
		point3f const *target_position = &target_state->position;
		real x_offset = target_position->x - actor->position.x;
		real y_offset = target_position->y - actor->position.y;
		real horizontal_distance = (real)sqrt(y_offset * y_offset + x_offset * x_offset);

		// The second and third markers both look up the weapon in the second slot, as in the original.
		// Separate unit lookups reload the slots between calls to match the original's code.
		s_object_marker marker;
		long weapon_index = ((s_unit_record *)object_get(actor->unit_index))->weapon_object_indices[_weapon_slot_first];
		if (weapon_index != NONE && object_find_markers(actor->unit_index, _marker_first_weapon_slot, &marker, 1, false) > 0)
			first_settings = (s_character_weapon_settings *)actor_get_character_weapon_settings(actor_index,
				object_get(weapon_index)->tag_index);
		long weapon_for_third_marker =
			((s_unit_record *)object_get(actor->unit_index))->weapon_object_indices[_weapon_slot_second];
		if (weapon_for_third_marker != NONE && object_find_markers(actor->unit_index, _marker_third_weapon_slot,
			&marker, 1, false) > 0)
			third_settings = (s_character_weapon_settings *)actor_get_character_weapon_settings(actor_index,
				object_get(weapon_for_third_marker)->tag_index);
		weapon_index = ((s_unit_record *)object_get(actor->unit_index))->weapon_object_indices[_weapon_slot_second];
		if (weapon_index != NONE && object_find_markers(actor->unit_index, _marker_second_weapon_slot, &marker, 1, false) > 0)
			second_settings = (s_character_weapon_settings *)actor_get_character_weapon_settings(actor_index,
				object_get(weapon_index)->tag_index);

		// Against a strong target, keep slot one out to 1.5 times slot two's minimum horizontal range.
		// The fallback when slot three is unavailable uses the full distance to the target.
		long chosen_slot;
		if (first_settings && ((is_strong_target && (!second_settings || second_settings->minimum_range > horizontal_distance ||
			(current_slot == _weapon_slot_first &&
				second_settings->minimum_range * k_first_slot_range_scale > horizontal_distance))) ||
			(!third_settings && (!second_settings || second_settings->minimum_range > target->distance))))
		{
			chosen_slot = _weapon_slot_first;
		}
		else if (second_settings && (horizontal_distance >= second_settings->minimum_range &&
			(actor_behavior_find_level(actor_index, _behavior_suppressive_fire) != NONE || is_strong_target) ||
				!third_settings))
		{
			chosen_slot = _weapon_slot_second;
		}
		else if (third_settings)
		{
			chosen_slot = _weapon_slot_third;
			if (second_settings)
			{
				short enemy_count = 0;
				// Switch to the second slot for a cluster of enemies clear of allies.
				if (actor_is_blast_area_safe(actor_index, target_position, k_blast_enemy_radius, k_blast_friendly_radius,
					&enemy_count) && enemy_count > k_blast_enemy_threshold)
					chosen_slot = _weapon_slot_second;
			}
		}
		else
		{
			goto done;
		}

		// The unit gets the chosen slot for its primary hand and no request for the other hand.
		unit->desired_primary_slot = (char)chosen_slot;
		unit->desired_secondary_slot = k_no_weapon_slot;
	}
done:
	return g_actor_behavior_choose_weapon_done;
}

// Gives taunting priority 3 if the unit is grounded, free to act and has taunt settings,
// and the damage since its last taunt exceeds the threshold. Otherwise returns zero.
// The default damage threshold is 0.35.
// @retail 0x257160
short __stdcall actor_behavior_taunt_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unit_index;

	if (!unit_animation_blocks_new_action(unit_index) && !actor->is_airborne)
	{
		s_character_taunt_settings *character =
			(s_character_taunt_settings *)character_taunt_settings_get(actor->character_index);

		if (character)
		{
			real threshold = k_default_taunt_threshold;
			if (character->threshold > 0.f)
			{
				threshold = character->threshold;
			}

			if (actor->damage_since_taunt > threshold)
			{
				result = k_actor_priority_high;
			}
		}
	}
	return result;
}

// Starts the taunt and always returns true. With taunt settings, it clears the accumulated damage
// and sets the timer to the specified duration or five seconds if the duration is not positive.
// Without settings it leaves both values alone.
// @retail 0x2571e0
bool __stdcall actor_behavior_taunt_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_taunt_slot *state = (s_taunt_slot *)slot;
	s_character_taunt_settings *character = (s_character_taunt_settings *)character_taunt_settings_get(actor->character_index);

	if (character)
	{
		actor->damage_since_taunt = 0.f;
		if (character->duration_seconds > 0.f)
		{
			state->remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * character->duration_seconds);
			return true;
		}

		state->remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_default_taunt_seconds);
	}
	return true;
}

// Repeats the melee flurry until time runs out and lets the last flurry finish.
// The timer advances only when the unit reports its current animation.
// @retail 0x257290
short __stdcall actor_behavior_taunt_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	short result = g_actor_behavior_taunt_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_taunt_slot *state = (s_taunt_slot *)slot;
	long mode_name;
	long action_name;

	if (unit_animation_get_current_names(actor->unit_index, &mode_name, &action_name))
	{
		if (state->remaining_ticks > 0)
		{
			state->remaining_ticks--;
		}

		if (action_name != _animation_melee_flurry)
		{
			if (state->remaining_ticks <= 0)
			{
				return g_actor_behavior_taunt_done;
			}
			unit_request_by_type(actor->unit_index, _unit_request_melee_flurry);
		}
	}
	return result;
}
