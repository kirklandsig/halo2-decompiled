#include "base_definitions.h"
#include "globals.h"
#include "squads.h"

// @flags /O2 /Ob1 /Gr

void ai_order_start_script(short arg_0, long arg_1);

#pragma inline_depth(0)
// Records group orders, their source and start time, clears pending changes and runs the order script if set.
// @retail 0x202e30
void squad_group_set_orders(short arg_0, long arg_1, byte arg_2)
{
    byte const *local_0 = &arg_2;
    arg_1 &= 0xffff;
    byte *local_1 = g_squad_groups->data + arg_1 * 0x38;
    local_1[0x16] = *local_0;
    *(short *)(local_1 + 0x14) = arg_0;
    *(long *)(local_1 + 0x18) = g_game_time_globals->game_time;
    *(short *)(local_1 + 0x1c) = NONE;
    *(short *)(local_1 + 0x1e) = NONE;
    if (arg_0 != NONE)
        ai_order_start_script(arg_0, arg_1 | 0x40000000);
}
#pragma inline_depth(255)
