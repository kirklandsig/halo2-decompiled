// @flags /O2 /Ob1 /arch:SSE /Gr /GL-
/* Ends the simulation of a map. This undoes simulation_begin_map when the game leaves a map or rebuilds the simulation
   after a load. The function is in a file of its own to match the original's code. */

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

// Disconnects the watcher, disposes of the simulation world and closes unfinished results when leaving a map.
// A map restart keeps all three intact.
// The watcher (g_simulation_session_tracker) follows the members of the network session for the world. Disconnecting it
// clears the pointer to it in the network observer, which keeps the channels to the other machines, and its own links
// to the observer, the session and the world. Reading the watcher twice matches the original's code.
// @retail 0x67f60
void simulation_leave_map(void)
{
	if (!g_main_map_restart_in_progress)
	{
		s_simulation_world_owner *watcher = g_simulation_session_tracker;
		s_network_observer **observer = &g_simulation_session_tracker->observer;
		if (*observer)
		{
			(*observer)->owners[_simulation_channel_owner].channel_owner = 0;
			*observer = 0;
		}
		watcher->session = 0;
		watcher->world = 0;
		// The world methods use the class view of the shared simulation data.
		simulation_world_dispose((c_simulation_world_state *)g_simulation_shared_game);
		game_results_finish_incomplete();
	}
}
