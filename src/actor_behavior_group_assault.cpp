// @flags /O2 /Gr
// The group assault lets actors with a target attack in melee, evade, take cover or hold position
// while the shared assault is active. ai_assault_update in ai_assault.cpp starts and ends that assault.

#include "actor_behavior_group_assault.h"
#include "actor_behavior.h"
#include "ai.h"
#include "ai_assault.h"
#include "props.h"

// What the group assault returns to end and to continue. The names also mention a release because the behavior that
// releases a creature (actor_behavior_release_creature_spawn.cpp) returns the same two variables.
short g_actor_assault_and_release_done = NONE;
short g_actor_assault_and_release_continue = k_actor_result_continue;

short __stdcall actor_behavior_group_assault_priority(long actor_index);
short __stdcall actor_behavior_group_assault_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);
short __stdcall actor_behavior_group_assault_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);

// The first two children are triggers. _behavior_cover_melee selects _behavior_melee.
// _behavior_evade_trigger requests the dodge itself.
s_slot_child g_actor_behavior_group_assault_children_table[] =
{
	{_behavior_cover_melee, k_child_can_interrupt_flag, NONE, {0}, 0.f, 0, 0},
	{_behavior_evade_trigger, k_child_can_interrupt_flag, NONE, {0}, 0.f, 0, 0},
	{_behavior_take_cover, k_child_can_interrupt_flag, NONE, {0}, 0.f, 0, 0},
	{_behavior_hold_position, 0, NONE, {0}, 0.f, 0, 0},
};

s_slot_group_handler g_actor_behavior_group_assault =
{
	{
		_behavior_group_assault, _slot_group, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
		actor_behavior_group_assault_priority, actor_behavior_group_assault_evaluate, slot_start_true, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_group_assault_choose, (long)NUMBEROF(g_actor_behavior_group_assault_children_table),
	g_actor_behavior_group_assault_children_table
};

// Gives the group assault high priority while the shared assault is active and the actor has a target.
// @retail 0x257070
short __stdcall actor_behavior_group_assault_priority(long actor_index)
{
	short result = k_actor_priority_none;

	if (((s_ai_assault_state *)g_ai_assault_state)->phase == _assault_active &&
		actor_get(actor_index)->current_target_prop_ref_index != NONE)
	{
		result = k_actor_priority_high;
	}
	return result;
}

// Continues the group assault while the shared assault is active and the actor has a target.
// @retail 0x2570b0
short __stdcall actor_behavior_group_assault_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_assault_and_release_done;

	if (((s_ai_assault_state *)g_ai_assault_state)->phase == _assault_active &&
		actor_get(actor_index)->current_target_prop_ref_index != NONE)
	{
		result = g_actor_assault_and_release_continue;
	}
	return result;
}

// Chooses a child behavior by priority and records target sightings for the shared assault timer.
// A target just lost still counts as a sighting.
// @retail 0x2570f0
short __stdcall actor_behavior_group_assault_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_ref *prop = prop_ref_get(actor->current_target_prop_ref_index);
		if (prop->state >= _prop_perceived && prop->state <= _prop_just_lost)
		{
			((s_ai_assault_state *)g_ai_assault_state)->was_target_seen = true;
		}
	}
	return result;
}
