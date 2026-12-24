// @flags /O2 /Ob1 /Gr
// Gives an order to a squad group.

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"

void ai_order_start_script(short order_index, long ai_index);

#pragma inline_depth(0)
// Gives an order of the scenario to a group, or none with NONE, and starts the order's script. is_own_order
// tells an order of the group itself from one that it takes from its parent. The start time is kept, and a
// change of orders that was waiting is dropped. The squads and groups below do not get the order here. The
// reference to is_own_order is there to match the original's code.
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
