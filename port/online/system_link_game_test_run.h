/* port: The system link game test and the full house test use this file to
   start and run each copy of the game. Both tests include it first.
   Begin with start_up and main_menu_first. Follow frames into frame for one
   pass of the main loop and pace for the wait at the end of a frame.
   This file also handles sign-in, reports the game and session state, and
   writes the files that tell the other copies how far this copy has come. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_RUN_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_RUN_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "main_globals.h"
#include "cache_copy_globals.h"
#include "saved_game_storage.h"
#include "async.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "session_states.h"
#include "game_variant_validation.h"
#include "player_profile_storage.h"
#include "physical_memory.h"
#include "program_lifecycle.h"
#include "vertical_blank_counts.h"
#include "player_queries.h"
#include "data_array.h"
#include "network_voice.h"
#include "kill_volumes.h"
#include "loading.h"
#include "main_map_resources.h"
#include "map_copy_pace.h"
#include "object_markers.h"
#include "saved_preferences.h"
#include "online_host.h"   /* the scripted headset's push to talk and what was heard */
#include "system_link_test_host.h"
#include "system_link_test_streams.h"
#include "test_checks.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* the start-up (program_run's and main_loop_run_until_exit's own calls) */
bool render_device_show_blank_frame();
void physical_memory_reserve_game_range();
void main_frame_timing_reset(void);
void game_start_subsystems(void);

/* one pass of the main loop: main_loop_run_frame's calls */
void xbox_start_disc_demo_menu(void);
void main_perform_pending_map_change(void);
bool main_start_player_revert(void);
void main_perform_revert(void);
void main_perform_level_restart(void);
void main_perform_change_bsp(void);
void main_perform_checkpoint_save(void);
void main_perform_quit(void);
void game_state_restore_from_core_file(char const *name);
void main_perform_profile_save(void);
void input_update_all(void);
void input_apply_layouts(void);
struct s_saved_game_location_table;
void saved_game_storage_list_files(long device_index, s_saved_game_location_table *list);
void global_preferences_write_if_changed(void);
void font_cache_update(void);
long async_count_pending_tasks(void);
real main_time_advance_frame(void);
void __stdcall window_manager_update(real elapsed);
void bink_playback_poll_frame_and_skip(bool synchronous);
class c_packet_link;
void network_link_receive(c_packet_link *link);
void network_update_services(void);
void simulation_update(void);
void network_session_manager_update(void);
bool simulation_is_running(void);
void game_time_compute_frame_ticks(real seconds, real *elapsed, long *ticks_due);
void __stdcall player_control_submit_local_actions(real arg_0, real arg_1);
void game_loop_run_ticks(long arg_1, real *arg_2);
void network_send_frame_updates(void);
void game_loop_frame_update(real arg_1);
void camera_modes_update(real elapsed);
void __stdcall camera_observer_update_all(real dt);
void rumble_advance_gamepad_effects(real seconds);
void sound_system_update(void);
void simulation_flush_watcher_changes(void);
void rumble_clear_all(void);
extern bool g_main_map_change_pending;
extern void *g_saved_game_storage_cache;
extern bool g_main_loop_suspended;
extern bool g_network_subsystems_running;
extern c_packet_link *g_network_packet_transport;

/* How many machines this copy expects in the session now. It begins as
   PORT_TEST_MEMBERS (2 by default: the host and one client) and changes during a
   run: the other copies count a late client only once it may come, and a machine
   that vanished counts no longer (system_link_game_test_end.h) */
static long members_expected = 2;

/* whether this copy is the host, by the name its lines begin with: "(host) ",
   "(client) " and so on */
static bool this_is_the_host(void)
{
	return who[1] == 'h';
}

/* whether this copy is the last client: the one that comes late, goes without a word
   or plays on the second team. The host is none, whatever PORT_TEST_CLIENT says */
