// @flags /O2 /arch:SSE /Gr
/* The retreat group holds on to the threat that an actor withdraws from. Its own priority is zero,
   but a trigger can select it at high priority (see actor_behavior_retreat_triggers.cpp).
   The group can plan a grenade throw while choosing whether to retreat, rally or wait.
   Its handler, g_actor_behavior_retreat_group, stands at the end and names the callbacks above it. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "actor_behavior_retreat_group.h"
#include "actor_behavior_cover_triggers.h"
#include "actor_behavior_deploy_weapon.h"
#include "actor_behavior.h"

// Decides whether the retreat goes on. If the actor has lost its reference to the threat, the copy in the
// behavior's slot restores it. The retreat ends when both are gone.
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

// A trigger can set has_retreat_request and supply the threat and dialogue line in the slot.
// Without that request, the actor retreats from its current target.
// With a threat, the actor asks to speak the requested line or the usual one for a retreat. Always returns true.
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
		actor->threat_prop_ref_index = actor->current_target_prop_ref_index;
		state->threat_prop_ref_index = actor->current_target_prop_ref_index;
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

s_slot_group_handler g_actor_behavior_retreat_group =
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
