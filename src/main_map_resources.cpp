// @flags /O2 /Gr
/* The game reserves memory for its subsystems according to the kind of game being played.
   Each map gets a separate heap for its caches. The main menu loads as a map too. */

#include "base_definitions.h"
#include "globals.h"
#include "physical_memory_stages.h"
#include "online_tasks.h"
#include "party_and_match_sessions.h"
#include <string.h>
#include "data_array.h"

/* This file declares what it uses from other files itself, unlike the rest of the source.
   The original compiler generates code for the whole program at once, and the order in which
   it first sees some functions reaches as far as the network sessions: with the headers here,
   23 of their functions no longer compile to the console's bytes. */
struct s_page_cache_allocator;
void physical_memory_flush(s_page_cache_allocator *physical);
extern s_page_cache_allocator *g_animation_cache_physical_memory;
extern s_record_pool *g_animation_cache_loads;
extern s_record_pool *g_animation_cache_requests;
extern bool g_animation_cache_initialized;
extern bool g_animation_cache_active;

enum
{
	_main_map_no_heap = 0,
	_main_map_loading = 1,
	_main_map_caches_active = 2,
	_main_map_caches_closed = 3,
	_main_map_texture_cache_only = 5,

	k_map_path_length = 0x104,
	k_game_memory_stage_callback_count = 8,
	k_texture_cache_initial_frame_index = 4,

	_game_state_campaign = 1,
	_game_loop_state_main_menu = 3,
	_simulation_distributed_client = 4,
	_simulation_distributed_authority = 5,

	_game_memory_stage_none = 0,
	_game_memory_stage_shared = 1,

	k_first_session_menu_reason = 2,
	k_last_session_menu_reason = 6
};

/* the stages of game_memory_stage_callbacks.h, which this file does not include */
#define _game_memory_stage_online_campaign 2
#define _game_memory_stage_campaign 4

// Tracks the map heap and its caches. The unloaded state keeps a texture cache for the interface.
long g_main_map_state;

// A load that reuses the map heap also keeps its caches in main_map_activate_caches.
// @retail 0x18ec20
void main_map_enter_loading_state(bool keep)
{
	g_main_map_state = _main_map_loading;
	if (!keep)
	{
		physical_memory_begin_nested_heap();
	}
}

void texture_cache_initialize_for_new_map(void);

/* The unloaded state still needs a texture cache for the interface. */
// @retail 0x18ee60
void main_map_enter_unloaded_state(void)
{
	physical_memory_begin_nested_heap();
	texture_cache_initialize_for_new_map();
	g_main_map_state = _main_map_texture_cache_only;
}

/* The globals tag has one 0x1c-byte string table per language. */
struct s_main_game_string_table
{
	void *references;
	void *data;
	byte unknown08[0x18 - 8];
	bool loaded;
	byte unknown19[3];
};

struct s_main_game_string_tables
{
	byte unknown000[0x188];
	s_main_game_string_table tables[1];
};

long language_from_console_setting(long value);
void sound_cache_unload_map(void);
void texture_cache_dispose_from_old_map(void);
void geometry_cache_dispose_from_old_map(void);
void animation_cache_deactivate(void);
void cache_files_dispose_map(void);

struct s_bsp3d;
struct s_collision_surface_list;
extern s_bsp3d *g_structure_bsp3d;
extern s_collision_surface_list *g_structure_collision_bsp;
long g_loaded_scenario_datum = NONE;

static inline long current_language()
{
	if (g_game_language == NONE)
	{
		g_game_language = language_from_console_setting(XGetLanguage());
	}
	return g_game_language;
}

static inline void main_game_string_table_unload()
{
	s_main_game_string_table *table = &((s_main_game_string_tables *)g_globals_tag)->tables[current_language()];

	if (table->loaded)
	{
		table->references = NULL;
		table->data = NULL;
		table->loaded = false;
	}
}

/* The repeated cleanup and the limits on inlining match the original's code. */
#pragma inline_depth(0)
// A failed load passes false to release the heap before the caches have become active.
// A full unload first closes the caches and clears references to the scenario and its BSP.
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
		s_main_game_string_table *table = &((s_main_game_string_tables *)g_globals_tag)->tables[language];
		if (table->loaded)
		{
			table->references = NULL;
			table->data = NULL;
			table->loaded = false;
		}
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
// Once the caches, language table and map name are clear, main_unload_current_map
// can release the scenario and the map heap.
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
	s_main_game_string_table *table = &((s_main_game_string_tables *)g_globals_tag)->tables[language];
	if (table->loaded)
	{
		table->references = NULL;
		table->data = NULL;
		table->loaded = false;
	}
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