static bool this_is_the_last_client(void)
{
	return !this_is_the_host() && port_link_test_setting_number("PORT_TEST_CLIENT", 1) == members_expected - 1;
}
/* a client's name in its output and in its files in the shared folder:
   "client", "client2" and so on */
static const char *client_name = "client";
static char client_name_buffer[16];
static char who_buffer[32];

static void step(const char *what)
{
	printf("%sstep: %s (%u ms)\n", who, what, port_link_test_milliseconds());
	fflush(NULL);
}

static void start_up(void)
{
	step("start-up: render_device_show_blank_frame 0x12420");
	check(render_device_show_blank_frame(), "render_device_show_blank_frame 0x12420 (the graphics device) succeeds");
	physical_memory_reserve_game_range();
	step("start-up: program_initialize 0x12000");
	check(program_initialize(), "program_initialize 0x12000 (the game's start-up) succeeds");
	main_globals.intro_movie_pending = 1;
	main_frame_timing_reset();
	step("start-up: game_start_subsystems 0x137c20 (the 68 subsystems)");
	game_start_subsystems();
	step("start-up done");
}

static bool streams_made;	/* the main menu's map has loaded at least once.
   Its load makes the network's message streams, which look_at_streams
   checks (system_link_test_streams.h) */

void main_time_wait_for_vblank(void);
extern s_vertical_blank_count g_main_time_last_frame_target_vblank;

/* Paces the frame as render_draw_and_present_frame 0x223240 does in the game.
   main_time_advance_frame 0x12b0e0 sets the target blank number in
   g_main_time_last_frame_target_vblank. The port's graphics device counts
   blanks in g_vertical_blank_counts.current.
   The original main_time_wait_for_vblank 0x12b2e0 spins. The port's
   replacement sleeps. This test polls until the count is within one blank
   of the target or has passed it, then calls main_time_wait_for_vblank.
   It gives up after 50 sleeps of 2 ms if the count never gets that far. */
static void pace(void)
{
	for (int i = 0; i < 50; i++)
	{
		__int64 now = *(__int64 volatile *)&g_vertical_blank_counts.current;
		__int64 asked = *(__int64 volatile *)&g_main_time_last_frame_target_vblank;
		if (now >= asked - 1)
		{
			main_time_wait_for_vblank();
			return;
		}
		port_link_test_sleep(2);
	}
}

/* Handles requests for a new map, a revert, a save or a change of program. */
static void process_main_loop_requests(void)
{
	if (main_globals.exit_requests[_main_exit_request_disc_demo])
	{
		main_globals.exit_requests[_main_exit_request_disc_demo] = false;
		xbox_start_disc_demo_menu();
	}
	if (g_main_map_state != _main_map_caches_active && g_main_map_state != _main_map_texture_cache_only &&
		!g_main_map_change_pending)
		main_menu_request(0);	/* 0 is _menu_open_reason_none */
	main_perform_pending_map_change();
	if (streams_made)
		look_at_streams();	/* right after a map's load may have built them anew */
	if (main_globals.player_revert_pending)
		main_start_player_revert();
	if (main_globals.revert_pending)
		main_perform_revert();
	if (main_globals.reset_map)
		main_perform_level_restart();
	if (main_globals.switch_structure_bsp)
		main_perform_change_bsp();
	if (main_globals.save_map)
		main_perform_checkpoint_save();
	if (main_globals.quit_game)
		main_perform_quit();
	if (main_globals.core_load_pending && g_current_game && g_current_game->is_running)
	{
		game_state_restore_from_core_file(main_globals.core_file_name);
		main_globals.core_load_pending = false;
	}
	if (main_globals.profile_save_pending)
		main_perform_profile_save();
}

