// @flags /O2 /arch:SSE /Gr
// Gets a squad ready after its actors are created: its first orders and the structure bsp it is active in.

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include <string.h>

void __stdcall squad_group_initialize_orders(long group_index, dword *handled_groups);
void __stdcall squad_set_orders(long squad_index, short order_index, long is_own_order);
bool squad_can_activate(long squad_index);
void squad_update_statistics(long squad_index);
void squad_update_activation(void);
void clump_regroup_all(void);

// Gives the squad its first orders, once only (flag 4): those of its scenario definition, or else those of
// its group, whose own first orders are set before that. Then binds the squad to the loaded structure bsp if
// a member can be active there, and updates its statistics, the activation of all squads and the clumps.
// @retail 0x2011f0
void squad_initialize_orders_and_activity(long squad_index)
{
    byte *squad = g_squads->data + (squad_index & 0xffff) * 0x98;
    byte *definition = *(byte **)((byte *)g_scenario + 0x164) + (squad_index & 0xffff) * 0x74;
    if (!(*(word *)(squad + 2) & 4))
    {
        byte *group = NULL;
        dword handled_groups[4];
        memset(handled_groups, 0, sizeof(handled_groups));
        *(word *)(squad + 2) |= 4;
        word group_index = *(word *)(definition + 0x26);
        if (group_index != (word)NONE)
        {
            group = g_squad_groups->data + group_index * 0x38;
            if (!group[0x23])
                squad_group_initialize_orders((short)group_index, handled_groups);
        }
        short order_index = *(short *)(definition + 0x42);
        if (order_index >= 0 && order_index < *(long *)((byte *)g_scenario + 0x240))
            squad_set_orders(squad_index, order_index, true);
        else if (*(short *)(squad + 0x2a) == NONE && group && group[0x23])
        {
            short group_order_index = *(short *)(group + 0x14);
            if (group_order_index != NONE)
                squad_set_orders(squad_index, group_order_index, false);
        }
    }
    if (g_loaded_level_section && squad_can_activate(squad_index))
        *(short *)(g_squads->data + (squad_index & 0xffff) * 0x98 + 0x7e) = g_scenario_loaded_structure;
    else
        *(short *)(g_squads->data + (squad_index & 0xffff) * 0x98 + 0x7e) = NONE;
    squad_update_statistics(squad_index);
    squad_update_activation();
    clump_regroup_all();
}
