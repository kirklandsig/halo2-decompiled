// @flags /O2 /Ob1 /Gr
/* The physics library reserves a scenery lookup table in game state and rebuilds it for the active BSP, the loaded part
   of the level. The physics shape of the level names a scenery object by its slot in this table. */
#include "object_kinds.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "physlib_scenery_map_setup.h"
#include "physlib_scenery_map.h"
#include "scenario_object_placement.h"

// Reserve the scenery lookup table in game state on the first call.
// The table holds up to 2000 object indices.
// physlib_allocate_simulation_resources calls this function.
// @retail 0x1edbc0
void physlib_scenery_map_allocate(void)
{
	if (!g_physlib_scenery_map)
	{
		g_physlib_scenery_map = (long *)game_state_reserve_block("unknown", "unknown", k_physlib_scenery_map_capacity * (long)sizeof(long));
	}
}

// A short view of s_scenery_placement in scenery.cpp.
struct s_scenery_mapping_placement
{
	byte placement_fields_before_mapping[0x58];
	short mapping_index; // One-based. Zero leaves the object out of the table.
	word multiplayer_flags;
};
CHECK_SIZE(s_scenery_mapping_placement, sizeof(s_scenario_object_placement));

// A short view of the scenario, for its scenery placements.
struct s_scenery_mapping_scenario
{
	byte scenario_fields_before_placements[0x54];
	s_scenery_mapping_placement *placements;
};

// Rebuilds the lookup from scenario mapping indices to live scenery objects for the active BSP.
// Only objects placed in a cluster count. A cluster is an area within the BSP.
// Filling every byte with 0xff sets each slot to NONE before the search.
// The true argument skips only the first test of the flag that prevents automatic creation of the object.
// The placement's BSP rules still apply, including any explicit mask.
// Scenario mapping indices start at one. Zero leaves the object out of the table.
// @retail 0x1edc10
void physlib_scenery_map_rebuild()
{
	s_record_pool *data = g_object_headers;
	memset(g_physlib_scenery_map, 0xff, k_physlib_scenery_map_capacity * (long)sizeof(long));
	long previous_slot = NONE;
	for (;;)
	{
		long index = data_next_absolute_index_inlined(data, previous_slot + 1);
		if (index == NONE) return;
		s_object_header_datum *header = (s_object_header_datum *)(data->data + data->size * index);
		long object_index = (header->identifier << k_record_pool_salt_shift) | index;
		previous_slot = index;
		if (header->cluster_index != NONE && ((1 << header->type) & k_object_scenery_flag) && !(header->flags & k_object_header_pending_deletion))
		{
			// The volatile read fetches the address of the headers again to match the original's code.
			s_object_common_datum *object =
				((s_object_header_datum *)(*(byte *volatile *)&data->data))[object_index & k_object_pool_index_mask].object;
			if (object->scenario_placement_index != NONE)
			{
				s_scenery_mapping_placement *placement =
					&((s_scenery_mapping_scenario *)g_scenario)->placements[object->scenario_placement_index];
				// The spawn test reads the fields common to all scenario placements.
				if (object_placement_can_spawn_here((const s_scenario_object_placement *)placement, true))
				{
					long mapping_index = placement->mapping_index - 1;
					// As in the original, there is no upper bound check here.
					if (mapping_index != NONE)
						g_physlib_scenery_map[mapping_index] = object_index;
				}
			}
		}
	}
}
