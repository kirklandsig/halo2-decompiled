/* A map change ends the current game and starts the next map at its chosen structure BSP. */

#ifndef MAIN_MAP_TRANSITIONS_H
#define MAIN_MAP_TRANSITIONS_H

struct s_session_options;

/* Recovery tries the menu map once. If that map also fails, the game stays in the unloaded state and
   reports a load error instead of trying the menu again. */
void __fastcall main_recover_from_map_failure(void);

/* The change discards pending requests for the old map. Null options mean an unload only. A failed load or
   startup returns false even if recovery succeeds in opening the menu. */
bool __stdcall main_change_map(s_session_options const *requested_options);

/* The restart flag preserves the players and simulation while the game reuses its start options. If the
   starting BSP is still loaded, its data stays in memory across the restart. */
void __fastcall main_restart_current_map(void);

/* The shared window's blocking dialogs delay both loads and unloads. Only a load has to wait for
   outstanding saved game requests. */
void __fastcall main_perform_pending_map_change(void);

#endif
