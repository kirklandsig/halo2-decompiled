// @flags /O2 /arch:SSE /Gr
// Hold position gives an actor a firing position as its post and sends it there. It looks for another
// when the squad no longer offers this one or the actor has strayed. Start at actor_behavior_hold_position_move.
// Standby is the group for alert states 0 and 1. Its default choices in g_actor_behavior_standby_child_table
// are a patrol, a squad area, hold position or rest. The actor's class can add other choices.
// A failed ranged attack can also request hold position,
// just for the move to a new position.

#include "actor_behavior.h"
#include "actor_movement.h"
#include "actor_threat_assessment.h"
#include "props.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "actor_behavior_hold_position.h"
#include "actor_path_movement.h"
#include "ai.h"

enum
{
	k_standby_child_count = 5,
	k_standby_states = 0x1c03 /* Alert states 0 and 1 on foot or in any seat. */
};

#define k_hold_position_radius_scale 2.0f

bool __stdcall actor_behavior_hold_position_move(long actor_index, s_slot *slot);

// Save the current firing position, reset movement and always return true.
// The actor takes its post after this reset.
// @retail 0x1b1eb0
bool __stdcall actor_behavior_hold_position_start(long actor_index, s_slot *slot)
{
	s_hold_position_slot *waiting = (s_hold_position_slot *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (!waiting->hold.has_custom_settings)
		waiting->hold.position_mode = _hold_position_default_mode;
	waiting->hold.reference = actor->claimed_firing_position;
	actor->uses_search_areas = false;
	actor_reset_state(actor_index);
	return true;
}

// Ends when the actor arrives, if the behavior was set to end there.
// @retail 0x1b1f30
short __stdcall actor_behavior_hold_position_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	s_hold_position_slot *waiting = (s_hold_position_slot *)slot;
	short result = g_actor_behavior_result_continue;

	if (waiting->hold.ends_on_arrival && actor_get(actor_index)->route_status == k_route_arrived)
		result = g_actor_behavior_result_none;
	return result;
}

// Chooses whether to request fire or lower the weapon while holding position.
// Above baseline alertness, the actor requests fire at a perceived or just-lost target.
// A recent threat or a failed search can keep it aiming at the same target
// with its weapon lowered.
// @retail 0x1b21f0
void __stdcall actor_behavior_hold_position_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->alert_state > k_alert_baseline && actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

		if (node->state >= _prop_perceived && node->state <= _prop_just_lost)
		{
			actor->aiming_direction_type = _actor_direction_target;
			actor->wants_to_fire = true;
			actor->aiming_mode = _actor_aim_while_moving;
			return;
		}

		s_prop_view_fields *view = prop_node_view(node);

		if (view)
		{
			if (view->threat_level >= _threat_recently_seen)
			{
				actor->aiming_mode = _actor_aim_requested;
				actor->aiming_direction_type = _actor_direction_target;
			}
			else if (view->is_search_complete && view->has_search_failed)
			{
				actor->aiming_mode = _actor_aim_requested;
				actor->aiming_direction_type = _actor_direction_target;
			}
		}
		actor->allows_idle_animation = true;
		actor->wants_weapon_lowered = true;
		return;
	}
	actor->allows_idle_animation = true;
	actor->wants_weapon_lowered = true;
}

// Clears the saved firing position when the actor releases its claims. A release of dynamic positions
// alone leaves a saved scenario position intact.
// @retail 0x1b22e0
void __stdcall actor_behavior_hold_position_forget(long actor_index, s_slot *slot, bool dynamic_only)
{
	s_hold_position_slot *waiting = (s_hold_position_slot *)slot;

	if (!dynamic_only || (waiting->hold.reference.block_or_type & k_dynamic_firing_position_flag))
		waiting->hold.reference = g_firing_position_none;
}

// Always return NONE so standby can consider its other children.
// @retail 0x1b2300
short __stdcall actor_behavior_never_trigger(long actor_index, s_slot *slot)
{
	return g_actor_behavior_result_none;
}

// Set the actor's activity mode to intermediate when standby starts and always return true.
// @retail 0x1b2310
bool __stdcall actor_behavior_standby_start(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->activity_mode = _activity_intermediate;
	return true;
}

s_slot_action_handler g_actor_behavior_hold_position =
{
	{
		_behavior_hold_position, _slot_action, NONE, k_initial_decision_stamp, 0,
		actor_behavior_priority_minimum, actor_behavior_hold_position_evaluate, actor_behavior_hold_position_start, 0, NONE, {0},
		0, 0, 0, 0, actor_behavior_hold_position_forget, 0, 0
	},
	actor_behavior_hold_position_move, 0, actor_behavior_hold_position_control
};

s_slot_trigger_handler g_actor_behavior_never_trigger =
{
	_behavior_never_trigger, _slot_trigger, NONE, k_initial_decision_stamp, 0, actor_behavior_never_trigger
};

