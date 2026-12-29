/* The main loop can unload a map, start a new one at its chosen structure BSP (section of the map)
   or restart the loaded map. If startup fails, it tries to return to the main menu. */

#ifndef MAIN_MAP_TRANSITIONS_H
#define MAIN_MAP_TRANSITIONS_H

struct s_game_options;

/* Unloads the map that failed and tries the menu map once. If that map also fails, the game stays in the
   unloaded state and reports a load error instead of trying the menu again. */
void __fastcall main_recover_from_map_failure(void);

/* Changes maps and returns true if the requested map starts or the caller asks only for an unload.
   The game unloads the current map and discards pending requests for it. NULL options request an
   unload only. The result stays false if recovery opens the menu instead of the requested map. */
bool __stdcall main_change_map(s_game_options const *requested_options);

/* Starts the loaded map again with the same options, players and simulation. The starting BSP stays in
   memory if it is still loaded. If startup fails, recovery tries to return to the menu. */
void __fastcall main_restart_current_map(void);

/* Performs a queued map load or unload and clears the request, along with any unload requested during the load.
   Both wait while a dialog about a lost or unavailable connection is open or queued in the window shared
   by all controllers. Loads also wait for saved game requests. An unload with only the texture cache
   active just clears the request. */
void __fastcall main_perform_pending_map_change(void);

#endif
