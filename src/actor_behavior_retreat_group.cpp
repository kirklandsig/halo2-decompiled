// @flags /O2 /arch:SSE /Gr
// Retreat from a threat, or enlist a searching ally to provide covering fire.

#include "base_definitions.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "ai_dialogue_requests.h"
#include "actor_behavior_retreat_group.h"
#include "actor_behavior_cover_triggers.h"
#include "actor_behavior_deploy_weapon.h"
#include "actor_behavior_command_script.h"
#include "actor_behavior.h"
#include "props.h"

enum
{
	_dialogue_support_tracking = 0x92,
	_insertion_after = 3
};

#define k_support_radius 4.0f

// Restores the actor's threat from the slot when it was cleared, and ends the retreat when both are gone.
// @retail 0x1b56b0
short __stdcall actor_behavior_retreat_group_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->threat_prop_ref_index == NONE)
	{
		s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

		if (state->threat_prop_ref_index != NONE)
			actor->threat_prop_ref_index = state->threat_prop_ref_index;
		else
			result = g_actor_behavior_result_none;
	}
	return result;
}

// Uses the threat from the request, or the current target if there is no request. With a threat,
// the actor requests the specified callout or the usual retreat line.
// @retail 0x1b5700
bool __stdcall actor_behavior_retreat_group_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_retreat_group_slot *state = (s_retreat_group_slot *)slot;
	short callout_type;

	if (state->has_retreat_request)
	{
		actor->threat_prop_ref_index = state->threat_prop_ref_index;
		callout_type = state->callout_type;
	}
	else
	{
		actor->threat_prop_ref_index = actor->prop_ref_index;
		state->threat_prop_ref_index = actor->prop_ref_index;
		callout_type = _dialogue_retreat_default;
	}
	if (callout_type == NONE)
		callout_type = _dialogue_retreat_default;
	if (actor->threat_prop_ref_index != NONE)
		ai_dialogue_request_actor_line(callout_type, actor_index, NULL,
			prop_node_get(actor->threat_prop_ref_index)->object_index, NONE);
	return true;
}

// Clears the threat reference when the actor stops retreating.
// @retail 0x1b5790
void __stdcall actor_behavior_retreat_group_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->threat_prop_ref_index = NONE;
}

// Keeps the actor in the retreat stance and chooses a child behavior by priority.
// @retail 0x1b57c0
short __stdcall actor_behavior_retreat_group_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	actor_get(actor_index)->activity_mode = _activity_retreat;
	return actor_behavior_choose_prioritized(actor_index, level, candidate_slot);
}

// Ask the nearest clump member within four units searching the same prop's last known position
// for covering fire. Skip the request if one of those searchers already gives support.
// @retail 0x1b57f0
short __stdcall actor_behavior_request_support_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE && actor->clump_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->search_mode == _search_last_known_position)
		{
			real best_weight = 0.0f;
			long nearest_ally_index = NONE;
			s_clump_member_iterator iterator;
			s_actor_view *ally;

			// Only allies following the same last sighting can help.
			iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
			while ((ally = clump_next_member(&iterator)) != NULL)
			{
				long ally_index = iterator.index;

				if (ally != actor && ally->prop_ref_index != NONE)
				{
					s_prop_node_view *ally_node = prop_node_get(ally->prop_ref_index);

					if (ally_node->prop_index == node->prop_index &&
						(actor_behavior_find_level(ally_index, _behavior_target_search) != NONE ||
						 actor_behavior_find_level(ally_index, _behavior_joint_search) != NONE))
					{
						s_prop_view_fields *ally_view = prop_node_view(ally_node);

						if (ally_view && ally_view->search_mode == _search_last_known_position)
						{
							real distance = distance3d(&actor->position, &ally->position);

							if (distance < k_support_radius)
							{
								// One nearby ally giving cover is enough.
								if (actor_behavior_find_level(ally_index, _behavior_support_ally) != NONE)
									goto done;

								real weight = 1.0f / (distance + 1.0f);

								if (weight > best_weight)
								{
									best_weight = weight;
									nearest_ally_index = ally_index;
								}
							}
						}
					}
				}
			}

			// Offer ally support for one second after inspection in target search, even for a joint searcher.
			if (nearest_ally_index != NONE)
			{
				s_actor_view *supporter = actor_get(nearest_ally_index);

				supporter->support_ally_index = actor_index;
				supporter->support_behavior_type = _behavior_track_target;
				supporter->support_dialogue_type = _dialogue_support_tracking;
				// Even joint searchers get the request after inspection in target search.
				actor_behavior_queue_request(nearest_ally_index, _behavior_support_ally,
					g_game_time_globals->ticks_per_second, k_actor_priority_high,
					_behavior_target_search, _behavior_inspect, _insertion_after);
			}
		}
	}
done:
	return g_actor_behavior_result_none;
}

/* The group can try a grenade throw, retreat, rally if retreat is blocked, or wait. */
s_slot_child g_actor_behavior_retreat_group_child_table[] =
{
	{_behavior_retreat_grenade, k_child_can_interrupt_flag, _group_start_timer, {0}, k_group_start_unused_delay, 0, 0},
	{_behavior_retreat, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_retreat_rally, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_retreat_wait, 0, NONE, {0}, 0.0f, 0, 0},
};

/* The actor states in which the behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for
   an actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_retreat_group_mask = k_alert_states_2_to_9;

s_slot_handler_1 g_actor_behavior_retreat_group =
{
	{
		_behavior_retreat_group, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_priority_zero, actor_behavior_retreat_group_evaluate, actor_behavior_retreat_group_start,
		actor_behavior_retreat_group_stop, _behavior_top, {0},
		0, actor_behavior_clear_matching_slot_index, 0, 0, 0, 0, 0
	},
	actor_behavior_retreat_group_choose, (long)NUMBEROF(g_actor_behavior_retreat_group_child_table),
	g_actor_behavior_retreat_group_child_table
};
static c_slot_mask_initializer actor_retreat_group_initialize_mask(
	g_actor_behavior_retreat_group.head.mask, g_actor_behavior_retreat_group_mask);

s_slot_handler_0 g_actor_behavior_request_support =
{
	_behavior_request_support, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
	actor_behavior_request_support_trigger
};
