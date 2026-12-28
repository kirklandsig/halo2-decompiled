// @flags /O2 /Gr
/* Memory for maps, and requests for the next map. The game divides memory among its subsystems by the kind
   of game (a memory stage) and gives each map a separate heap for its caches. The heaps are nested.
   physical_memory_begin_nested_heap starts a new one inside the current one. Lowering heap_depth frees the
   current heap with everything in it. physical_memory_stages.h calls each nested heap a stage too, but that is
   not the memory stage meant here. Start at game_memory_switch_stage for the subsystems and at
   main_map_activate_caches for the caches.
   The main menu loads as a map too. Start at main_request_map_change to see how a request reaches the main loop
   and when the game keeps its network session. */

#include "base_definitions.h"
#include "globals.h"
#include "localized_string_table_records.h"
#include "physical_memory_stages.h"
#include "texture_cache_bitmaps.h"
#include "online_tasks.h"
#include "party_and_match_sessions.h"
#include <string.h>
#include "data_array.h"

/* Including headers for the declarations below changes the order in which the original
   compiler sees functions. That changes the code of 23 network session functions. */
struct s_page_cache_allocator;
void physical_memory_flush(s_page_cache_allocator *physical);
extern s_page_cache_allocator *g_animation_cache_physical_memory;
extern s_record_pool *g_animation_cache_loads;
extern s_record_pool *g_animation_cache_requests;
extern bool g_animation_cache_initialized;
extern bool g_animation_cache_active;

/* Values of main_map_resources.h, game_loop.h, game_memory_stage_callbacks.h and window_manager.h,
   which this file leaves out for the same reason. Only k_main_menu_local_player_count is this file's own. */
enum
{
	_main_map_no_heap = 0,
	_main_map_loading = 1,
	_main_map_caches_active = 2,
	_main_map_caches_closed = 3,
	_main_map_texture_cache_only = 5,

	k_game_memory_stage_callback_count = 8,

	_simulation_distributed_client = 4,
	_simulation_distributed_authority = 5,

	_game_memory_stage_none = 0,
	_game_memory_stage_shared = 1,

	k_main_menu_local_player_count = 1,
	_menu_open_reason_statistics = 2,
	_menu_open_reason_match_over = 6
};

/* the stages of game_memory_stage_callbacks.h, which this file does not include */
#define _game_memory_stage_online_campaign 2
#define _game_memory_stage_campaign 4

// Tracks the map heap and its caches. The unloaded state keeps a texture cache for the interface.
long g_main_map_state;

// Marks the map as loading and starts a new heap unless the load reuses the current one.
// main_map_activate_caches handles cache reuse separately.
// @retail 0x18ec20
void main_map_enter_loading_state(bool reuse_heap)
{
	g_main_map_state = _main_map_loading;
	if (!reuse_heap)
	{
		physical_memory_begin_nested_heap();
	}
}

void texture_cache_initialize_for_new_map(void);

/* Starts a heap with only a texture cache, which the interface needs while no map is loaded. */
// @retail 0x18ee60
void main_map_enter_unloaded_state(void)
{
	physical_memory_begin_nested_heap();
	texture_cache_initialize_for_new_map();
	g_main_map_state = _main_map_texture_cache_only;
}

long language_from_console_setting(long console_language);
void sound_cache_unload_map(void);
void texture_cache_dispose_from_old_map(void);
void geometry_cache_dispose_from_old_map(void);
void animation_cache_deactivate(void);
void cache_files_dispose_map(void);

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
extern s_bsp3d *g_structure_collision_bsp;
long g_loaded_scenario_datum = NONE;

static inline long current_language()
{
	if (g_game_language == NONE)
	{
		g_game_language = language_from_console_setting(XGetLanguage());
	}
	return g_game_language;
}

/* The repeated cleanup and the limits on inlining match the original's code. In particular
   main_map_release_memory_stage and main_map_unload_caches look up the current language themselves, even
   though main_map_activate_caches uses current_language. */