s_slot_child g_actor_behavior_standby_child_table[k_standby_child_count] =
{
	{_behavior_never_trigger, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_patrol_route, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_squad_area, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_hold_position, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_at_rest, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
};

// The handler gets this mask at startup, as in the original.
long g_actor_behavior_standby_mask = k_standby_states;

s_slot_group_handler g_actor_behavior_standby =
{
	{
		_behavior_standby, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_continue, actor_behavior_standby_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_choose_prioritized, k_standby_child_count, g_actor_behavior_standby_child_table
};
static c_slot_mask_initializer actor_standby_initialize_mask(g_actor_behavior_standby.head.mask, g_actor_behavior_standby_mask);

// Updates the actor's post and always returns true, even if the move fails.
// Reconsider the post when it is no longer allowed or the actor has strayed.
// If the search finds no reusable path, try the saved position before accepting its result.
// @retail 0x1b1f70
bool __stdcall actor_behavior_hold_position_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	// Keep the movement callback based at the payload, as in the original.
	s_hold_position_state *state = (s_hold_position_state *)slot->local_variables;

	// Swarms and passengers skip the position search.
	if (actor->is_swarm)
	{
		state->position_mode = _hold_position_swarm_mode;
		return true;
	}
	if (!actor->is_passenger)
	{
		// Check whether the squad still offers the current post. Once the search for a threat
		// is over, skip default areas if the active order list has preferred areas.
		bool restrict_default_areas = actor->threat_level <= _threat_search_complete;
		if (!state->needs_new_position_flag && state->position_mode == _hold_position_default_mode)
		{
			if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
				state->needs_new_position_flag = !squad_has_firing_position(actor_index,
					actor->claimed_firing_position, restrict_default_areas);
			else
				state->needs_new_position_flag = true;
		}

		// A forward flyer without a path always needs another position.
		if (actor->steering_mode == _actor_steer_forward_flight && !actor_is_following_path(actor_index))
			state->needs_new_position_flag = true;
		else if (!state->needs_new_position_flag && !actor_is_following_path(actor_index) &&
			state->position_mode == _hold_position_default_mode &&
			!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
		{
			s_firing_position_definition_view *target = firing_position_resolve_reference(actor->claimed_firing_position);
			// The original compares squared distance with twice the unsquared arrival radius.
			if (target && path_point_world_distance_squared(&target->point, &actor->position) >
				k_hold_position_radius_scale * actor_get_arrival_radius(actor_index))
				state->needs_new_position_flag = true;
		}

		// A position earns a bonus if all its usage flags fit the mask.
		// Keep combat's mask. Otherwise use 0x02 when alert and 0xff when quiet.
		if (actor->can_update_path && (state->needs_new_position_flag || !actor->has_reached_firing_position))
		{
			long displaced_actor_index = NONE;
			if (!state->has_custom_settings)
				state->preferred_position_flags = actor->alert_state >= k_alert_hazard ?
					k_hold_position_alert_flags : k_hold_position_quiet_flags;
			s_firing_position_request request;
			memset(&request, 0, sizeof(request));
			request.type = _firing_position_search_squad_area;
			request.allows_random_fallback = true;
			request.preferred_flags = state->preferred_position_flags;
			request.uses_flag_bonus = true;
			request.restricts_default_areas = restrict_default_areas;
			request.allows_perches = true;
			byte *scratch = ai_scratch_buffer_get();
			bool has_valid_search_path = false;
			// The union gives the reference four-byte alignment to match the original's code.
			union
			{
				s_reference reference;
				dword bits;
			} selected;

			// Keep the saved position only if it is permitted and outside the recent history.
			if (state->needs_new_position_flag)
			{
				selected.reference = actor_find_firing_position(actor_index, &request, NULL,
					&displaced_actor_index, scratch, &has_valid_search_path);
				if (!has_valid_search_path)
				{
					if (!REFERENCE_EQUAL(state->reference, g_firing_position_none) &&
						squad_has_firing_position(actor_index, state->reference, restrict_default_areas) &&
						!firing_position_is_in_history(actor_index, state->reference))
						// As in the original, the search can displace an actor even when we use the saved position.
						selected.reference = state->reference;
					else
						state->reference = selected.reference;
				}
			}
			else
				selected.reference = actor->claimed_firing_position;

			// Forget the saved position if the move to it fails and path_exclusion_mask is at its last value.
			// The mask selects the links that a new route avoids. Failed routes advance it.
			if (!REFERENCE_EQUAL(actor_adopt_firing_position(actor_index, selected.reference, displaced_actor_index,
				scratch, has_valid_search_path, true), g_firing_position_none))
			{
				state->needs_new_position_flag = false;
			}
			else if (actor->path_exclusion_mask >= k_last_path_exclusion_mask &&
				REFERENCE_EQUAL(selected.reference, state->reference))
				state->reference = g_firing_position_none;
			ai_scratch_buffer_release(scratch);
		}
	}
	return true;
}