/* Reads the gamepads and advances storage, font and map loading work. */
static void update_input_and_storage(void)
{
	input_update_all();
	input_apply_layouts();
	if (g_saved_game_storage_globals.is_initialized && g_saved_game_storage_cache &&
		(g_saved_game_storage_globals.refresh_flags & k_saved_game_refresh_disk_flag))
	{
		saved_game_storage_list_files(0,	/* the hard disk's */
			(s_saved_game_location_table *)&((s_saved_game_storage_cache *)g_saved_game_storage_cache)->locations);
		g_saved_game_storage_globals.refresh_flags &= ~k_saved_game_refresh_disk_flag;
	}
	if (global_preferences_globals.dirty)
		global_preferences_write_if_changed();
	font_cache_update();
	async_globals.tasks_added = async_count_pending_tasks();
	if (g_cache_copy_globals.done)
		map_copy_advance_for_picture();
	map_load_request_update();
}

/* Advances time, exchanges network updates and runs the simulation ticks due. */
static void advance_network_and_game(void)
{
	real elapsed = 0.0f;
	long ticks = 0;
	real dt = main_time_advance_frame();
	real seconds = g_main_loop_suspended ? 0.0f : dt;

	window_manager_update(dt);
	bink_playback_poll_frame_and_skip(false);
	if (g_network_subsystems_running)
	{
		g_network_time_is_fixed = true;
		g_network_time_fixed_value = GetTickCount();
		network_link_receive(g_network_packet_transport);
		g_network_time_is_fixed = false;
		g_network_time_fixed_value = GetTickCount();
	}
	network_update_services();
	simulation_update();
	network_session_manager_update();
	if (simulation_is_running())
	{
		game_time_compute_frame_ticks(seconds, &elapsed, &ticks);
		player_control_submit_local_actions(seconds, elapsed);
		game_loop_run_ticks(ticks, &elapsed);
		network_send_frame_updates();
		game_loop_frame_update(elapsed);
		camera_modes_update(seconds);
		camera_observer_update_all(seconds);
		rumble_advance_gamepad_effects(seconds);
	}
	else
	{
		simulation_flush_watcher_changes();
		network_send_frame_updates();
		rumble_clear_all();
	}
	/* here the game draws and waits for the vertical blank: pace does the waiting */
	sound_system_update();
}

/* Runs one frame of the game's main loop without drawing it. Follows the order
   of main_loop_run_frame, leaving out render_draw_and_present_frame */
static void frame(void)
{
	process_main_loop_requests();
	update_input_and_storage();
	if (!g_main_loop_suspended)
		advance_network_and_game();
}

/* Returns the game's clock, 30 ticks a second, or -1 before there is one. */
static long game_ticks(void)
{
	return g_game_time_globals ? g_game_time_globals->game_time : -1;
}

/* one line on the game's state: its options, whether a map change is pending,
   and the state the session manager is in */
static void status(const char *label)
{
	s_current_game *options = g_current_game;
	printf("%s%s: options %s state %ld loaded %d name '%.40s'; change pending %d; session owner state %ld\n",
		who, label, options ? "set" : "null", options ? options->game_mode : -1L,
		options ? (int)options->is_running : -1, options ? options->map_path : "",
		(int)g_main_map_change_pending, g_session_lifecycle_state.initialized ? g_session_lifecycle_state.state : -1L);
	fflush(NULL);
}

static unsigned int last_status;	/* when frames last told the state */

/* Runs frames at the game's pace for up to milliseconds and reports status
   every two seconds. Returns true as soon as done returns true.
   Checks done once more when time runs out. Returns false if done never
   returns true or if the caller passes NULL. */
static bool frames(unsigned int milliseconds, bool (*done)(void))
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < milliseconds)
	{
		if (done && done())
			return true;
		frame();
		pace();
		if (port_link_test_milliseconds() - last_status >= 2000)
		{
			last_status = port_link_test_milliseconds();
			status("status");
		}
	}
	return done && done();
}

static bool menu_is_loaded(void)
{
	return g_current_game && g_current_game->is_running && strstr(g_current_game->map_path, "mainmenu") != NULL;
}

/* a map to play on, not the main menu's */
static bool map_is_loaded(void)
{
	return g_current_game && g_current_game->is_running && !menu_is_loaded();
}

