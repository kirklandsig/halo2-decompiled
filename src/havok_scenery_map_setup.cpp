// @flags /O2 /Ob1 /Gr
/* Havok reserves a scenery lookup table in game state and rebuilds it for the active BSP. */
#include "object_kinds.h"
#include "object_lifecycle.h"
#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "havok_scenery_map_setup.h"
#include "havok_scenery_map.h"
#include "scenario_object_placement.h"

// havok_allocate_simulation_resources reserves the table once for up to 2000 scenery objects.
// @retail 0x1edbc0
void havok_scenery_map_allocate(void)
{
	if (!g_havok_scenery_map)
	{
		g_havok_scenery_map = (long *)game_state_reserve_block("unknown", "unknown", k_havok_scenery_map_capacity * (long)sizeof(long));
	}
}

struct s_mapping_object
{
	byte field_0[0x1a];
	short scenario_index;
};

struct s_mapping_header
{
	short salt;
	byte flags;
	byte type;
	short cluster;
	byte field_6[2];
	s_mapping_object *object;
};

struct s_mapping_definition
{
	byte field_0[0x58];
	short mapping_index;
	byte field_5a[2];
};

struct s_mapping_scenario
{
	byte field_0[0x54];
	s_mapping_definition *definitions;
};

// Rebuilds the lookup from scenario mapping indices to live scenery objects in clusters for the active BSP.
// The placement check ignores the automatic placement flag but still enforces any explicit BSP mask.
// Scenario mapping indices start at one. Zero leaves the object out of the table.
// @retail 0x1edc10
void havok_scenery_map_rebuild()
{
	s_record_pool *data = g_object_headers;
	memset(g_havok_scenery_map, 0xff, k_havok_scenery_map_capacity * (long)sizeof(long));
	long previous_slot = NONE;
	for (;;)
	{
		long index = data_next_absolute_index_inlined(data, previous_slot + 1);
		if (index == NONE) return;
		s_mapping_header *header = (s_mapping_header *)(data->data + data->size * index);
		long object_index = (header->salt << 16) | index;
		previous_slot = index;
		if (header->cluster != NONE && ((1 << header->type) & k_object_scenery_flag) && !(header->flags & k_object_header_pending_deletion))
		{
			s_mapping_object *object = ((s_mapping_header *)(*(byte *volatile *)&data->data))[object_index & 0xffff].object;
			if (object->scenario_index != NONE)
			{
				s_mapping_definition *definition = &((s_mapping_scenario *)g_scenario)->definitions[object->scenario_index];
				if (object_placement_can_spawn_here((const s_scenario_object_placement *)definition, true))
				{
					long mapping_index = definition->mapping_index - 1;
					// As in the original, there is no upper bound check here.
					if (mapping_index != NONE)
						g_havok_scenery_map[mapping_index] = object_index;
				}
			}
		}
	}
}
