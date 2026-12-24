// @flags /O2 /Ob1 /arch:SSE /Gr /GL-
/* What the simulation of a network game does when the game leaves a map. It is in a file of its own to match
   the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_view_records.h"

extern bool g_main_map_restart_in_progress;
void game_results_finish_incomplete(void);
void __stdcall simulation_world_dispose(c_simulation_world_state *world);

// A map restart keeps the watcher, world and results intact. Otherwise the watcher disconnects from
// the network observer, session and world before the world is disposed of and incomplete results are closed.
// Reading the watcher twice matches the original's code.
// @retail 0x67f60
void simulation_leave_map(void)
{
	if (!g_main_map_restart_in_progress)
	{
		s_simulation_world_owner *watcher = (s_simulation_world_owner *)g_simulation_session_tracker;
		byte **link = (byte **)((s_simulation_world_owner *)g_simulation_session_tracker)->observer;
		if (*link)
		{
			// Clear the observer's pointer back to the watcher.
			*(long *)(*link + 0x80) = 0;
			*link = 0;
		}
		watcher->session = 0;
		watcher->world = 0;
		simulation_world_dispose((c_simulation_world_state *)g_simulation_shared_game);
		game_results_finish_incomplete();
	}
}
