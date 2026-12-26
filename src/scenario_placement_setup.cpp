// @flags /O2 /Gr
/* Subsystem 57 tracks the previous structure BSP so object placement can detect a change of section. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "game_state_memory.h"
#include "scenario_placement_setup.h"

s_object_placement_globals *g_object_placement_globals;

// @retail 0xd4de0
void object_placement_allocate_globals(void)
{
	g_object_placement_globals = (s_object_placement_globals *)game_state_reserve_block(
		"object placement", "object placement", sizeof(s_object_placement_globals));
}

/* Resets the previous BSP index to NONE so the first BSP load on a new map counts as a change. */
// @retail 0xd4e20
void object_placement_on_map_load(void)
{
	g_object_placement_globals->last_bsp_index = NONE;
}