#pragma inline_depth(0)
// Releases the map's heap and sets the map state to _main_map_no_heap.
// The memory stage that game_memory_switch_stage chose stays as it is.
// With unload set, first closes the caches and clears the references to the scenario and its BSP (section
// of the map). The only caller passes false after a failed load, when the caches are not active yet.
// @retail 0x18ed00
void main_map_release_memory_stage(bool unload)
{
	if (unload)
	{
		sound_cache_unload_map();
		texture_cache_dispose_from_old_map();
		geometry_cache_dispose_from_old_map();

		long language = g_game_language;
		if (language == NONE)
		{
			g_game_language = language_from_console_setting(XGetLanguage());
			language = g_game_language;
		}
		s_string_table *table = &((s_string_table_globals *)g_globals_tag)->tables[language];
		if (table->loaded)
		{
			table->references = NULL;
			table->data = NULL;
			table->loaded = false;
		}

		// The scenario and its structure point into the tag memory we are releasing.
		animation_cache_deactivate();
		cache_files_dispose_map();
		g_loaded_scenario_datum = NONE;
		g_scenario = NULL;
		g_globals_tag = NULL;
		g_scenario_loaded_structure = NONE;
		g_loaded_level_section = NULL;
		g_level_baked_lighting = NULL;
		g_structure_collision_bsp = NULL;
		g_structure_bsp3d = NULL;
	}
	g_physical_memory_stages.heap_depth--;
	g_main_map_state = _main_map_no_heap;
}
#pragma inline_depth(255)

char g_main_active_map_path[k_map_path_length];

static inline char *string_copy_bounded(char *destination, char const *source, dword size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

#pragma inline_depth(0)
// Closes the map's caches and clears its text table for the current language and the active map path.
// main_unload_current_map then releases the scenario and the map heap.
// @retail 0x18edb0
void main_map_unload_caches(void)
{
	sound_cache_unload_map();
	texture_cache_dispose_from_old_map();
	geometry_cache_dispose_from_old_map();
	long language = g_game_language;
	if (language == NONE)
	{
		g_game_language = language_from_console_setting(XGetLanguage());
		language = g_game_language;
	}
	s_string_table *table = &((s_string_table_globals *)g_globals_tag)->tables[language];
	if (table->loaded)
	{
		table->references = NULL;
		table->data = NULL;
		table->loaded = false;
	}

	// Invalidate outstanding animation requests before another map can use the cache.
	if (g_animation_cache_initialized && g_animation_cache_active)
	{
		physical_memory_flush(g_animation_cache_physical_memory);
		if (g_animation_cache_loads)
			g_animation_cache_loads->valid = false;
		if (g_animation_cache_requests)
			g_animation_cache_requests->valid = false;
		g_animation_cache_active = false;
	}
	g_main_map_state = _main_map_caches_closed;
	strncpy(g_main_active_map_path, "", sizeof(g_main_active_map_path));
	g_main_active_map_path[sizeof(g_main_active_map_path) - 1] = 0;
}
#pragma inline_depth(255)

// Selects the game memory stage from the game options and online connection.
// Campaigns have separate online and offline stages for solo and cooperative play.
// Distributed games (where the host decides and clients predict) use the shared stage even in a campaign.
// @retail 0x18eeb0
long game_memory_select_stage(s_game_options const *options)
{
	long result = _game_memory_stage_shared;

	if (options && options->game_type == _game_state_campaign &&
		!(options->simulation_mode >= _simulation_distributed_client &&
		options->simulation_mode <= _simulation_distributed_authority))
	{
		if (online_logon_connected())
		{
			result = (options->is_cooperative != 0) + _game_memory_stage_online_campaign;
		}
		else
		{
			result = (options->is_cooperative != 0) + _game_memory_stage_campaign;
		}
	}
	return result;
}

// The same pair as in game_memory_stage_callbacks.cpp. It is declared locally to keep the compiler's
// order of the functions.
struct s_callback_pair
{
	void (*dispose)(void);
	void (__stdcall *initialize)(long stage);
};

extern s_callback_pair g_game_memory_stage_callback_table[k_game_memory_stage_callback_count];
long g_game_memory_stage;

// Gives the subsystems the memory that the next game needs. Maps that use the same stage share the
// subsystem allocations. A change of stage releases the old heap between the cleanup and startup callbacks.
// @retail 0x18ef00
void game_memory_switch_stage(s_game_options const *options)
{
	long stage = game_memory_select_stage(options);

	if (g_game_memory_stage != stage)
	{
		long i;

		if (g_game_memory_stage > _game_memory_stage_none)
		{
			for (i = 0; i < NUMBEROF(g_game_memory_stage_callback_table); i++)
			{
				if (g_game_memory_stage_callback_table[i].dispose)
				{
					g_game_memory_stage_callback_table[i].dispose();
				}
			}
			g_physical_memory_stages.heap_depth--;
		}

		physical_memory_begin_nested_heap();
		g_game_memory_stage = stage;
		for (i = 0; i < NUMBEROF(g_game_memory_stage_callback_table); i++)
		{
			if (g_game_memory_stage_callback_table[i].initialize)
			{
				g_game_memory_stage_callback_table[i].initialize(stage);
			}
		}
	}
}

void game_options_set_defaults(s_game_options *options);
void __stdcall session_options_add_local_players(long count, s_game_options *options);
void __stdcall window_manager_open_initial_screen(long reason);
void main_request_map_change(s_game_options const *options);

#pragma inline_depth(0)
// Requests the menu map with one local player. If the menu is already running,
// the window manager opens the requested screen immediately.
// @retail 0x18f1c0
void __stdcall main_menu_request(long reason)
{
	s_game_options options;
	if (!g_current_game || !g_current_game->is_running || g_current_game->game_type != _game_loop_state_main_menu)
	{
		game_options_set_defaults(&options);
		options.game_type = _game_loop_state_main_menu;
		// With inlining disabled here the path copy has to stay in the caller.
		strncpy(options.map_path, "scenarios\\ui\\mainmenu\\mainmenu", sizeof(options.map_path));
		options.map_path[sizeof(options.map_path) - 1] = 0;
		options.menu_reason = reason;
		session_options_add_local_players(k_main_menu_local_player_count, &options);
		main_request_map_change(&options);
	}
	else
	{
		window_manager_open_initial_screen(reason);
	}
}
#pragma inline_depth(255)

extern bool g_main_map_change_pending;
extern bool g_main_map_unload_requested;
extern dword g_main_map_change_request_time;
s_game_options g_main_pending_game_options;

void network_session_manager_reset(void);

// Asks the main loop to load a map with a copy of these options. Null options request an unload.
// A running game or match keeps its session for another network game or for menu reasons
// that open the lobby or the postgame statistics.
// @retail 0x18e790
void main_request_map_change(s_game_options const *options)
{
	if (options)
	{
		g_main_pending_game_options = *options;
	}
	g_main_map_unload_requested = options == NULL;
	g_main_map_change_pending = true;
	g_main_map_change_request_time = GetTickCount();

	if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == _session_manager_state_in_game ||
		g_session_lifecycle_state.state == _session_manager_state_in_match))
	{
		if (options)
		{
			if (options->network_session_type_plus_one)
			{
				return;
			}
			if (options->game_type == _game_loop_state_main_menu &&
				options->menu_reason >= _menu_open_reason_statistics &&
				options->menu_reason <= _menu_open_reason_match_over)
			{
				return;
			}
		}
		network_session_manager_reset();
	}
}

