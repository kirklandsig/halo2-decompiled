// @flags /O2 /Gr
/* A behavior that finishes as soon as it is evaluated (3). */

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_behavior_immediate_finish.h"

// Always reports that the current behavior has finished. The rally group uses it as well.
// @retail 0x1b2d90
short __stdcall actor_behavior_evaluate_finish(long actor_index, s_slot *slot, bool active)
{
	return g_actor_behavior_result_none;
}

s_slot_handler_2 g_actor_behavior_immediate_finish =
{
	{
		3, 2, NONE, -2, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_finish, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, 0
};
