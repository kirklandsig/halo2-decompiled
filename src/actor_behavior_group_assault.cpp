// @flags /O2 /Gr
/* The group assault (behavior 0x78), which actors with a target run while the assault that all actors share
   is on. They attack in melee, evade or take cover, and otherwise hold their position. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "props.h"
#include "actor_behavior_group_assault.h"
#include "ai.h"
#include "actor_props.h"

/* The part used here of the state of the shared assault. Phase 1 means that the assault is on;
   ai_assault_update switches the phases after casualties and timeouts. */
struct s_ai_assault_state_view
{
	short phase;
	byte unknown2[0xe];
	bool was_target_seen;
};

short g_actor_assault_and_release_done = -1;
short g_actor_assault_and_release_continue = -2;

short __stdcall actor_behavior_group_assault_priority(long actor_index);
short __stdcall actor_behavior_group_assault_evaluate(long actor_index, s_slot *slot, bool active);
short __stdcall actor_behavior_group_assault_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);

s_slot_child g_actor_behavior_group_assault_children_table[4] =
{
	{0x32, 1, -1, {0}, 0.f, 0, 0},
	{0x2e, 1, -1, {0}, 0.f, 0, 0},
	{0x2b, 1, -1, {0}, 0.f, 0, 0},
	{5, 0, -1, {0}, 0.f, 0, 0},
};

s_slot_handler_1 g_actor_behavior_group_assault =
{
	{
		0x78, 1, 0x7ff, -2, 0,
		actor_behavior_group_assault_priority, actor_behavior_group_assault_evaluate, slot_start_true, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_group_assault_choose, 4, g_actor_behavior_group_assault_children_table
};

// Returns priority three while the shared assault is on and the actor has a target.
// @retail 0x257070
short __stdcall actor_behavior_group_assault_priority(long actor_index)
{
	short result = 0;

	if (((s_ai_assault_state_view *)g_ai_assault_state)->phase == 1 && actor_get(actor_index)->prop_ref_index != NONE)
	{
		result = 3;
	}
	return result;
}

// Goes on while the shared assault is on and the actor has a target.
// @retail 0x2570b0
short __stdcall actor_behavior_group_assault_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_assault_and_release_done;

	if (((s_ai_assault_state_view *)g_ai_assault_state)->phase == 1 && actor_get(actor_index)->prop_ref_index != NONE)
	{
		result = g_actor_assault_and_release_continue;
	}
	return result;
}

// Chooses the best child behavior, and notes in the shared state when the target is seen.
// @retail 0x2570f0
short __stdcall actor_behavior_group_assault_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);

	if (actor->prop_ref_index != NONE)
	{
		s_prop_datum *prop = prop_ref_get(actor->prop_ref_index);
		if (prop->state >= 1 && prop->state <= 2)
		{
			((s_ai_assault_state_view *)g_ai_assault_state)->was_target_seen = true;
		}
	}
	return result;
}
