/* Object placement remembers the last requested structure BSP index to detect a new request
   for a different section of the level. */

#ifndef SCENARIO_PLACEMENT_SETUP_H
#define SCENARIO_PLACEMENT_SETUP_H

#include "layout_checks.h"

struct s_object_placement_globals
{
	short last_bsp_index;
	short unknown2;
};
CHECK_SIZE(s_object_placement_globals, 4);

extern s_object_placement_globals *g_object_placement_globals;

void object_placement_allocate_globals(void);

/* Reset the last BSP to NONE so the first load counts as a change. */
void object_placement_on_map_load(void);

#endif
