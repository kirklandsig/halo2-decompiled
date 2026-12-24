// @flags /O2 /Ob1 /arch:SSE /Gr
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
/* the main loop's request flag at 0x547f29 (main_globals + 1, include/main_globals.h) */
#include "main_globals.h"
extern bool g_disc_error_active;
extern bool g_main_map_change_pending;
extern bool g_main_map_unload_requested;
extern dword g_main_map_change_request_time;
long map_location_get(char const *arg_0);
bool __stdcall main_wait_for_map_copy(char const *arg_0);
void main_map_enter_loading_state(bool arg_0);
bool cache_files_load_map(char const *arg_0);
void map_construct_physics_shapes(void);
void main_map_activate_caches(bool arg_0, char const *arg_1);
void main_map_release_memory_stage(bool arg_0);
void network_session_manager_reset(void);

#pragma inline_depth(0)
// Waits for the map copy if needed, loads the map file and initializes physics shapes and caches.
// @retail 0x18eaa0
bool main_load_from_options(s_game_options_map_path const *arg_0)
{
	volatile bool local_0 = false;
	char const *local_1 = arg_0->map_path;
	switch (map_location_get(local_1))
	{
	case 0:
		if (!main_wait_for_map_copy(local_1)) goto local_3;
		goto local_2;
	case 1:
		if (!main_wait_for_map_copy(local_1)) goto local_3;
		goto local_2;
	case 2:
		if (!main_wait_for_map_copy(local_1)) goto local_3;
	case 3:
	local_2:
		g_main_map_load_in_progress = true;
		g_main_map_load_start_time = GetTickCount();
		main_map_enter_loading_state(false);
		if (cache_files_load_map(local_1))
		{
			map_construct_physics_shapes();
			main_map_activate_caches(false, local_1);
			local_0 = true;
			g_main_map_load_in_progress = false;
			return true;
		}
		else
			main_map_release_memory_stage(false);
		g_main_map_load_in_progress = false;
		break;
	case 4:
	local_3:
		g_disc_error_active = true;
		main_globals.has_load_error = true;
		g_main_map_unload_requested = true;
		g_main_map_change_pending = true;
		g_main_map_change_request_time = GetTickCount();
		if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == 3 || g_session_lifecycle_state.state == 8))
			network_session_manager_reset();
		break;
	default:
		__assume(0);
	}
	return local_0;
}
#pragma inline_depth(255)
