// @flags /O2 /Gr
/* Runs command scripts, directs fire during path recovery and finds a running behavior on the actor's
   stack. A command script gives an actor one order at a time (command_scripts.h). Start at
   actor_behavior_command_script_choose, which runs the script and selects a child when an order calls for one.
   These functions are built without SSE, unlike the functions in actor_behavior.cpp. */

#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "actor_behavior_slots.h"
#include "slot_handler.h"
#include "actor_behavior.h"
#include "command_scripts.h"
#include "props.h"
#include "swarm.h"
#include "port_differences.h"

enum
{
	_swarm_target_type_none = 0
};

/* Returns the first level of the actor's behavior stack that matches the given type, starting at the root,
   or NONE if there is no match. Kept out of line to match the original's code. */
__declspec(noinline) short actor_behavior_find_level(long actor_index, short type);

// @retail 0x1a6fe0
short actor_behavior_find_level(long actor_index, short type)
{
	short result = NONE;
	s_behavior_actor_view *owner = (s_behavior_actor_view *)(g_actors->data +
		(actor_index & k_record_pool_index_mask) * sizeof(s_behavior_actor_view));
	short current = owner->deepest_slot_index;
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

/* Returns continue for an eligible running child that asks to continue, or the behavior the script
   chooses next. The script makes that choice even if the child proposes a replacement.
   A finished script or one without a thread selects the at-rest behavior.
   candidate_slot_address points to the candidate slot. An order that supplies parameters for a new
   behavior writes them there.
   The volatile read of result matches the original's code. */
// @retail 0x1b2e80
short __stdcall actor_behavior_command_script_choose(long actor_index, short level, long candidate_slot_address)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = _behavior_at_rest;
	s_command_script_behavior_state *state = level < k_actor_behavior_depth ?
		(s_command_script_behavior_state *)&actor->slots[level] : NULL;

	if (state->child_active)
	{
		s_slot *child = level + 1 < k_actor_behavior_depth ? &actor->slots[level + 1] : NULL;
		short type = child->type;
		if (type >= 0 && type < k_slot_type_count &&
			g_actor_behavior_handler_table[type]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
			(g_actor_behavior_handler_table[type]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
			(g_actor_behavior_allowed_types[type >> k_behavior_type_word_shift] &
				(1 << (type & k_behavior_type_bit_mask))) && child->state == _slot_running &&
			/* Ask the child whether to continue. Some evaluators also write parameters for a replacement.
			   The PC version passes the full candidate slot address. The original passes just the first
			   byte of the address as a bool. */
			g_actor_behavior_handler_table[type]->PORT_OR_CONSOLE(evaluate_argument, evaluate)(actor_index, child,
				PORT_OR_CONSOLE(candidate_slot_address, *(bool *)&candidate_slot_address)) == g_actor_behavior_result_continue)
		{
			result = g_actor_behavior_result_continue;
		}
		else
			state->child_active = false;
	}
	if (!state->child_active)
	{
		short status = command_script_step_behavior(actor_index, candidate_slot_address, actor->active_command_script_index, &result);
		if (status == _script_step_finished || status == _script_step_no_thread)
		{
			state->finished = true;
			result = _behavior_at_rest;
		}
		else if (*(short const volatile *)&result != _behavior_at_rest)
			state->child_active = true;
	}
	if (result != _behavior_empty && actor->swarm_index != NONE)
	{
		actor->swarm_order_type = _swarm_order_command_script;
		actor->swarm_target_index = NONE;
		actor->swarm_target_type = _swarm_target_type_none;
	}
	return result;
}

// Returns high priority for an active command script and zero otherwise.
// @retail 0x1b2da0
short __stdcall actor_behavior_command_script_priority(long actor_index)
{
	short result = k_actor_priority_none;

	if (actor_get(actor_index)->active_command_script_index != NONE)
		result = k_actor_priority_high;
	return result;
}

// Prepares the command script behavior to choose its first child and always returns true.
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
	s_actor_view *actor = (s_actor_view *)(g_actors->data +
		(actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	s_command_script_behavior_state *state = (s_command_script_behavior_state *)slot;

	if (!state->finished && actor->active_command_script_index != NONE)
		command_script_suspend(actor->active_command_script_index, actor_index);
}
#pragma inline_depth(255)

/* Returns continue while the actor has an active command script, or NONE to end the behavior.
   Losing the script marks it finished so the stop callback skips suspension. */
// @retail 0x1b2e40
short __stdcall actor_behavior_command_script_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_command_script_behavior_state *state = (s_command_script_behavior_state *)slot;
	short result = g_actor_behavior_result_continue;

	if (actor_get(actor_index)->active_command_script_index == NONE)
	{
		state->finished = true;
		result = g_actor_behavior_result_none;
	}
	return result;
}

s_slot_group_handler g_actor_behavior_command_script =
{
	{
		_behavior_command_script, _slot_group, NONE, k_initial_decision_stamp, 0,
		actor_behavior_command_script_priority, actor_behavior_command_script_evaluate,
		actor_behavior_command_script_start, actor_behavior_command_script_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_choose)actor_behavior_command_script_choose, 0, 0
};

/* Requests aim and fire at a perceived or just lost target during path recovery.
   Leaves the controls alone otherwise. */
// @retail 0x1c22c0
void __stdcall actor_behavior_path_recovery_update_controls(long actor_index, s_slot *unused)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *prop = prop_node_get(actor->current_target_prop_ref_index);

		if (prop->state >= _prop_perceived && prop->state <= _prop_just_lost)
		{
			actor->aiming_mode = _actor_aim_to_fire;
			actor->aiming_direction_type = _actor_direction_target;
			actor->wants_to_fire = true;
		}
	}
}
