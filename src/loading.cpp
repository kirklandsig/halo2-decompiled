// @flags /O2 /arch:SSE /Gr
/* The game copies maps from disc to the utility drive ahead of play.
   If a needed map is still missing, the loading screen keeps the network session
   running while the game waits for the copy. */

#include "base_definitions.h"
#include "campaign_map_path.h"
#include "globals.h"
#include "main_globals.h"
#include <xtl.h>
#include "cache_copy_globals.h"

#include "cache_copy_requests.h"
#include "cache_copy_state_machine.h"
#include "map_transfer_status.h"
#include "render_device.h"
#include "player_slot_state.h"
#include "frustum_projection.h"
#include "movie_player.h"
#include "user_interface_attract_mode.h"
#include "input_gamepads.h"
#include "main_frame_timing.h"
#include "link_endpoints_and_routes.h"
#include "network_frame.h"
#include "render_frame_views.h"
#include "loading_progress_frame.h"
#include "link_connection.h"

/* A map stays unavailable after three failed copy attempts. */
enum
{
	_map_location_none = 0,
	_map_location_queued,
	_map_location_copying,
	_map_location_cached,
	_map_location_failed
};

struct s_map_load_request
{
	char const *map_name;
	long priority;
	bool copy_only;
};

struct s_loading_scenario_view
{
	byte unknown00[0x10];
	short type;
};

struct s_network_session_state_view
{
	byte unknown00[0x741c];
	long session_state;
};

class c_network_game_session
{
public:
	bool get_map_selection(long *a, long *b, byte **c);
};

char const *g_map_shared_path = g_map_shared_path_literal;
char const *g_map_campaign_shared_path = g_map_campaign_shared_path_literal;
char const *g_map_main_menu_path = "scenarios\\ui\\mainmenu\\mainmenu";
char const *g_map_introduction_path = g_map_introduction_path_literal;

char const *g_loading_awaited_map_name;

#if !GAME_BUILD
// The PC version stores this timer in the gamepad record so input_gamepad_state_initialize
// clears both together.
extern dword g_input_gamepad_change_grace_start_time;
#endif

// The main menu and shared map come first. In the menu or with no scenario loaded, selecting
// level 1 gives the introduction priority over the shared campaign map unless a session supplies a map.
// If the introduction is already queued, map_load_request_update leaves its priority unchanged.
// @retail 0x163680
bool map_load_request_get(s_map_load_request *request)
{
	s_loading_scenario_view *scenario = (s_loading_scenario_view *)g_scenario;
	bool should_cache_intro = player_slots_get_campaign_level() == 1;
	bool has_scenario = scenario != NULL;
	bool is_main_menu = false;
	bool is_campaign = false;
	long location = map_location_get(g_map_introduction_path);
	s_network_session_state_view *session = NULL;
	s_map_load_request result;

	if (network_session_manager_get_active(&session) && session->session_state > 2 && session->session_state <= 8)
	{
		long a;
		long b;
		byte *c;

		if (((c_network_game_session *)session)->get_map_selection(&a, &b, &c))
		{
			should_cache_intro = false;
		}
	}
	if (has_scenario)
	{
		short type = scenario->type;

		is_main_menu = type == 2;
		is_campaign = type == 0;
	}

	result.copy_only = true;
	result.map_name = NULL;
	result.priority = 0;
	if (map_location_get(g_map_main_menu_path) == _map_location_none)
	{
		result.map_name = g_map_main_menu_path;
		result.priority = 6;
	}
	else if (map_location_get(g_map_shared_path) == _map_location_none)
	{
		result.map_name = g_map_shared_path;
		result.priority = 5;
	}
	else
	{
		if ((is_main_menu || !has_scenario) && should_cache_intro &&
			(location == _map_location_none || location == _map_location_queued))
		{
			result.map_name = g_map_introduction_path;
			result.priority = 4;
		}
		else if (is_main_menu && !should_cache_intro && cache_copy_priority(g_map_introduction_path) == 4)
		{
			// The introduction can finish at low priority once the menu no longer needs it.
			result.map_name = g_map_introduction_path;
			result.copy_only = should_cache_intro;
			result.priority = 0;
		}
		else if (map_location_get(g_map_campaign_shared_path) == _map_location_none)
		{
			result.map_name = g_map_campaign_shared_path;
			result.priority = 3;
		}
		else
		{
			char const *name = NULL;

			if (is_campaign)
			{
				name = campaign_get_next_map_path();
			}
			else if (is_main_menu && !bink_playback_has_open_movie())
			{
				name = player_slots_campaign_level_path();
			}
			if (name)
			{
				result.map_name = name;
				result.priority = 0;
			}
		}
	}

	if (request)
	{
		*request = result;
	}

	return result.map_name != NULL;
}

/* The separate calls from main_loop_run_frame and map_request_and_wait match the original's code. */
__declspec(noinline) void map_load_request_update(void);

