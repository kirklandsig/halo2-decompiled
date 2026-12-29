/* Checks the behavior that an order in a level's script names before the game uses it. Only the PC version does. The
   console takes the number unchecked and can crash with one that it has no behavior for. */

#ifndef SCRIPT_ORDER_CHECKS_H
#define SCRIPT_ORDER_CHECKS_H

#include "port_differences.h"

#if GAME_BUILD

#include "actor_behavior.h"
#include "slot_handler.h"

/* Returns true if an order may name this behavior: a group or an action that the game has, or NONE for no behavior. The
   other kind, a trigger, cannot be started. Its record (s_slot_trigger_handler) has no start callback. */
inline bool behavior_can_be_ordered(short type)
{
	if (type == NONE)
		return true;
	return type >= 0 && type < k_slot_type_count && g_actor_behavior_handler_table[type] &&
		g_actor_behavior_handler_table[type]->kind != _slot_trigger;
}

#endif

#endif
