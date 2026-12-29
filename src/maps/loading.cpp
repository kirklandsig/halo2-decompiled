// @flags /O2 /arch:SSE /Gr
/* The game copies maps from disc to the hard disk ahead of play.
   Start at map_load_request_get to see how the game chooses the next background copy.
   map_copy_request_by_mode handles a request for a particular map. If the game must wait for
   the copy, a movie or progress screen keeps the network session running. */

#include "base_definitions.h"
#include "campaign_map_path.h"
#include "globals.h"
#include "main_globals.h"
#include <xtl.h>
#include "cache_copy_globals.h"
#include "cache_copy_requests.h"
#include "cache_copy_state_machine.h"
#include "map_transfer_status.h"
#include "map_copy_signal.h"
#include "render_device.h"
#include "party_and_match_sessions.h"
#include "player_slot_state.h"
#include "movie_player.h"
#include "user_interface_attract_mode.h"
#include "input_gamepads.h"
#include "main_frame_timing.h"
#include "link_endpoints_and_routes.h"
#include "network_frame.h"
#include "render_frame_views.h"
#include "loading_progress_frame.h"
#include "link_connection.h"
#include "map_types.h"
#include "network_session_records.h"
#include "loading.h"
#include "gamepad_change_grace.h"
#include "map_copy_pace.h"
#include "port_differences.h"

/* The map to copy next. */
struct s_map_load_request
{
	char const *map_name;
	long priority;                        /* e_map_copy_priority */
	bool only_if_missing;                 /* leave a copy that is already asked for as it is */
};

char const *g_map_shared_path = g_map_shared_path_literal;
char const *g_map_campaign_shared_path = g_map_campaign_shared_path_literal;
char const *g_map_main_menu_path = "scenarios\\ui\\mainmenu\\mainmenu";
char const *g_map_introduction_path = g_map_introduction_path_literal;

char const *g_loading_awaited_map_name;

// Chooses the map for the next background copy and returns whether there is one. map_load_request_update decides
// whether to ask for the copy. The introduction is the map of the first level, not the intro movie.
// In the main menu, if the remembered level differs from the default or a live session has a map,
// a queued or active copy at introduction priority drops to the lowest priority.
// Another map can then take its place in the queue or interrupt its copy.
// @retail 0x163680
bool map_load_request_get(s_map_load_request *request)
{
	s_loaded_scenario *scenario = g_scenario;
	bool prioritize_intro = player_slots_get_campaign_level() == k_default_campaign_level;
	bool has_scenario = scenario != NULL;
	bool is_main_menu = false;
	bool is_campaign = false;
	long intro_location = map_location_get(g_map_introduction_path);
	c_network_game_session *session = NULL;
	s_map_load_request result;

	// A live session with a map removes the introduction's special priority.
	if (network_session_manager_get_active((s_network_session_state_view **)&session) &&
		SESSION_STATE_IS_LIVE(session->state))
	{
		long campaign_id;
		long map_id;
		byte *scenario_path;

		if (session->get_map_selection(&campaign_id, &map_id, &scenario_path))
		{
			prioritize_intro = false;
		}
	}
	if (has_scenario)
	{
		short type = scenario->type;

		is_main_menu = type == _map_type_main_menu;
		is_campaign = type == _map_type_campaign;
	}

	// Request the main menu and the shared map before considering the introduction.
	result.only_if_missing = true;
	result.map_name = NULL;
	result.priority = _map_copy_priority_next_level;
	if (map_location_get(g_map_main_menu_path) == _map_location_none)
	{
		result.map_name = g_map_main_menu_path;
		result.priority = _map_copy_priority_main_menu;
	}
	else if (map_location_get(g_map_shared_path) == _map_location_none)
	{
		result.map_name = g_map_shared_path;
		result.priority = _map_copy_priority_shared;
	}
	else
	{
		// When the first level is selected, copy the introduction before the shared campaign map.
		if ((is_main_menu || !has_scenario) && prioritize_intro &&
			(intro_location == _map_location_none || intro_location == _map_location_queued))
		{
			result.map_name = g_map_introduction_path;
			result.priority = _map_copy_priority_introduction;
		}
		else if (is_main_menu && !prioritize_intro && cache_copy_priority(g_map_introduction_path) ==
			_map_copy_priority_introduction)
		{
			// Clear only_if_missing so even a queued or active introduction gets the lower priority.
			result.map_name = g_map_introduction_path;
			result.only_if_missing = prioritize_intro;
			result.priority = _map_copy_priority_next_level;
		}
		else if (map_location_get(g_map_campaign_shared_path) == _map_location_none)
		{
			result.map_name = g_map_campaign_shared_path;
			result.priority = _map_copy_priority_campaign_shared;
		}
		else
		{
			// During play look ahead one level. In the menu use the selected level.
			char const *level_path = NULL;

			if (is_campaign)
			{
				level_path = campaign_get_next_map_path();
			}
			else if (is_main_menu && !bink_playback_has_open_movie())
			{
				level_path = player_slots_campaign_level_path();
			}
			// As in the original, even the empty string for a missing level counts as a path.
			if (level_path)
			{
				result.map_name = level_path;
				result.priority = _map_copy_priority_next_level;
			}
		}
	}

	if (request)
	{
		*request = result;
	}

	return result.map_name != NULL;
}

