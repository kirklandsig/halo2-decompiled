// Checks how fast a map copies to disk during loading, in the menus and in a level.
// include/maps/map_copy_pace.h sets this pace. The test simulates the clock, the disk and the pictures.
// The loading screen lets the disk set the pace. The menus copy one piece per picture.
// In a level the game still takes one step per picture, as in the original. Each piece takes two steps.

#include "../../../src/main/main_loop_frame.cpp"
#include "../../../src/maps/loading.cpp"
#include "check.h"

enum
{
	port_map_pieces = 100,
	port_disk_milliseconds = 3,
	port_picture_milliseconds = 16,
	port_max_wait_milliseconds = 12, /* k_loading_picture_interval_milliseconds in map_copy_pace.h */
	port_picture_limit = 1000,

	port_copy_states = _cache_copy_state_end + 1,
	/* Expect ten steps from open_map through begin_data and seven from flush_data through end.
	   Each piece takes one request and one completion between these two groups. */
	port_other_steps = 17,
	port_expected_steps = 2 * port_map_pieces + port_other_steps
};

s_cache_copy_globals g_cache_copy_globals;
s_main_globals main_globals;
long g_main_map_state = _main_map_caches_active;
bool g_main_loop_suspended = true; /* the frame ends after the copy step and the check for another map request */
static s_loaded_scenario port_scenario;
s_loaded_scenario *g_scenario = &port_scenario;
s_async_globals async_globals;
s_bink_globals g_movie_player_state;
s_global_preferences_globals global_preferences_globals;
s_saved_game_storage_globals g_saved_game_storage_globals;
byte g_input_gamepad_globals[sizeof(s_player_gamepad_storage)];
static dword port_now, port_piece_done_at;
static long port_waits, port_pieces, port_pictures, port_steps;

static void port_time_passes(dword until)
{
	port_now = until;
	if (port_now >= port_piece_done_at)
		g_cache_copy_globals.done = true;
}

extern "C" DWORD __stdcall GetTickCount(void) { return port_now; }
extern "C" void __stdcall SwitchToThread(void) { port_time_passes(port_now + 1); }

extern "C" void __cdecl port_copy_wait(bool const volatile *done, unsigned int milliseconds)
{
	if (*done || !milliseconds || milliseconds > port_max_wait_milliseconds)
		port_check(false, "only until the next picture or the disk");
	port_waits++;
	dword until = port_now + milliseconds;
	port_time_passes(until < port_piece_done_at ? until : port_piece_done_at);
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
	if (g_cache_copy_globals.state == _cache_copy_state_copy_piece)
	{
		g_cache_copy_globals.buffer = 1;
		g_cache_copy_globals.done = false;
		port_piece_done_at = port_now + port_disk_milliseconds;
		g_cache_copy_globals.state = _cache_copy_state_piece_copied;
	}
	else if (g_cache_copy_globals.state == _cache_copy_state_piece_copied)
		g_cache_copy_globals.state = ++port_pieces < port_map_pieces
			? _cache_copy_state_copy_piece : _cache_copy_state_flush_data;
	else
		g_cache_copy_globals.state = (g_cache_copy_globals.state + 1) % port_copy_states;
	return true;
}

long map_location_get(char const *)
{
	return port_pieces == port_map_pieces && g_cache_copy_globals.state == _cache_copy_state_idle
		? _map_location_cached : _map_location_copying;
}
bool map_names_equal(char const *, char const *) { return true; }
bool cache_copy_is_pending(real *) { return true; }
long cache_copy_current_priority(char const *) { return _map_copy_priority_waited_for; }
long cache_copy_priority(char const *) { return _map_copy_priority_waited_for; }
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
	port_now = port_piece_done_at = port_waits = port_pieces = port_pictures = port_steps = 0;
	g_cache_copy_globals.state = _cache_copy_state_open_map;
	g_cache_copy_globals.buffer = 0;
	g_cache_copy_globals.done = true;
}

/* Count main loop pictures until the map arrives or the test reaches its limit.
   Each main loop picture takes two 16-millisecond intervals here. port_picture advances
   the clock to the next picture boundary. The extra interval brings the total to 32 milliseconds. */
static long port_pictures_of_a_copy(short scenario_type)
{
	port_copy_begins();
	port_scenario.type = scenario_type;
	while (port_pictures < port_picture_limit && map_location_get("") != _map_location_cached)
	{
		main_loop_run_frame();
		port_picture();
		port_time_passes(port_now + port_picture_milliseconds);
	}
	return port_pictures;
}

static void port_test(void)
{
	long const level = port_pictures_of_a_copy(_map_type_campaign);
	long const menus = port_pictures_of_a_copy(_map_type_main_menu);

	printf("the map is there after %ld pictures of the menus and %ld of a level\n", menus, level);
	port_check(level == port_expected_steps, "one step for each picture of a level, as in the original");
	/* (the first piece is asked for in a picture of its own) */
	port_check(menus == port_map_pieces + 1 + port_other_steps, "one piece for each picture of the menus");

	port_copy_begins();
	port_check(map_copy_request_by_mode("", _map_request_wait_required), "the loading screen waits for the map");
	printf("%lu milliseconds and %ld pictures of the loading screen\n", port_now, port_pictures);
	/* Allow twice the disk's own time for the pieces and one picture for each of the other steps. */
	port_check(port_now < 2 * port_map_pieces * port_disk_milliseconds + port_other_steps * port_picture_milliseconds,
		"most of the wait is the disk's");
	/* Allow one fewer picture than the number of complete 16-millisecond intervals. */
	port_check(port_pictures >= (long)port_now / port_picture_milliseconds - 1,
		"the loading screen still shows 60 pictures a second");
	port_check(port_waits > 0, "the game sleeps between pictures while the disk works");
	port_check(port_steps == port_expected_steps, "no step is left out");

	long const before = port_pictures;
	g_cache_copy_globals.state = _cache_copy_state_copy_piece;
	g_cache_copy_globals.buffer = 0;
	loading_progress_draw_when_due(0.0f, true, loading_progress_frame_draw);
	port_check(port_pictures == before + 1, "with no copy buffer the next try waits for the picture");
}
