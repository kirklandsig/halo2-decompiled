/* Maps with the same memory requirements share subsystem allocations. Each map has a separate heap for its
   caches. The main menu loads as a map too. */

#ifndef MAIN_MAP_RESOURCES_H
#define MAIN_MAP_RESOURCES_H

/* How far the map is loaded (g_main_map_state) */
enum e_main_map_state
{
	_main_map_no_heap = 0,
	_main_map_loading,
	_main_map_caches_active,
	_main_map_caches_closed,
	_main_map_unload_state_4,    /* no map loader selects it */
	_main_map_texture_cache_only /* for the interface, without a map */
};

struct s_game_options;

extern long g_main_map_state;
extern s_game_options g_main_pending_game_options;

/* Marks the map as loading and starts a nested heap unless reusing the current one. */
void __fastcall main_map_enter_loading_state(bool reuse_heap);

/* The unloaded state still needs a texture cache for the interface. */
void __fastcall main_map_enter_unloaded_state(void);

/* A failed load passes false to release the heap before the caches have become active. A full unload first
   closes the caches and clears references to the scenario and its BSP. */
void __fastcall main_map_release_memory_stage(bool unload);

/* Once the caches, language table and map name are clear, main_unload_current_map can release the scenario
   and the map heap. */
void __fastcall main_map_unload_caches(void);

/* Menus, multiplayer, distributed campaigns and null options use the shared stage. Other campaigns select
   a stage by online sign-in and cooperative play. A change of stage releases the old heap between the
   cleanup and startup callbacks. */
void __fastcall game_memory_switch_stage(s_game_options const *options);

/* reason is an e_menu_open_reason. Requests the menu map with one local player. If the menu map is already
   running, the window manager opens the requested screen immediately. */
void __stdcall main_menu_request(long reason);

/* Copies the options for the main loop. Null requests an unload. An active game or match keeps its session for
   another network game or a return to the lobby or statistics screens. */
void __fastcall main_request_map_change(s_game_options const *options);

/* Map failure recovery uses these options to enter the main menu with one local player. */
void __fastcall main_menu_build_game_options(s_game_options *options, long reason);

/* A fresh map needs its own caches and the strings for the current language. A reused map only needs its
   active state and path restored. */
void __fastcall main_map_activate_caches(bool reuse_caches, char const *map_name);

#endif
