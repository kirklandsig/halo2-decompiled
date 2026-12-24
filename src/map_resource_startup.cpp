// @flags /O2 /Ob1 /arch:SSE /Gr
/* The main loop loads the map named in the game options. Once the tags are in memory, it builds
   the physics shapes and starts the resource caches for that map. */

#include "base_definitions.h"
#include "party_and_match_sessions.h"
#include <xtl.h>

struct s_game_options_map_path
{
	byte field_0[0x1c];
	char map_path[1];
};

bool g_main_map_load_in_progress;
dword g_main_map_load_start_time;

#include "main_globals.h"
extern bool g_disc_error_active;
extern bool g_main_map_change_pending;
extern bool g_main_map_unload_requested;
extern dword g_main_map_change_request_time;
long map_location_get(char const *map_name);
bool __stdcall main_wait_for_map_copy(char const *map_name);
void main_map_enter_loading_state(bool keep);
bool cache_files_load_map(char const *map_name);
void map_construct_physics_shapes(void);
void main_map_activate_caches(bool keep, char const *map_name);
void main_map_release_memory_stage(bool unload);
void network_session_manager_reset(void);

// The pragma and separate wait cases match the original code.
#pragma inline_depth(0)
// The loader waits for a copy unless the map is already cached or has failed three times.
// A copy failure requests an unload. A failure reading the cached map releases its memory stage.
// @retail 0x18eaa0
bool main_load_from_options(s_game_options_map_path const *options)
{
	volatile bool loaded = false;
	char const *map_name = options->map_path;
	switch (map_location_get(map_name))
	{
	// The map can be absent (0), queued (1) or already being copied (2).
	case 0:
		if (!main_wait_for_map_copy(map_name)) goto copy_failed;
		goto load_cached_map;
	case 1:
		if (!main_wait_for_map_copy(map_name)) goto copy_failed;
		goto load_cached_map;
	case 2:
		if (!main_wait_for_map_copy(map_name)) goto copy_failed;
	case 3:
	load_cached_map:
		g_main_map_load_in_progress = true;
		g_main_map_load_start_time = GetTickCount();
		main_map_enter_loading_state(false);
		if (cache_files_load_map(map_name))
		{
			map_construct_physics_shapes();
			main_map_activate_caches(false, map_name);
			loaded = true;
			g_main_map_load_in_progress = false;
			return true;
		}
		else
			main_map_release_memory_stage(false);
		g_main_map_load_in_progress = false;
		break;
	case 4:
	copy_failed:
		g_disc_error_active = true;
		main_globals.has_load_error = true;
		g_main_map_unload_requested = true;
		g_main_map_change_pending = true;
		g_main_map_change_request_time = GetTickCount();
		// States 3 and 8 mean a game or a match is in progress.
		if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == 3 || g_session_lifecycle_state.state == 8))
			network_session_manager_reset();
		break;
	default:
		__assume(0);
	}
	return loaded;
}
#pragma inline_depth(255)
