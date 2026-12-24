// @flags /O2 /arch:SSE /Gr
/* LOADING.CPP: the map the game wants next and the loading screen that waits
   for a map to be copied to the utility drive (0x163680..0x163b60; campaign_get_next_map_path,
   the multiplayer map named by the game options, is in frustum_projection.cpp).
   The map file states are cache_copy_requests.cpp's. */

#include "base_definitions.h"
#include "globals.h"
#include "main_globals.h"
#include <xtl.h>
#include "cache_copy_globals.h"

/* cache_copy_requests.cpp */
long map_location_get(char const *map_name);
long cache_copy_current_priority(char const *map_name);
long cache_copy_queued_priority(char const *map_name);
long cache_copy_priority(char const *map_name);
bool map_copy_request(char const *map_name, long priority);
bool map_names_equal(char const *map_name, char const *other_map_name);
bool cache_copy_advance(void);
bool cache_copy_is_pending(real *progress);


enum
{
	_map_location_none = 0,
	_map_location_queued,
	_map_location_copying,
	_map_location_open,
	_map_location_copied
};

/* the map to load next (163680) */
struct s_map_load_request
{
	char const *map_name;
	long priority;
	bool copy_only;
};

/* the scenario, as read here */
struct s_loading_scenario_view
{
	byte unknown00[0x10];
	short type;
};

/* the network session (network_session_records.h), as read here */
struct s_network_session_state_view
{
	byte unknown00[0x741c];
	long session_state;
};

class c_network_game_session
{
public:
	bool get_values_4d08(long *a, long *b, byte **c);
};

bool network_session_manager_get_active(s_network_session_state_view **out);
long player_slots_get_campaign_level(void);
char const *player_slots_campaign_level_path(void);
char *campaign_get_next_map_path();
bool bink_playback_has_open_movie(void);
void bink_playback_poll_frame_and_skip(bool synchronous);
void bink_playback_open_movie(char const *name, dword flags);
bool attract_mode_movie_path(char *path, char const *name);
void input_update_all(void);
void input_update_device_changes(void);
void main_time_wait_for_vblank(void);
class c_packet_link;
void network_link_receive(c_packet_link *link);
void network_update_services(void);
void network_send_frame_updates(void);
void render_draw_interface_only(void);
void back_buffer_swap(long a, long b);
void loading_progress_frame_draw(real progress);

/* the maps the game keeps on the utility drive */
extern char const g_map_introduction_path_literal[];
extern char const g_map_campaign_shared_path_literal[];
extern char const g_map_shared_path_literal[];

char const *g_map_shared_path = g_map_shared_path_literal;
char const *g_map_campaign_shared_path = g_map_campaign_shared_path_literal;
char const *g_map_main_menu_path = "scenarios\\ui\\mainmenu\\mainmenu";
char const *g_map_introduction_path = g_map_introduction_path_literal;

char const *g_loading_awaited_map_name;

extern bool g_network_subsystems_running;
extern c_packet_link *g_network_packet_transport;
#if !GAME_BUILD // a field of the input record in the whole game (globals.h)
extern dword g_input_gamepad_change_grace_start_time;
#endif

// @retail 0x163680
bool map_load_request_get(s_map_load_request *request)
{
	s_loading_scenario_view *scenario = (s_loading_scenario_view *)g_scenario;
	bool should_cache_intro = player_slots_get_campaign_level() == 1;
	bool has_scenario = scenario != NULL;
	bool multiplayer = false;
	bool campaign = false;
	long location = map_location_get(g_map_introduction_path);
	s_network_session_state_view *session = NULL;
	s_map_load_request result;

	if (network_session_manager_get_active(&session) && session->session_state > 2 && session->session_state <= 8)
	{
		long a;
		long b;
		byte *c;

		if (((c_network_game_session *)session)->get_values_4d08(&a, &b, &c))
		{
			should_cache_intro = false;
		}
	}
	if (has_scenario)
	{
		short type = scenario->type;

		multiplayer = type == 2;
		campaign = type == 0;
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
		if ((multiplayer || !has_scenario) && should_cache_intro &&
			(location == _map_location_none || location == _map_location_queued))
		{
			result.map_name = g_map_introduction_path;
			result.priority = 4;
		}
		else if (multiplayer && !should_cache_intro && cache_copy_priority(g_map_introduction_path) == 4)
		{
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

			if (campaign)
			{
				name = campaign_get_next_map_path();
			}
			else if (multiplayer && !bink_playback_has_open_movie())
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

/* retail calls this out of line from both of its callers (main_loop_run_frame, map_request_and_wait) */
__declspec(noinline) void map_load_request_update(void);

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

// Tells whether no map is being copied to the utility drive or waiting for it.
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

/* keeps the network and the screen alive while the loading screen waits */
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

/* cache_copy_priority (cache_copy_requests.cpp), which retail inlines here but
   calls from map_load_request_get */
static inline long cache_copy_priority_inlined(char const *map_name)
{
	long result = cache_copy_current_priority(map_name);

	if (result == NONE)
	{
		result = cache_copy_queued_priority(map_name);
	}
	return result;
}

// Asks for a map to be copied to the utility drive and, in mode 2, shows the loading screen until it is there.
// @retail 0x163890
bool __stdcall map_request_and_wait(char const *map_name, long mode)
{
	volatile bool result = true;
	long location = map_location_get(map_name);

	if (location != _map_location_open && location != _map_location_copied)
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

				if (current == _map_location_open)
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
				if (map_location_get(map_name) == _map_location_none)
				{
					map_copy_request(map_name, priority);
				}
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
					loading_progress_frame_draw(progress);
				}
				location = map_location_get(map_name);
			}
			while (location == _map_location_copying || location == _map_location_queued || location == _map_location_none);

			g_input_gamepad_change_grace_start_time = GetTickCount();
			input_update_all();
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
	if (mode == 2 && location == _map_location_copied)
	{
		result = false;
	}

	return result;
}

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
	case _map_location_open:
		result = 2;
		break;
	case _map_location_copied:
		result = 3;
		break;
	default:
		__assume(0);
	}
	return result;
}

// Tells whether the campaign's next map is still missing, queued or being copied to the utility drive.
// @retail 0x163b60
bool campaign_next_map_is_pending(void)
{
	bool result = false;
	char const *map_name = campaign_get_next_map_path();

	if (map_name)
	{
		switch (map_location_get(map_name))
		{
		case _map_location_open:
			result = false;
			break;
		case _map_location_copied:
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
