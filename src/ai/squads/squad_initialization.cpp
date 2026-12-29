// @flags /O2 /arch:SSE /Gr
// Brings a squad up to date after its members change: its first order, the part of the level that it is bound to,
// its statistics and its activity.

#include "scenario_squads.h"
#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "squads.h"
#include <string.h>
#include "squad_initialization.h"
#include "squad_management.h"
#include "ai_clumps.h"

// Sets up a squad's first order and updates its activity. A valid order of its own in the scenario takes precedence
// over one inherited from its group.
// Each call binds the squad to the loaded part of the level (the structure BSP) if a member or an unassigned
// actor intended for the squad can be active there. Otherwise it clears the binding.
// It recounts the squad's statistics, updates the activation of all squads and regroups nearby teammates
// into clumps. Actors in a clump share what they notice. Regrouping can remove actors marked for cleanup.
// @retail 0x2011f0
void squad_initialize_orders_and_activity(long squad_index)
{
	// Look up the live squad and its scenario definition. These are squad_get(squad_index) and
	// g_scenario->squads[squad_index & k_record_pool_index_mask].
	// Both lookups use byte offsets to match the original's code.
	s_squad_datum *squad = (s_squad_datum *)(g_squads->data + (squad_index & k_record_pool_index_mask) * sizeof(s_squad_datum));
	s_squad_placement_definition *definition = (s_squad_placement_definition *)(
		g_scenario->squad_bytes + (squad_index & k_record_pool_index_mask) * sizeof(s_squad_placement_definition));
	if (!(squad->flags & k_squad_orders_initialized_flag))
	{
		s_squad_group_datum *group = NULL;
		// A set bit means the group has finished looking for its first order, even if it finds none.
		dword handled_groups[(k_maximum_squad_groups + k_bit_vector_dword_mask) / k_bit_vector_dword_bits];
		memset(handled_groups, 0, sizeof(handled_groups));
		// Mark the squad first so a parent initializing its orders can pass them down to it.
		squad->flags |= k_squad_orders_initialized_flag;
		word group_index = definition->parent;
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
