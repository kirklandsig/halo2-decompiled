// @flags /O2 /arch:SSE /Gr
/* The retreat group (type 0x38), whose child behaviors take an actor away from its threat. Also the trigger
   of type 0x28, with which an actor that searches for its target gets an ally to support it. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "ai_dialogue_requests.h"
#include "actor_behavior_retreat_group.h"
#include "actor_behavior_cover_triggers.h"
#include "actor_behavior_deploy_weapon.h"
#include "actor_behavior_command_script.h"
#include "actor_behavior.h"
#include "object_script_values.h"
#include "props.h"

enum
{
	k_support_priority = 3,
	_dialogue_support_tracking = 0x92,
	_insertion_after = 3
};

#define k_support_radius 4.0f

bool __stdcall actor_behavior_retreat_group_start(long actor_index, s_slot *slot);

// Restores the actor's threat from the slot when it was cleared, and ends the retreat when both are gone.
// @retail 0x1b56b0
short __stdcall actor_behavior_retreat_group_evaluate(long actor_index, s_slot *slot, bool active)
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
	short type;

	if (state->has_retreat_request)
	{
		actor->threat_prop_ref_index = state->threat_prop_ref_index;
		type = state->callout_type;
	}
	else
	{
		actor->threat_prop_ref_index = actor->prop_ref_index;
		state->threat_prop_ref_index = actor->prop_ref_index;
		type = _dialogue_retreat_default;
	}
	if (type == NONE)
		type = _dialogue_retreat_default;
	if (actor->threat_prop_ref_index != NONE)
		ai_dialogue_request_actor_line(type, actor_index, NULL, prop_node_get(actor->threat_prop_ref_index)->object_index, NONE);
	return true;
}

// Clears the threat reference when the actor stops retreating.
// @retail 0x1b5790
void __stdcall actor_behavior_retreat_group_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->threat_prop_ref_index = NONE;
}

// Keeps the actor in the retreat activity during the retreat and chooses the child with the highest priority.
// @retail 0x1b57c0
short __stdcall actor_behavior_retreat_group_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	actor_get(actor_index)->activity_mode = _activity_retreat;
	return actor_behavior_choose_prioritized(actor_index, level, candidate_slot);
}

/* The iterator follows the actor list of a clump in g_clumps. */
struct s_actor_support_iterator
{
	long index;
	long next_index;
};

static inline s_actor_view *actor_support_next_clump_member(s_actor_support_iterator *iterator)
{
	s_actor_view *member = NULL;

	if (iterator->next_index != NONE)
	{
		member = actor_get(iterator->next_index);
		iterator->index = iterator->next_index;
		iterator->next_index = member->next_index;
	}
	return member;
}

// Ask the nearest clump member searching for the same prop to help for one second.
// Stop as soon as anyone in range is already giving support.
// @retail 0x1b57f0
short __stdcall actor_behavior_request_support_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE && actor->clump_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->search_mode == _search_inactive)
		{
			real best_weight = 0.0f;
			long best_index = NONE;
			s_actor_support_iterator iterator;
			s_actor_view *other;

			iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
			while ((other = actor_support_next_clump_member(&iterator)) != NULL)
			{
				long other_index = iterator.index;

				if (other != actor && other->prop_ref_index != NONE)
				{
					s_prop_node_view *other_node = prop_node_get(other->prop_ref_index);

					if (other_node->prop_index == node->prop_index &&
						(actor_behavior_find_level(other_index, _behavior_target_search) != NONE || actor_behavior_find_level(other_index, _behavior_joint_search) != NONE))
					{
						s_prop_view_fields *other_view = prop_node_view(other_node);

						if (other_view && other_view->search_mode == _search_inactive)
						{
							real distance = distance3d(&actor->position, &other->position);

							if (distance < k_support_radius)
							{
								if (actor_behavior_find_level(other_index, _behavior_support_ally) != NONE)
									goto done;

								real weight = 1.0f / (distance + 1.0f);

								if (weight > best_weight)
								{
									best_weight = weight;
									best_index = other_index;
								}
							}
						}
					}
				}
			}
			if (best_index != NONE)
			{
				s_actor_view *best = actor_get(best_index);

				best->support_ally_index = actor_index;
				best->support_behavior_type = _behavior_track_target;
				best->support_dialogue_type = _dialogue_support_tracking;
				actor_behavior_queue_request(best_index, _behavior_support_ally, g_game_time_globals->ticks_per_second,
					k_support_priority, _behavior_target_search, _behavior_inspect, _insertion_after);
			}
		}
	}
done:
	return g_actor_behavior_result_none;
}

/* The group can try a grenade throw, retreat, rally if retreat is blocked, or wait. */
s_slot_child g_actor_behavior_retreat_group_child_table[] =
{
	{_behavior_retreat_grenade, k_reconsider_child_flag, _group_start_timer, {0}, -1.0f, 0, 0},
	{_behavior_retreat, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_retreat_rally, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_retreat_wait, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_retreat_group_mask = k_retreat_wait_states;

s_slot_handler_1 g_actor_behavior_retreat_group =
{
	{
		_behavior_retreat_group, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_priority_zero, actor_behavior_retreat_group_evaluate, actor_behavior_retreat_group_start, actor_behavior_retreat_group_stop, _behavior_top, {0},
		0, actor_behavior_clear_matching_slot_index, 0, 0, 0, 0, 0
	},
	actor_behavior_retreat_group_choose, (long)NUMBEROF(g_actor_behavior_retreat_group_child_table), g_actor_behavior_retreat_group_child_table
};
static c_slot_mask_initializer actor_retreat_group_initialize_mask(g_actor_behavior_retreat_group.head.mask, g_actor_behavior_retreat_group_mask);

s_slot_handler_0 g_actor_behavior_request_support =
{
	_behavior_request_support, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_request_support_trigger
};
