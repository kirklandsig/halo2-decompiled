/* Memory for maps, and requests for the next map. Maps with the same memory requirements share subsystem
   allocations. Each map has a separate heap for its caches. The main menu loads as a map too. */

#ifndef MAIN_MAP_RESOURCES_H
#define MAIN_MAP_RESOURCES_H

/* How far the map is loaded (g_main_map_state) */
enum e_main_map_state
{
	_main_map_no_heap = 0,
	_main_map_loading,
	_main_map_caches_active,
	_main_map_caches_closed,
	_main_map_unused_with_caches,    /* no map loader selects it */
	_main_map_texture_cache_only /* for the interface, without a map */
};

struct s_game_options;

extern long g_main_map_state;
extern s_game_options g_main_pending_game_options;

/* Marks the map as loading and starts a nested heap unless reusing the current one. */
void __fastcall main_map_enter_loading_state(bool reuse_heap);

/* Starts a heap with only a texture cache, which the interface needs while no map is loaded. */
void __fastcall main_map_enter_unloaded_state(void);

/* Releases the map's heap and sets the map state to _main_map_no_heap. The memory stage that
   game_memory_switch_stage chose stays as it is. With unload set, first closes the
   caches and clears the references to the scenario and its BSP (section of the map). The only caller passes
   false after a failed load, when the caches are not active yet. */
void __fastcall main_map_release_memory_stage(bool unload);

/* Closes the map's caches and clears its text table for the current language and the active map path.
   main_unload_current_map then releases the scenario and the map heap. */
void __fastcall main_map_unload_caches(void);

/* Gives the subsystems the memory that the next game needs. Each kind of game has a stage, a division of
   memory among the subsystems. Menus, multiplayer and null options use the shared stage. So do campaigns
   with distributed simulation, where the host decides and clients predict. Other campaigns select a stage
   by online sign-in and cooperative play. A change of stage releases the old heap between the cleanup
   and startup callbacks. */
void __fastcall game_memory_switch_stage(s_game_options const *options);

/* Requests the menu map with one local player. If the menu map is already running, the window manager opens
   the requested screen immediately. reason is an e_menu_open_reason. */
void __stdcall main_menu_request(long reason);

/* Asks the main loop to load a map with a copy of these options. Null requests an unload. An active game or
   match keeps its session for another network game or a return to the lobby or statistics screens. */
void __fastcall main_request_map_change(s_game_options const *options);

/* Fills in the options that load the main menu with one local player. Map failure recovery uses them. */
void __fastcall main_menu_build_game_options(s_game_options *options, long reason);

/* Starts the caches of a newly loaded map and loads its strings for the current language. A reused map only
   needs its active state and path restored. */
void __fastcall main_map_activate_caches(bool reuse_caches, char const *map_name);

#endif
