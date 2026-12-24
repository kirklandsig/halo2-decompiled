// @flags /O2 /Gr
/* The behavior that carries out a command script (4), the aim of the path recovery (0x81), the lookup of a
   running behavior on the actor's stack, and the intersection of two sets of behavior types. Unlike the
   functions in actor_behavior.cpp, these are built without SSE. */

#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "slot_owner.h"
#include "slot_handler.h"
#include "actor_behavior.h"

/* The level of the actor's behavior stack that runs the given type, or NONE. Kept out of line to match the
   original's code. */
__declspec(noinline) short actor_behavior_find_level(long actor_index, short type);

// @retail 0x1a6fe0
short actor_behavior_find_level(long actor_index, short type)
{
	short result = NONE;
	s_slot_owner_entry *owner = (s_slot_owner_entry *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_slot_owner_entry));
	short current = owner->current;
	short level;

	for (level = 0; level <= current; level++)
	{
		if (owner->slots[level].type == type)
		{
			result = level;
			break;
		}
	}

	return result;
}

void __stdcall actor_behavior_command_script_stop(long actor_index, s_slot *slot);
short __stdcall actor_behavior_command_script_choose(long actor_index, short level, long active);
void command_script_suspend(long index, long actor_index);

short command_script_step_behavior(long actor_index, long unknown, long cs_index, short *result);

/* Goes on with the behavior that the script started one level down, as long as that one runs. After that the
   script takes its next step, which may give a new behavior; 2, the idle one, means that the script waits or
   has ended. The volatile read of result matches the original's code. */
// @retail 0x1b2e80
short __stdcall actor_behavior_command_script_choose(long actor_index, short level, long active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 2;
	s_command_script_behavior_state *state = level < 4 ? (s_command_script_behavior_state *)&actor->slots[level] : NULL;
	if (state->child_active)
	{
		s_slot *child = level + 1 < 4 ? &actor->slots[level + 1] : NULL;
		short type = child->type;
		if (type >= 0 && type < k_slot_type_count &&
			g_actor_behavior_handler_table[type]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
			(g_actor_behavior_handler_table[type]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
			(g_actor_behavior_allowed_types[type >> 5] & (1 << (type & 31))) && child->state == 0 &&
#if GAME_BUILD
			/* Some evaluators take the address of a slot to fill in here. The PC version passes the argument
			   whole, because as a bool it could be cut to one byte. */
			g_actor_behavior_handler_table[type]->evaluate_argument(actor_index, child, active) == g_actor_behavior_result_continue)
#else
			g_actor_behavior_handler_table[type]->evaluate(actor_index, child, *(bool *)&active) == g_actor_behavior_result_continue)
#endif
		{
			result = g_actor_behavior_result_continue;
		}
		else
			state->child_active = false;
	}
	if (!state->child_active)
	{
		short status = command_script_step_behavior(actor_index, active, actor->command_script_index, &result);
		if (status == 1 || status == 2)
		{
			state->finished = true;
			result = 2;
		}
		else if (*(short const volatile *)&result != 2)
			state->child_active = true;
	}
	if (result != 0 && *(long *)actor->perception_index != NONE)
	{
		actor->swarm_order_type = 7;
		actor->swarm_target_index = NONE;
		actor->swarm_target_type = 0;
	}
	return result;
}

/* Priority three while the actor has a command script. */
// @retail 0x1b2da0
short __stdcall actor_behavior_command_script_priority(long actor_index)
{
	short result = 0;

	if (actor_get(actor_index)->command_script_index != NONE)
		result = 3;
	return result;
}

// @retail 0x1b2de0
bool __stdcall actor_behavior_command_script_start(long actor_index, s_slot *slot)
{
	s_command_script_behavior_state *state = (s_command_script_behavior_state *)slot;

	state->child_active = false;
	state->finished = false;
	return true;
}

/* Suspends a script that has not finished. Inlining is off to match the original's code. */
#pragma inline_depth(0)
// @retail 0x1b2e00
void __stdcall actor_behavior_command_script_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	s_command_script_behavior_state *state = (s_command_script_behavior_state *)slot;

	if (!state->finished && actor->command_script_index != NONE)
		command_script_suspend(actor->command_script_index, actor_index);
}
#pragma inline_depth(255)

/* Ends the behavior when the actor no longer has a command script. */
// @retail 0x1b2e40
short __stdcall actor_behavior_command_script_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_command_script_behavior_state *state = (s_command_script_behavior_state *)slot;
	short result = g_actor_behavior_result_continue;

	if (actor_get(actor_index)->command_script_index == NONE)
	{
		state->finished = true;
		result = g_actor_behavior_result_none;
	}
	return result;
}

s_slot_handler_1 g_actor_behavior_command_script =
{
	{
		4, 1, NONE, -2, 0,
		actor_behavior_command_script_priority, actor_behavior_command_script_evaluate,
		actor_behavior_command_script_start, actor_behavior_command_script_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_choose)actor_behavior_command_script_choose, 0, 0
};

/* The control update of the path recovery (0x81, handler in actor_behavior_path_recovery.cpp): the actor aims
   at its target and may fire while the target is in sight (prop state 1 or 2). */
// @retail 0x1c22c0
void __stdcall actor_behavior_81_update48(long actor_index, long unused)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *prop = prop_node_get(actor->prop_index);

		if (prop->state >= 1 && prop->state <= 2)
		{
			actor->aiming_mode = 4;
			actor->aiming_direction_type = 2;
			actor->wants_to_fire = 1;
		}
	}
}

/* Keeps the bits that are set in both a and b. bit_count is rounded up to whole dwords. */
// @retail 0x1c2330
void bit_vector_intersect(dword *result, dword *a, dword *b, long bit_count)
{
	long count = (bit_count + 31) >> 5;
	long i;

	for (i = 0; i < count; i++)
	{
		result[i] = a[i] & b[i];
	}
}
