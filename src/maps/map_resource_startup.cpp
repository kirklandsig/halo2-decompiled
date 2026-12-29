// @flags /O2 /Ob1 /arch:SSE /Gr
/* The main loop loads the map named in the game options. Once the tags are in memory, it builds
   the physics shapes and starts the resource caches for that map. */

#include "base_definitions.h"
#include "party_and_match_sessions.h"
#include <xtl.h>
#include "map_resource_startup.h"
#include "game_option_records.h"
#include "disc_error_overlay.h"
#include "main_requests.h"
#include "cache_copy_requests.h"
#include "main_map_copy_wait.h"
#include "main_map_resources.h"
#include "map_tags_and_load_progress.h"
#include "map_physics_shapes.h"

bool g_main_map_load_in_progress;
dword g_main_map_load_start_time;

#include "main_globals.h"

// The pragma and separate wait cases match the original code.
#pragma inline_depth(0)
// Loads the map named in the game options and returns true once its shapes are built and its caches are active.
// Waits for a copy to the cache if necessary. A copy failure requests an unload and resets an active game
// or match session. If the read fails, main_map_release_heap in main_map_resources.cpp
// frees the map heap and leaves the selected memory stage in place.
// @retail 0x18eaa0
bool main_load_from_options(s_game_options const *options)
{
	volatile bool loaded = false;
	char const *map_name = options->map_path;
	switch (map_location_get(map_name))
	{
	case _map_location_none:
		if (!main_wait_for_map_copy(map_name))
			goto copy_failed;
		goto load_cached_map;
	case _map_location_queued:
		if (!main_wait_for_map_copy(map_name))
			goto copy_failed;
		goto load_cached_map;
	case _map_location_copying:
		if (!main_wait_for_map_copy(map_name))
			goto copy_failed;
	case _map_location_cached:
	load_cached_map:
		// The start time excludes time spent copying the map. Nothing reads it or the flag set with it.
		// The first two false arguments rule out reuse of the heap and caches.
		// On failure, false releases just the heap because the caches are not active yet.
		g_main_map_load_in_progress = true;
		g_main_map_load_start_time = GetTickCount();
		main_map_enter_loading_state(false);
		if (cache_files_load_map(map_name))
		{
			// The map's tags supply the shapes for collision tests.
			map_construct_physics_shapes();
			main_map_activate_caches(false, map_name);
			loaded = true;
			g_main_map_load_in_progress = false;
			return true;
		}
		else
			main_map_release_heap(false);
		g_main_map_load_in_progress = false;
		break;
	case _map_location_failed:
	copy_failed:
		// A failed copy triggers the disc error overlay.
		g_disc_error_active = true;
		main_globals.has_load_error = true;
		g_main_map_unload_requested = true;
		g_main_map_change_pending = true;
		g_main_map_change_request_time = GetTickCount();
		if (g_session_lifecycle_state.initialized &&
			(g_session_lifecycle_state.state == _session_manager_state_in_game ||
				g_session_lifecycle_state.state == _session_manager_state_in_match))
			network_session_manager_reset();
		break;
	default:
		__assume(0);
	}
	return loaded;
}
#pragma inline_depth(255)
