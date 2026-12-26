/* The main loop can unload a map, start a new one at its chosen structure BSP or restart the
   loaded map. If startup fails, it tries to return to the main menu. */

#ifndef MAIN_MAP_TRANSITIONS_H
#define MAIN_MAP_TRANSITIONS_H

struct s_game_options;

/* Recovery tries the menu map once. If that map also fails, the game stays in the unloaded state and
   reports a load error instead of trying the menu again. */
void __fastcall main_recover_from_map_failure(void);

/* Discard requests for the old map. NULL options unload it and return true. Otherwise return true
   only if the requested map loads and starts, even if recovery opens the menu. */
bool __stdcall main_change_map(s_game_options const *requested_options);

/* Restart with the same options, players and simulation. The starting BSP stays in memory if it
   is still loaded. If startup fails, try to return to the menu. */
void __fastcall main_restart_current_map(void);

/* Defer a queued change while the shared window reports a lost or unavailable connection. Loads also wait
   for saved game requests. An unload with only the texture cache active just clears the request. */
void __fastcall main_perform_pending_map_change(void);

#endif