/* Requests the next background map copy. The separate calls from main_loop_run_frame and
   map_copy_request_by_mode match the original's code. */
__declspec(noinline) void map_load_request_update(void);

// Requests the next background map copy. With only_if_missing set, a queued or active copy keeps its priority.
// map_load_request_get clears only_if_missing to lower the introduction's priority.
// @retail 0x163820
void map_load_request_update(void)
{
	s_map_load_request request;

	if (map_load_request_get(&request))
	{
		if (request.only_if_missing)
		{
			if (map_location_get(request.map_name) == _map_location_none)
			{
				map_copy_request(request.map_name, request.priority);
			}
		}
		else
		{
			map_copy_request(request.map_name, request.priority);
		}
	}
}

// Returns whether the copier has nothing to do. A queued map keeps it busy even between transfers.
// @retail 0x163870
bool map_copy_is_idle(void)
{
	bool result = true;

	if (cache_copy_is_pending(NULL))
	{
		result = false;
	}
	return result;
}

// Returns whether a movie is open. The wait loop tests for one inline to match the original's code.
// The choice of the background copy calls bink_playback_has_open_movie.
static inline bool loading_bink_playing(void)
{
	return g_movie_player_state.movie && g_movie_player_state.initialized;
}

// Runs one frame of the network and the interface while the movie plays. Packets in one batch share a timestamp.
static __forceinline void loading_screen_idle(void)
{
	if (g_network_subsystems_running)
	{
		g_network_time_is_fixed = 1;
		g_network_time_fixed_value = GetTickCount();
		network_link_receive(g_network_packet_transport);
		g_network_time_is_fixed = 0;
		g_network_time_fixed_value = GetTickCount();
	}
	network_update_services();
	network_send_frame_updates();
	render_draw_interface_only();
	main_time_wait_for_vblank();
	back_buffer_swap(0, 0);
}

/* Returns the priority of the map's copy, in progress or queued, or NONE if there is none. Inlining
   cache_copy_priority only in map_copy_request_by_mode matches the original's code. */
static inline long cache_copy_priority_inlined(char const *map_name)
{
	long result = cache_copy_current_priority(map_name);

	if (result == NONE)
	{
		result = cache_copy_queued_priority(map_name);
	}
	return result;
}

