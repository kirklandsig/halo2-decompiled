// @flags /O2 /Ob1 /Gr
// Changes the order of one squad group. squad_group_propagate_orders in squad_management.cpp passes a
// change on to the groups and squads below.

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "squad_group_transitions.h"
#include "ai_triggers_and_scenes.h"

#pragma inline_depth(0)
// Replace this group's order and cancel any delayed change. Even a repeated order starts
// a new thread for its script if it has one. The caller handles inheritance by descendants.
// @retail 0x202e30
void squad_group_set_orders(short order_index, long group_index, byte is_own_order)
{
	// is_own_order is read from the stack through a pointer to match the original's code.
	byte const *own_order_reference = &is_own_order;
	group_index &= k_record_pool_index_mask;
	// The lookup is written out. The pragma above would turn squad_group_get into a call.
	s_squad_group_datum *group = (s_squad_group_datum *)(g_squad_groups->data + group_index * sizeof(s_squad_group_datum));
	group->has_own_order = *own_order_reference;
	group->order_index = order_index;
	group->order_start_time = g_game_time_globals->game_time;
	group->pending_order_index = NONE;
	group->order_delay_ticks = NONE;
	if (order_index != NONE)
		ai_order_start_script(order_index, group_index | k_squad_group_reference_flag);
}
#pragma inline_depth(255)
