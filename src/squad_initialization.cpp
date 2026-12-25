// @flags /O2 /arch:SSE /Gr
// Gets a squad ready after its actors are created: its first orders and the structure bsp it is active in.

#include "scenario_squads.h"
#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include <string.h>
#include "squad_initialization.h"
#include "squad_management.h"
#include "ai_clumps.h"

// On the first call (flag 4), initializes the group first. A valid scenario order takes precedence.
// Only a squad still without orders inherits the group's order here. Each call sets or clears the binding
// to the loaded structure BSP, updates squad statistics and activation, and regroups the clumps.
// @retail 0x2011f0
void squad_initialize_orders_and_activity(long squad_index)
{
    s_squad_datum *squad = (s_squad_datum *)(g_squads->data + (squad_index & 0xffff) * 0x98);
    s_squad_placement_definition *definition = (s_squad_placement_definition *)(g_scenario->squad_data + ((squad_index & 0xffff)) * 0x74);
    if (!(squad->flags & 4))
    {
        s_squad_group_datum *group = NULL;
        dword handled_groups[4];
        memset(handled_groups, 0, sizeof(handled_groups));
        squad->flags |= 4;
        word group_index = definition->parent_group;
        if (group_index != (word)NONE)
        {
            group = (s_squad_group_datum *)(g_squad_groups->data + group_index * 0x38);
            if (!group->orders_initialized)
                squad_group_initialize_orders((short)group_index, handled_groups);
        }
        short order_index = definition->order_index;
        if (order_index >= 0 && order_index < g_scenario->order_count)
            squad_set_orders(squad_index, order_index, true);
        else if (squad->order_index == NONE && group && group->orders_initialized)
        {
            short group_order_index = group->order_index;
            if (group_order_index != NONE)
                squad_set_orders(squad_index, group_order_index, false);
        }
    }
    if (g_loaded_level_section && squad_can_activate(squad_index))
        squad_get(squad_index)->bsp_index = g_scenario_loaded_structure;
    else
        squad_get(squad_index)->bsp_index = NONE;
    squad_update_statistics(squad_index);
    squad_update_activation();
    clump_regroup_all();
}
