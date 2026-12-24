// @flags /O2 /Gr
/* MAIN_MAP_RESOURCES.CPP: saved game and map loading helpers: pushing the
   physical memory heap, and the kind of a saved game */

#include "base_definitions.h"
#include "globals.h"
#include "physical_memory_stages.h"
#include "online_tasks.h"
#include "party_and_match_sessions.h"
#include <string.h>
#include "data_array.h"

struct s_physical_object;
void physical_memory_flush(s_physical_object *arg_0);
extern s_physical_object *g_4e3b54;
extern s_record_pool *g_4e3b48;
extern s_record_pool *g_4e3b4c;
extern bool g_510c20;
extern bool g_510c21;

long g_4ed294;

// Marks the map as loading and starts a new memory stage unless the current one is being reused.
// @retail 0x18ec20
void main_map_enter_loading_state(bool keep)
{
	g_4ed294 = 1;
	if (!keep)
	{
		physical_memory_begin_nested_heap();
	}
}

void texture_cache_initialize_for_new_map(void); /* texture_cache_bitmaps.cpp */

/* starts the physical memory stage of a new map and the texture cache in it */
// @retail 0x18ee60
void main_map_enter_unloaded_state(void)
{
	physical_memory_begin_nested_heap();
	texture_cache_initialize_for_new_map();
	g_4ed294 = 5;
}

/* one language's string table in the globals tag (0x1c bytes) */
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
void sound_cache_unload_map(void); /* sound_cache.cpp */
void texture_cache_dispose_from_old_map(void); /* texture_cache_bitmaps.cpp */
void geometry_cache_dispose_from_old_map(void); /* geometry_cache_blocks.cpp */
void animation_cache_deactivate(void);
void cache_files_dispose_map(void);

struct s_bsp3d;
struct s_slot_entry_list;
extern s_bsp3d *g_4e033c;
extern s_slot_entry_list *g_4e0340;
long g_4686c0 = NONE;

static inline long current_language()
{
	if (g_47ff38 == NONE)
	{
		g_47ff38 = language_from_console_setting(XGetLanguage());
	}
	return g_47ff38;
}

/* forgets the current language's string table of the globals tag */
static inline void main_game_string_table_unload()
{
	s_main_game_string_table *table = &((s_main_game_string_tables *)g_4e034c)->tables[current_language()];

	if (table->loaded)
	{
		table->references = NULL;
		table->data = NULL;
		table->loaded = false;
	}
}

/* unloads the map's caches and tags and pops its physical memory stage */
#pragma inline_depth(0)
// Optionally unloads map caches and tags, then pops the map memory stage and resets the load state.
// @retail 0x18ed00
void main_map_release_memory_stage(bool unload)
{
	if (unload)
	{
		sound_cache_unload_map();
		texture_cache_dispose_from_old_map();
		geometry_cache_dispose_from_old_map();

		long local_0 = g_47ff38;
		if (local_0 == NONE)
		{
			g_47ff38 = language_from_console_setting(XGetLanguage());
			local_0 = g_47ff38;
		}
		s_main_game_string_table *local_1 = &((s_main_game_string_tables *)g_4e034c)->tables[local_0];
		if (local_1->loaded)
		{
			local_1->references = NULL;
			local_1->data = NULL;
			local_1->loaded = false;
		}
		animation_cache_deactivate();
		cache_files_dispose_map();
		g_4686c0 = NONE;
		g_4e0350 = NULL;
		g_4e034c = NULL;
		g_4686c4 = NONE;
		g_4e0348 = NULL;
		g_4e0344 = NULL;
		g_4e0340 = NULL;
		g_4e033c = NULL;
	}
	g_global_f9ae07.field_0--;
	g_4ed294 = 0;
}
#pragma inline_depth(255)

char g_4ed298[0x104];