// A copy_only request applies only to a missing map. Other requests can change the priority
// of a queued or active copy.
// @retail 0x163820
void map_load_request_update(void)
{
	s_map_load_request request;

	if (map_load_request_get(&request))
	{
		if (request.copy_only)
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

#if GAME_BUILD
/* The two steps of cache_copy_advance that copy a map's data, a piece at a time. */
enum
{
	_copy_step_ask_for_piece = 11,
	_copy_step_take_piece = 12
};

static bool map_copy_is_in_data(void)
{
	return g_cache_copy_globals.state == _copy_step_ask_for_piece || g_cache_copy_globals.state == _copy_step_take_piece;
}

// The copy's step for one picture. A piece of data takes two steps, and a PC's disk is done with it long before
// the next picture. So in the menus the step that ends a piece asks for the next one at once.
void map_copy_advance_for_picture(void)
{
	s_loading_scenario_view *scenario = (s_loading_scenario_view *)g_scenario;
	bool in_menus = !scenario || scenario->type == 2;
	bool piece_came = g_cache_copy_globals.state == _copy_step_take_piece;

	cache_copy_advance();
	if (in_menus && piece_came && map_copy_is_in_data())
	{
		cache_copy_advance();
	}
}
#endif

// A queued map keeps the copier busy even between transfers.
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

static inline bool loading_bink_playing(void)
{
	return g_movie_player_state.movie && g_movie_player_state.initialized;
}

/* While the intro plays, the game processes network traffic and draws the interface over the movie. */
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

#if GAME_BUILD
/* A picture waits for the display, and the copy would wait with it. So most of the 16 milliseconds between two
   pictures belong to a map's data alone. The other steps, and so a new try after a fault, keep the original's
   pace of one a picture. */
static void loading_progress_frame_draw_when_due(real progress, bool asked_for_piece)
{
	dword const milliseconds_for_data = 12;
	static dword last_picture_time;
	dword const elapsed = GetTickCount() - last_picture_time;

	// With no buffer there is no disk work to wake us. Try again after the picture.
	if (!map_copy_is_in_data() || (asked_for_piece && !g_cache_copy_globals.buffer) || elapsed >= milliseconds_for_data)
	{
		loading_progress_frame_draw(progress);
		last_picture_time = GetTickCount();
	}
	else if (!g_cache_copy_globals.done)
	{
		port_copy_wait(&g_cache_copy_globals.done, milliseconds_for_data - elapsed);
	}
}
#endif

/* Inlining cache_copy_priority only in map_request_and_wait matches the original's code. */
static inline long cache_copy_priority_inlined(char const *map_name)
{
	long result = cache_copy_current_priority(map_name);

	if (result == NONE)
	{
		result = cache_copy_queued_priority(map_name);
	}
	return result;
}

// Modes 0 and 1 request a minimum priority of 0 or 1 and return immediately.
// All other modes request at least priority 2 and show the intro or copy progress while waiting.
// Only mode 2 returns false after three failed attempts to copy the map.
// @retail 0x163890
bool __stdcall map_request_and_wait(char const *map_name, long mode)
{
	volatile bool result = true;
	long location = map_location_get(map_name);

	if (location != _map_location_cached && location != _map_location_failed)
	{
		bool wait = false;
		long priority;

		switch (mode)
		{
		case 0:
			priority = 0;
			break;
		case 1:
			priority = 1;
			break;
		default:
			priority = 2;
			wait = true;
			break;
		}
		if (cache_copy_priority_inlined(map_name) < priority)
		{
			map_copy_request(map_name, priority);
		}
		if (wait)
		{
			g_loading_awaited_map_name = map_name;
			if (main_globals.intro_movie_pending)
			{
				char path[256];

				if (g_input_globals.initialized)
				{
					input_update_device_changes();
				}
				path[0] = 0;
				if (attract_mode_movie_path(path, "intro"))
				{
					bink_playback_open_movie(path, 0x3c6);
				}
				main_globals.intro_movie_pending = false;
			}
			do
			{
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
				map_load_request_update();
				// A request of equal or higher priority can displace the awaited map from the queue.
				if (map_location_get(map_name) == _map_location_none)
				{
					map_copy_request(map_name, priority);
				}
#if GAME_BUILD
				bool const asked_for_piece = g_cache_copy_globals.state == _copy_step_ask_for_piece;
#endif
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
#if GAME_BUILD
					loading_progress_frame_draw_when_due(progress, asked_for_piece);
#else
					loading_progress_frame_draw(progress);
#endif
				}
				location = map_location_get(map_name);
			}
			while (location == _map_location_copying || location == _map_location_queued || location == _map_location_none);

			g_input_gamepad_change_grace_start_time = GetTickCount();
			input_update_all();
			// Once the wait ends, the player can skip the rest of the intro.
			g_movie_player_state.can_skip = 1;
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
	if (mode == 2 && location == _map_location_failed)
	{
		result = false;
	}

	return result;
}

// The progress code is 0 for a missing map, 1 for a queued or active copy, 2 for a cached map
// and 3 after three failed attempts.
// @retail 0x163b20
long map_location_progress_get(char const *map_name)
{
	long result;

	switch (map_location_get(map_name))
	{
	case _map_location_none:
		result = 0;
		break;
	case _map_location_queued:
		result = 1;
		break;
	case _map_location_copying:
		result = 1;
		break;
	case _map_location_cached:
		result = 2;
		break;
	case _map_location_failed:
		result = 3;
		break;
	default:
		__assume(0);
	}
	return result;
}

// A missing map counts as pending even before it enters the queue. Three failed copies end the wait.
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
