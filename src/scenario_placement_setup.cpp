// @flags /O2 /Gr
/* Subsystem 57 tracks the previous structure BSP so object placement can detect a change of section. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "game_state_memory.h"
#include "scenario_placement_setup.h"

struct s_object_placement_globals
{
	short last_bsp_index;
	short unknown2;
};
CHECK_SIZE(s_object_placement_globals, 4);

s_object_placement_globals *g_object_placement_globals;

// @retail 0xd4de0
void object_placement_allocate_globals(void)
{
	g_object_placement_globals = (s_object_placement_globals *)game_state_reserve_block(
		"object placement", "object placement", sizeof(s_object_placement_globals));
}

/* A new map has no previous BSP. */
// @retail 0xd4e20
void object_placement_on_map_load(void)
{
	g_object_placement_globals->last_bsp_index = NONE;
}
