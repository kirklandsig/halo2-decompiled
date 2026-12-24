// @flags /O2 /Ob1 /Gr
/* HAVOK_SCENERY_MAP_SETUP.CPP: a caller optimized for speed, which has
game_state_reserve_block inlined. /Ob1 keeps this function out of line in its
caller havok_allocate_simulation_resources (0x1c25a0), as retail does. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>

extern long *g_havok_scenery_map;

// Allocates space in the game state for 2000 scenery object indices if the table is absent.
// @retail 0x1edbc0
void havok_scenery_map_allocate(void)
{
	if (!g_havok_scenery_map)
	{
		g_havok_scenery_map = (long *)game_state_reserve_block("unknown", "unknown", 8000);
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

struct s_scenario_object_placement;
bool object_placement_can_spawn_here(const s_scenario_object_placement *datum, bool force);

// Clears the table and maps eligible scenery placements in the active BSP to their object indices.
// @retail 0x1edc10
void havok_scenery_map_rebuild()
{
	s_record_pool *data = g_object_headers;
	memset(g_havok_scenery_map, 0xff, 8000);
	long previous = NONE;
	for (;;)
	{
		long index = data_next_absolute_index_inlined(data, previous + 1);
		if (index == NONE) return;
		s_mapping_header *header = (s_mapping_header *)(data->data + data->size * index);
		long object_index = (header->salt << 16) | index;
		previous = index;
		if (header->cluster != NONE && ((1 << header->type) & 0x40) && !(header->flags & 0x10))
		{
			s_mapping_object *object = ((s_mapping_header *)(*(byte *volatile *)&data->data))[object_index & 0xffff].object;
			if (object->scenario_index != NONE)
			{
				s_mapping_definition *definition = &((s_mapping_scenario *)g_scenario)->definitions[object->scenario_index];
				if (object_placement_can_spawn_here((const s_scenario_object_placement *)definition, true))
				{
					long mapping_index = definition->mapping_index - 1;
					if (mapping_index != NONE)
						g_havok_scenery_map[mapping_index] = object_index;
				}
			}
		}
	}
}
