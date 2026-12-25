/* Subsystem 57 tracks the previous structure BSP so object placement can detect a change of section. */

#ifndef SCENARIO_PLACEMENT_SETUP_H
#define SCENARIO_PLACEMENT_SETUP_H

struct s_object_placement_globals;

void object_placement_allocate_globals(void);

/* A new map has no previous BSP. */
void object_placement_on_map_load(void);

extern s_object_placement_globals *g_object_placement_globals;

#endif
