// @flags /O2 /Ob1 /Gr
// Gives an order to a squad group.

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "squad_group_transitions.h"
#include "ai_triggers_and_scenes.h"

#pragma inline_depth(0)
// Sets this group's order without passing it to descendants. is_own_order distinguishes a direct order
// from an inherited one. Records the start time, cancels any pending change and starts the script unless
// NONE clears the order. The reference to is_own_order matches the original's code.
// @retail 0x202e30
void squad_group_set_orders(short order_index, long group_index, byte is_own_order)
{
    byte const *own_order_reference = &is_own_order;
    group_index &= 0xffff;
    byte *group = g_squad_groups->data + group_index * 0x38;
    group[0x16] = *own_order_reference;
    *(short *)(group + 0x14) = order_index;
    *(long *)(group + 0x18) = g_game_time_globals->game_time;
    *(short *)(group + 0x1c) = NONE;
    *(short *)(group + 0x1e) = NONE;
    if (order_index != NONE)
        ai_order_start_script(order_index, group_index | 0x40000000);
}
#pragma inline_depth(255)
