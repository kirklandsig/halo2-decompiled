// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include <string.h>

void __stdcall squad_group_initialize_orders(long arg_0, dword *arg_1);
void __stdcall squad_set_orders(long arg_0, short arg_1, long arg_2);
bool squad_can_activate(long arg_0);
void squad_update_statistics(long arg_0);
void squad_update_activation(void);
void clump_regroup_all(void);

// Sets initial or inherited orders if needed, assigns the BSP and refreshes statistics, activation and clumps.
// @retail 0x2011f0
void squad_initialize_orders_and_activity(long arg_0)
{
    byte *local_2 = g_squads->data + (arg_0 & 0xffff) * 0x98;
    byte *local_1 = *(byte **)((byte *)g_scenario + 0x164) + (arg_0 & 0xffff) * 0x74;
    if (!(*(word *)(local_2 + 2) & 4))
    {
        byte *local_4 = NULL;
        dword local_3[4];
        memset(local_3, 0, sizeof(local_3));
        *(word *)(local_2 + 2) |= 4;
        word local_5 = *(word *)(local_1 + 0x26);
        if (local_5 != (word)NONE)
        {
            local_4 = g_squad_groups->data + local_5 * 0x38;
            if (!local_4[0x23])
                squad_group_initialize_orders((short)local_5, local_3);
        }
        short local_6 = *(short *)(local_1 + 0x42);
        if (local_6 >= 0 && local_6 < *(long *)((byte *)g_scenario + 0x240))
            squad_set_orders(arg_0, local_6, true);
        else if (*(short *)(local_2 + 0x2a) == NONE && local_4 && local_4[0x23])
        {
            short local_7 = *(short *)(local_4 + 0x14);
            if (local_7 != NONE)
                squad_set_orders(arg_0, local_7, false);
        }
    }
    if (g_loaded_level_section && squad_can_activate(arg_0))
        *(short *)(g_squads->data + (arg_0 & 0xffff) * 0x98 + 0x7e) = g_scenario_loaded_structure;
    else
        *(short *)(g_squads->data + (arg_0 & 0xffff) * 0x98 + 0x7e) = NONE;
    squad_update_statistics(arg_0);
    squad_update_activation();
    clump_regroup_all();
}
