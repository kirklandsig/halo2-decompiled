// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "party_and_match_sessions.h"
#include <xtl.h>

struct s_game_options_map_path
{
	byte field_0[0x1c];
	char field_1c[1];
};

bool g_4e9bbc;
dword g_4e9bc0;
/* the main loop's request flag at 0x547f29 (main_globals + 1, include/main_globals.h) */
#include "main_globals.h"
#define g_547f29 (main_globals.unknown29)
extern bool g_51ea00;
extern bool g_4ed39d;
extern bool g_4ed39e;
extern dword g_4ed3a0;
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
	char const *local_1 = arg_0->field_1c;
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
		g_4e9bbc = true;
		g_4e9bc0 = GetTickCount();
		main_map_enter_loading_state(false);
		if (cache_files_load_map(local_1))
		{
			map_construct_physics_shapes();
			main_map_activate_caches(false, local_1);
			local_0 = true;
			g_4e9bbc = false;
			return true;
		}
		else
			main_map_release_memory_stage(false);
		g_4e9bbc = false;
		break;
	case 4:
	local_3:
		g_51ea00 = true;
		g_547f29 = true;
		g_4ed39e = true;
		g_4ed39d = true;
		g_4ed3a0 = GetTickCount();
		if (g_527330.initialized && (g_527330.state == 3 || g_527330.state == 8))
			network_session_manager_reset();
		break;
	default:
		__assume(0);
	}
	return local_0;
}
#pragma inline_depth(255)
