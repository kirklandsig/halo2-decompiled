// @flags /O2 /Gr
// The immediate finish behavior ends as soon as it is evaluated and gives the actor no orders of its own.
// A command script requests it while its follow order is active (command_scripts.cpp).
// The rally group shares its evaluator.
#include "actor_behavior.h"
#include "actor_behavior_immediate_finish.h"

// Always reports that the current behavior has finished. The rally group uses it as well.
// @retail 0x1b2d90
short __stdcall actor_behavior_evaluate_finish(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	return g_actor_behavior_result_none;
}

s_slot_action_handler g_actor_behavior_immediate_finish =
{
	{
		_behavior_immediate_finish, _slot_action, NONE, k_initial_decision_stamp, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_finish, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, 0
};