// Fills in the options that load the main menu with one local player. Map failure recovery uses them.
// @retail 0x18f170
void main_menu_build_game_options(s_game_options *options, long reason)
{
	game_options_set_defaults(options);
	options->game_type = _game_loop_state_main_menu;
	string_copy_bounded(options->map_path, "scenarios\\ui\\mainmenu\\mainmenu", sizeof(options->map_path));
	options->menu_reason = reason;
	session_options_add_local_players(k_main_menu_local_player_count, options);
}

bool string_table_load(s_string_table *table);
void animation_cache_activate(void);
void geometry_cache_initialize_for_new_map(void);
void texture_cache_load_shared_data(void);
extern bool g_texture_cache_shared_data_preferred;
extern bool g_texture_cache_map_is_closing;
extern long g_texture_cache_wait_frame_count;
extern long g_texture_cache_frame_index;
extern s_record_pool *g_sound_cache_entries;

// Starts the caches of a newly loaded map and loads its strings for the current language.
// A reused map only needs its active state and path restored.
// @retail 0x18ec60
void main_map_activate_caches(bool reuse_caches, char const *map_name)
{
	if (!reuse_caches)
	{
		animation_cache_activate();
		string_table_load(&((s_string_table_globals *)g_globals_tag)->tables[current_language()]);
		geometry_cache_initialize_for_new_map();
		g_texture_cache_shared_data_preferred = false;
		g_texture_cache_map_is_closing = false;
		g_texture_cache_wait_frame_count = 0;
		g_texture_cache_frame_index = k_texture_cache_initial_frame_index;
		texture_cache_load_shared_data();
		texture_cache_initialize_for_new_map();
		s_record_pool *entries = g_sound_cache_entries;
		entries->valid = true;
		record_pool_release_all(entries);
	}
	g_main_map_state = _main_map_caches_active;
	string_copy_bounded(g_main_active_map_path, map_name, sizeof(g_main_active_map_path));
}
