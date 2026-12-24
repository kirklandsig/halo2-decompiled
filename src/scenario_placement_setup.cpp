// @flags /O2 /Gr
/* SCENARIO_PLACEMENT_SETUP.CPP: the object placement lifecycle callbacks (entry 57) */

#include "base_definitions.h"
#include "game_state_memory.h"

struct s_object_placement_globals
{
	short last_bsp_index;
	short unknown2;
};

s_object_placement_globals *g_object_placement_globals;

// Allocates the object placement globals in game state memory.
// @retail 0xd4de0
void object_placement_allocate_globals(void)
{
	g_object_placement_globals = (s_object_placement_globals *)game_state_reserve_block("object placement", "object placement", sizeof(s_object_placement_globals));
}

// Resets the previous structure BSP index to -1 when a new map loads.
// @retail 0xd4e20
void object_placement_on_map_load(void)
{
	g_object_placement_globals->last_bsp_index = NONE;
}
