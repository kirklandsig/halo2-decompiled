// @flags /O2 /Ob1 /arch:SSE /Gr /GL-
/* Undo simulation_begin_map when leaving a map or rebuilding the simulation after a load.
   It is in a file of its own to match the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_view_records.h"
#include "simulation_map_dispose.h"
#include "player_lifecycle.h"
#include "game_results_record_and_updates.h"
#include "simulation_world_and_updates.h"
#include "session_channel_observer.h"

CHECK_OFFSET(s_network_observer, owners, 0x14);
CHECK_SIZE(s_network_observer_owner, 0x24);

// A map restart keeps the watcher, world and results intact. Otherwise unregister the watcher as the
// observer's simulation channel owner before disposing of the world and closing unfinished results.
// Reading the watcher twice matches the original's code.
// @retail 0x67f60
void simulation_leave_map(void)
{
	if (!g_main_map_restart_in_progress)
	{
		s_simulation_world_owner *watcher = (s_simulation_world_owner *)g_simulation_session_tracker;
		s_network_observer **monitor = &((s_simulation_world_owner *)g_simulation_session_tracker)->channel_monitor;
		if (*monitor)
		{
			(*monitor)->owners[_simulation_channel_owner].active = 0;
			*monitor = 0;
		}
		watcher->session = 0;
		watcher->world = 0;
		simulation_world_dispose((c_simulation_world_state *)g_simulation_shared_game);
		game_results_finish_incomplete();
	}
}