static inline char *string_copy_bounded(char *destination, char const *source, dword size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

/* unloads the map's caches and forgets the map's name */
#pragma inline_depth(0)
// Disposes map caches, releases the current language table and clears the loaded map name.
// @retail 0x18edb0
void main_map_unload_caches(void)
{
	sound_cache_unload_map();
	texture_cache_dispose_from_old_map();
	geometry_cache_dispose_from_old_map();
	long local_0 = g_47ff38;
	if (local_0 == NONE)
	{
		g_47ff38 = language_from_console_setting(XGetLanguage());
		local_0 = g_47ff38;
	}
	s_main_game_string_table *local_1 = &((s_main_game_string_tables *)g_4e034c)->tables[local_0];
	if (local_1->loaded)
	{
		local_1->references = NULL;
		local_1->data = NULL;
		local_1->loaded = false;
	}
	if (g_510c20 && g_510c21)
	{
		physical_memory_flush(g_4e3b54);
		if (g_4e3b48)
			g_4e3b48->valid = false;
		if (g_4e3b4c)
			g_4e3b4c->valid = false;
		g_510c21 = false;
	}
	g_4ed294 = 3;
	strncpy(g_4ed298, "", sizeof(g_4ed298));
	g_4ed298[sizeof(g_4ed298) - 1] = 0;
}
#pragma inline_depth(255)

struct s_saved_game_header
{
	long version;
	char type;
	byte unknown05[0x12c - 5];
	bool flag12c;
};

// Selects the memory stage from the game type, simulation mode, cooperative play flag and online status.
// @retail 0x18eeb0
long game_memory_select_stage(s_saved_game_header const *header)
{
	long result = 1;

	if (header && header->version == 1 && !(header->type >= 4 && header->type <= 5))
	{
		if (online_logon_connected())
		{
			result = (header->flag12c != 0) + 2;
		}
		else
		{
			result = (header->flag12c != 0) + 4;
		}
	}
	return result;
}

struct s_callback_pair
{
	void (*dispose)(void);
	void (__stdcall *initialize)(long stage);
};

extern s_callback_pair g_453c00[8];
long g_4ed290;

// Replaces the memory stage and restarts its subsystems when the requested game needs a different stage.
// @retail 0x18ef00
void game_memory_switch_stage(s_saved_game_header const *header)
{
	long stage = game_memory_select_stage(header);

	if (g_4ed290 != stage)
	{
		long i;

		if (g_4ed290 > 0)
		{
			for (i = 0; i < sizeof(g_453c00) / sizeof(g_453c00[0]); i++)
			{
				if (g_453c00[i].dispose)
				{
					g_453c00[i].dispose();
				}
			}
			g_global_f9ae07.field_0--;
		}
		physical_memory_begin_nested_heap();
		g_4ed290 = stage;
		for (i = 0; i < sizeof(g_453c00) / sizeof(g_453c00[0]); i++)
		{
			if (g_453c00[i].initialize)
			{
				g_453c00[i].initialize(stage);
			}
		}
	}
}
/* the options a game starts with (0x1118 bytes) */
struct s_game_options
{
	long field_0_2;
	byte unknown04;
	bool flag05;
	byte unknown06[0x1c - 6];
	char field_1c_2[0x104];
	byte unknown120[0x264 - 0x120];
	long difficulty;
	byte unknown268[0x1118 - 0x268];
};

struct s_session_options;
void game_options_set_defaults(s_game_options *options);
void __stdcall session_options_add_local_players(long count, s_session_options *options);
void __stdcall window_manager_open_initial_screen(long value);
void main_request_map_change(s_game_options const *options);

#pragma inline_depth(0)
// Queues the main menu map or opens the requested screen immediately if that map is already running.
// @retail 0x18f1c0
void __stdcall main_menu_request(long reason)
{
	s_game_options options;
	if (!g_4e6948 || !g_4e6948->flag1120 || g_4e6948->state != 3)
	{
		game_options_set_defaults(&options);
		options.field_0_2 = 3;
		strncpy(options.field_1c_2, "scenarios\\ui\\mainmenu\\mainmenu", sizeof(options.field_1c_2));
		options.field_1c_2[sizeof(options.field_1c_2) - 1] = 0;
		options.difficulty = reason;
		session_options_add_local_players(1, (s_session_options *)&options);
		main_request_map_change(&options);
	}
	else
	{
		window_manager_open_initial_screen(reason);
	}
}
#pragma inline_depth(255)

/* main_requests.cpp */
extern bool g_4ed39d;
extern bool g_4ed39e;
extern dword g_4ed3a0;
s_game_options g_4ed3a8;

void network_session_manager_reset(void);

// Queues a map load or unload, records the request time and resets the network session when needed.
// @retail 0x18e790
void main_request_map_change(s_game_options const *options)
{
	if (options)
	{
		g_4ed3a8 = *options;
	}
	g_4ed39e = options == NULL;
	g_4ed39d = true;
	g_4ed3a0 = GetTickCount();

	if (g_527330.initialized && (g_527330.state == 3 || g_527330.state == 8))
	{
		if (options)
		{
			if (options->flag05)
			{
				return;
			}
			if (options->field_0_2 == 3 && options->difficulty >= 2 && options->difficulty <= 6)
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

// Sets up the main menu map with one local player and the supplied reason for opening it.
// @retail 0x18f170
void main_menu_build_game_options(s_game_options *options, long value)
{
	game_options_set_defaults(options);
	options->field_0_2 = 3;
	string_copy_bounded(options->field_1c_2, "scenarios\\ui\\mainmenu\\mainmenu", sizeof(options->field_1c_2));
	options->difficulty = value;
	session_options_add_local_players(1, (s_session_options *)options);
}

struct s_string_table;
bool string_table_load(s_string_table *table);
void animation_cache_activate(void);
void geometry_cache_initialize_for_new_map(void);
void texture_cache_load_shared_data(void);
extern bool g_4e647b;
extern bool g_4e6479;
extern long g_4e6470;
extern long g_4e6488;
extern s_record_pool *g_502104;

// Initializes caches and localized strings unless reused, then records the name of the loaded map.
// @retail 0x18ec60
void main_map_activate_caches(bool keep, char const *map_name)
{
	if (!keep)
	{
		animation_cache_activate();
		string_table_load((s_string_table *)&((s_main_game_string_tables *)g_4e034c)->tables[current_language()]);
		geometry_cache_initialize_for_new_map();
		g_4e647b = false;
		g_4e6479 = false;
		g_4e6470 = 0;
		g_4e6488 = 4;
		texture_cache_load_shared_data();
		texture_cache_initialize_for_new_map();
		s_record_pool *data = g_502104;
		data->valid = true;
		record_pool_release_all(data);
	}
	g_4ed294 = 2;
	string_copy_bounded(g_4ed298, map_name, sizeof(g_4ed298));
}

