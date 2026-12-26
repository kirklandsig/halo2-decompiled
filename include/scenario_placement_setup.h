/* Object placement remembers the last structure BSP to tell when the player changes sections. */

#ifndef SCENARIO_PLACEMENT_SETUP_H
#define SCENARIO_PLACEMENT_SETUP_H

struct s_object_placement_globals;

extern s_object_placement_globals *g_object_placement_globals;

void object_placement_allocate_globals(void);

/* Reset the last BSP to NONE so the first load counts as a change. */
void object_placement_on_map_load(void);

#endif