/* Runs frames until the main menu's map is loaded. The game itself
   begins there too. After 30 s it starts no more frames. Returns false
   if the map is still not loaded at the final check. */
static bool main_menu_first(void)
{
	step("main menu: frames until it is loaded (30 s at most)");
	bool loaded = frames(30000, menu_is_loaded);
	status("main menu");
	check(loaded, "the main menu is loaded within 30 s (main_menu_request 0x18f1c0, main_perform_pending_map_change 0x18e810)");
	if (loaded)
		printf("%sjoin: the main menu's stage made %ld connections, with the game's own clients\n", who, g_link_connection_capacity);
	streams_made = loaded;
	return loaded;
}

/* ---- the game's functions the steps call, as their files declare them ---- */

struct s_player_profile_settings;
void __stdcall player_slot_set_profile(long index, s_player_profile_settings *settings, long profile_index);
void player_profile_initialize(s_player_profile *profile, long look_direction);
bool network_session_interface_get_user_xuid(long index, XUID *xuid);
bool network_session_manager_host_system_link(void);
bool network_session_manager_get_hosted_session(c_network_game_session **session);
void session_search_menu_open(bool flag);
void session_search_menu_close(void);
long session_search_menu_next(long start);
void session_search_menu_join(long index);
const char *level_get_scenario_path(long campaign_id, long map_id);
long level_first_multiplayer_map();
bool network_session_interface_set_map_selection(long campaign_id, long map_id, const char *string);
bool __stdcall network_session_interface_set_variant(s_game_variant *variant);
bool network_session_interface_request_countdown_change(long user_index, bool start, long countdown, long delay_mode);
long network_session_interface_get_members_status(long *progress);
long map_location_get(char const *map_name);
extern s_page_cache_allocator *g_texture_cache_physical_memory;
long network_session_interface_get_map_load_status(long *percent);
/* what the pause menu calls when the session's leader ends the game for
   everyone: the host's in-game state finishes the game (0x6ea20, game_finish
   0x1388e0), and after the finish countdown the session is in its post-game mode */
bool session_party_request_game_end(void);
/* what the results screens call when the leader takes everybody back to the
   lobby: the post-game state (0x6f050) hands over to the pre-game one */
void session_party_return_to_lobby(void);
void player_slot_send_session_record(long index);
byte *network_session_interface_get_game_variant(void);

/* the path of a file in the shared folder; out has 1,024 bytes */
static void path(char *out, const char *directory, const char *name)
{
	sprintf(out, "%s/%s", directory, name);
}

static bool file_there(const char *directory, const char *name)
{
	char file[1024], data[4];
	path(file, directory, name);
	return port_link_test_read(file, data, sizeof(data)) >= 0;
}

/* which game of the run this is */
static int game_number = 1;

/* the machine that goes without a word in the middle of the game, or 0 for
   none (PORT_TEST_VANISH; vanish in system_link_game_test_end.h) */
enum { VANISH_CLIENT = 1, VANISH_HOST = 2 };
static long vanish_asked;
/* the last client joins when the others are in the game already
   (PORT_TEST_LATE; late_comer_arrives in system_link_game_test_end.h) */
static bool late_asked;
/* the times of the players' samples are the machine's clock in 30ths of a second,
   and not the game's ticks: with a late client, which counts its ticks from 0.
   The clock is the one that all copies share (port_link_test_shared_milliseconds) */
static bool samples_by_clock;

/* Returns the file name for this game. For the first game it returns
   name itself, which stays valid as long as the caller's string does.
   For later games it appends the game number, such as "-2" for the
   second game, to the first 48 characters of name or the whole name
   if shorter. This copy stays valid until the fourth subsequent call
   that appends a game number. */
static const char *numbered(const char *name)
{
	static char buffer[4][64];
	static int next;
	if (game_number < 2)
		return name;
	char *out = buffer[next++ & 3];
	sprintf(out, "%.48s-%d", name, game_number);
	return out;
}