// Requests a map copy at the priority set by the mode and returns true unless a required copy has failed
// after the last attempt. Background and soon requests return true immediately even if refused.
// While waiting for a copy, the game shows the intro or a progress screen.
// @retail 0x163890
bool __stdcall map_copy_request_by_mode(char const *map_name, long mode)
{
	// Keep the return value in its stack slot across the wait.
	volatile bool result = true;
	long location = map_location_get(map_name);

	if (location != _map_location_cached && location != _map_location_failed)
	{
		bool wait = false;
		long priority;

		switch (mode)
		{
		case _map_request_in_background:
			priority = _map_copy_priority_next_level;
			break;
		case _map_request_soon:
			priority = _map_copy_priority_soon;
			break;
		default:
			priority = _map_copy_priority_waited_for;
			wait = true;
			break;
		}
		// Request the copy if none is pending, or raise its priority if this request is more urgent.
		if (cache_copy_priority_inlined(map_name) < priority)
		{
			map_copy_request(map_name, priority);
		}

		if (wait)
		{
			// The simulation watcher uses this name to report that it is waiting for a map.
			g_loading_awaited_map_name = map_name;

			// Try the intro just once, even if its movie file is missing.
			if (main_globals.intro_movie_pending)
			{
				char path[k_movie_path_length];

				if (g_input_globals.initialized)
				{
					input_update_device_changes();
				}
				path[0] = 0;
				if (attract_mode_movie_path(path, "intro"))
				{
					bink_playback_open_movie(path, k_loading_intro_movie_flags);
				}
				main_globals.intro_movie_pending = false;
			}
			// The copy advances between pictures as disk operations finish.
			do
			{
				// Show progress only for the map that blocked the load.
				real progress = 0.0f;
				long current = map_location_get(map_name);

				if (current == _map_location_cached)
				{
					progress = 1.0f;
				}
				else if (current == _map_location_copying)
				{
					if (map_names_equal(g_cache_copy_globals.path, map_name))
					{
						cache_copy_is_pending(&progress);
					}
				}
				else
				{
					progress = 0.0f;
				}

				// The next background copy can displace the awaited map from the only waiting slot.
				// If it does, ask for the awaited map again.
				map_load_request_update();
				if (map_location_get(map_name) == _map_location_none)
				{
					map_copy_request(map_name, priority);
				}

				// Advance the copy between frames and give the disk thread a turn.
				PORT_ONLY(bool const was_in_copy_piece_state = g_cache_copy_globals.state == _cache_copy_state_copy_piece;)
				if (g_cache_copy_globals.done)
				{
					cache_copy_advance();
				}
				SwitchToThread();
				if (loading_bink_playing())
				{
					loading_screen_idle();
				}
				else
				{
					PORT_OR_CONSOLE(
						loading_progress_draw_when_due(progress, was_in_copy_piece_state, loading_progress_frame_draw),
						loading_progress_frame_draw(progress));
				}
				location = map_location_get(map_name);
			}
			while (location == _map_location_copying || location == _map_location_queued ||
				location == _map_location_none);

			// Restart the gamepad-change grace period, poll input and let the player skip the rest of the intro.
			g_input_gamepad_change_grace_start_time = GetTickCount();
			input_update_all();
			g_movie_player_state.loader_allows_skip = 1;
			while (loading_bink_playing())
			{
				input_update_all();
				bink_playback_poll_frame_and_skip(false);
				loading_screen_idle();
			}
			g_loading_awaited_map_name = NULL;
			location = map_location_get(map_name);
		}
	}
	if (mode == _map_request_wait_required && location == _map_location_failed)
	{
		result = false;
	}

	return result;
}

// Reports whether the map copy is missing, pending, ready or failed.
// A queued copy and one already reading from disc both count as pending.
// @retail 0x163b20
long map_copy_state_get(char const *map_name)
{
	long result;

	switch (map_location_get(map_name))
	{
	case _map_location_none:
		result = _map_copy_missing;
		break;
	case _map_location_queued:
		result = _map_copy_pending;
		break;
	case _map_location_copying:
		result = _map_copy_pending;
		break;
	case _map_location_cached:
		result = _map_copy_ready;
		break;
	case _map_location_failed:
		result = _map_copy_failed;
		break;
	default:
		__assume(0);
	}
	return result;
}

// Returns whether the next campaign map still has to be copied. A missing map counts as pending even before it
// enters the queue. Three failed copies end the wait.
// @retail 0x163b60
bool campaign_next_map_is_pending(void)
{
	bool result = false;
	char const *map_name = campaign_get_next_map_path();

	if (map_name)
	{
		switch (map_location_get(map_name))
		{
		case _map_location_cached:
			result = false;
			break;
		case _map_location_failed:
			result = false;
			break;
		case _map_location_none:
			result = true;
			break;
		case _map_location_queued:
			result = true;
			break;
		case _map_location_copying:
			result = true;
			break;
		default:
			__assume(0);
		}
	}
	return result;
}
