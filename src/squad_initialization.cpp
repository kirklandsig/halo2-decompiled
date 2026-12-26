// @flags /O2 /arch:SSE /Gr

#include "scenario_squads.h"
#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include <string.h>
#include "squad_initialization.h"
#include "squad_management.h"
#include "ai_clumps.h"

// Sets up a squad's initial orders and updates its activity. A valid scenario order takes precedence.
// Each call refreshes the squad's BSP binding and statistics, then updates activation and clumps
// globally. This can remove actors marked for cleanup.
// @retail 0x2011f0
void squad_initialize_orders_and_activity(long squad_index)
{
	s_squad_datum *squad = (s_squad_datum *)(g_squads->data + (squad_index & 0xffff) * sizeof(s_squad_datum));
	s_squad_placement_definition *definition = (s_squad_placement_definition *)(
		g_scenario->squad_data + (squad_index & 0xffff) * sizeof(s_squad_placement_definition));
	if (!(squad->flags & k_squad_orders_initialized_flag))
	{
		s_squad_group_datum *group = NULL;
		dword handled_groups[(k_maximum_squad_groups + 31) / 32];
		memset(handled_groups, 0, sizeof(handled_groups));
		// Mark the squad first so a parent initializing its orders can pass them down to it.
		squad->flags |= k_squad_orders_initialized_flag;
		word group_index = definition->parent_group;
		if (group_index != (word)NONE)
		{
			group = squad_group_get(group_index);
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
