// @flags /O2 /Ob1 /arch:SSE /Gr /GL-
/* What the simulation of a network game does when the game leaves a map. It is in a file of its own to match
   the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_view_records.h"

extern bool g_main_map_restart_in_progress;
void game_results_finish_incomplete(void);
void __stdcall simulation_world_dispose(c_simulation_world_state *world);

// Detaches the watcher, which follows the machines and players of the session, from its network observer,
// the session and the world, disposes of the world and closes the game results. A restart of the same map
// (g_main_map_restart_in_progress) leaves all of it alone. The watcher is read from its global twice to
// match the original's code.
// @retail 0x67f60
void simulation_leave_map(void)
{
	if (!g_main_map_restart_in_progress)
	{
		s_simulation_world_owner *watcher = (s_simulation_world_owner *)g_simulation_session_tracker;
		byte **link = (byte **)((s_simulation_world_owner *)g_simulation_session_tracker)->observer;
		if (*link)
		{
			// the observer's pointer back to the watcher
			*(long *)(*link + 0x80) = 0;
			*link = 0;
		}
		watcher->session = 0;
		watcher->world = 0;
		simulation_world_dispose((c_simulation_world_state *)g_simulation_shared_game);
		game_results_finish_incomplete();
	}
}