/* Returns a shared file name made from the client's name and what happened.
   The result stays valid until the fourth subsequent call to client_file. */
static const char *client_file(const char *what)
{
	static char buffer[4][48];
	static int next;
	char *out = buffer[next++ & 3];
	sprintf(out, "%.16s-%.24s", client_name, what);
	return out;
}

/* leaves a file of that name in the shared folder, for which the other copies
   wait. When it cannot be written, this copy says so: they would only say that
   nothing came */
static void tell(const char *directory, const char *name)
{
	char file[1024];
	path(file, directory, name);
	if (port_link_test_write(file, name, (int)strlen(name)) != 0)
	{
		printf("%sstop: the file %s cannot be written in the shared folder\n", who, name);
		check(false, "this copy tells the others how far it is (a file in the shared folder)");
	}
}

/* the party session object, or NULL before the session manager's start.
   The object's state can be _network_session_state_none. */
static c_network_game_session *session(void)
{
	return g_session_lifecycle_state.initialized ? (c_network_game_session *)g_session_lifecycle_state.party_session : NULL;
}

/* two lines on the session: its state and mode, the members and how far each is
   with the map, the players, the countdown and the map; then how far this
   machine is with the map (network_session_interface_update_map_status 0x65340),
   the map's place in the cache (0x213f10), and the map copy's state and queue */
static void session_status(const char *label)
{
	c_network_game_session *s = session();
	if (!s)
		return;
	long campaign_id = NONE, map_id = NONE;
	byte *name = NULL;
	if (SESSION_STATE_IS_LIVE(s->state))
		s->get_map_selection(&campaign_id, &map_id, &name);
	long progress = 0;
	long members_status = network_session_interface_get_members_status(&progress);
	printf("%s%s: session state %ld mode %ld, members %ld (map status", who, label, s->state, s->session_mode,
		s->member_count);
	for (long i = 0; i < s->member_count && i < 16; i++)
		printf(" %ld/%ld", s->members[i].properties.map_load_status, s->members[i].properties.map_load_percent);
	printf("), all %ld at %ld%%, players %ld, countdown %d %ld, map %ld %ld '%.48s', kind %ld; owner state %ld\n",
		members_status, progress, s->player_count, (int)s->is_countdown_active, s->countdown_time, campaign_id, map_id,
		name ? (const char *)name : "", s->simulation_kind, g_session_lifecycle_state.state);
	long own_progress = 0;
	long own = network_session_interface_get_map_load_status(&own_progress);
	printf("%s%s: own map status %ld at %ld%%, location %ld; copy state %ld done %d result %ld task %ld '%.40s'; requests '%.40s' %ld, '%.40s' %ld\n",
		who, label, own, own_progress, name && name[0] ? map_location_get((const char *)name) : -1L,
		g_cache_copy_globals.state, (int)g_cache_copy_globals.done, g_cache_copy_globals.result, g_cache_copy_globals.task, g_cache_copy_globals.path,
		g_cache_copy_globals.requests[0].map_name, g_cache_copy_globals.requests[0].priority, g_cache_copy_globals.requests[1].map_name,
		g_cache_copy_globals.requests[1].priority);
	fflush(NULL);
}

static bool signed_in(void)
{
	XUID xuid;
	return network_session_interface_get_user_xuid(0, &xuid);
}

/* controller 0 signs in with a new guest profile, as on the profile screens
   (player_profile_initialize 0x1a07b0, player_slot_set_profile 0x18fb34) */
static void sign_in(void)
{
	static s_player_profile profile;
	step("sign-in: controller 0 with a new profile (player_profile_initialize, player_slot_set_profile)");
	player_profile_initialize(&profile, 0);
	player_slot_set_profile(0, (s_player_profile_settings *)&profile, NONE);
	check(signed_in(), "the session interface has a local user (network_session_interface_allocate_user 0x64610)");
}

#endif
