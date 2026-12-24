// @flags /O2 /Ob1 /arch:SSE /Gr /GL-
/* SIMULATION_MAP_DISPOSE.CPP: the simulation watcher's teardown: it detaches the
   watcher from its network observer, clears its session and world, and
   disposes of the simulation world.
   Retail built it without LTCG: the watcher copy (`mov edx, eax`) is taken
   from the global's second load before the observer slot's address is
   formed (`add eax, 8`), and the clears store immediate zeros. That is what
   VC gives when the two loads of g_simulation_session_tracker are merged only after code
   generation, as for a global outside the LTCG image; with /GL the loads merge
   first, the slot's address folds into the stores and a zero register takes
   their place (55 bytes against 73, in src/simulation_world_and_updates.cpp). */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_view_records.h"

extern bool g_main_map_restart_in_progress;
void game_results_finish_incomplete(void);
void __stdcall simulation_world_dispose(c_simulation_world_state *world);

// Detaches the watcher from its observer, session and world, and disposes of the world.
// @retail 0x67f60
void simulation_leave_map(void)
{
	if (!g_main_map_restart_in_progress)
	{
		s_simulation_world_owner *watcher = (s_simulation_world_owner *)g_simulation_session_tracker;
		byte **link = (byte **)((s_simulation_world_owner *)g_simulation_session_tracker)->unknown08;
		if (*link)
		{
			*(long *)(*link + 0x80) = 0;
			*link = 0;
		}
		watcher->session = 0;
		watcher->world = 0;
		simulation_world_dispose((c_simulation_world_state *)g_simulation_shared_game);
		game_results_finish_incomplete();
	}
}