/* The start options select the memory stage and supply the main menu's opening reason. */
struct s_game_options
{
	long game_type;
	char simulation_mode;
	bool has_network_session;
	byte unknown06[0x1c - 6];
	char map_path[k_map_path_length];
	byte unknown120[0x12c - 0x120];
	bool is_cooperative;
	byte unknown12d[0x264 - 0x12d];
	long menu_reason;
	byte unknown268[0x1118 - 0x268];
};

// Non-distributed campaigns use stages 2 and 3 online or 4 and 5 offline, with the
// higher stage in each pair for cooperative play. All other cases use the shared stage.
// @retail 0x18eeb0
long game_memory_select_stage(s_game_options const *options)
{
	long result = _game_memory_stage_shared;

	if (options && options->game_type == _game_state_campaign && !(options->simulation_mode >= _simulation_distributed_client && options->simulation_mode <= _simulation_distributed_authority))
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

struct s_callback_pair
{
	void (*dispose)(void);
	void (__stdcall *initialize)(long stage);
};

extern s_callback_pair g_game_memory_stage_callback_table[k_game_memory_stage_callback_count];
long g_game_memory_stage;

// Maps that use the same stage share the subsystem allocations. A change of stage
// releases the old heap between the cleanup and startup callbacks.
// @retail 0x18ef00
void game_memory_switch_stage(s_game_options const *options)
{
	long stage = game_memory_select_stage(options);

	if (g_game_memory_stage != stage)
	{
		long i;

		if (g_game_memory_stage > _game_memory_stage_none)
		{
			for (i = 0; i < sizeof(g_game_memory_stage_callback_table) / sizeof(g_game_memory_stage_callback_table[0]); i++)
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
		for (i = 0; i < sizeof(g_game_memory_stage_callback_table) / sizeof(g_game_memory_stage_callback_table[0]); i++)
		{
			if (g_game_memory_stage_callback_table[i].initialize)
			{
				g_game_memory_stage_callback_table[i].initialize(stage);
			}
		}
	}
}


struct s_session_options;
void game_options_set_defaults(s_game_options *options);
void __stdcall session_options_add_local_players(long count, s_session_options *options);
void __stdcall window_manager_open_initial_screen(long value);
void main_request_map_change(s_game_options const *options);

#pragma inline_depth(0)
// The menu map starts with one local player. If the map is already running,
// the window manager opens the requested screen immediately.
// @retail 0x18f1c0
void __stdcall main_menu_request(long reason)
{
	s_game_options options;
	if (!g_current_game || !g_current_game->is_running || g_current_game->game_type != _game_loop_state_main_menu)
	{
		game_options_set_defaults(&options);
		options.game_type = _game_loop_state_main_menu;
		strncpy(options.map_path, "scenarios\\ui\\mainmenu\\mainmenu", sizeof(options.map_path));
		options.map_path[sizeof(options.map_path) - 1] = 0;
		options.menu_reason = reason;
		session_options_add_local_players(1, (s_session_options *)&options);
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

// The request keeps a copy of the options for the main loop. Null options request an unload.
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

	if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == _session_manager_state_in_game || g_session_lifecycle_state.state == _session_manager_state_in_match))
	{
		if (options)
		{
			if (options->has_network_session)
			{
				return;
			}
			if (options->game_type == _game_loop_state_main_menu && options->menu_reason >= k_first_session_menu_reason && options->menu_reason <= k_last_session_menu_reason)
			{
				return;
			}
		}
		network_session_manager_reset();
	}
}

struct s_session_options;
void game_options_set_defaults(s_game_options *options);
void __stdcall session_options_add_local_players(long count, s_session_options *options);
void __stdcall window_manager_open_initial_screen(long value);

// Map failure recovery uses these options to enter the main menu with one local player.
// @retail 0x18f170
void main_menu_build_game_options(s_game_options *options, long reason)
{
	game_options_set_defaults(options);
	options->game_type = _game_loop_state_main_menu;
	string_copy_bounded(options->map_path, "scenarios\\ui\\mainmenu\\mainmenu", sizeof(options->map_path));
	options->menu_reason = reason;
	session_options_add_local_players(1, (s_session_options *)options);
}

struct s_string_table;
bool string_table_load(s_string_table *table);
void animation_cache_activate(void);
void geometry_cache_initialize_for_new_map(void);
void texture_cache_load_shared_data(void);
extern bool g_texture_cache_shared_data_preferred;
extern bool g_texture_cache_map_is_closing;
extern long g_texture_cache_wait_frame_count;
extern long g_texture_cache_frame_index;
extern s_record_pool *g_sound_cache_entries;

// A fresh map needs its own caches and the strings for the current language.
// A reused map only needs its active state and path restored.
// @retail 0x18ec60
void main_map_activate_caches(bool keep, char const *map_name)
{
	if (!keep)
	{
		animation_cache_activate();
		string_table_load((s_string_table *)&((s_main_game_string_tables *)g_globals_tag)->tables[current_language()]);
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

