// port/compat/console_results/copy_beside_the_pictures.cpp: a map's copy to the hard disk goes on at the pace of a PC's
// disk while the menus and the loading screen are shown (src/loading.cpp, src/main_loop_frame.cpp). The original takes
// one step of the copy for each picture, which kept a console's disc busy. In a level it is still one step.

#include "../../../src/main_loop_frame.cpp"
#define c_network_game_session c_loading_session /* loading.cpp has a short view of its own of the class */
#include "../../../src/loading.cpp"
#undef c_network_game_session
#include "check.h"

/* a made-up map of 100 pieces, a disk that needs 3 milliseconds for each, and a display with 60 pictures a second */
enum { port_map_pieces = 100, port_disk_milliseconds = 3, port_picture_milliseconds = 16 };
/* the real copy's steps by their numbers: 11 asks for a piece, 12 takes it, and 17 others come before and after */
enum { port_step_ask = 11, port_step_take = 12, port_steps_in_all = 20, port_other_steps = 17 };
enum { port_level = 0, port_menus = 2 }; /* a scenario's type */

s_cache_copy_globals g_cache_copy_globals;
s_main_globals main_globals;
long g_main_map_state = 2;
bool g_main_loop_suspended = true; /* the frame ends once the copy had its turn */
static s_loaded_scenario port_scenario;
s_loaded_scenario *g_scenario = &port_scenario;
s_async_globals async_globals;
s_bink_globals g_movie_player_state;
s_global_preferences_globals global_preferences_globals;
s_saved_game_storage_globals g_saved_game_storage_globals;
byte g_input_gamepad_globals[0x1bc];
static dword port_now, port_disk_is_done;
static long port_waits, port_pieces, port_pictures, port_steps;

static void port_time_passes(dword until)
{
	port_now = until;
	if (port_now >= port_disk_is_done)
		g_cache_copy_globals.done = true;
}

extern "C" DWORD __stdcall GetTickCount(void) { return port_now; }
extern "C" void __stdcall SwitchToThread(void) { port_time_passes(port_now + 1); }

extern "C" void __cdecl port_copy_wait(bool const volatile *done, unsigned int milliseconds)
{
	if (*done || !milliseconds || milliseconds > 12)
		port_check(false, "only until the next picture or the disk");
	port_waits++;
	dword until = port_now + milliseconds;
	port_time_passes(until < port_disk_is_done ? until : port_disk_is_done);
}

static void port_picture(void)
{
	port_pictures++;
	port_time_passes((port_now / port_picture_milliseconds + 1) * port_picture_milliseconds);
}
void loading_progress_frame_draw(real) { port_picture(); }

bool cache_copy_advance(void)
{
	port_steps++;
	if (g_cache_copy_globals.state == port_step_ask)
	{
		g_cache_copy_globals.buffer = 1;
		g_cache_copy_globals.done = false;
		port_disk_is_done = port_now + port_disk_milliseconds;
		g_cache_copy_globals.state = port_step_take;
	}
	else if (g_cache_copy_globals.state == port_step_take)
		g_cache_copy_globals.state = ++port_pieces < port_map_pieces ? port_step_ask : port_step_take + 1;
	else
		g_cache_copy_globals.state = (g_cache_copy_globals.state + 1) % port_steps_in_all;
	return true;
}

long map_location_get(char const *)
{
	return port_pieces == port_map_pieces && !g_cache_copy_globals.state ? _map_location_cached : _map_location_copying;
}
bool map_names_equal(char const *, char const *) { return true; }
bool cache_copy_is_pending(real *) { return true; }
long cache_copy_current_priority(char const *) { return 2; }
long cache_copy_priority(char const *) { return 2; }
long player_slots_get_campaign_level(void) { return 0; }
char const *player_slots_campaign_level_path(void) { return NULL; }
char *campaign_get_next_map_path() { return NULL; }
bool network_session_manager_get_active(s_network_session_state_view **) { return false; }
bool bink_playback_has_open_movie(void) { return false; }
void main_perform_pending_map_change(void) {}
void input_update_all(void) {}
void input_apply_layouts(void) {}
void font_cache_update(void) {}
long async_count_pending_tasks(void) { return 0; }

static void port_copy_begins(void)
{
	port_now = port_disk_is_done = port_pieces = port_pictures = port_steps = 0;
	g_cache_copy_globals.state = 1;
	g_cache_copy_globals.buffer = 0;
	g_cache_copy_globals.done = true;
}

/* how many pictures the main loop shows until the map is there, at 30 a second */
static long port_pictures_of_a_copy(short scenario_type)
{
	port_copy_begins();
	port_scenario.type = scenario_type;
	while (port_pictures < 1000 && map_location_get("") != _map_location_cached)
	{
		main_loop_run_frame();
		port_picture();
		port_time_passes(port_now + port_picture_milliseconds);
	}
	return port_pictures;
}

static void port_test(void)
{
	long const level = port_pictures_of_a_copy(port_level), menus = port_pictures_of_a_copy(port_menus);

	printf("the map is there after %ld pictures of the menus and %ld of a level\n", menus, level);
	port_check(level == 2 * port_map_pieces + port_other_steps, "one step for each picture of a level, as in the original");
	/* (the first piece is asked for in a picture of its own) */
	port_check(menus == port_map_pieces + 1 + port_other_steps, "one piece for each picture of the menus");

	port_copy_begins();
	port_check(map_request_and_wait("", 2), "the loading screen waits for the map");
	printf("%lu milliseconds and %ld pictures of the loading screen\n", port_now, port_pictures);
	port_check(port_now < 2 * port_map_pieces * port_disk_milliseconds + port_other_steps * port_picture_milliseconds,
		"most of the wait is the disk's");
	port_check(port_pictures >= (long)port_now / port_picture_milliseconds - 1, "the loading screen still shows 60 pictures a second");
	port_check(port_waits > 0, "the game sleeps between pictures while the disk works");
	port_check(port_steps == 2 * port_map_pieces + port_other_steps, "no step is left out");

	long const before = port_pictures;
	g_cache_copy_globals.state = port_step_ask;
	g_cache_copy_globals.buffer = 0;
	loading_progress_frame_draw_when_due(0.0f, true);
	port_check(port_pictures == before + 1, "with no copy buffer the next try waits for the picture");
}
