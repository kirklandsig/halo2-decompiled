/* A structure BSP switch notifies the game subsystems and replaces the current section's geometry,
   collision data and baked lighting. */

#ifndef SCENARIO_STRUCTURE_CHANGE_H
#define SCENARIO_STRUCTURE_CHANGE_H

/* Pass NONE to leave the current BSP. unload_previous also releases the old BSP from the cache.
   Return true if already there or the switch succeeds, false for an invalid index or failed load. */
bool __stdcall structure_change(short bsp_index, bool unload_previous);

#endif
