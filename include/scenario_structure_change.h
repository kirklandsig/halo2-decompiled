/* A structure BSP switch notifies the game subsystems and replaces the current section's geometry,
   collision data and baked lighting. */

#ifndef SCENARIO_STRUCTURE_CHANGE_H
#define SCENARIO_STRUCTURE_CHANGE_H

/* Pass NONE to leave the current BSP. The game index can change during game_bsp_end, so read it again
   before deciding whether to start the requested BSP. */
bool __stdcall structure_change(short bsp_index, bool unload_previous);

#endif
