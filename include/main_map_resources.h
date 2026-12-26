/* The game reserves memory for its subsystems according to the kind of game being played. */

#ifndef MAIN_MAP_RESOURCES_H
#define MAIN_MAP_RESOURCES_H

struct s_game_options;

/* A load that reuses the map heap also keeps its caches in main_map_activate_caches. */
void __fastcall main_map_enter_loading_state(bool keep);

/* The unloaded state still needs a texture cache for the interface. */
void __fastcall main_map_enter_unloaded_state(void);

/* A failed load passes false to release the heap before the caches have become active. A full unload first
   closes the caches and clears references to the scenario and its BSP. */
void __fastcall main_map_release_memory_stage(bool unload);

/* Once the caches, language table and map name are clear, main_unload_current_map can release the scenario
   and the map heap. */
void __fastcall main_map_unload_caches(void);

/* Maps that use the same stage share the subsystem allocations. A change of stage releases the old heap
   between the cleanup and startup callbacks. */
void __fastcall game_memory_switch_stage(s_game_options const *options);

/* The menu map starts with one local player. If the map is already running, the window manager opens the
   requested screen immediately. */
void __stdcall main_menu_request(long reason);

/* The request keeps a copy of the options for the main loop. */
void __fastcall main_request_map_change(s_game_options const *options);

/* Map failure recovery uses these options to enter the main menu with one local player. */
void __fastcall main_menu_build_game_options(s_game_options *options, long reason);

/* A fresh map needs its own caches and the strings for the current language. A reused map only needs its
   active state and path restored. */
void __fastcall main_map_activate_caches(bool keep, char const *map_name);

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

extern long g_main_map_state;
extern s_game_options g_main_pending_game_options;

#endif
