// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds out how far this machine has loaded the selected map. The session interface tells the other machines.
   The function also takes the active session's playlist, which is called a hopper here. A player has a level in each
   playlist, so the playlist decides which level each local player shows. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "network_session_map_status.h"
#include "session_local_users.h"
#include "session_interface_globals.h"
#include "game_loop_status.h"
#include "loading.h"
#include "map_tags_and_load_progress.h"

// Returns true and puts the selected session in out if that session is open.
// A regular game uses the party. Matchmaking and matches use the match session.
// The manager selects neither while joining. The caller checks whether the session is live.
static __forceinline bool network_session_interface_get_active_session(c_network_game_session **out)
{
	long state = _session_manager_state_none;
	if (g_session_lifecycle_state.initialized)
		state = g_session_lifecycle_state.state;
	switch (state)
	{
	case _session_manager_state_pre_game:
	case _session_manager_state_start_game:
	case _session_manager_state_in_game:
	case _session_manager_state_post_game:
	{
		bool result = false;
		if (g_session_lifecycle_state.initialized)
		{
			c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.party_session;
			if (current->state)
			{
				*out = current;
				result = true;
			}
		}
		return result;
	}
	case _session_manager_state_matchmaking:
	case _session_manager_state_start_match:
	case _session_manager_state_in_match:
	case _session_manager_state_post_match:
	{
		bool result = false;
		if (g_session_lifecycle_state.initialized)
		{
			c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.match_session;
			if (current->state)
			{
				*out = current;
				result = true;
			}
		}
		return result;
	}
	}
	return false;
}

/* Updates this machine's map load status and refreshes local player ratings for matchmaking.
   The status describes the selected map alone. The percentage includes the maps it depends on.
   A missing map stays at _map_load_status_none on the tick that requests it. */
// @retail 0x65340
void network_session_interface_update_map_status(void)
{
	c_network_game_session *session = 0;
	long status = _map_load_status_none;
	real progress = 0.0f;
	long hopper_index = NONE;
	bool found = network_session_interface_get_active_session(&session);
	if (found && session && SESSION_STATE_IS_LIVE(session->state))
	{
		long campaign_id;
		long map_id;
		byte *scenario_path;
		if (session->get_map_selection(&campaign_id, &map_id, &scenario_path) &&
			map_id != NONE && scenario_path[0])
		{
			// The running game counts only if the path also matches.
			if (game_loop_running() && g_current_game->campaign_id == campaign_id &&
				g_current_game->map_id == map_id &&
				!strncmp((char const *)scenario_path, g_current_game->map_path, (int)k_map_path_length))
			{
				status = _map_load_status_in_game;
				progress = 1.0f;
			}
			else
			{
				long copy_state = map_location_progress_get((char const *)scenario_path);
				progress = map_load_get_progress(scenario_path, _map_load_progress_fraction,
					campaign_id == NONE ? _map_type_multiplayer : _map_type_campaign);
				switch (copy_state)
				{
				case _map_copy_pending:
					status = _map_load_status_copying;
					break;
				case _map_copy_ready:
					status = _map_load_status_ready;
					break;
				case _map_copy_failed:
					status = _map_load_status_failed;
					break;
				default:
					// The map is missing. This request mode queues the copy and does not wait for it.
					map_copy_request_by_mode((char const *)scenario_path, _map_request_soon);
					break;
				}
			}
		}
		// The playlist sets the displayed level even without a selected map.
		long session_hopper_index = NONE;
		if (SESSION_STATE_IS_LIVE(session->state))
			session_hopper_index = session->matchmaking_list_index;
		hopper_index = session_hopper_index;
	}
	g_network_session_interface_globals.map_load_status = status;
	g_network_session_interface_globals.map_load_percent = (long)(progress * 100.0f);
	g_network_session_interface_globals.matchmaking_list_index = hopper_index;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		if (g_network_session_interface_globals.users[i].valid)
			network_session_interface_update_ratings(i);
	}
}

