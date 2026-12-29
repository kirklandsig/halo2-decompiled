/* A structure BSP switch notifies the game subsystems and replaces the current section's geometry,
   collision data and baked lighting. */

#ifndef SCENARIO_STRUCTURE_CHANGE_H
#define SCENARIO_STRUCTURE_CHANGE_H

/* Switch to the requested BSP and return true on success. Pass NONE to end the current BSP without loading another.
   unload_previous also releases the old BSP from the cache.
   Return true without notifying subsystems if the requested BSP is both loaded and active.
   An invalid index leaves the current BSP alone. A failed load leaves no BSP loaded. Both return false. */
bool __stdcall structure_change(short bsp_index, bool unload_previous);

#endif
