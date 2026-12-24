/* port: a system link game started through the game's own code, as far as
   two copies of the port get into loading it. Each copy is a whole-game
   image from port/link.py with the native networking (--online-native),
   with the game's maps on its d: drive (HALO2_PORT_DRIVE_D, the user's own
   copy; system_link_game_test.py passes it through and never writes it).
   port/online/README.md lists where the copies stop, in order, and why.

   The start-up is the game's own, whole: program_run 0x12190 as far as
   its main loop (render_device_show_blank_frame 0x12420, the graphics device and the video
   settings; physical_memory_reserve_game_range 0x12b400, the physical memory;
   program_initialize 0x12000, the utility drive, the async worker, the
   preferences, the fonts, the game state, the rasterizer, sound), then
   main_loop_run_until_exit 0x12b690 as far as its loop (main_frame_timing_reset 0x12b070,
   the frame clock; game_start_subsystems 0x137c20, all 68 subsystems).

   A frame is one pass of the main loop, main_loop_run_frame 0x12b450, in its
   order, without its last but one call, render_draw_and_present_frame 0x223240, which
   draws the frame and waits for the vertical blank. The test waits for
   that blank itself, by the game's own wait (main_time_wait_for_vblank
   0x12b2e0, on the count the port's graphics device advances 60 times a
   second), after sleeping until it is nearly due: the game asks for a
   frame every second blank, and main_time_advance_frame 0x12b0e0 gives each frame
   that long, so the game runs at its own speed (30 ticks a second; a
   test that slept 16 ms a frame would run the game twice as fast).

   "menu" is the game's own way in: the first pass asks for the main menu
   (main_menu_request 0x18f1c0) and main_perform_pending_map_change 0x18e810 loads it, with
   its loading screen.

   "host" and "client" load the main menu the same way first, with the user
   interface's update (window_manager_update 0x1479c3); "direct" leaves out the
   main menu's request and that update, and the test then makes the memory stage and the
   interface heap itself. Then both take the steps the game's own screens
   would take, by the game's own functions:
   1. with "direct", the join's stand-ins, as system_link_test.cpp has
      them (its head comment says why): the network's memory stage
      (network_memory_initialize 0x81780; with a map, the stage table runs it) and
      the user interface heap (user_interface_memory_pool_create 0x1a474c). Each stream
      the game hands out names the message types g_network_runtime_objects.collection by
      its address (network_stream_allocate 0x82150): every frame looks at them once the stage has run,
      and each game's frames in the map end with one check. The connections
      keep the game's own clients (c_link_connection_own_client, with the eight slots of
      retail's table at 0x450d40);
   2. controller 0 signs in with a new profile, as the profile screens do
      (player_profile_initialize 0x1a07b0, player_slot_set_profile
      0x18fb34), so the session interface has a local user (network_session_interface_allocate_user
      0x64610);
   3. the host hosts a system link session (network_session_manager_host_online
      0x591f0); the client finds it on the system link list and joins it as
      the network squad browser does (session_search_menu_open 0x199b33,
      session_search_menu_next 0x199b6a, session_search_menu_join 0x199c47);
   4. the host sets the session's map (network_session_interface_set_value4d08
      0x63f60; the lobby takes the path from the level tables, level_get_scenario_path
      0x19c970, which only the main menu's map fills; the test is given
      the map's name unless asked to look it up, since the game makes a
      map's file d:\maps\NAME.map from a path's last part, s_map_name
      0x214db0, and checks that the tables are filled) and a
      default game variant of type 0
      (game_variant_initialize_defaults 0x19d220, network_session_interface_set_variant 0x64060), as the lobby's
      choices do;
   5. the host starts the countdown (network_session_interface_start_countdown
      0x64900); the session states then need every member to have the map
      (network_session_interface_update_map_status 0x65340 reports it, the pre-game state 0x6e410 waits
      for it) before they take both copies through the start of the game
      (start-game 0x6e500, in-game 0x6eb90, which launches the game,
      network_session_start_game 0x6ec80) and the main loop loads the map
      (main_perform_pending_map_change); then frames in the map (PORT_TEST_MAP_SECONDS,
      10 s by default), in which the game time must advance. Each copy
      samples every player's unit position each frame. Every copy walks
      its own player (the first of its local players, g_local_player_assignments) with
      port/runtime's scripted gamepad (slot 0): the host's walk reaches
      the clients as game state, and a client's stick reaches the host
      only through the game's own networking. The host checks that its
      player walks on the ground and that every other player walks there
      too, and writes its samples ("host-samples"); each client checks
      that it has the players where the host has them, that it sees the
      host's player walk on the ground as far as the host has it walk,
      that its own player walks on its ground, and that the host has that
      walk too. With PORT_TEST_CLIENT_STICK 0 the clients plug no gamepad
      in, and the players no stick moves must stand.
      With PORT_TEST_ACTIONS 1 every gamepad also presses its buttons and
      triggers in a cycle after ten seconds (jump, fire, grenade, melee,
      reload, weapon switch, crouch), and the game must make objects
      while they act; with 2 every player walks one way without end (off
      an edge, on most maps: death and respawn);
   6. the host ends the game for everyone as the pause menu's choice does
      (session_party_request_game_end 0x19a1bd; PORT_TEST_END_GAME, 1 by default): the
      game's own finish countdown (game_finish 0x1388e0, 210 ticks), then
      the session's post-game state on every copy (owner state 4, session
      type 5), the main menu's map loaded again, and the members kept;
   7. the host takes the session back to the lobby as the post-game
      screens do (session_party_return_to_lobby 0x19a942; PORT_TEST_SECOND_GAME, 1 by
      default): owner state 1 and session type 1 on every copy; then
      steps 4 to 6 once more, a second game with the same members.
   Each copy prints the session's state, its members' map status, its own
   map status and the map copy's state (cache_copy_advance 0x2141f0) as it
   goes, and a "stop:" line where it stops.

   With PORT_TEST_VOICE 1 every copy has the scripted headset
   on its first port and the copies talk through the game's own voice
   code: all at once in the lobby, before the host sets the map, and in
   turns in the map, where the host puts the others inside and outside
   the distance a talker's voice goes (the comment at the voice code
   below says how, and what each copy must hear).

   With PORT_TEST_SPEAK (how long, in milliseconds) the copies
   have the sound headset instead, and the host speaks a sound file in the
   lobby, which the script compares with what the clients wrote; with no
   gamepad actions and map frames long enough the host speaks it again in
   the map, with the others put inside its reach. A copy
   given PORT_TEST_SPEAKERS 1 as well has no headset: its game
   must play the host on the speakers (the engine's port 4), and its sound
   device's voice source must take the talk and play it, both times. With
   PORT_TEST_LATE 1 the last client joins when the others are in the game
   (late_comer_arrives below). With PORT_TEST_VANISH 1
   the last client's program just ends after its frames in the map, and
   with 2 the host's: the others' game must go on without it, and one of
   the clients become the host, before the game is ended (vanish below).
   With PORT_TEST_KILL_EDGE 1 and the fire the host moves the
   fire's first vehicle to a kill volume's edge before the first cycle,
   and must refuse places in the volume (kill_edge_move below).

   Settings (system_link_game_test.py sets them from its options):
   PORT_TEST_MAP_SECONDS, PORT_TEST_VARIANT (the default variant's type,
   0 to 6), PORT_TEST_TIME_LIMIT (network_away_test.py's, for a long run),
   PORT_TEST_ACTIONS, PORT_TEST_CLIENT_STICK, PORT_TEST_END_GAME,
   PORT_TEST_SECOND_GAME, PORT_TEST_VOICE, PORT_TEST_RADIO, PORT_TEST_MUTE,
   PORT_TEST_SPEAK, PORT_TEST_SPEAKERS, PORT_TEST_LATE, PORT_TEST_VANISH,
   PORT_TEST_KILL_EDGE, PORT_TEST_KEEP_SAMPLES (poor_network_test.py's: a
   client leaves its samples in DIR too, as "NAME-samples"),
   PORT_TEST_MEMBERS (how many machines the session has, 2 to 4) and
   PORT_TEST_CLIENT (which client a copy is, 1 to 3: its name is "client", "client2" or "client3").

   Usage (system_link_game_test.py runs it): system_link_game_test menu DIR,
   or system_link_game_test host DIR MAP_ID PATH|tables [direct], or
   system_link_game_test client DIR [direct]. The host names the map by its
   id and its name or path ("tables" looks the path up as the lobby does).
   The copies share DIR: the host writes "hosting" there once it hosts,
   "ending" when it ends a game, and its samples; a client writes "joined"
   once it has joined and "NAME-done" at its end; and each writes
   "host-loaded" or "NAME-loaded" when its map loads (the second game's
   files end in "-2"); with the voice, a client writes "NAME-voice-ready"
   once its game has every member's player, and the host "voice-lobby"
   when every copy is to talk; a machine that goes writes "vanished"; and
   for a client that comes late the others write "NAME-late-ready", the
   host "late-now" and its samples "late-samples", and the client itself
   "late-in-map" and "late-walked". */

#ifdef PORT_ONLINE_NATIVE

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
#include "link_connection.h"
#include "network_configuration_records.h"
#include "game_variant_validation.h"
#include "player_profile_storage.h"
#include "network_lifecycle.h"
#include "physical_memory.h"
#include "counters_storage.h"
#include "player_queries.h"
#include "data_array.h"
#include "network_voice.h"
#include "kill_volumes.h"
#include "object_markers.h"
#include "online_host.h"   /* the scripted headset's push to talk and what was heard */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* the start-up (program_run's and main_loop_run_until_exit's own calls) */
bool render_device_show_blank_frame();
void physical_memory_reserve_game_range();
bool program_initialize();
void main_frame_timing_reset(void);
void game_start_subsystems(void);

/* one pass of the main loop: main_loop_run_frame's calls, as its file
   declares them */
void xbox_start_disc_demo_menu(void);
void __stdcall main_menu_request(long reason);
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
struct s_saved_game_directory_list;
void saved_game_storage_list_files(long memory_unit, s_saved_game_directory_list *list);
void global_preferences_write_if_changed(void);
void font_cache_update(void);
long async_count_pending_tasks(void);
bool cache_copy_advance(void);
void map_load_request_update(void);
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
extern long g_main_map_state;
extern bool g_main_map_change_pending;
extern void *g_saved_game_storage_cache;
#include "saved_preferences.h"   /* global_preferences_globals.dirty */
extern bool g_main_loop_suspended;
extern bool g_network_subsystems_running;
extern c_packet_link *g_network_packet_transport;
#define g_async_pending_task_count (async_globals.tasks_added)

extern "C" {
void __attribute__((cdecl)) port_link_test_sleep(int milliseconds);
unsigned int __attribute__((cdecl)) port_link_test_milliseconds(void);
unsigned int __attribute__((cdecl)) port_link_test_shared_milliseconds(void);
int __attribute__((cdecl)) port_link_test_write(const char *path, const void *data, int size);
int __attribute__((cdecl)) port_link_test_read(const char *path, void *data, int size);
void __attribute__((cdecl)) port_link_test_exit(int status);
void __attribute__((cdecl)) port_link_test_report_faults(void);
}

static int failures;
static int checks;
static const char *who = "";
/* how many machines the session has (PORT_TEST_MEMBERS, 2 by default: the
   host and one client), and a client's name for its output and its files
   in the shared folder ("client", "client2", ...) */
static long members_expected = 2;
static const char *client_name = "client";
static char client_name_buffer[16];
static char who_buffer[32];

static void check(bool ok, const char *what)
{
	checks++;
	if (!ok)
	{
		failures++;
		printf("FAIL: %s%s\n", who, what);
	}
	fflush(NULL);
}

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

/* host and client load the main menu first, as the game does, unless
   asked to leave it out ("direct"): then the frames leave out its request and the interface's
   update, whose screens need the main menu's interface data */
static bool leave_out_main_menu;
static bool direct_way_in;

/* once the memory stage has made the streams, each frame looks at the
   message types of those handed out, after a map's load */
static bool streams_made;
static void streams_after_load(void);

/* the end of a frame, as render_draw_and_present_frame 0x223240 ends it: the vertical
   blank the frame asked for (main_time_advance_frame 0x12b0e0 keeps it, one more
   than the wait's target, in g_main_time_last_frame_vblank_count); sleeps until the blank count
   (g_counters_storage.current, which the port's graphics device advances) is that close,
   then waits as the game does (main_time_wait_for_vblank 0x12b2e0, which
   spins); at most 100 ms, after which it does not wait */
void main_time_wait_for_vblank(void);
extern s_connection_counter g_main_time_last_frame_vblank_count;
static void pace(void)
{
	for (int i = 0; i < 50; i++)
	{
		__int64 now = *(__int64 volatile *)&g_counters_storage.current;
		__int64 asked = *(__int64 volatile *)&g_main_time_last_frame_vblank_count;
		if (now >= asked - 1)
		{
			main_time_wait_for_vblank();
			return;
		}
		port_link_test_sleep(2);
	}
}

/* main_loop_run_frame 0x12b450, in its order, without render_draw_and_present_frame */
static void frame(void)
{
	if (main_globals.exit_requests[0])
	{
		main_globals.exit_requests[0] = false;
		xbox_start_disc_demo_menu();
	}
	if (g_main_map_state != 2 && g_main_map_state != 5 && !g_main_map_change_pending && !leave_out_main_menu)
		main_menu_request(0);
	main_perform_pending_map_change();
	streams_after_load();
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
	if (main_globals.core_load_pending && g_current_game_options && g_current_game_options->is_running)
	{
		game_state_restore_from_core_file(main_globals.core_file_name);
		main_globals.core_load_pending = false;
	}
	if (main_globals.profile_save_pending)
		main_perform_profile_save();
	input_update_all();
	input_apply_layouts();
	if (g_saved_game_storage_globals.is_initialized && g_saved_game_storage_cache && (g_saved_game_storage_globals.refresh_flags & 1))
	{
		saved_game_storage_list_files(0, (s_saved_game_directory_list *)((byte *)g_saved_game_storage_cache + 0xbef8));
		g_saved_game_storage_globals.refresh_flags &= ~1;
	}
	if (global_preferences_globals.dirty)
		global_preferences_write_if_changed();
	font_cache_update();
	g_async_pending_task_count = async_count_pending_tasks();
	if (g_cache_copy_globals.done)
		cache_copy_advance();
	map_load_request_update();
	if (!g_main_loop_suspended)
	{
		real elapsed = 0.0f;
		long ticks = 0;
		real dt = main_time_advance_frame();
		real seconds = g_main_loop_suspended ? 0.0f : dt;

		/* the interface's update needs the main menu's interface data
		   (its screens open on the session's changes) */
		if (!leave_out_main_menu)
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
		/* render_draw_and_present_frame (drawing, the vertical blank) left out */
		sound_system_update();
	}
}

static unsigned int last_status;

/* one line on the game's state: its options, the pending change, the
   session states */
static void status(const char *label)
{
	s_game_options_view *options = g_current_game_options;
	printf("%s%s: options %s state %ld loaded %d name '%.40s'; change pending %d; session owner state %ld\n",
		who, label, options ? "set" : "null", options ? options->state : -1L,
		options ? (int)options->is_running : -1, options ? options->name : "",
		(int)g_main_map_change_pending, g_session_lifecycle_state.initialized ? g_session_lifecycle_state.state : -1L);
	fflush(NULL);
}

/* frames, as many a second as the game asks for, for milliseconds, or
   until done() says so */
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
	return g_current_game_options && g_current_game_options->is_running && strstr(g_current_game_options->name, "mainmenu") != NULL;
}

static int menu(const char *directory)
{
	(void)directory;
	who = "(menu) ";
	start_up();
	status("after start-up");
	step("main menu: frames until it is loaded (30 s at most)");
	bool loaded = frames(30000, menu_is_loaded);
	status("main menu");
	check(loaded, "the main menu is loaded within 30 s (main_menu_request 0x18f1c0, main_perform_pending_map_change 0x18e810)");
	if (loaded)
		frames(3000, NULL);
	return 0;
}

/* ---- the join's stand-ins, as system_link_test.cpp has them (its head
   comment says why; the memory stage runs with a map's stage, which the
   test leaves out with the main menu) ---- */

void __stdcall network_memory_initialize(long stage);
void __stdcall user_interface_memory_pool_create(long stage);

static void stand_in_memory_stage(void)
{
	/* with the main menu loaded, its stage has run the table (the memory
	   stage and the interface heap): nothing is stood in */
	if (leave_out_main_menu)
	{
		network_memory_initialize(1);
		/* and the user interface heap, the stage's too (the join test makes
		   it before the system link list; here the sign-in's dialog needs it) */
		user_interface_memory_pool_create(1);
	}
	streams_made = true;
	if (leave_out_main_menu)
		printf("%sjoin stand-in: the memory stage network_memory_initialize(1) and the interface heap user_interface_memory_pool_create(1), %ld connections with the game's own clients\n",
			who, g_link_connection_capacity);
	else
		printf("%sjoin: the main menu's stage made %ld connections, with the game's own clients\n",
			who, g_link_connection_capacity);
}

/* host and client, the game's own way in: the main menu first, as the menu
   copy loads it; false if it is not loaded within 30 s */
static bool main_menu_first(void)
{
	if (leave_out_main_menu)
		return true;
	step("main menu: frames until it is loaded (30 s at most)");
	bool loaded = frames(30000, menu_is_loaded);
	status("main menu");
	check(loaded, "the main menu is loaded within 30 s (main_menu_request 0x18f1c0, main_perform_pending_map_change 0x18e810)");
	return loaded;
}

/* the streams' message types: network_stream_allocate 0x82150 stores the
   address of g_network_runtime_objects.collection in each stream it hands out (active). A
   map's load may run the stage table again (game_memory_switch_stage 0x18ef00);
   network_memory_initialize 0x81780 then builds the connections and their streams
   anew. Once the memory stage has run, each frame looks at the active
   streams right after the load (main_perform_pending_map_change 0x18e810), before the
   network's update uses them; the most active at once and the frames
   that found one naming anything else (the first is printed) go to one
   check at the end of each game's frames in the map */
static long streams_active_most;
static long streams_other_frames;
static void streams_after_load(void)
{
	if (!streams_made)
		return;
	long active = 0, other = 0;
	for (long i = 0; i < g_link_connection_capacity; i++)
	{
		s_network_stream_header *stream = network_stream_get(i);
		if (!stream->active)
			continue;
		active++;
		if (stream->codec_table != &g_network_runtime_objects.collection)
		{
			if (!other && !streams_other_frames)
				printf("%sstream %ld names the message types at %p, not g_network_runtime_objects.collection at %p\n",
					who, i, stream->codec_table, (void *)&g_network_runtime_objects.collection);
			other++;
		}
	}
	if (active > streams_active_most)
		streams_active_most = active;
	if (other)
		streams_other_frames++;
}

/* ---- the game's functions the steps call, as their files declare them ---- */

struct s_player_profile_settings;
void __stdcall player_slot_set_profile(long index, s_player_profile_settings *settings, long profile_index);
void player_profile_initialize(s_player_profile *profile, long type);
bool network_session_interface_get_user_xuid(long index, XUID *xuid);
bool network_session_manager_host_online(void);
bool network_session_manager_get_hosted_session(c_network_game_session **session);
void session_search_menu_open(bool flag);
long session_search_menu_next(long start);
void session_search_menu_join(long index);
const char *level_get_scenario_path(long campaign_id, long map_id);
long level_first_multiplayer_map();
bool network_session_interface_set_value4d08(long value4d08, long value4d0c, const char *string);
bool __stdcall network_session_interface_set_variant(s_game_variant *variant);
bool network_session_interface_start_countdown(long user_index, bool start, long countdown, long mode);
long network_session_interface_get_members_status(long *progress);
long map_location_get(char const *map_name);
extern s_physical_object *g_texture_cache_physical_memory;
long network_session_interface_get_value_90(long *value94);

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

/* which game of the run this is (the second one's files in the shared
   folder end in -2) */
static int game_number = 1;

/* the machine that goes without a word in the middle of the game
   (PORT_TEST_VANISH; vanish below): 0 none */
enum { VANISH_CLIENT = 1, VANISH_HOST = 2 };
static long vanish_asked;
/* the last client joins when the others are in the game already
   (PORT_TEST_LATE; late_comer_arrives below) */
static bool late_asked;
/* the samples' times are the machine's clock in 30ths of a second, not the
   game's ticks: a client that joins a game under way counts its ticks and
   its world's blocks from 0, and the copies share the machine. The clock is
   the one every copy shares, Windows programs under Wine too
   (port_link_test_shared_milliseconds: the steady clocks of the two kinds
   of program drift apart) */
static bool samples_by_clock;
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

/* a client's file in the shared folder: its name and what happened */
static const char *client_file(const char *what)
{
	static char buffer[4][48];
	static int next;
	char *out = buffer[next++ & 3];
	sprintf(out, "%.16s-%.24s", client_name, what);
	return out;
}

static void tell(const char *directory, const char *name)
{
	char file[1024];
	path(file, directory, name);
	port_link_test_write(file, name, (int)strlen(name));
}

/* the session the session manager keeps first (g_session_lifecycle_state.session_a) */
static c_network_game_session *session(void)
{
	return g_session_lifecycle_state.initialized ? (c_network_game_session *)g_session_lifecycle_state.session_a : NULL;
}

/* one line on the session: its state and type (the mode), members and
   their map status, players, the countdown, the map and the kind */
static void session_status(const char *label)
{
	c_network_game_session *s = session();
	if (!s)
		return;
	long first = NONE, second = NONE;
	byte *name = NULL;
	if (s->state > 2 && s->state <= 8)
		s->get_values_4d08(&first, &second, &name);
	long progress = 0;
	long members_status = network_session_interface_get_members_status(&progress);
	printf("%s%s: session state %ld type %ld, members %ld (map status", who, label, s->state, s->type,
		s->member_count);
	for (long i = 0; i < s->member_count && i < 16; i++)
		printf(" %ld/%ld", s->members[i].map_status, s->members[i].unknown8c);
	printf("), all %ld at %ld%%, players %ld, countdown %d %ld, map %ld %ld '%.48s', kind %ld; owner state %ld\n",
		members_status, progress, s->player_count, (int)s->is_countdown_active, s->countdown_time, first, second,
		name ? (const char *)name : "", s->simulation_kind, g_session_lifecycle_state.state);
	/* this machine's own map status (network_session_interface_update_map_status 0x65340 sets it each
	   pass), the map's place in the cache (0x213f10), and the copy's state
	   and queue (g_cache_copy_globals) */
	long own_progress = 0;
	long own = network_session_interface_get_value_90(&own_progress);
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

/* controller 0 signs in with a new guest profile, as the profile screens
   do (player_profile_storage.cpp 0x1a07b0, player_slots.cpp 0x18fb34) */
static void sign_in(void)
{
	static s_player_profile profile;
	step("sign-in: controller 0 with a new profile (player_profile_initialize, player_slot_set_profile)");
	player_profile_initialize(&profile, 0);
	player_slot_set_profile(0, (s_player_profile_settings *)&profile, NONE);
	check(signed_in(), "the session interface has a local user (network_session_interface_allocate_user 0x64610)");
}

/* ---- in the map: the game time, the host's player walking, and what the
   client sees of it ---- */

/* the runtime's gamepad slots (port/runtime/host_input.h): the host plugs
   a gamepad into the first port once its map is loaded and walks its
   player with the left stick */
extern "C" {
void __attribute__((cdecl)) port_gamepad_connect(int port);
void __attribute__((cdecl)) port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
int __attribute__((cdecl)) port_link_test_setting_number(const char *name, int fallback);
}

enum
{
	SAMPLED_PLAYERS = 4,	/* the first four player slots */
	MAXIMUM_SAMPLES = 8192	/* one a frame: over four minutes at 30 a second */
};

/* each frame in the map: the game time and the position of each sampled
   player's unit */
struct s_player_sample
{
	long game_time;
	unsigned int clock;	/* the wall clock, in milliseconds, which every copy on a machine shares */
	long unit_mask;		/* bit i: player i has a unit */
	long seat_mask;		/* bit i: player i's unit rides in something (a vehicle's seat) */
	real position[SAMPLED_PLAYERS][3];
};

/* what the host hands the client after its frames in the map (the file
   host-samples in the shared folder) */
struct s_host_samples
{
	long count;
	long walker;		/* the player whose unit the host's stick moved, or NONE */
	long walker_on_ground;	/* how far (hundredths) it walked on the ground */
	long second;		/* the player the client's stick moved on the host, or NONE */
	long second_on_ground;	/* how far (hundredths) that one walked on the ground there */
	s_player_sample samples[MAXIMUM_SAMPLES];
};

static s_host_samples own_samples;
static s_host_samples host_samples;

/* the game's own calls for an object's place, as its teleporters use them
   on a player's unit (teleporters.cpp): where an object is in the world,
   also when it rides in another (0xb9dd0); taking it off what it stands
   on (0xb9a50) and putting it somewhere (0xb75a0, with the world's up
   vector g_real_math_up3d); and a local player's facing (0x1874b0) */
point3f *object_get_world_position(long object_index, point3f *result);
void __stdcall object_detach_by_type(long unit_index);
struct s_location;
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void player_control_point_view(long player_index, vector3f const *forward);

/* an object's own data (the header's pointer at 8), or NULL */
static byte *object_data(long object_index)
{
	byte *header = g_object_headers && object_index != NONE ? datum_get_inlined(g_object_headers, object_index) : NULL;
	return header ? *(byte **)(header + 8) : NULL;
}

/* a player's unit, and what that unit rides in (the object's parent at
   0x14, teleporters.h's s_teleporter_object: NONE unless it sits in a
   vehicle's seat); NONE when the player slot is free or has no unit */
static long player_unit(long player_index, long *parent)
{
	if (parent)
		*parent = NONE;
	if (!g_player_records || !g_object_headers)
		return NONE;
	byte *player = datum_get_absolute_inlined(g_player_records, player_index);
	if (!player)
		return NONE;
	long unit_index = ((s_player_datum *)player)->unit_index;
	byte *object = object_data(unit_index);
	if (!object)
		return NONE;
	if (parent)
		*parent = *(long *)(object + 0x14);
	return unit_index;
}

/* the position of a player's unit (the object's position at 0x64, as the
   object code reads it: object_transforms.cpp; for a unit that rides in a
   vehicle that field is its place in the vehicle's frame, and the game's
   own call gives its place in the world); false when the player slot is
   free or has no unit */
static bool player_unit_position(long player_index, real *position)
{
	long parent = NONE;
	long unit_index = player_unit(player_index, &parent);
	if (unit_index == NONE)
		return false;
	if (parent != NONE && object_data(parent))
	{
		point3f world;
		object_get_world_position(unit_index, &world);
		position[0] = world.x;
		position[1] = world.y;
		position[2] = world.z;
		return true;
	}
	memcpy(position, object_data(unit_index) + 0x64, sizeof(real) * 3);
	return true;
}

/* the game's collision ray (0x1697c0, as bipeds.cpp declares it); its
   result starts with the kind of surface hit and the fraction of the ray,
   then the point (s_biped_collision, bipeds.cpp) */
struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

/* each player's unit when last sampled, to see a new one */
static long sampled_units[SAMPLED_PLAYERS] = {NONE, NONE, NONE, NONE};
/* and how many units it had, one after another, since the samples began. A
   long step alone is no new unit: a player who ran on while the network was
   away is that much farther when the news comes */
static long units_had[SAMPLED_PLAYERS];

/* the ground under a player's new unit: a ray from half a unit above its
   position to 20 below, with the flags of the biped's footstep probe
   (0x84000d, bipeds.cpp) and, the unit left out, of its standing probe
   (0x800001) */
static void ground_under(long player_index, long unit_index, const real *position)
{
	static const long flags[2] = {0x84000d, 0x800001};
	printf("%splayer %ld has a new unit 0x%lx at (%.3f %.3f %.3f) at game time %ld:", who, player_index,
		(unsigned long)unit_index, position[0], position[1], position[2], g_game_time_globals ? g_game_time_globals->game_time : -1L);
	for (int k = 0; k < 2; k++)
	{
		point3f start;
		vector3f down;
		start.x = position[0];
		start.y = position[1];
		start.z = position[2] + 0.5f;
		down.i = 0.0f;
		down.j = 0.0f;
		down.k = -20.5f;
		union
		{
			byte bytes[0x100];
			struct { long type; real t; real point[3]; } hit;
		} result;
		memset(&result, 0, sizeof(result));
		bool hit = collision_trace_line(flags[k], &start, &down, unit_index, NONE, (s_collision_test_result *)&result);
		if (hit)
			printf(" ray 0x%lx hits (kind %ld) at z %.3f, %.3f below", (unsigned long)flags[k], result.hit.type,
				result.hit.point[2], position[2] - result.hit.point[2]);
		else
			printf(" ray 0x%lx hits nothing", (unsigned long)flags[k]);
	}
	printf("\n");
	fflush(NULL);
}

static void sample_players(void)
{
	if (own_samples.count >= MAXIMUM_SAMPLES)
		return;
	if (own_samples.count == 0)
		memset(units_had, 0, sizeof(units_had));
	s_player_sample *sample = &own_samples.samples[own_samples.count++];
	memset(sample, 0, sizeof(*sample));
	sample->game_time = g_game_time_globals ? g_game_time_globals->game_time : NONE;
	sample->clock = port_link_test_shared_milliseconds();
	if (samples_by_clock)
	{
		unsigned int now = sample->clock;
		sample->game_time = (long)(now / 100 * 3 + now % 100 * 3 / 100);
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long unit_index = NONE;
		if (player_unit_position(i, sample->position[i]))
		{
			long parent = NONE;
			sample->unit_mask |= 1 << i;
			unit_index = player_unit(i, &parent);
			if (parent != NONE)
				sample->seat_mask |= 1 << i;
			if (unit_index != sampled_units[i])
				ground_under(i, unit_index, sample->position[i]);
			units_had[i] += unit_index != sampled_units[i] || units_had[i] == 0;
		}
		/* a unit lost: the player died; it has none until it
		   comes back */
		if (unit_index == NONE && sampled_units[i] != NONE && own_samples.count >= 2 &&
			(own_samples.samples[own_samples.count - 2].unit_mask & (1 << i)))
		{
			const real *was = own_samples.samples[own_samples.count - 2].position[i];
			printf("%splayer %ld has lost its unit 0x%lx at game time %ld: it was last at (%.3f %.3f %.3f)\n", who, i,
				(unsigned long)sampled_units[i], g_game_time_globals ? g_game_time_globals->game_time : -1L, was[0], was[1], was[2]);
		}
		sampled_units[i] = unit_index;
	}
}

static real separation(const real *a, const real *b)
{
	real dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
	return (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
}

/* how far a unit's position is above what the biped's footstep probe hits
   under it (the ray of ground_under); false when the ray hits nothing */
static bool height_above_ground(long unit_index, const real *position, real *height)
{
	point3f start;
	vector3f down;
	start.x = position[0];
	start.y = position[1];
	start.z = position[2] + 0.5f;
	down.i = 0.0f;
	down.j = 0.0f;
	down.k = -20.5f;
	union
	{
		byte bytes[0x100];
		struct { long type; real t; real point[3]; } hit;
	} result;
	memset(&result, 0, sizeof(result));
	if (!collision_trace_line(0x84000d, &start, &down, unit_index, NONE, (s_collision_test_result *)&result))
		return false;
	*height = position[2] - result.hit.point[2];
	return true;
}

/* no player hangs in the air: a unit that has not moved for the last
   second of this copy's frames in the map must have the ground within half
   a unit under it. Called right after those frames, while the world is as
   the last sample has it. (A player can stop just past the top of a jump
   and stay there, README.md's stop 9; the walking checks do not see
   that. The reason: the physics library puts
   the player's island to sleep at the top of a standing jump when its
   gamepad does nothing at all, as retail's code does, and only the stick
   wakes it; the actions now step after each jump, so a player still
   hanging here is one its own stick did not wake.) */
static void none_hangs(void)
{
	if (own_samples.count < 31)
		return;
	const s_player_sample *last = &own_samples.samples[own_samples.count - 1];
	long hanging = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		bool still = sampled_units[i] != NONE;
		for (long k = own_samples.count - 31; still && k < own_samples.count; k++)
		{
			const s_player_sample *sample = &own_samples.samples[k];
			still = (sample->unit_mask & (1 << i)) && separation(sample->position[i], last->position[i]) <= 0.05f;
		}
		if (!still)
			continue;
		if (last->seat_mask & (1 << i))
		{
			printf("%splayer %ld sits still in a vehicle's seat\n", who, i);
			continue;
		}
		real height = 0.0f;
		bool ground = height_above_ground(sampled_units[i], last->position[i], &height);
		if (ground && height <= 0.5f)
			printf("%splayer %ld stands still %.3f above the ground under it\n", who, i, height);
		else
		{
			++hanging;
			if (ground)
				printf("%sstop: player %ld stands still %.3f above the ground under it: it hangs in the air\n", who, i, height);
			else
				printf("%sstop: player %ld stands still with no ground within 20 under it: it hangs in the air\n", who, i);
		}
	}
	check(hanging == 0, "no player hangs in the air (a unit that stood still for the last second has the ground within 0.5 under it)");
}

/* how far a player's unit went across: the length of its path in x and
   y, from sample to sample, leaving out steps of more than half a unit (a
   new unit, a spawn somewhere else) and gaps without a unit; on the ground
   only, it counts only the steps that rise or drop no more than they go
   across (as a walk up or down a slope does, not a fall) */
static real walked(const s_host_samples *samples, long player_index, bool on_ground)
{
	const real *last = NULL;
	real result = 0.0f;
	for (long i = 0; i < samples->count; i++)
	{
		const s_player_sample *sample = &samples->samples[i];
		if (!(sample->unit_mask & (1 << player_index)))
		{
			last = NULL;
			continue;
		}
		const real *here = sample->position[player_index];
		if (last)
		{
			real flat_here[3] = {here[0], here[1], 0.0f}, flat_last[3] = {last[0], last[1], 0.0f};
			real step = separation(flat_here, flat_last);
			real rise = here[2] - last[2];
			if (step <= 0.5f && (!on_ground || (rise < 0.0f ? -rise : rise) <= step + 0.01f))
				result += step;
		}
		last = here;
	}
	return result;
}

/* how far a player's units fell in all (the drops in z from sample to
   sample, under the same rule) and how many units it had (a new one after
   a gap or a jump) */
static real fallen(const s_host_samples *samples, long player_index, long *units)
{
	const real *last = NULL;
	real result = 0.0f;
	*units = 0;
	for (long i = 0; i < samples->count; i++)
	{
		const s_player_sample *sample = &samples->samples[i];
		if (!(sample->unit_mask & (1 << player_index)))
		{
			last = NULL;
			continue;
		}
		const real *here = sample->position[player_index];
		if (!last || separation(here, last) > 0.5f)
			++*units;
		else if (here[2] < last[2])
			result += last[2] - here[2];
		last = here;
	}
	return result;
}

/* how many of a player's samples have its unit in a seat, and how far it
   went across while it sat (the steps between two such samples, of half a
   unit at most, as walked counts them) */
static long seated_samples(const s_host_samples *samples, long player_index, real *rode)
{
	const real *last = NULL;
	long count = 0;
	*rode = 0.0f;
	for (long i = 0; i < samples->count; i++)
	{
		const s_player_sample *sample = &samples->samples[i];
		if (!(sample->unit_mask & sample->seat_mask & (1 << player_index)))
		{
			last = NULL;
			continue;
		}
		const real *here = sample->position[player_index];
		++count;
		if (last)
		{
			real flat_here[3] = {here[0], here[1], 0.0f}, flat_last[3] = {last[0], last[1], 0.0f};
			real step = separation(flat_here, flat_last);
			if (step <= 0.5f)
				*rode += step;
		}
		last = here;
	}
	return count;
}

/* the players no stick moves: each must keep the one unit it has and drop
   less than half a unit in all, which is a unit that stands (one that
   falls through the ground drops until it is removed and replaced by a new
   one); others is how many such players have a unit. walker is the host's
   player and second the client's (NONE when its stick is off) */
static bool others_stand(const s_host_samples *samples, long walker, long second, long *others)
{
	bool stand = true;
	*others = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long units = 0;
		real fell = fallen(samples, i, &units);
		if (i == walker || i == second || !units)
			continue;
		++*others;
		if (units != 1 || fell >= 0.5f)
			stand = false;
	}
	return stand;
}

/* where a player's unit is here and on the host: of this copy's samples in
   which it has a unit, how many have one on the host within a quarter
   second either side (8 ticks) and how many of those lie within 0.25 of
   one of the host's positions in that window; the farthest such nearest
   distance (a quarter second is 8 ticks of 1/30 s) */
static void compare_with_host(long player_index, long *common, long *near, real *worst)
{
	const long window = 8;
	*common = 0;
	*near = 0;
	*worst = 0.0f;
	long first = 0;
	for (long i = 0; i < own_samples.count; i++)
	{
		const s_player_sample *mine = &own_samples.samples[i];
		if (!(mine->unit_mask & (1 << player_index)))
			continue;
		while (first < host_samples.count && host_samples.samples[first].game_time < mine->game_time - window)
			first++;
		real best = -1.0f;
		for (long j = first; j < host_samples.count && host_samples.samples[j].game_time <= mine->game_time + window; j++)
		{
			const s_player_sample *theirs = &host_samples.samples[j];
			if (!(theirs->unit_mask & (1 << player_index)))
				continue;
			real d = separation(mine->position[player_index], theirs->position[player_index]);
			if (best < 0.0f || d < best)
				best = d;
		}
		if (best < 0.0f)
			continue;
		++*common;
		if (best <= 0.25f)
			++*near;
		if (best > *worst)
			*worst = best;
	}
}

/* the game time and the length of a tick (g_game_time_globals), and the simulation
   world (g_simulation_shared_game, simulation_view_records.h): the game's mode
   (g_current_game_options, 2/3 a synchronous client/host, 4/5 a distributed
   client/host), the world's state (simulation_world_initialize 0x68c00 maps the
   modes to 3, 2, 5, 4) and step (4 when it runs, simulation_is_running 0x68250),
   the next block's number (unknown28, simulation_distribute_tick_update 0x684e0), the blocks
   a client has queued from the host (simulation_world_update_queue_push 0x6ab90), the number
   of the last one it queued (unknown1210) and how many it has taken
   (unknown120c, simulation_world_update_queue_pop 0x6ac30), and each view's type, state and
   whether it is established */
static void world_status(const char *label)
{
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	if (!world)
		return;
	printf("%s%s: game time %ld (ticks of %.4f s), objects %ld, mode %d, world state %ld step %ld, next block %ld, queued %ld, last queued %ld, taken %ld, views %ld",
		who, label, g_game_time_globals ? g_game_time_globals->game_time : -1L, g_game_time_globals ? g_game_time_globals->rate : 0.0f,
		g_object_headers ? g_object_headers->actual_count : -1L,
		g_current_game_options ? (int)g_current_game_options->mode : -1,
		world->state, world->connection_state, world->expected_tick_sequence, world->block_count, world->last_queued_update,
		world->first_queued_update, world->view_count);
	for (long i = 0; i < world->view_count && i < 15; i++)
	{
		c_simulation_view *view = world->views[i];
		if (view)
			printf(" [type %d state %ld %s]", (int)view->type, view->state,
				view->established() ? "established" : "not established");
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real position[3];
		if (player_unit_position(i, position))
			printf("; player %ld at (%.3f %.3f %.3f)", i, position[0], position[1], position[2]);
	}
	printf("\n");
	fflush(NULL);
}

/* a gamepad's state for one frame, as port_gamepad_set_state takes it */
struct s_pad_state
{
	unsigned short buttons;
	unsigned char analog[8];
	short left_x, left_y, right_x, right_y;
};

/* the host's stick: still for the first second, then forward, right, back
   and left, two seconds each, over and over */
static void host_stick(unsigned int milliseconds, s_pad_state *pad)
{
	static const short directions[4][2] = {{0, 32767}, {32767, 0}, {0, -32767}, {-32767, 0}};
	if (milliseconds >= 1000)
	{
		long phase = (long)((milliseconds - 1000) / 2000) % 4;
		pad->left_x = directions[phase][0];
		pad->left_y = directions[phase][1];
	}
}

/* the client's stick: still for the first second, then right,
   forward, left and back, each pushed for one second and let go for one.
   It pushes half the time the host's does, so the host's player stays the
   one that goes farthest, and in another order, so the two paths differ */
static void client_stick(unsigned int milliseconds, s_pad_state *pad)
{
	static const short directions[4][2] = {{32767, 0}, {0, 32767}, {-32767, 0}, {0, -32767}};
	if (milliseconds >= 1000 && (milliseconds - 1000) % 2000 < 1000)
	{
		long phase = (long)((milliseconds - 1000) / 2000) % 4;
		pad->left_x = directions[phase][0];
		pad->left_y = directions[phase][1];
	}
}

/* the actions (PORT_TEST_ACTIONS, 0 by default): after the
   first ten seconds, which are the walk, each stick is let go and its
   gamepad goes through a cycle of sixteen seconds, over and over: the A
   button, the right trigger held for two seconds (with the left stick
   pushed forward and then back for 0.15 s each, half a second in), the
   right stick down, the left trigger with the stick still down, the stick
   back up, then B, X, Y, the right trigger again, the left stick's
   button, and the white and black buttons. In the game's default layout
   that is a jump, a burst of fire (and a step there and back), a grenade
   at the player's own feet, a melee, a reload, the other weapon and a
   burst from it, a crouch, and the two last buttons. The step is there
   for README.md's stop 9: a standing jump with a gamepad that does
   nothing else can stop at its top, because the physics library puts the
   player's island to sleep there (retail's own code: the island's
   listener swaps the game's deactivator, which keeps a biped in the air
   awake, for the library's plain one after the player's first rest), and
   nothing but the stick wakes it; a person's thumb always does.
   milliseconds counts from the cycle's start */
static void pad_actions(unsigned int milliseconds, s_pad_state *pad)
{
	unsigned int c = milliseconds % 16000;
	if (c < 300)
		pad->analog[0] = 255;
	if (c >= 1500 && c < 1650)
		pad->left_y = 32767;
	if (c >= 1650 && c < 1800)
		pad->left_y = -32767;
	if (c >= 1000 && c < 3000)
		pad->analog[7] = 255;
	if (c >= 3000 && c < 6000)
		pad->right_y = -32767;
	if (c >= 4500 && c < 4800)
		pad->analog[6] = 255;
	if (c >= 6000 && c < 7500)
		pad->right_y = 32767;
	if (c >= 8000 && c < 8300)
		pad->analog[1] = 255;
	if (c >= 9000 && c < 9300)
		pad->analog[2] = 255;
	if (c >= 10000 && c < 10300)
		pad->analog[3] = 255;
	if (c >= 11000 && c < 13000)
		pad->analog[7] = 255;
	if (c >= 13000 && c < 13500)
		pad->buttons |= 0x40;
	if (c >= 14000 && c < 14300)
		pad->analog[5] = 255;
	if (c >= 15000 && c < 15300)
		pad->analog[4] = 255;
}

/* ---- the varied actions (PORT_TEST_ACTIONS 3): the gamepads
   strafe, crouch, turn and fire on foot, then each player is put beside a
   vehicle, if the map has one, and its gamepad asks for a seat, drives and
   leaves again. The cycle is forty seconds and follows the game time, which
   every copy has alike, from tick 300 on (the walk's ten seconds):

     0 to 14 s   on foot: a strafe right with fire; a strafe left with fire
                 and a slow turn; a crouched walk forward with a turn; a
                 running jump; a walk back with fire and a fast turn; the aim
                 raised, a grenade, the aim lowered; a melee on the move; the
                 other weapon, a strafe with fire and the zoom
     14 to 23 s  the seat: ten tries of 0.9 s, each the X button held for
                 0.6 s, until the player's unit rides in something
     23 to 35 s  the drive (a player with no seat strafes and jumps): the
                 left stick forward, the right stick to one side and the
                 other, the right trigger, the A button
     35 to 36 s  the X button again, to leave the seat
     36 to 40 s  a walk forward with a turn, and a jump ---- */

enum
{
	MAXIMUM_VEHICLES = 16,
	VARIED_CYCLE = 40000,	/* milliseconds of game time */
	VARIED_SEAT_FROM = 14000,
	VARIED_SEAT_TO = 23000,
	VARIED_TRY = 900,	/* one try for a seat: 27 ticks */
	VARIED_TRY_PRESS = 100,	/* the X button goes down this far into a try */
	VARIED_TRY_LET_GO = 700,	/* and up again here */
	VARIED_DRIVE_TO = 35000,
	VARIED_LEAVE_TO = 36000
};

/* where the varied cycle is, in milliseconds, by the game time; before
   tick 300 it is at its start */
static unsigned int varied_phase(void)
{
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	if (ticks < 300)
		return 0;
	return (unsigned int)((ticks - 300) % (VARIED_CYCLE * 30 / 1000)) * 1000 / 30;
}

/* a vehicle's seats, the seats whose flags make their rider a gunner,
   its first weapon and its gunner (units.cpp: the unit's tag has its seat
   count at 0x1c8 and its seats, 0xb0 bytes each, at 0x1cc; the unit
   object holds its weapons' objects at 0x218. vehicle_update_driver_and_gunner, 0xcc810,
   unit_object_type.cpp: a seat's flags have the driver at bit 2 and the
   gunner at bit 3, and the vehicle keeps its driver's unit at 0x248 and
   its gunner's at 0x24c, the one that fires its weapon) */
static long vehicle_seats(const byte *object, long *gunner_seats = NULL)
{
	long definition_index = *(const long *)object;
	const byte *definition = g_tag_instances && definition_index != NONE ? g_tag_instances[definition_index & 0xffff].bytes : NULL;
	long count = definition ? *(const long *)(definition + 0x1c8) : 0;
	if (gunner_seats)
	{
		*gunner_seats = 0;
		const byte *seats = definition ? *(byte *const *)(definition + 0x1cc) : NULL;
		for (long i = 0; seats && i < count; i++)
			if ((*(const dword *)(seats + i * 0xb0) >> 3) & 1)
				++*gunner_seats;
	}
	return count;
}

static long vehicle_weapon(const byte *object)
{
	return *(const long *)(object + 0x218);
}

static long gunner_seat_occupant(long vehicle)
{
	const byte *object = object_data(vehicle);
	return object ? *(const long *)(object + 0x24c) : NONE;
}

/* whether a vehicle's weapon has a barrel firing now (weapons.cpp: the
   weapon object keeps its two barrels, 0x34 bytes each, from 0x1a4, a
   barrel's state in its second byte; the barrel update, 0xfdfb0, fires
   the barrel through 0x102fb0 while its state is 1). The object count
   does not show such a fire: a gunner's-seat-only vehicle's projectiles
   end in the tick that makes them */
static bool vehicle_barrel_firing(long vehicle)
{
	const byte *object = object_data(vehicle);
	const byte *weapon = object ? object_data(vehicle_weapon(object)) : NULL;
	return weapon && (weapon[0x1a4 + 1] == 1 || weapon[0x1a4 + 0x34 + 1] == 1);
}

/* whether a unit sits in a gunner's seat (its seat's index at 0x1fc,
   units.cpp, in its parent's seats) */
static bool in_gunner_seat(long unit_index)
{
	const byte *unit = object_data(unit_index);
	long parent = unit ? *(const long *)(unit + 0x14) : NONE;
	const byte *vehicle = object_data(parent);
	if (!vehicle)
		return false;
	short seat = *(const short *)(unit + 0x1fc);
	long definition_index = *(const long *)vehicle;
	const byte *definition = g_tag_instances && definition_index != NONE ? g_tag_instances[definition_index & 0xffff].bytes : NULL;
	if (!definition || seat < 0 || seat >= *(const long *)(definition + 0x1c8))
		return false;
	const byte *seats = *(byte *const *)(definition + 0x1cc);
	return seats && ((*(const dword *)(seats + seat * 0xb0) >> 3) & 1);
}

/* the vehicles whose gunner held the trigger through a whole fire of the
   vehicle fire and hurt nobody, on this copy (left out of its later
   cycles) */
static long silent_vehicles[MAXIMUM_VEHICLES];
static long silent_count;

/* the map's vehicles on this copy: the objects of type 1 (teleporters.h:
   units are types 0 and 1, and a biped is 0) that ride in nothing; each
   element of the object headers starts with its salt and holds the
   object's pointer at 8. armed (the vehicle fire) asks for those with a
   weapon and a gunner's seat, or, if the map has none, any with a weapon,
   less the ones whose gunner hurt nobody (silent_vehicles) */
static long find_vehicles(long *vehicles, bool armed = false)
{
	long count = 0;
	if (!g_object_headers)
		return 0;
	for (int pass = armed ? 0 : 1; pass < 2 && count == 0; pass++)
		for (long i = 0; i < g_object_headers->maximum_count && count < MAXIMUM_VEHICLES; i++)
		{
			byte *header = g_object_headers->data + i * g_object_headers->size;
			word salt = *(word *)header;
			byte *object = salt ? *(byte **)(header + 8) : NULL;
			long gunner_seats = 0;
			if (!object || object[0xaa] != 1 || *(long *)(object + 0x14) != NONE)
				continue;
			if (armed && vehicle_weapon(object) == NONE)
				continue;
			if (armed && pass == 0 && (vehicle_seats(object, &gunner_seats), gunner_seats == 0))
				continue;
			bool silent = false;
			for (long k = 0; armed && k < silent_count; k++)
				silent = silent || silent_vehicles[k] == (long)(((dword)salt << 16) | (dword)i);
			if (silent)
				continue;
			vehicles[count++] = (long)(((dword)salt << 16) | (dword)i);
		}
	return count;
}

/* the gamepad in the varied cycle; seated is whether this copy's own
   player rides in something, and asks whether it holds X in a seat try
   (alive, seatless, beside a vehicle a try may use: face_seat_vehicle) */
static void pad_varied(unsigned int c, bool seated, bool asks, s_pad_state *pad)
{
	if (c < 2000)
	{
		pad->left_x = 32767;
		pad->analog[7] = 255;
	}
	else if (c < 4000)
	{
		pad->left_x = -32767;
		pad->right_x = 12000;
		pad->analog[7] = 255;
	}
	else if (c < 6000)
	{
		pad->buttons |= 0x40;
		pad->left_y = 32767;
		pad->right_x = -16000;
	}
	else if (c < 7000)
	{
		pad->left_y = 32767;
		if (c < 6300)
			pad->analog[0] = 255;
	}
	else if (c < 9000)
	{
		pad->left_y = -32767;
		pad->right_x = 32767;
		pad->analog[7] = 255;
	}
	else if (c < 10500)
	{
		if (c < 9500)
			pad->right_y = 32767;
		else if (c < 9800)
			pad->analog[6] = 255;
		else if (c >= 10000)
			pad->right_y = -32767;
	}
	else if (c < 11000)
	{
		pad->left_y = 32767;
		if (c < 10800)
			pad->analog[1] = 255;
	}
	else if (c < VARIED_SEAT_FROM)
	{
		if (c < 11300)
			pad->analog[3] = 255;
		if (c >= 11500 && c < 13000)
		{
			pad->left_x = 32767;
			pad->analog[7] = 255;
		}
		if (c >= 12000 && c < 12300)
			pad->buttons |= 0x80;
	}
	else if (c < VARIED_SEAT_TO)
	{
		unsigned int t = (c - VARIED_SEAT_FROM) % VARIED_TRY;
		if (asks && t >= VARIED_TRY_PRESS && t < VARIED_TRY_LET_GO)
			pad->analog[2] = 255;
	}
	else if (c < VARIED_DRIVE_TO)
	{
		unsigned int d = c - VARIED_SEAT_TO;
		if (seated)
		{
			pad->left_y = 32767;
			pad->right_x = (d / 3000) % 2 ? -20000 : 20000;
			if (d >= 6000 && d < 8000)
				pad->analog[7] = 255;
			if (d >= 9000 && d < 9300)
				pad->analog[0] = 255;
		}
		else
		{
			pad->left_x = (d / 1500) % 2 ? -32767 : 32767;
			pad->right_x = 10000;
			if (d % 3000 < 300)
				pad->analog[0] = 255;
			if (d >= 6000 && d < 8000)
				pad->analog[7] = 255;
		}
	}
	else if (c < VARIED_LEAVE_TO)
	{
		if (seated && c < VARIED_DRIVE_TO + 700)
			pad->analog[2] = 255;
	}
	else
	{
		pad->left_y = 32767;
		pad->right_x = -12000;
		if (c >= 37000 && c < 37300)
			pad->analog[0] = 255;
	}
}

bool trigger_volume_contains_point(long trigger_volume_index, point3f const *point);

/* the kill volume a unit put on the ground at a place would stand in, or
   NONE (on map B a place the rays took as level ground killed
   the player put there on the next tick, so its turn's talker had no
   unit). The game tests a unit's centre against the scenario's list of
   kill volumes (kill_volume_is_object_inside 0x1ec500: the list's count at 0x230 of
   the scenario and its trigger volume indices at 0x234; a volume whose
   bit is set in g_kill_volume_globals is off), one volume a tick; the test asks the
   game's own test of a point in a trigger volume (trigger_volume_contains_point
   0x11c470) for every volume that is on, at heights up to 1 above the
   ground */
static long kill_volume_at(const real *ground)
{
	if (!g_scenario || !g_kill_volume_globals)
		return NONE;
	byte *scenario = (byte *)g_scenario;
	long count = *(long *)(scenario + 0x230);
	short *volumes = *(short **)(scenario + 0x234);
	long trigger_volumes = *(long *)(scenario + 0x108);
	for (long index = 0; volumes && index < count && index < 256; index++)
	{
		short volume = volumes[index];
		if ((g_kill_volume_globals->bits[index >> 5] & (1u << (index & 31))) || volume < 0 || volume >= trigger_volumes)
			continue;
		for (int step = 0; step < 4; step++)
		{
			point3f point;
			point.x = ground[0];
			point.y = ground[1];
			point.z = ground[2] + 0.1f + 0.3f * (real)step;
			if (trigger_volume_contains_point(volume, &point))
				return volume;
		}
	}
	return NONE;
}

/* ---- the places the host gives in the seat tries and the vehicle fire
   keep the voice turns' rules: no place in a kill volume, and
   none within PLACE_APART of a player that stays where it is or of a
   place given before it in the same go (place_refused). A player put
   in a kill volume loses its unit on the next tick ---- */
static const real PLACE_APART = 2.0f;	/* as VOICE_APART */
enum
{
	PLACE_TAKEN,
	PLACE_KILL_VOLUME,
	PLACE_NEAR_PLAYER,	/* within PLACE_APART of a player that stays */
	PLACE_NEAR_PLACE,	/* within PLACE_APART of a place given before it */
	PLACE_SEAT_TEST,	/* the seat tries only: the game's own seat-entry test offers no seat of the vehicle there */
	PLACE_REASONS
};
static bool ground_at(real x, real y, real z, real *ground_z);

/* whether a unit put on the ground at a place keeps the rules: from the
   players whose moving[] is false (moving[] marks the one to be put there
   and the others put in the same go) and from the given places;
   PLACE_TAKEN, or why not (the kill volume in *volume) */
static int place_refused(const real *place, const bool *moving, real given[][3], long given_count, long *volume)
{
	*volume = kill_volume_at(place);
	if (*volume != NONE)
		return PLACE_KILL_VOLUME;
	for (long j = 0; j < SAMPLED_PLAYERS; j++)
	{
		real there[3];
		if (!moving[j] && player_unit_position(j, there) && separation(there, place) < PLACE_APART)
			return PLACE_NEAR_PLAYER;
	}
	for (long k = 0; k < given_count; k++)
		if (separation(given[k], place) < PLACE_APART)
			return PLACE_NEAR_PLACE;
	return PLACE_TAKEN;
}

/* the places refused in a game, by reason, and the goes that left a
   player with no place (this copy's host: the seat tries' and the fire's
   places beside a vehicle, and the fire's places in front of one) */
static long beside_refused[PLACE_REASONS];
static long beside_unplaced;
static long front_ways_refused[PLACE_REASONS];
static long front_unplaced;
static real refused_first[3];	/* the first place refused for a kill volume in the game, */
static long refused_volume = NONE;	/* and its trigger volume */

static void note_refused(long *refused, int reason, const real *place, long volume)
{
	refused[reason]++;
	if (reason == PLACE_KILL_VOLUME && refused_volume == NONE)
	{
		memcpy(refused_first, place, sizeof(refused_first));
		refused_volume = volume;
	}
}

/* the host's totals of the game, at its end */
static void place_rules_report(void)
{
	printf("%sthe place rules: %ld places beside a vehicle refused (%ld in a kill volume, %ld within %.0f of a player that stays, %ld of a place given before it, %ld by the game's own seat-entry test), %ld times a player was not put; %ld ways in front of a vehicle refused (%ld in a kill volume, %ld near a player that stays), %ld fires with nobody put\n",
		who, beside_refused[PLACE_KILL_VOLUME] + beside_refused[PLACE_NEAR_PLAYER] + beside_refused[PLACE_NEAR_PLACE] +
		beside_refused[PLACE_SEAT_TEST],
		beside_refused[PLACE_KILL_VOLUME], beside_refused[PLACE_NEAR_PLAYER], PLACE_APART, beside_refused[PLACE_NEAR_PLACE],
		beside_refused[PLACE_SEAT_TEST], beside_unplaced, front_ways_refused[PLACE_KILL_VOLUME] + front_ways_refused[PLACE_NEAR_PLAYER],
		front_ways_refused[PLACE_KILL_VOLUME], front_ways_refused[PLACE_NEAR_PLAYER], front_unplaced);
	if (refused_volume != NONE)
		printf("%s  the first place refused for a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, refused_first[0],
			refused_first[1], refused_first[2], refused_volume);
}

/* the host, while the gamepads ask for a seat: at the start of each try
   every player whose unit rides in nothing is put beside a vehicle, facing
   it, the way the game's own teleporters move a unit (teleporters.cpp:
   0xb9a50, then 0xb75a0 with the world's up vector). A player's tries go
   round the map's vehicles, player i starting at vehicle i, and each time
   round takes the next place of the table: a side (eighths of a turn from
   the vehicle's left) and a distance from its origin, the places that got
   a seat most often first. A try at another vehicle is a long
   way off, which matters for a client's player: in one run the
   host's short moves of one (0.7 round the same vehicle) did not hold,
   the unit was back at its place in the next frame (why is not known).
   A place of the table that breaks the rules (place_refused) is passed
   over for the next one; when all 24 do, the player is not put in this
   try. placed_try is the last try that dealt with the player, put or not */
static long placed_try[SAMPLED_PLAYERS];
static long placed_count[SAMPLED_PLAYERS];
static real placed_where[SAMPLED_PLAYERS][3];
static long vehicles_seen;

/* the table of places beside a vehicle: a side (eighths of a turn from
   the vehicle's left) and a distance from its origin, the places that got
   a seat most often first */
static const struct { byte side; real distance; } BESIDE_PLACES[] =
{
	{0, 0.9f}, {1, 1.3f}, {4, 0.9f}, {2, 1.3f}, {0, 1.3f}, {7, 1.3f}, {3, 1.3f}, {4, 1.3f},
	{2, 0.9f}, {0, 1.8f}, {1, 0.9f}, {5, 1.3f}, {6, 1.3f}, {2, 1.8f}, {4, 1.8f}, {1, 1.8f},
	{7, 0.9f}, {3, 0.9f}, {5, 0.9f}, {6, 0.9f}, {3, 1.8f}, {5, 1.8f}, {6, 1.8f}, {7, 1.8f}
};
enum { BESIDE_PLACE_COUNT = sizeof(BESIDE_PLACES) / sizeof(BESIDE_PLACES[0]) };

/* place n of the table beside a vehicle whose origin is centre: on the
   ground under it, or (none within 4 under the vehicle's origin and 1
   above it) at the height of the origin; the angle of its side (put_beside_vehicle and the place survey share it) */
static double beside_place(const point3f *centre, const real *vehicle_forward, long n, real *ground)
{
	double angle = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]) + 1.5707963 +
		(double)BESIDE_PLACES[n].side * 0.7853982;
	ground[0] = centre->x + BESIDE_PLACES[n].distance * (real)cos(angle);
	ground[1] = centre->y + BESIDE_PLACES[n].distance * (real)sin(angle);
	if (!ground_at(ground[0], ground[1], centre->z, &ground[2]))
		ground[2] = centre->z;
	return angle;
}

/* the game's own seat-entry test at a place (defined with the
   seat tries below): whether a player standing there, facing as its copy
   will face, would be offered a seat of the vehicle; *why gets the line
   on the nearest miss */
static bool seat_test_at_place(long vehicle, long unit_index, const real *ground, char *why, size_t why_size);
static void measure_eye_height(void);

/* puts player i's unit beside a vehicle, facing it: the place is the k-th
   of the table (a side, in eighths of a turn from the vehicle's left, and
   a distance from its origin), or the first after it that keeps the rules
   (place_refused, with moving[] and the places given in this go, to which
   it adds its own; in the seat tries, seat_test, also the game's own
   seat-entry test: seat_test_at_place); slot and count only go into the
   line it prints. Whether the player was put */
static bool put_beside_vehicle(long i, long unit_index, long vehicle, long k, long this_try, long slot, long count,
	const bool *moving, real given[][3], long *given_count, bool seat_test = false)
{
	byte *object = object_data(vehicle);
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	if (!object)
		return false;
	point3f centre, place;
	vector3f forward;
	real now[3] = {0.0f, 0.0f, 0.0f}, off = 0.0f;
	if (placed_count[i] && placed_try[i] == this_try - 1 && player_unit_position(i, now))
		off = (real)sqrt((double)((now[0] - placed_where[i][0]) * (now[0] - placed_where[i][0]) +
			(now[1] - placed_where[i][1]) * (now[1] - placed_where[i][1])));
	object_get_world_position(vehicle, &centre);
	const real *vehicle_forward = (const real *)(object + 0x70);
	long side = 0, refused[PLACE_REASONS] = {0, 0, 0, 0, 0};
	real distance = 0.0f, ground[3] = {0.0f, 0.0f, 0.0f}, first_killing[3] = {0.0f, 0.0f, 0.0f};
	double angle = 0.0;
	long first_volume = NONE, skipped = 0, first_refused_side = NONE;
	real first_refused_distance = 0.0f;
	char first_seat_why[512] = "";
	bool found = false;
	placed_try[i] = this_try;
	for (long n = 0; n < BESIDE_PLACE_COUNT && !found; n++)
	{
		side = BESIDE_PLACES[(k + n) % BESIDE_PLACE_COUNT].side;
		distance = BESIDE_PLACES[(k + n) % BESIDE_PLACE_COUNT].distance;
		angle = beside_place(&centre, vehicle_forward, (k + n) % BESIDE_PLACE_COUNT, ground);
		long volume = NONE;
		int reason = place_refused(ground, moving, given, *given_count, &volume);
		char why[512] = "";
		if (reason == PLACE_TAKEN && seat_test && !seat_test_at_place(vehicle, unit_index, ground, why, sizeof(why)))
		{
			reason = PLACE_SEAT_TEST;
			if (first_refused_side == NONE)
			{
				first_refused_side = side;
				first_refused_distance = distance;
				memcpy(first_seat_why, why, sizeof(first_seat_why));
			}
		}
		if (reason == PLACE_TAKEN)
		{
			found = true;
			break;
		}
		if (reason == PLACE_KILL_VOLUME && first_volume == NONE)
		{
			memcpy(first_killing, ground, sizeof(first_killing));
			first_volume = volume;
		}
		refused[reason]++;
		skipped++;
		note_refused(beside_refused, reason, ground, volume);
	}
	if (skipped)
		printf("%splayer %ld: %ld places beside vehicle 0x%lx were refused in try %ld: %ld in a kill volume, %ld within %.0f of a player that stays, %ld within it of a place given before it, %ld by the game's own seat-entry test%s\n",
			who, i, skipped, (unsigned long)vehicle, this_try, refused[PLACE_KILL_VOLUME], refused[PLACE_NEAR_PLAYER],
			PLACE_APART, refused[PLACE_NEAR_PLACE], refused[PLACE_SEAT_TEST], found ? "" : "; none was left, it is not put in this try");
	if (first_refused_side != NONE && (placed_count[i] < 6 || placed_count[i] % 8 == 0 || !found))
		printf("%s  the first place the seat-entry test refused: side %ld, %.1f away: %s\n", who, first_refused_side,
			first_refused_distance, first_seat_why);
	if (first_volume != NONE)
		printf("%s  the first place in a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, first_killing[0],
			first_killing[1], first_killing[2], first_volume);
	if (!found)
	{
		beside_unplaced++;
		return false;
	}
	memcpy(given[*given_count], ground, sizeof(ground));
	(*given_count)++;
	place.x = ground[0];
	place.y = ground[1];
	place.z = centre.z + 0.3f;
	forward.i = -(real)cos(angle);
	forward.j = -(real)sin(angle);
	forward.k = 0.0f;
	object_detach_by_type(unit_index);
	object_set_position_and_axes(unit_index, &place, &forward, g_real_math_up3d, NULL, false);
	if (placed_count[i] < 6 || placed_count[i] % 8 == 0)
		printf("%splayer %ld is put beside vehicle 0x%lx (%ld of %ld here, at %.3f %.3f %.3f): side %ld, %.1f away, at game time %ld (try %ld; it stood %.2f from its last place)\n",
			who, i, (unsigned long)vehicle, slot, count, centre.x, centre.y, centre.z, side,
			distance, ticks, placed_count[i], off);
	placed_where[i][0] = place.x;
	placed_where[i][1] = place.y;
	placed_where[i][2] = place.z;
	placed_count[i]++;
	return true;
}

static void place_by_vehicles(long this_try, long only, bool armed = false)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles, armed);
	if (count > vehicles_seen)
		vehicles_seen = count;
	if (!count)
		return;
	bool moving[SAMPLED_PLAYERS];
	long units[SAMPLED_PLAYERS];
	real given[SAMPLED_PLAYERS][3];
	long given_count = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		units[i] = player_unit(i, &parent);
		moving[i] = units[i] != NONE && parent == NONE && placed_try[i] != this_try && (only == NONE || i == only);
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (!moving[i])
			continue;
		long k = placed_count[i];
		put_beside_vehicle(i, units[i], vehicles[(i + k) % count], k / count, this_try, (i + k) % count, count, moving, given,
			&given_count);
	}
}

/* ---- the varied cycle's seat tries: a check of the game's
   seats, not of the schedule. Two things can spoil it. A player killed by a
   teammate who presses X while dead asks the game to boot the killer's
   machine (retail's own betrayal boot, game_engine_boot_player), and
   when the killer is the host's player the host boots itself. And a
   player can be put where no seat is to be had: some of a map's vehicles
   stand raised and are seldom entered from the places used, and in the
   second window the low ones may be ridden or driven off. So:
   - every copy presses X only while its own player is alive (pad_frame,
     in every action cycle);
   - the host puts each seatless living player beside a vehicle of its
     own (one player to a vehicle) that nobody rides, that stands within
     SEAT_HOME of its first place, and that is low (its first place no
     more than SEAT_RAISED above the lowest vehicle's); a player left
     over waits for the next try. The place is one the
     game's own seat-entry test accepts for that vehicle
     (seat_test_at_place);
   - a copy holds X in a try only while its player is alive, seatless and
     within SEAT_NEAR of such a vehicle, and the seat check counts a miss
     only when the player had such a try and never sat;
   - a try whose vehicle goes to another player (a placed player beside
     the same vehicle got in first), leaves its place, or whose player
     dies before it sits is a lost try, printed apart and not a miss. */
enum
{
	SEAT_FIRST_PLACES = 64
};
#define SEAT_HOME 3.0f		/* how far a vehicle may be from its first place */
#define SEAT_RAISED 2.0f	/* how much higher than the lowest vehicle's first place a raised one starts */
#define SEAT_NEAR 3.0f		/* how close the player must be to the vehicle */
#define SEAT_UPRIGHT 0.5f	/* the least upward part of a vehicle's up (at 0x7c) for a seat try: one left on its back has -0.9 */
static long first_vehicles[SEAT_FIRST_PLACES];
static real first_places[SEAT_FIRST_PLACES][3];
static long first_count;
static long seat_tries;		/* this copy's tries that met every condition */
static long seat_try_last;
static long seat_waits;		/* tries with the player alive and seatless, no such vehicle beside it */
static long seat_wait_last;
static long seat_dead;		/* tries with the player dead (no unit): the X button stays up */
static long seat_dead_last;
static long seat_try_vehicle;	/* the vehicle of the try's first press, until the player sits */
static long seat_lost;		/* tries that met every condition at their first press, then lost the vehicle before the player sat */
static long seat_lost_to;	/* the player riding the last lost vehicle, or NONE */

/* each vehicle's first place on this copy (the vehicles that ride in
   nothing, as the copy first sees them) */
static void note_vehicle_places(void)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles);
	for (long v = 0; v < count; v++)
	{
		bool known = false;
		for (long k = 0; k < first_count && !known; k++)
			known = first_vehicles[k] == vehicles[v];
		if (known || first_count >= SEAT_FIRST_PLACES)
			continue;
		point3f centre;
		object_get_world_position(vehicles[v], &centre);
		first_vehicles[first_count] = vehicles[v];
		first_places[first_count][0] = centre.x;
		first_places[first_count][1] = centre.y;
		first_places[first_count][2] = centre.z;
		first_count++;
	}
}

/* the vehicles a seat try may use, in the order the copy finds them:
   ridden by no player, within SEAT_HOME of their first place, low, and
   upright (not on its side or back) */
static long seat_vehicles(long *out)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles), found = 0;
	if (count > vehicles_seen)
		vehicles_seen = count;
	real lowest = 0.0f;
	for (long k = 0; k < first_count; k++)
		if (k == 0 || first_places[k][2] < lowest)
			lowest = first_places[k][2];
	for (long v = 0; v < count; v++)
	{
		long k = 0;
		while (k < first_count && first_vehicles[k] != vehicles[v])
			k++;
		if (k == first_count || first_places[k][2] > lowest + SEAT_RAISED)
			continue;
		bool ridden = false;
		for (long i = 0; i < SAMPLED_PLAYERS && !ridden; i++)
		{
			long parent = NONE;
			ridden = player_unit(i, &parent) != NONE && parent == vehicles[v];
		}
		point3f centre;
		object_get_world_position(vehicles[v], &centre);
		real dx = centre.x - first_places[k][0], dy = centre.y - first_places[k][1], dz = centre.z - first_places[k][2];
		byte *object = object_data(vehicles[v]);
		if (ridden || dx * dx + dy * dy + dz * dz > SEAT_HOME * SEAT_HOME || !object ||
			((const real *)(object + 0x7c))[2] < SEAT_UPRIGHT)
			continue;
		out[found++] = vehicles[v];
	}
	return found;
}

/* whether a vehicle is still one a seat try may use (seat_vehicles) */
static bool seat_vehicle_free(long vehicle)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = seat_vehicles(vehicles);
	for (long k = 0; k < count; k++)
		if (vehicles[k] == vehicle)
			return true;
	return false;
}

/* the player riding a vehicle, or NONE */
static long vehicle_rider(long vehicle)
{
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		if (player_unit(i, &parent) != NONE && parent == vehicle)
			return i;
	}
	return NONE;
}

/* the vehicles given to a player in the seat try under way: one player
   to a vehicle for the whole try. The host calls place_by_free_vehicles
   in every frame of a try, and without this a player left over in its
   first frame would be put beside a vehicle already given in the next one:
   four players beside one vehicle in four frames */
static long seat_given_try = NONE;
static long seat_given[MAXIMUM_VEHICLES];
static long seat_given_count;

/* each vehicle (by its first place) in the seat tries: the host's puts
   beside it, and on every copy the frames of the tries in which a player
   rode it (on map E one of three vehicles parked about 2 apart
   got puts in try after try and no rider), in the game and in the seat
   window under way (one a VARIED_CYCLE), and this copy's tries in that
   window that met every condition at it. When a window ends,
   this copy's tries in it at a vehicle that no player got into in that
   window are set apart, as the lost tries are, if some other vehicle was
   ridden in the window (on map E nobody got into the middle one of the
   three in any game's first window, while its neighbours stood beside
   it; in the second window, after one of them had been driven off,
   players did); when no vehicle was ridden in the window they count */
static long vehicle_puts[SEAT_FIRST_PLACES];
static long vehicle_ridden[SEAT_FIRST_PLACES];
static long window_ridden[SEAT_FIRST_PLACES];
static long window_tries_at[SEAT_FIRST_PLACES];
static long seat_window = NONE;		/* the window under way (its cycle from the game's start), or NONE */
static long unentered_tries;		/* tries set apart, in the game */
static long unentered_windows;		/* windows with such tries */
static long unentered_vehicle = NONE;	/* the first such vehicle's first place */
static long unentered_counted;		/* tries at a vehicle nobody got into, in windows with no vehicle ridden: counted */
static long counted_at[SEAT_FIRST_PLACES];	/* this copy's tries that count, at each vehicle, in the game */

static long first_place_of(long vehicle)
{
	for (long k = 0; k < first_count; k++)
		if (first_vehicles[k] == vehicle)
			return k;
	return NONE;
}

/* the host's line for each vehicle at the end of a game's seat tries */
static void seat_vehicles_report(void)
{
	real lowest = 0.0f;
	for (long k = 0; k < first_count; k++)
		if (k == 0 || first_places[k][2] < lowest)
			lowest = first_places[k][2];
	for (long k = 0; k < first_count; k++)
	{
		byte *object = object_data(first_vehicles[k]);
		long gunner_seats = 0, seats = object ? vehicle_seats(object, &gunner_seats) : 0;
		printf("%sseat vehicle 0x%lx (%ld seats, %ld of them a gunner's): first at (%.3f %.3f %.3f)%s, its up %.2f; put beside it %ld times in the seat tries, ridden in %ld frames of them\n",
			who, (unsigned long)first_vehicles[k], seats, gunner_seats, first_places[k][0], first_places[k][1],
			first_places[k][2], first_places[k][2] > lowest + SEAT_RAISED ? ", raised" : "",
			object ? ((const real *)(object + 0x7c))[2] : 0.0f, vehicle_puts[k], vehicle_ridden[k]);
	}
}

/* the host, in each frame of a seat try: each seatless living player not
   yet dealt with in the try (in an order that turns with the tries, so a
   player left over is another one each time) beside a vehicle of its own
   from seat_vehicles, one not given in this try; one whose vehicle has no
   place that keeps the rules is not put */
static void place_by_free_vehicles(long this_try)
{
	long free_vehicles[MAXIMUM_VEHICLES], vehicles[MAXIMUM_VEHICLES];
	long free_count = seat_vehicles(free_vehicles), count = 0;
	measure_eye_height();
	if (seat_given_try != this_try)
	{
		seat_given_try = this_try;
		seat_given_count = 0;
	}
	for (long v = 0; v < free_count; v++)
	{
		bool given_before = false;
		for (long g = 0; g < seat_given_count && !given_before; g++)
			given_before = seat_given[g] == free_vehicles[v];
		if (!given_before)
			vehicles[count++] = free_vehicles[v];
	}
	long seatless[SAMPLED_PLAYERS], units[SAMPLED_PLAYERS], waiting = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		long unit_index = player_unit(i, &parent);
		if (unit_index == NONE || parent != NONE || placed_try[i] == this_try)
			continue;
		seatless[waiting] = i;
		units[waiting++] = unit_index;
	}
	bool moving[SAMPLED_PLAYERS] = {false, false, false, false};
	real given[SAMPLED_PLAYERS][3];
	long given_count = 0;
	for (long j = 0; j < waiting && j < count; j++)
		moving[seatless[(j + this_try) % waiting]] = true;
	for (long j = 0; j < waiting && j < count; j++)
	{
		long w = (j + this_try) % waiting;
		long i = seatless[w];
		if (put_beside_vehicle(i, units[w], vehicles[j], placed_count[i], this_try, j, count, moving, given, &given_count, true))
		{
			long k = first_place_of(vehicles[j]);
			if (k != NONE)
				vehicle_puts[k]++;
			if (seat_given_count < MAXIMUM_VEHICLES)
				seat_given[seat_given_count++] = vehicles[j];
		}
	}
}

/* every copy, in each frame of a seat try: the vehicles a player rides */
static void count_vehicle_riders(void)
{
	for (long k = 0; k < first_count; k++)
		if (vehicle_rider(first_vehicles[k]) != NONE)
		{
			vehicle_ridden[k]++;
			window_ridden[k]++;
		}
}

/* every copy, as a seat window ends (the next one begins, or the game's
   end): this copy's tries in it at a vehicle no player got into in it */
static void close_seat_window(void)
{
	long ridden = 0, apart = 0;
	for (long k = 0; k < first_count; k++)
		if (window_ridden[k] > 0)
			ridden++;
	for (long k = 0; k < first_count; k++)
	{
		if (window_ridden[k] > 0 || !ridden)
			counted_at[k] += window_tries_at[k];
		if (window_ridden[k] > 0 || window_tries_at[k] == 0)
			continue;
		if (!ridden)
		{
			unentered_counted += window_tries_at[k];
			continue;
		}
		apart += window_tries_at[k];
		if (unentered_vehicle == NONE)
			unentered_vehicle = k;
	}
	if (apart)
	{
		unentered_tries += apart;
		unentered_windows++;
	}
	memset(window_ridden, 0, sizeof(window_ridden));
	memset(window_tries_at, 0, sizeof(window_tries_at));
}

/* this copy's own player, alive and seatless in a seat try: turned
   towards the nearest vehicle of seat_vehicles within SEAT_NEAR; that
   vehicle, or NONE */
static long face_seat_vehicle(long own, long local_index)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = seat_vehicles(vehicles), chosen = NONE;
	real position[3];
	if (own == NONE || local_index == NONE || !player_unit_position(own, position))
		return NONE;
	real best = SEAT_NEAR;
	vector3f forward;
	for (long k = 0; k < count; k++)
	{
		point3f centre;
		object_get_world_position(vehicles[k], &centre);
		real dx = centre.x - position[0], dy = centre.y - position[1];
		real d = (real)sqrt((double)(dx * dx + dy * dy));
		if (d < best && d > 0.01f)
		{
			best = d;
			forward.i = dx / d;
			forward.j = dy / d;
			forward.k = 0.0f;
			chosen = vehicles[k];
		}
	}
	if (chosen != NONE)
		player_control_point_view(local_index, &forward);
	return chosen;
}

/* this copy's own player, as it asks for a seat: turned towards the
   nearest vehicle within 3 of its unit (the facing its machine keeps, as
   the game's teleporters set it for a local player) */
static void face_nearest_vehicle(long own, long local_index, bool armed = false)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles, armed);
	real position[3];
	if (count > vehicles_seen)
		vehicles_seen = count;
	if (own == NONE || local_index == NONE || !player_unit_position(own, position))
		return;
	real best = 3.0f;
	vector3f forward;
	bool found = false;
	for (long k = 0; k < count; k++)
	{
		point3f centre;
		object_get_world_position(vehicles[k], &centre);
		real dx = centre.x - position[0], dy = centre.y - position[1];
		real d = (real)sqrt((double)(dx * dx + dy * dy));
		if (d < best && d > 0.01f)
		{
			best = d;
			forward.i = dx / d;
			forward.j = dy / d;
			forward.k = 0.0f;
			found = true;
		}
	}
	if (found)
		player_control_point_view(local_index, &forward);
}

/* this copy's own player: the first local player slot that holds one
   (g_local_player_assignments's entries, local_players.h: a player's index with its salt in
   the high half), as an index into the players; NONE while there is none.
   local_index, if given, gets the slot */
static long own_player(long *local_index = NULL)
{
	if (local_index)
		*local_index = NONE;
	if (!g_local_player_assignments)
		return NONE;
	for (long i = 0; i < 4; i++)
		if (g_local_player_assignments->entries[i] != NONE)
		{
			if (local_index)
				*local_index = i;
			return g_local_player_assignments->entries[i] & 0xffff;
		}
	return NONE;
}

/* ---- weapons fired from a vehicle (PORT_TEST_ACTIONS 4): the
   players take turns, one a cycle of thirty seconds of game time from tick
   300 on (the walk's ten seconds), in the order of their player slots
   (cycle k's shooter is player k modulo the session's players, the same on
   every copy because each reads the game's own tick count). The shooter is
   put beside a vehicle and asks for a seat with its X button, as in the
   varied cycle; once it sits, the host puts every other player in front of
   that vehicle, and the shooter's gamepad turns its player to the nearest
   of them and holds the right trigger:

     0 to 9 s     the seat: ten tries of 0.9 s, the shooter only
     9 s          the host puts the others 8 from the shooter's
                  vehicle on a clear line (the pair moved 2 to a side
                  when that clears it; 12 or 16 away when nothing at 8
                  does), 2 apart, facing it (a long
                  move: the host's moves of a client's player within 2
                  of where that client has it do not hold, README.md)
     10 to 16 s   the shooter aims at the nearest other player and fires
     16 to 17 s   the X button, to leave the seat
     17 to 30 s   all still (a player killed comes back)

   Every copy keeps, for each cycle, whether the shooter sat in a vehicle
   when the fire began, the objects made while it fired, the frames in
   which the vehicle's weapon had a barrel firing, and each other player's
   shield and body (the object's vitality at 0xf0 and 0xec, damage.cpp's
   object) at the start and at their lowest, or that its unit was gone or
   replaced (killed). The host hands its cycles to the clients (host-fire
   in the shared folder). ---- */
enum
{
	FIRE_CYCLE = 30000,	/* milliseconds of game time */
	FIRE_SEAT_TO = 9000,
	FIRE_FROM = 10000,
	FIRE_TO = 16000,
	FIRE_LEAVE_TO = 17000,
	FIRE_CYCLES = 16
};

/* how far from the vehicle the others stand: 8, or when no way out is
   clear at 8, the first of 12 and 16 that has one (on map E,
   at 8 a turret on a platform and a vehicle its driver fires had none: both hurt from 12) */
static const real FIRE_AHEAD[] = {8.0f, 12.0f, 16.0f};
enum { FIRE_DISTANCES = sizeof(FIRE_AHEAD) / sizeof(FIRE_AHEAD[0]) };
static const real FIRE_APART = 2.0f;	/* and how far apart */
/* how far above a vehicle's origin its shots begin: they
   start 0.26 to 0.43 above a gunner's-seat-only vehicle's origin, and 0.03
   to 0.6 above that of a vehicle its driver fires */
static const real FIRE_MUZZLE = 0.4f;
/* where the shooter aims: this far above the target unit's origin (a
   unit put on the ground has its origin there) */
static const real FIRE_AIM = 0.5f;

struct s_fire_cycle
{
	long shooter;		/* NONE until the cycle begins on this copy */
	long vehicle;		/* what the shooter sat in when the fire began, or NONE */
	long gunner;		/* the shooter sat in a gunner's seat (1), and was the vehicle's gunner too (3) */
	long sat_frames;	/* frames of the fire with the shooter in a seat */
	long fire_frames;	/* frames of the fire */
	long objects_start;
	long objects_most;
	long shot_frames;	/* frames of the fire with a barrel of the vehicle's weapon firing */
	long target;		/* the player the shooter aims at, the nearest at the fire's first frame (or NONE) */
	long placed;		/* the host put the others in front (how many; -1: no way kept the place rules) */
	long judged;		/* the fire's end was seen (silent_vehicles) */
	long units[SAMPLED_PLAYERS];	/* each other player's unit when the fire began, or NONE */
	real shield_start[SAMPLED_PLAYERS];
	real body_start[SAMPLED_PLAYERS];
	real shield_least[SAMPLED_PLAYERS];
	real body_least[SAMPLED_PLAYERS];
	long killed[SAMPLED_PLAYERS];	/* the unit was gone or replaced before the fire's end */
};

struct s_host_fire
{
	long count;
	s_fire_cycle cycles[FIRE_CYCLES];
};

static s_host_fire own_fire;
static s_host_fire host_fire;
static bool fire_listed;

/* an object's shield and body vitality (damage.cpp's object: 0xf0 and
   0xec, the fractions of the maximum the damage code keeps) */
static bool unit_vitality(long unit_index, real *shield, real *body)
{
	byte *object = object_data(unit_index);
	if (!object)
		return false;
	*body = *(real *)(object + 0xec);
	*shield = *(real *)(object + 0xf0);
	return true;
}

/* whether a cycle's other player was hurt: its shield or body went down
   by more than a hundredth, or its unit was killed */
static bool fire_hurt(const s_fire_cycle *cycle, long i)
{
	if (cycle->units[i] == NONE)
		return false;
	return cycle->killed[i] || cycle->shield_least[i] < cycle->shield_start[i] - 0.01f ||
		cycle->body_least[i] < cycle->body_start[i] - 0.01f;
}

/* the game's collision ray from a point along a vector, with the flags
   given: whether it hits, and where. FOOTSTEP_RAY is ground_under's flags
   for the biped's footstep probe; SHOT_RAY is the projectile's path test's
   (`projectile_path_has_collision`, 0xfc030), which also stops at things the footstep
   flags pass through (a turret's platform edge, hit type 3) */
static const long FOOTSTEP_RAY = 0x84000d;
static const long SHOT_RAY = 0x2480000f;
/* what a ray hit: the kind of hit (1 the level, 4 an object, as the
   projectile's impact code reads them), how far along the vector (0 to 1),
   where, and the object (NONE for the level) */
struct s_ray_hit
{
	long type;
	real t;
	real point[3];
	long object_index;
};
static bool collision_ray(long flags, const point3f *from, const vector3f *along, long ignore_object, long ignore_unit, real *hit_z,
	s_ray_hit *what = NULL)
{
	union
	{
		byte bytes[0x100];
		struct { long type; real t; real point[3]; byte unknown14[0x40 - 0x14]; long object_index; } hit;
	} result;
	memset(&result, 0, sizeof(result));
	bool hit = collision_trace_line(flags, from, along, ignore_object, ignore_unit, (s_collision_test_result *)&result);
	if (hit && hit_z)
		*hit_z = result.hit.point[2];
	if (hit && what)
	{
		what->type = result.hit.type;
		what->t = result.hit.t;
		memcpy(what->point, result.hit.point, sizeof(what->point));
		what->object_index = result.hit.type == 4 ? result.hit.object_index : NONE;
	}
	return hit;
}

/* the ground within 4 under a place (a ray from 1 above it); false when
   there is none */
static bool ground_at(real x, real y, real z, real *ground_z)
{
	point3f from;
	vector3f down;
	from.x = x;
	from.y = y;
	from.z = z + 1.0f;
	down.i = 0.0f;
	down.j = 0.0f;
	down.k = -5.0f;
	return collision_ray(FOOTSTEP_RAY, &from, &down, NONE, NONE, ground_z);
}

/* ---- the game's own seat-entry test ----
   A rule of distances alone leaves misses (a player put in the 2.5 gap
   between two of map E's three side-by-side vehicles holds X, turns to
   the nearer one and gets no seat), so the seat tries judge a place by
   the game's own test. A player's X
   takes the target the game's own search offers it (player_find_interaction_target
   0x151110, which the player's control calls each tick; the press goes
   to player_interaction_use_target 0x151c90). For a vehicle that is the best seat
   unit_find_best_seat 0xc8bb0 finds (through unit_get_enterable_seat 0xc8ef0), and a
   seat is one only when
   - the unit may have it at all (unit_find_best_seat): a unit whose +0x13c is
     set (a player's) none of a vehicle whose +0x134 has bit 12, and a
     seat whose flags lack bit 16 (bit 17 for a unit whose +0x13c is
     NONE); a seat with bit 9 only once the vehicle has a driver (+0x248);
   - vehicle_seat_is_in_reach 0xc6fb0 holds: for one of the seat's entry markers (at
     most four, the marker named at the seat's +0xc, object_find_markers
     0xb8d30, in the world), vehicle_seat_accepts_approach 0xc9040: the marker nearer the
     unit's eye point (unit_get_eye_position 0xcafc0) than the seat's +0x98, the
     angle between the unit's facing (its +0x168) and the way to the
     marker no more than the seat's +0xa0, the marker facing the unit (pi
     less the angle between its forward and that way no more than the
     seat's +0x9c), and the unit's and the vehicle's speeds no further
     apart than the seat's +0xa4;
   - the unit has an entry animation for it, and vehicle_seat_can_take_unit 0xc92c0
     lets it in: the seat free, the unit's weapons fit it, the riders
     right for it (a grouped seat, flags bit 11, with a partner seat at
     its +0x3e only beside a rider of another team in that seat: the
     seats a player boards; one with no partner and bit 14 only with
     such a rider aboard; any other seat only with no such rider aboard),
     and for a player a clear line from its point (object_get_center_of_mass
     0xb9ef0) to the vehicle's, by the game's ray with the flags 0x80080d,
     the unit and the vehicle left out.
   The host judges each place of the table by all but the animation, with
   the eye and the line's point at the place and the facing its copy will
   give it there (both at rest), for the vehicle as a seat try finds it,
   with no rider (seat_vehicles); the copies check what the game's own
   calls say once their players stand there (seat_check_frame). A
   test by the markers alone refuses nothing: on
   the low vehicles of maps E and B only one seat (the driver's, seat 0)
   is open while nobody rides them, its marker is near the middle with a
   reach of 1.25, and the boarding seats' markers (reach 1.5 to 3) passed
   in every frame of every try that got no seat, where vehicle_seat_can_take_unit
   refused them */
bool __stdcall vehicle_seat_is_in_reach(long unit_index, long a, short seat_index);
bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *grouped);
void unit_get_eye_position(long unit_index, point3f *position);
void __stdcall player_find_interaction_target(long player_index, void *output);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
point3f *object_get_center_of_mass(long object_index, point3f *result);
bool weapon_prevents_driver_seat(long weapon_index);
bool weapon_prevents_gunner_seat(long weapon_index);

static const long SEAT_LINE_RAY = 0x80080d;	/* vehicle_seat_can_take_unit's flags for a player's line to the vehicle */

enum { SEAT_ENTRY_MARKERS = 4 };	/* as many as vehicle_seat_is_in_reach asks object_find_markers for */

/* a seat's 0xb0 bytes in the vehicle's tag (vehicle_seats), or NULL */
static const byte *seat_definition(const byte *object, long seat)
{
	long definition_index = *(const long *)object;
	const byte *definition = g_tag_instances && definition_index != NONE ? g_tag_instances[definition_index & 0xffff].bytes : NULL;
	if (!definition || seat < 0 || seat >= *(const long *)(definition + 0x1c8))
		return NULL;
	const byte *seats = *(byte *const *)(definition + 0x1cc);
	return seats ? seats + seat * 0xb0 : NULL;
}

/* whether unit_find_best_seat looks at a seat's markers for this unit at all */
static bool seat_offered_to(const byte *vehicle_object, const byte *seat, const byte *unit_object)
{
	dword flags = *(const dword *)seat;
	bool player = *(const long *)(unit_object + 0x13c) != NONE;
	if (player && ((*(const dword *)(vehicle_object + 0x134) >> 12) & 1))
		return false;
	if (player ? ((flags >> 16) & 1) : ((flags >> 17) & 1))
		return false;
	if (((flags >> 9) & 1) && *(const long *)(vehicle_object + 0x248) == NONE)
		return false;
	return true;
}

/* vehicle_seat_can_take_unit's leave but for the line, for a vehicle with no rider
   (the seats taken, the partners and the riders aboard all none): a
   grouped seat with a partner refused, one without a partner refused
   when its flags have bit 14; a seat with bit 2 refused while a weapon in
   one of the unit's two hands (the slots at its +0x212 and +0x213 of the
   four at +0x218) is one weapon_prevents_driver_seat 0x101380 holds for, a seat with
   bit 3 while one is one weapon_prevents_gunner_seat 0x1013e0 holds for */
static bool seat_open_when_empty(const byte *seat, const byte *unit_object)
{
	dword flags = *(const dword *)seat;
	if ((flags >> 11) & 1)
	{
		if (*(const short *)(seat + 0x3e) != NONE || ((flags >> 14) & 1))
			return false;
	}
	for (long hand = 0; hand < 2; hand++)
	{
		long slot = *(const signed char *)(unit_object + 0x212 + hand);
		long weapon = slot >= 0 && slot < 4 ? *(const long *)(unit_object + 0x218 + slot * 4) : NONE;
		if (weapon != NONE && ((((flags >> 2) & 1) && weapon_prevents_driver_seat(weapon)) || (((flags >> 3) & 1) && weapon_prevents_gunner_seat(weapon))))
			return false;
	}
	return true;
}

/* one entry marker against vehicle_seat_accepts_approach's three tests of place */
struct s_seat_marker_test
{
	long seat;		/* NONE: no marker looked at */
	real distance, reach;	/* from the eye; the seat's +0x98 */
	real facing, facing_limit;	/* the facing's angle to the way to the marker; the seat's +0xa0 */
	real cone, cone_limit;	/* pi less the marker forward's angle to that way; the seat's +0x9c */
	int failed;		/* how many of the three fail */
	real excess;		/* by how much, added up */
};

/* the angle between two unit vectors, as unit_vector3f_angle_between 0x11cf50 */
static real vector_angle(const real *a, const real *b)
{
	if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2])
		return 0.0f;
	real d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	d = d < -1.0f ? -1.0f : d > 1.0f ? 1.0f : d;
	return (real)acos((double)d);
}

static void seat_marker_test(const byte *seat, long seat_index, const s_object_marker *marker, const real *eye,
	const real *facing, s_seat_marker_test *test)
{
	real way[3] = {marker->matrix.position.x - eye[0], marker->matrix.position.y - eye[1], marker->matrix.position.z - eye[2]};
	real length = (real)sqrt((double)(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]));
	if (!(fabs(length) < 0.0001f))
	{
		real scale = 1.0f / length;
		way[0] *= scale;
		way[1] *= scale;
		way[2] *= scale;
	}
	else
		length = 0.0f;
	const real forward[3] = {marker->matrix.forward.i, marker->matrix.forward.j, marker->matrix.forward.k};
	test->seat = seat_index;
	test->distance = length;
	test->reach = *(const real *)(seat + 0x98);
	test->facing = vector_angle(facing, way);
	test->facing_limit = *(const real *)(seat + 0xa0);
	test->cone = 3.1415927f - vector_angle(forward, way);
	test->cone_limit = *(const real *)(seat + 0x9c);
	test->failed = 0;
	test->excess = 0.0f;
	if (!(test->reach > test->distance))
	{
		test->failed++;
		test->excess += test->distance - test->reach;
	}
	if (!(test->facing_limit >= test->facing))
	{
		test->failed++;
		test->excess += test->facing - test->facing_limit;
	}
	if (!(test->cone_limit >= test->cone))
	{
		test->failed++;
		test->excess += test->cone - test->cone_limit;
	}
}

/* every entry marker of the vehicle's seats the unit may have (with
   open_only, only those seat_open_when_empty leaves open), for an eye
   point and a facing: whether one passes the three tests of place; *best
   gets that one, or the one nearest to passing */
static bool seat_markers_test(long vehicle, const byte *unit_object, const real *eye, const real *facing,
	s_seat_marker_test *best, bool open_only = false)
{
	byte *object = object_data(vehicle);
	bool passes = false;
	memset(best, 0, sizeof(*best));
	best->seat = NONE;
	best->failed = 4;
	if (!object || !unit_object)
		return false;
	long count = vehicle_seats(object);
	for (long s = 0; s < count && !passes; s++)
	{
		const byte *seat = seat_definition(object, s);
		if (!seat || !seat_offered_to(object, seat, unit_object) || (open_only && !seat_open_when_empty(seat, unit_object)))
			continue;
		s_object_marker markers[SEAT_ENTRY_MARKERS];
		short found = object_find_markers(vehicle, *(const long *)(seat + 0xc), markers, SEAT_ENTRY_MARKERS, false);
		for (short m = 0; m < found && !passes; m++)
		{
			s_seat_marker_test test;
			seat_marker_test(seat, s, &markers[m], eye, facing, &test);
			if (test.failed < best->failed || (test.failed == best->failed && test.excess < best->excess))
				*best = test;
			passes = test.failed == 0;
		}
	}
	return passes;
}

static int seat_marker_text(char *text, const s_seat_marker_test *test)
{
	if (test->seat == NONE)
		return sprintf(text, "no entry marker of a seat it may have");
	return sprintf(text, "the nearest entry marker to passing is seat %ld's: %.2f from the eye (reach %.2f), facing off %.2f (limit %.2f), its cone %.2f (limit %.2f)",
		test->seat, test->distance, test->reach, test->facing, test->facing_limit, test->cone, test->cone_limit);
}

/* how high a standing player's eye point (unit_get_eye_position) and its line's
   point (object_get_center_of_mass) are above the ground under it, as the host
   measures them on the players themselves (on foot, not crouching, not
   falling; the last measure kept); 0 until there is one */
static real seat_eye_height;
static real seat_line_height;
static long seat_eye_measures;

static void measure_eye_height(void)
{
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		long unit_index = player_unit(i, &parent);
		byte *unit = object_data(unit_index);
		real position[3], ground_z = 0.0f;
		if (unit_index == NONE || parent != NONE || !unit || !player_unit_position(i, position))
			continue;
		vector3f velocity;
		object_root_read_velocities(unit_index, &velocity, NULL);
		if (*(const real *)(unit + 0x2c4) != 0.0f || fabs(velocity.k) > 0.05f)
			continue;
		point3f from;
		vector3f down;
		from.x = position[0];
		from.y = position[1];
		from.z = position[2] + 1.0f;
		down.i = 0.0f;
		down.j = 0.0f;
		down.k = -5.0f;
		if (!collision_ray(FOOTSTEP_RAY, &from, &down, unit_index, NONE, &ground_z))
			continue;
		point3f eye, line;
		unit_get_eye_position(unit_index, &eye);
		object_get_center_of_mass(unit_index, &line);
		real height = eye.z - ground_z, line_height = line.z - ground_z;
		if (height > 0.2f && height < 2.0f && line_height > 0.0f && line_height < 2.0f)
		{
			if (!seat_eye_measures)
				printf("%sthe seat-entry test: a standing player's eye is %.3f above the ground under it, its line's point %.3f (%.3f across from its position; player %ld)\n",
					who, height, line_height, (real)sqrt((double)((line.x - position[0]) * (line.x - position[0]) +
					(line.y - position[1]) * (line.y - position[1]))), i);
			seat_eye_height = height;
			seat_line_height = line_height;
			seat_eye_measures++;
		}
	}
}

static bool seat_test_at_place(long vehicle, long unit_index, const real *ground, char *why, size_t why_size)
{
	byte *unit = object_data(unit_index);
	if (!unit || seat_eye_height <= 0.0f)
	{
		sprintf(why, "the eye's height is not measured yet: not judged");
		return true;
	}
	/* the facing its copy will give it there (face_seat_vehicle) */
	long vehicles[MAXIMUM_VEHICLES];
	long count = seat_vehicles(vehicles), faced = NONE;
	real nearest = SEAT_NEAR, facing[3] = {0.0f, 0.0f, 0.0f};
	for (long k = 0; k < count; k++)
	{
		point3f centre;
		object_get_world_position(vehicles[k], &centre);
		real dx = centre.x - ground[0], dy = centre.y - ground[1];
		real d = (real)sqrt((double)(dx * dx + dy * dy));
		if (d < nearest && d > 0.01f)
		{
			nearest = d;
			facing[0] = dx / d;
			facing[1] = dy / d;
			faced = vehicles[k];
		}
	}
	if (faced == NONE)
	{
		sprintf(why, "no vehicle a try may use within %.0f there: its copy would not ask", SEAT_NEAR);
		return false;
	}
	const real eye[3] = {ground[0], ground[1], ground[2] + seat_eye_height};
	s_seat_marker_test best;
	if (!seat_markers_test(vehicle, unit, eye, facing, &best, true))
	{
		int n = faced == vehicle ? sprintf(why, "facing it, of the seats open while nobody rides it ") :
			sprintf(why, "facing vehicle 0x%lx, %.2f away, of the seats open while nobody rides it ", (unsigned long)faced, nearest);
		if (n > 0 && (size_t)n < why_size)
			seat_marker_text(why + n, &best);
		return false;
	}
	/* vehicle_seat_can_take_unit's line, from the unit's point at the place to the
	   vehicle's (its collision result's +0x24 set to NONE, as there) */
	point3f from, to;
	vector3f along;
	from.x = ground[0];
	from.y = ground[1];
	from.z = ground[2] + seat_line_height;
	object_get_center_of_mass(vehicle, &to);
	along.i = to.x - from.x;
	along.j = to.y - from.y;
	along.k = to.z - from.z;
	union
	{
		byte bytes[0x100];
		struct { long type; real t; real point[3]; } hit;
	} result;
	memset(&result, 0, sizeof(result));
	*(short *)(result.bytes + 0x24) = NONE;
	if (collision_trace_line(SEAT_LINE_RAY, &from, &along, unit_index, vehicle, (s_collision_test_result *)&result))
	{
		sprintf(why, "seat %ld's marker passes, but the line from there to the vehicle hits something (kind %ld) %.2f of the way",
			best.seat, result.hit.type, result.hit.t);
		return false;
	}
	return true;
}

/* each copy, in each frame of a seat try while its own player holds X at
   a vehicle (pad_frame): the game's own verdict on that player where it
   stands. The game's own search (player_find_interaction_target: a seat when its
   priority is 4 to 6), the game's own marker test (vehicle_seat_is_in_reach) and
   leave (vehicle_seat_can_take_unit) for each seat of the vehicle the player may
   have, and this file's copy of the marker test's place part
   (seat_markers_test) beside them; one line as a try's presses end with
   no seat (a few lines for tries that got one, to compare). A try with
   no frame in which the game's own two calls let the player into some
   seat is one whose place the game's own test refuses */
static long check_try = NONE;
static long check_vehicle = NONE;
static long check_frames;	/* frames of the try with X held at a vehicle */
static long check_offered;	/* of them, frames the game's own search offered a seat */
static long check_markers;	/* frames vehicle_seat_is_in_reach held for a seat of the vehicle */
static long check_refused;	/* frames vehicle_seat_can_take_unit refused every seat whose markers held */
static long check_enterable;	/* frames both let it into some seat */
static long check_open;		/* frames this file's place test passed for a seat open while nobody rides the vehicle */
static long check_differs;	/* frames this file's place test and vehicle_seat_is_in_reach disagreed */
static bool check_sat;
static short check_priority;
static short check_seat;
static long check_object = NONE;
static real check_speeds;	/* how far apart the unit's and the vehicle's speeds were, at most */
static real check_eye[3];
static real check_facing[3];
static s_seat_marker_test check_nearest;
static s_seat_marker_test check_open_nearest;
static long checks_printed_sat;
static long game_refused_tries;	/* tries with no seat whose place the game's own test refused (no frame with check_enterable) */
static long game_offered_tries;	/* tries with no seat in which it let the player into some seat in a frame */

static void seat_check_end(void)
{
	if (check_try != NONE && check_frames > 0 && (!check_sat || checks_printed_sat < 3))
	{
		char nearest[512];
		seat_marker_text(nearest, &check_open_nearest);
		printf("%sseat try %ld at vehicle 0x%lx: %s; X held in %ld frames, the game's own search offered a seat in %ld (the last: priority %d, object 0x%lx, seat %d), its marker test held in %ld, its leave refused in %ld, both let the player into a seat in %ld; this file's place test disagreed with the marker test in %ld, passed for a seat open with no rider in %ld; at the last: the eye at (%.3f %.3f %.3f), facing (%.2f %.2f %.2f), of the seats open with no rider %s; speeds apart %.2f at most\n",
			who, check_try, (unsigned long)check_vehicle, check_sat ? "it got a seat" : "no seat", check_frames, check_offered,
			check_priority, (unsigned long)check_object, check_seat, check_markers, check_refused, check_enterable, check_differs,
			check_open, check_eye[0], check_eye[1], check_eye[2], check_facing[0], check_facing[1], check_facing[2], nearest,
			check_speeds);
		if (check_sat)
			checks_printed_sat++;
	}
	if (check_try != NONE && check_frames > 0 && !check_sat)
	{
		if (check_enterable)
			game_offered_tries++;
		else
			game_refused_tries++;
	}
	check_try = NONE;
	check_vehicle = check_object = NONE;
	check_frames = check_offered = check_markers = check_refused = check_differs = check_enterable = check_open = 0;
	check_sat = false;
	check_priority = 0;
	check_seat = NONE;
	check_speeds = 0.0f;
}

static void seat_check_frame(long own, long this_try, bool holding, long vehicle, bool seated)
{
	if (this_try != check_try)
	{
		seat_check_end();
		check_try = this_try;
	}
	if (seated)
		check_sat = true;
	long unit_index = holding ? player_unit(own, NULL) : NONE;
	byte *unit = object_data(unit_index), *object = object_data(vehicle);
	if (!unit || !object)
		return;
	check_frames++;
	check_vehicle = vehicle;
	byte offer[16];
	memset(offer, 0, sizeof(offer));
	player_find_interaction_target(own, offer);
	check_priority = *(const short *)offer;
	check_seat = *(const short *)(offer + 2);
	check_object = *(const long *)(offer + 4);
	if (check_priority >= 4 && check_priority <= 6)
		check_offered++;
	point3f eye;
	unit_get_eye_position(unit_index, &eye);
	check_eye[0] = eye.x;
	check_eye[1] = eye.y;
	check_eye[2] = eye.z;
	memcpy(check_facing, unit + 0x168, sizeof(check_facing));
	bool place = seat_markers_test(vehicle, unit, check_eye, check_facing, &check_nearest);
	if (seat_markers_test(vehicle, unit, check_eye, check_facing, &check_open_nearest, true))
		check_open++;
	bool markers = false, leave = false;
	long count = vehicle_seats(object);
	for (long s = 0; s < count; s++)
	{
		const byte *seat = seat_definition(object, s);
		if (!seat || !seat_offered_to(object, seat, unit) || !vehicle_seat_is_in_reach(vehicle, unit_index, (short)s))
			continue;
		markers = true;
		long blocker = NONE;
		bool grouped = false;
		if (vehicle_seat_can_take_unit(unit_index, vehicle, (short)s, &blocker, &grouped))
			leave = true;
	}
	if (markers)
		check_markers++;
	if (markers && !leave)
		check_refused++;
	if (leave)
		check_enterable++;
	vector3f unit_velocity, vehicle_velocity;
	object_root_read_velocities(unit_index, &unit_velocity, NULL);
	object_root_read_velocities(vehicle, &vehicle_velocity, NULL);
	real dx = unit_velocity.i - vehicle_velocity.i, dy = unit_velocity.j - vehicle_velocity.j,
		dz = unit_velocity.k - vehicle_velocity.k;
	real speeds = (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
	if (speeds > check_speeds)
		check_speeds = speeds;
	/* this file's test is the place part alone (vehicle_seat_is_in_reach also asks
	   for the speeds): a place it passes counts against the game's only
	   with the player at rest */
	if ((markers && !place) || (place && !markers && speeds < 0.05f))
		check_differs++;
}

/* the host, once a game: each low seat vehicle's seats as the seat-entry
   test reads them, and where their entry markers are now, in the
   vehicle's own frame (forward, left, up from object_get_world_position's point) and
   which way they face */
static void seat_entries_report(void)
{
	real lowest = 0.0f;
	for (long k = 0; k < first_count; k++)
		if (k == 0 || first_places[k][2] < lowest)
			lowest = first_places[k][2];
	for (long k = 0; k < first_count; k++)
	{
		long vehicle = first_vehicles[k];
		byte *object = object_data(vehicle);
		if (!object || first_places[k][2] > lowest + SEAT_RAISED)
			continue;
		const real *forward = (const real *)(object + 0x70), *up = (const real *)(object + 0x7c);
		const real left[3] = {up[1] * forward[2] - up[2] * forward[1], up[2] * forward[0] - up[0] * forward[2],
			up[0] * forward[1] - up[1] * forward[0]};
		point3f centre;
		object_get_world_position(vehicle, &centre);
		long count = vehicle_seats(object);
		for (long s = 0; s < count; s++)
		{
			const byte *seat = seat_definition(object, s);
			if (!seat)
				continue;
			s_object_marker markers[SEAT_ENTRY_MARKERS];
			short found = object_find_markers(vehicle, *(const long *)(seat + 0xc), markers, SEAT_ENTRY_MARKERS, false);
			printf("%sthe seat-entry test: vehicle 0x%lx seat %ld: flags 0x%lx, reach %.2f, facing limit %.2f, cone %.2f, speeds %.2f; %d entry markers",
				who, (unsigned long)vehicle, s, (unsigned long)*(const dword *)seat, *(const real *)(seat + 0x98),
				*(const real *)(seat + 0xa0), *(const real *)(seat + 0x9c), *(const real *)(seat + 0xa4), found);
			for (short m = 0; m < found; m++)
			{
				const real d[3] = {markers[m].matrix.position.x - centre.x, markers[m].matrix.position.y - centre.y,
					markers[m].matrix.position.z - centre.z};
				const real f[3] = {markers[m].matrix.forward.i, markers[m].matrix.forward.j, markers[m].matrix.forward.k};
				printf("%s at (%.2f %.2f %.2f) facing (%.2f %.2f %.2f)", m ? "," : ":",
					d[0] * forward[0] + d[1] * forward[1] + d[2] * forward[2], d[0] * left[0] + d[1] * left[1] + d[2] * left[2],
					d[0] * up[0] + d[1] * up[1] + d[2] * up[2], f[0] * forward[0] + f[1] * forward[1] + f[2] * forward[2],
					f[0] * left[0] + f[1] * left[1] + f[2] * left[2], f[0] * up[0] + f[1] * up[1] + f[2] * up[2]);
			}
			printf("\n");
		}
	}
}

/* the host, once a cycle, when the shooter sits: every other player whose
   unit rides in nothing is put FIRE_AHEAD[0] from the shooter's vehicle,
   FIRE_APART from each other, facing it, with the calls the seat tries
   use. The way out from the vehicle is the first of its forward and then
   each eighth of a turn either side of it, then behind it, that has the
   ground under the place and, for each of the others' places, nothing
   between FIRE_MUZZLE above the vehicle's origin and FIRE_AIM above the
   ground there (the point the shooter aims at) for the game's ray with
   the projectile's flags. A wall or a building on the way stops the
   shots; so does the edge of the platform a turret
   stands on (on map E, a line from 1.2 up passed over it, and
   so did one to the middle between the two places, while the shots at
   the farther of them hit the edge 3 from the turret). Each way is tried
   with the others side by side across it, then moved FIRE_APART to its
   left and then to its right (on map E, the level 6.5 ahead of
   a vehicle stopped the line to the right-hand place, and the left-hand
   one was clear). When no way out is clear at that distance, the same ways are
   tried at each farther one of FIRE_AHEAD; when none is clear at any, the
   others stand at the first distance in the vehicle's forward.
   Every place also keeps the place rules (place_refused): a
   way with a place in a kill volume or within PLACE_APART of a player
   that stays is passed over like one that is not clear; when no way is
   clear, the forward is taken only if its places keep the rules, or else
   the first way with the ground there whose places do, and when none
   does nobody is put (the cycle's placed is -1) */
static bool shot_line_clear(long shooter, long vehicle, const point3f *centre, real distance, real x, real y, real across,
	real ground_z, s_ray_hit *what = NULL)
{
	point3f from;
	vector3f along;
	real px = centre->x + x * distance - y * across, py = centre->y + y * distance + x * across, z = ground_z;
	if (!ground_at(px, py, ground_z, &z))
		z = ground_z;
	from.x = centre->x;
	from.y = centre->y;
	from.z = centre->z + FIRE_MUZZLE;
	along.i = px - from.x;
	along.j = py - from.y;
	along.k = z + FIRE_AIM - from.z;
	return !collision_ray(SHOT_RAY, &from, &along, vehicle, player_unit(shooter, NULL), NULL, what);
}

/* the fire's place t of count in front of a vehicle: FIRE_APART apart
   across the way (x, y) at a distance from the vehicle's origin, moved
   shift to the side; on the ground under it, or at ground_z when there is
   none within 4 */
static void front_place(const point3f *centre, real x, real y, real distance, real shift, long t, long count, real ground_z,
	real *place)
{
	real across = shift + ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART;
	place[0] = centre->x + x * distance - y * across;
	place[1] = centre->y + y * distance + x * across;
	if (!ground_at(place[0], place[1], ground_z, &place[2]))
		place[2] = ground_z;
}

/* whether all of a way's places keep the rules (place_refused; they are
   FIRE_APART from each other already): PLACE_TAKEN, or why the first that
   does not is refused, and where it is */
static int front_way_refused(const point3f *centre, real x, real y, real distance, real shift, long count, real ground_z,
	const bool *moving, real *where, long *volume)
{
	for (long t = 0; t < count; t++)
	{
		real place[3];
		front_place(centre, x, y, distance, shift, t, count, ground_z, place);
		int reason = place_refused(place, moving, NULL, 0, volume);
		if (reason != PLACE_TAKEN)
		{
			memcpy(where, place, sizeof(place));
			return reason;
		}
	}
	return PLACE_TAKEN;
}

static long place_before_vehicle(long shooter, long vehicle)
{
	static const int turns[8] = {0, 1, -1, 2, -2, 3, -3, 4};
	byte *object = object_data(vehicle);
	if (!object)
		return 0;
	point3f centre;
	object_get_world_position(vehicle, &centre);
	const real *vehicle_forward = (const real *)(object + 0x70);
	double heading = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]);
	static const real shifts[3] = {0.0f, FIRE_APART, -FIRE_APART};
	real fx = 1.0f, fy = 0.0f, ground_z = centre.z, distance = FIRE_AHEAD[0], shift = 0.0f;
	int chosen = -1;
	long others[SAMPLED_PLAYERS], count = 0;
	bool moving[SAMPLED_PLAYERS] = {false, false, false, false};
	long refused[PLACE_REASONS] = {0, 0, 0, 0}, first_volume = NONE;
	real first_killing[3] = {0.0f, 0.0f, 0.0f};
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		if (i != shooter && player_unit(i, &parent) != NONE && parent == NONE)
		{
			moving[i] = true;
			others[count++] = i;
		}
	}
	for (int a = 0; a < FIRE_DISTANCES && chosen < 0; a++)
	{
		for (int d = 0; d < 8 && chosen < 0; d++)
		{
			double angle = heading + (double)turns[d] * 0.7853982;
			real x = (real)cos(angle), y = (real)sin(angle);
			for (int m = 0; m < 3 && chosen < 0; m++)
			{
				real z = 0.0f;
				if (!ground_at(centre.x + x * FIRE_AHEAD[a] - y * shifts[m], centre.y + y * FIRE_AHEAD[a] + x * shifts[m], centre.z, &z))
					continue;
				bool clear = true;
				for (long t = 0; clear && t < count; t++)
					clear = shot_line_clear(shooter, vehicle, &centre, FIRE_AHEAD[a], x, y,
						shifts[m] + ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART, z);
				if (!clear)
					continue;
				real where[3];
				long volume = NONE;
				int reason = front_way_refused(&centre, x, y, FIRE_AHEAD[a], shifts[m], count, z, moving, where, &volume);
				if (reason != PLACE_TAKEN)
				{
					refused[reason]++;
					note_refused(front_ways_refused, reason, where, volume);
					if (reason == PLACE_KILL_VOLUME && first_volume == NONE)
					{
						memcpy(first_killing, where, sizeof(first_killing));
						first_volume = volume;
					}
					continue;
				}
				chosen = d;
				fx = x;
				fy = y;
				ground_z = z;
				distance = FIRE_AHEAD[a];
				shift = shifts[m];
			}
		}
	}
	/* when no way is clear: the vehicle's forward at the first distance as
	   before, if its places keep the rules, or else the first way (in the
	   same order) with the ground there whose places do, its lines not
	   clear; when none does, nobody is put */
	real hx = (real)cos(heading), hy = (real)sin(heading);
	bool unclear_turned = false, put = true;
	if (chosen < 0)
	{
		fx = hx;
		fy = hy;
		real where[3];
		long volume = NONE;
		int reason = front_way_refused(&centre, fx, fy, distance, 0.0f, count, ground_z, moving, where, &volume);
		if (reason != PLACE_TAKEN)
		{
			refused[reason]++;
			note_refused(front_ways_refused, reason, where, volume);
			if (reason == PLACE_KILL_VOLUME && first_volume == NONE)
			{
				memcpy(first_killing, where, sizeof(first_killing));
				first_volume = volume;
			}
			put = false;
			for (int a = 0; a < FIRE_DISTANCES && !put; a++)
				for (int d = 0; d < 8 && !put; d++)
				{
					double angle = heading + (double)turns[d] * 0.7853982;
					real x = (real)cos(angle), y = (real)sin(angle);
					for (int m = 0; m < 3 && !put; m++)
					{
						real z = 0.0f;
						if (!ground_at(centre.x + x * FIRE_AHEAD[a] - y * shifts[m], centre.y + y * FIRE_AHEAD[a] + x * shifts[m], centre.z, &z) ||
							front_way_refused(&centre, x, y, FIRE_AHEAD[a], shifts[m], count, z, moving, where, &volume) != PLACE_TAKEN)
							continue;
						put = unclear_turned = true;
						fx = x;
						fy = y;
						ground_z = z;
						distance = FIRE_AHEAD[a];
						shift = shifts[m];
					}
				}
		}
	}
	if (refused[PLACE_KILL_VOLUME] + refused[PLACE_NEAR_PLAYER])
		printf("%sthe ways out from vehicle 0x%lx refused by the place rules: %ld with a place in a kill volume, %ld with one within %.0f of a player that stays\n",
			who, (unsigned long)vehicle, refused[PLACE_KILL_VOLUME], refused[PLACE_NEAR_PLAYER], PLACE_APART);
	if (first_volume != NONE)
		printf("%s  the first place in a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, first_killing[0],
			first_killing[1], first_killing[2], first_volume);
	/* the vehicle's nose up (or down, below 0) in degrees: a weapon its
	   driver fires points where the vehicle points */
	double nose = asin(vehicle_forward[2] < -1.0f ? -1.0 : vehicle_forward[2] > 1.0f ? 1.0 : (double)vehicle_forward[2]) * 57.29578;
	printf("%sthe way out from vehicle 0x%lx: %s, at %.0f, %.0f to the side (its nose %.1f degrees up)\n", who, (unsigned long)vehicle,
		!put ? "none is clear and none keeps the place rules: nobody is put" :
		unclear_turned ? "none is clear, and its forward breaks the place rules: the first way that keeps them, not clear" :
		chosen < 0 ? "none is clear, its forward" : chosen == 0 ? "its forward, clear" : "an eighth of a turn or more off its forward, clear",
		distance, shift, nose);
	for (int a = 0; chosen < 0 && a < FIRE_DISTANCES; a++)
	{
		/* what stops the forward lines, at each distance: the level, or an
		   object (a body or a weapon a killed player left there is one) */
		real z = centre.z;
		if (!ground_at(centre.x + hx * FIRE_AHEAD[a], centre.y + hy * FIRE_AHEAD[a], centre.z, &z))
		{
			printf("%s  at %.0f ahead: no ground\n", who, FIRE_AHEAD[a]);
			continue;
		}
		for (long t = 0; t < count; t++)
		{
			s_ray_hit what;
			memset(&what, 0, sizeof(what));
			real across = ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART;
			if (shot_line_clear(shooter, vehicle, &centre, FIRE_AHEAD[a], hx, hy, across, z, &what))
				printf("%s  at %.0f ahead, %.1f to the side: clear\n", who, FIRE_AHEAD[a], across);
			else if (what.object_index != NONE)
			{
				byte *object = object_data(what.object_index);
				printf("%s  at %.0f ahead, %.1f to the side: object 0x%lx (type %d) %.0f%% of the way, at %.2f %.2f %.2f\n", who,
					FIRE_AHEAD[a], across, (unsigned long)what.object_index, object ? (int)object[0xaa] : -1, what.t * 100.0f,
					what.point[0], what.point[1], what.point[2]);
			}
			else
				printf("%s  at %.0f ahead, %.1f to the side: the level (hit %ld) %.0f%% of the way, at %.2f %.2f %.2f\n", who,
					FIRE_AHEAD[a], across, what.type, what.t * 100.0f, what.point[0], what.point[1], what.point[2]);
		}
	}
	if (!put)
	{
		front_unplaced++;
		return -1;
	}
	for (long t = 0; t < count; t++)
	{
		long unit_index = player_unit(others[t], NULL);
		real across = shift + ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART;
		point3f place;
		vector3f forward;
		real ground[3];
		front_place(&centre, fx, fy, distance, shift, t, count, ground_z, ground);
		place.x = ground[0];
		place.y = ground[1];
		place.z = ground[2] + 0.3f;
		forward.i = -fx;
		forward.j = -fy;
		forward.k = 0.0f;
		object_detach_by_type(unit_index);
		object_set_position_and_axes(unit_index, &place, &forward, g_real_math_up3d, NULL, false);
		printf("%splayer %ld is put %.1f from vehicle 0x%lx (at %.3f %.3f %.3f), %.1f to the side, at %.3f %.3f %.3f, at game time %ld\n",
			who, others[t], distance, (unsigned long)vehicle, centre.x, centre.y, centre.z, across, place.x, place.y,
			place.z, g_game_time_globals ? g_game_time_globals->game_time : -1L);
	}
	return count;
}

/* ---- the place survey: which of the places the host may
   give stand in a kill volume, for every vehicle as it stands when the
   seat tries begin (all the vehicles) or when the fire lists them (the
   ones its shooters take a seat in). Most maps have no such place, so
   the survey says on which map and beside which vehicle the rule for
   kill volumes can be tested. The host, once a game; it puts nobody. Beside a
   vehicle: the BESIDE_PLACE_COUNT places of the table, on the ground as
   put_beside_vehicle finds it. In front of one: every way out the fire
   tries (FIRE_DISTANCES distances, eight headings, three shifts) that
   has the ground under it, with front_place's places for the players
   the fire puts there ---- */
static bool places_surveyed;
static long survey_beside;	/* places beside a vehicle in a kill volume, in the game's survey */
static long survey_front;	/* ways in front of a vehicle with a place in one */

bool trigger_volume_get_matrix(long trigger_volume_index, transform4x3f *matrix);

/* how far a point is from a trigger volume's box (0 inside it), measured
   in the box's own space as trigger_volume_contains_point brings a point into it (the
   box runs from its matrix's position along its forward, left and up for
   the volume's extents, at 0x30 of its 0x44 bytes); and the box's centre.
   -1 when the volume has no place now (the object it names is gone) */
static real volume_distance(long volume, const real *point, real *centre)
{
	transform4x3f matrix;
	if (!g_scenario || !trigger_volume_get_matrix(volume, &matrix) || matrix.scale == 0.0f)
		return -1.0f;
	const real *extents = (const real *)(*(byte **)((byte *)g_scenario + 0x10c) + volume * 0x44 + 0x30);
	real x = point[0] - matrix.position.x, y = point[1] - matrix.position.y, z = point[2] - matrix.position.z;
	real local[3] =
	{
		(matrix.forward.i * x + matrix.forward.j * y + matrix.forward.k * z) / matrix.scale,
		(matrix.left.i * x + matrix.left.j * y + matrix.left.k * z) / matrix.scale,
		(matrix.up.i * x + matrix.up.j * y + matrix.up.k * z) / matrix.scale
	};
	real outside = 0.0f;
	for (int axis = 0; axis < 3; axis++)
	{
		real over = local[axis] < 0.0f ? -local[axis] : local[axis] > extents[axis] ? local[axis] - extents[axis] : 0.0f;
		outside += over * over;
	}
	centre[0] = matrix.position.x + matrix.scale * 0.5f * (matrix.forward.i * extents[0] + matrix.left.i * extents[1] + matrix.up.i * extents[2]);
	centre[1] = matrix.position.y + matrix.scale * 0.5f * (matrix.forward.j * extents[0] + matrix.left.j * extents[1] + matrix.up.j * extents[2]);
	centre[2] = matrix.position.z + matrix.scale * 0.5f * (matrix.forward.k * extents[0] + matrix.left.k * extents[1] + matrix.up.k * extents[2]);
	return matrix.scale * (real)sqrt((double)outside);
}

/* the map's kill volumes (the list kill_volume_at reads), each with how
   far the nearest of the surveyed vehicles' origins is from its box */
static void survey_kill_volumes(const long *vehicles, long vehicle_count)
{
	if (!g_scenario || !g_kill_volume_globals)
	{
		printf("%sthe place survey: no scenario or no kill volume bits\n", who);
		return;
	}
	byte *scenario = (byte *)g_scenario;
	long count = *(long *)(scenario + 0x230);
	short *volumes = *(short **)(scenario + 0x234);
	long trigger_volumes = *(long *)(scenario + 0x108), on = 0;
	for (long index = 0; volumes && index < count && index < 256; index++)
	{
		short volume = volumes[index];
		if ((g_kill_volume_globals->bits[index >> 5] & (1u << (index & 31))) || volume < 0 || volume >= trigger_volumes)
			continue;
		on++;
		real centre[3] = {0.0f, 0.0f, 0.0f}, nearest = -1.0f;
		long nearest_vehicle = NONE;
		for (long v = 0; v < vehicle_count; v++)
		{
			point3f origin;
			object_get_world_position(vehicles[v], &origin);
			real at[3] = {origin.x, origin.y, origin.z};
			real d = volume_distance(volume, at, centre);
			if (d >= 0.0f && (nearest < 0.0f || d < nearest))
			{
				nearest = d;
				nearest_vehicle = vehicles[v];
			}
		}
		const real *extents = (const real *)(*(byte **)(scenario + 0x10c) + volume * 0x44 + 0x30);
		if (nearest < 0.0f)
			printf("%sthe place survey: kill volume %ld (trigger volume %d) has no place now\n", who, index, volume);
		else
			printf("%sthe place survey: kill volume %ld (trigger volume %d), its box's centre at (%.3f %.3f %.3f), %.1f by %.1f by %.1f: the nearest vehicle 0x%lx is %.2f from it\n",
				who, index, volume, centre[0], centre[1], centre[2], extents[0], extents[1], extents[2],
				(unsigned long)nearest_vehicle, nearest);
	}
	printf("%sthe place survey: %ld kill volumes in the scenario's list, %ld of them on\n", who, count, on);
}

static void survey_places(bool armed, long others)
{
	static const int turns[8] = {0, 1, -1, 2, -2, 3, -3, 4};
	static const real shifts[3] = {0.0f, FIRE_APART, -FIRE_APART};
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles, armed);
	if (!count)
		return;
	places_surveyed = true;
	survey_beside = survey_front = 0;
	long ways_with_ground = 0;
	for (long v = 0; v < count; v++)
	{
		byte *object = object_data(vehicles[v]);
		if (!object)
			continue;
		point3f centre;
		object_get_world_position(vehicles[v], &centre);
		const real *vehicle_forward = (const real *)(object + 0x70);
		char list[BESIDE_PLACE_COUNT * 4 + 1];
		long beside = 0, beside_volume = NONE;
		list[0] = 0;
		for (long n = 0; n < BESIDE_PLACE_COUNT; n++)
		{
			real ground[3];
			beside_place(&centre, vehicle_forward, n, ground);
			long volume = kill_volume_at(ground);
			if (volume == NONE)
				continue;
			sprintf(list + strlen(list), " %ld", n);
			if (beside_volume == NONE)
				beside_volume = volume;
			beside++;
		}
		double heading = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]);
		long ways = 0, front = 0, front_volume = NONE;
		real first_front[3] = {0.0f, 0.0f, 0.0f};
		for (int a = 0; a < FIRE_DISTANCES; a++)
			for (int d = 0; d < 8; d++)
			{
				double angle = heading + (double)turns[d] * 0.7853982;
				real x = (real)cos(angle), y = (real)sin(angle);
				for (int m = 0; m < 3; m++)
				{
					real z = 0.0f;
					if (!ground_at(centre.x + x * FIRE_AHEAD[a] - y * shifts[m], centre.y + y * FIRE_AHEAD[a] + x * shifts[m], centre.z, &z))
						continue;
					ways++;
					for (long t = 0; t < others; t++)
					{
						real place[3];
						front_place(&centre, x, y, FIRE_AHEAD[a], shifts[m], t, others, z, place);
						long volume = kill_volume_at(place);
						if (volume == NONE)
							continue;
						if (front_volume == NONE)
						{
							memcpy(first_front, place, sizeof(first_front));
							front_volume = volume;
						}
						front++;
						break;
					}
				}
			}
		survey_beside += beside;
		survey_front += front;
		ways_with_ground += ways;
		long gunner_seats = 0, seats = vehicle_seats(object, &gunner_seats);
		printf("%sthe place survey: vehicle 0x%lx (%ld seats, %ld of them a gunner's) at (%.3f %.3f %.3f), its up %.2f: %ld of %d places beside it in a kill volume%s%s",
			who, (unsigned long)vehicles[v], seats, gunner_seats, centre.x, centre.y, centre.z, ((const real *)(object + 0x7c))[2],
			beside, (int)BESIDE_PLACE_COUNT,
			beside ? " (the table's" : "", list);
		if (beside)
			printf("; trigger volume %ld)", beside_volume);
		printf("; %ld of %ld ways in front of it with the ground there have a place in one (for %ld players)", front, ways,
			others);
		if (front)
			printf(", the first at (%.3f %.3f %.3f), trigger volume %ld", first_front[0], first_front[1], first_front[2],
				front_volume);
		printf("\n");
	}
	printf("%sthe place survey of %ld %svehicles: %ld places beside them and %ld of %ld ways in front of them in a kill volume\n",
		who, count, armed ? "armed " : "", survey_beside, survey_front, ways_with_ground);
	survey_kill_volumes(vehicles, count);
}

/* ---- the kill volume edge (PORT_TEST_KILL_EDGE 1, with the
   fire, PORT_TEST_ACTIONS 4). The place survey found no place beside or
   in front of a vehicle in a kill volume where the vehicles stand, so in
   a plain run the place rules' kill volume path does not run. With this
   switch the host moves the fire's first vehicle (the first armed one,
   which the first cycle's shooter is put beside) once, at game time
   KILL_EDGE_TICKS, onto the ground just outside a kill volume, its left
   towards the volume's box, so that the shooter's first places beside it
   (on its left, 0.9 and 1.3 away) and the others' places on the forward
   way's left stand in the volume, and the rules must pass them over. The
   spot: along each upright side of each kill volume's box (every
   KILL_EDGE_STEP, at heights from its top down to its bottom), the
   nearest to the vehicle (a metre up or down counting as KILL_EDGE_CLIMB
   along the level, so that a spot at the vehicle's own height comes
   first; on map E the nearest that keeps the rules below is on a roof 21
   above the street, where the fire still passes, though a player put in
   front of the vehicle there drops off and dies before it) that is
   KILL_EDGE_OUT[] outside the side, has ground under it no more than
   KILL_EDGE_DROP below the ground under the vehicle (on map
   A the only spot left was at the foot of the cliffs, 26 below, beside
   the box under the whole map, and the shooter put there died before
   the fire), stands in no kill volume
   itself, has level ground under the vehicle (1.5 ahead and behind along
   the side and 1.2 to its right, within KILL_EDGE_LEVEL of the spot's
   height and in no kill volume: on map A a spot on a slope beside a small
   volume let the vehicle slide into the pit below, with a player it
   struck), and puts the first place of the table (on its left, 0.9 away)
   in this volume. When no spot keeps all that, nothing is moved and the
   check below is not made. The game's own call moves it (0xb75a0, as the
   seat tries move a unit); its height above the ground is kept */
#define KILL_EDGE_TICKS 150
#define KILL_EDGE_STEP 2.0f
#define KILL_EDGE_CLIMB 4.0f
#define KILL_EDGE_LEVEL 0.3f
#define KILL_EDGE_DROP 8.0f
static const real KILL_EDGE_OUT[] = {0.6f, 0.5f, 0.7f};
static bool kill_edge_done;
static long kill_edge_vehicle = NONE;	/* the vehicle moved, in this game */

static void kill_edge_move(void)
{
	kill_edge_done = true;
	long vehicles[MAXIMUM_VEHICLES];
	if (!g_scenario || !g_kill_volume_globals || !find_vehicles(vehicles, true))
	{
		printf("%sthe kill volume edge: no armed vehicle or no kill volume list; nothing moved\n", who);
		return;
	}
	long vehicle = vehicles[0];
	point3f origin;
	object_get_world_position(vehicle, &origin);
	real below = 0.0f, height = 0.0f;
	if (ground_at(origin.x, origin.y, origin.z, &below))
		height = origin.z - below;
	byte *scenario = (byte *)g_scenario;
	long count = *(long *)(scenario + 0x230);
	short *volumes = *(short **)(scenario + 0x234);
	long trigger_volumes = *(long *)(scenario + 0x108);
	real best = -1.0f, best_spot[3] = {0.0f, 0.0f, 0.0f}, best_out[2] = {0.0f, 0.0f}, best_offset = 0.0f;
	long best_index = NONE, best_volume = NONE, sides = 0, spots = 0;
	for (long index = 0; volumes && index < count && index < 256; index++)
	{
		short volume = volumes[index];
		if ((g_kill_volume_globals->bits[index >> 5] & (1u << (index & 31))) || volume < 0 || volume >= trigger_volumes)
			continue;
		transform4x3f matrix;
		if (!trigger_volume_get_matrix(volume, &matrix) || matrix.scale != 1.0f || matrix.up.k < 0.9f)
			continue;	/* placed on an object, scaled or not upright */
		const real *extents = (const real *)(*(byte **)(scenario + 0x10c) + volume * 0x44 + 0x30);
		const vector3f *axes[2] = {&matrix.forward, &matrix.left};
		for (int a = 0; a < 2; a++)
			for (int far_side = 0; far_side < 2; far_side++)
			{
				/* the side across axis a, at 0 or at its extent; out is
				   its outward normal on the level */
				int b = 1 - a;
				real sign = far_side ? 1.0f : -1.0f;
				real out[2] = {sign * axes[a]->i, sign * axes[a]->j};
				real length = (real)sqrt((double)(out[0] * out[0] + out[1] * out[1]));
				if (length < 0.5f)
					continue;
				out[0] /= length;
				out[1] /= length;
				sides++;
				long steps = (long)(extents[b] / KILL_EDGE_STEP);
				for (long n = 0; n <= steps && n < 512; n++)
				{
					real along = steps ? extents[b] * (real)n / (real)steps : extents[b] * 0.5f;
					for (real up = extents[2]; up > -4.0f; up -= 4.0f)
					{
						real local[3];
						local[a] = far_side ? extents[a] : 0.0f;
						local[b] = along;
						local[2] = up < 0.0f ? 0.0f : up;
						real edge[3] =
						{
							matrix.position.x + matrix.forward.i * local[0] + matrix.left.i * local[1] + matrix.up.i * local[2],
							matrix.position.y + matrix.forward.j * local[0] + matrix.left.j * local[1] + matrix.up.j * local[2],
							matrix.position.z + matrix.forward.k * local[0] + matrix.left.k * local[1] + matrix.up.k * local[2]
						};
						bool taken = false;
						for (unsigned int k = 0; k < sizeof(KILL_EDGE_OUT) / sizeof(KILL_EDGE_OUT[0]) && !taken; k++)
						{
							real spot[3] = {edge[0] + out[0] * KILL_EDGE_OUT[k], edge[1] + out[1] * KILL_EDGE_OUT[k], 0.0f};
							if (!ground_at(spot[0], spot[1], edge[2], &spot[2]) || spot[2] < origin.z - height - KILL_EDGE_DROP)
								continue;
							real dx = spot[0] - origin.x, dy = spot[1] - origin.y, dz = spot[2] + height - origin.z;
							real move = (real)sqrt((double)(dx * dx + dy * dy)) + KILL_EDGE_CLIMB * (dz < 0.0f ? -dz : dz);
							if (best >= 0.0f && move >= best)
								continue;
							if (kill_volume_at(spot) != NONE)
								continue;
							/* level ground under the vehicle: (out, along) */
							static const real feet[3][2] = {{0.0f, 1.5f}, {0.0f, -1.5f}, {1.2f, 0.0f}};
							bool level = true;
							for (int f = 0; f < 3 && level; f++)
							{
								real foot[3] =
								{
									spot[0] + out[0] * feet[f][0] - out[1] * feet[f][1],
									spot[1] + out[1] * feet[f][0] + out[0] * feet[f][1],
									0.0f
								};
								level = ground_at(foot[0], foot[1], spot[2] + 0.5f, &foot[2]) &&
									foot[2] - spot[2] < KILL_EDGE_LEVEL && spot[2] - foot[2] < KILL_EDGE_LEVEL &&
									kill_volume_at(foot) == NONE;
							}
							if (!level)
								continue;
							real first[3] = {spot[0] - out[0] * 0.9f, spot[1] - out[1] * 0.9f, spot[2]};
							if (!ground_at(first[0], first[1], spot[2] + height, &first[2]))
								first[2] = spot[2] + height;
							if (kill_volume_at(first) != volume)
								continue;
							spots++;
							taken = true;
							best = move;
							memcpy(best_spot, spot, sizeof(best_spot));
							best_out[0] = out[0];
							best_out[1] = out[1];
							best_offset = KILL_EDGE_OUT[k];
							best_index = index;
							best_volume = volume;
						}
						if (taken)
							break;
					}
				}
			}
	}
	if (best_volume == NONE)
	{
		printf("%sthe kill volume edge: no spot found along %ld sides of the kill volumes for vehicle 0x%lx; nothing moved\n",
			who, sides, (unsigned long)vehicle);
		return;
	}
	/* its left (the forward turned a quarter to the left) towards the box */
	point3f place;
	vector3f forward;
	place.x = best_spot[0];
	place.y = best_spot[1];
	place.z = best_spot[2] + height + 0.05f;
	forward.i = -best_out[1];
	forward.j = best_out[0];
	forward.k = 0.0f;
	object_detach_by_type(vehicle);
	object_set_position_and_axes(vehicle, &place, &forward, g_real_math_up3d, NULL, false);
	kill_edge_vehicle = vehicle;
	printf("%sthe kill volume edge: vehicle 0x%lx moved from (%.3f %.3f %.3f) to (%.3f %.3f %.3f), %.1f outside a side of kill volume %ld (trigger volume %ld), its left towards it, at game time %ld (%ld sides looked at, %ld spots nearer than the one before)\n",
		who, (unsigned long)vehicle, origin.x, origin.y, origin.z, place.x, place.y, place.z, best_offset, best_index,
		best_volume, g_game_time_globals ? g_game_time_globals->game_time : -1L, sides, spots);
}

/* the shooter's copy: its player turned to its target (the point 0.5
   above that unit's origin, from its own unit's place). The target is the
   nearest other player at the fire's first frame, and is held from then
   on: the others stand 2 apart at about the same distance, and an aim
   that went to whichever was nearer in each frame swung between them,
   so a turret's gun, which turns only so far a tick, ended between the
   two and hit neither */
static void aim_at_target(long own, long local_index, long *target)
{
	real from[3], to[3], best = -1.0f;
	vector3f forward;
	if (!player_unit_position(own, from))
		return;
	long held = *target;
	if (held != NONE && !player_unit_position(held, to))
		held = NONE;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (i == own || (held != NONE && i != held) || !player_unit_position(i, to))
			continue;
		real dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] + FIRE_AIM - from[2];
		real d = (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
		if (d > 0.01f && (best < 0.0f || d < best))
		{
			best = d;
			*target = i;
			forward.i = dx / d;
			forward.j = dy / d;
			forward.k = dz / d;
		}
	}
	if (best > 0.0f)
		player_control_point_view(local_index, &forward);
}

/* the gamepad in the fire cycle, and this copy's record of the cycle */
static void pad_fire(bool hosting, s_pad_state *pad)
{
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	long players = port_link_test_setting_number("PORT_TEST_MEMBERS", 2);
	if (hosting && !kill_edge_done && ticks >= KILL_EDGE_TICKS && port_link_test_setting_number("PORT_TEST_KILL_EDGE", 0) != 0)
		kill_edge_move();
	if (ticks < 300 || players < 2 || players > SAMPLED_PLAYERS)
		return;
	long cycle_ticks = FIRE_CYCLE * 30 / 1000;
	long k = (ticks - 300) / cycle_ticks;
	unsigned int c = (unsigned int)((ticks - 300) % cycle_ticks) * 1000 / 30;
	long shooter = k % players;
	long local_index = NONE, parent = NONE;
	long own = own_player(&local_index);
	bool seated = own != NONE && player_unit(own, &parent) != NONE && parent != NONE;
	s_fire_cycle *cycle = k < FIRE_CYCLES ? &own_fire.cycles[k] : NULL;
	if (cycle && cycle->shooter == NONE)
	{
		memset(cycle, 0, sizeof(*cycle));
		cycle->shooter = shooter;
		cycle->vehicle = NONE;
		cycle->target = NONE;
		cycle->objects_start = -1;
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
			cycle->units[i] = NONE;
		if (k + 1 > own_fire.count)
			own_fire.count = k + 1;
	}
	long shooter_parent = NONE;
	long shooter_unit = player_unit(shooter, &shooter_parent);
	if (c < FIRE_SEAT_TO)
	{
		if (k == 0 && c < 100 && !fire_listed)
		{
			/* the map's vehicles, once */
			long all[MAXIMUM_VEHICLES], armed[MAXIMUM_VEHICLES];
			long count = find_vehicles(all), armed_count = find_vehicles(armed, true);
			fire_listed = true;
			for (long v = 0; v < count; v++)
			{
				byte *object = object_data(all[v]);
				bool chosen = false;
				long gunner_seats = 0;
				long seats = object ? vehicle_seats(object, &gunner_seats) : 0;
				for (long a = 0; a < armed_count; a++)
					chosen = chosen || armed[a] == all[v];
				printf("%svehicle 0x%lx: %ld seats, %ld of them a gunner's, weapon 0x%lx%s\n", who, (unsigned long)all[v],
					seats, gunner_seats, object ? (unsigned long)vehicle_weapon(object) : 0xffffffffUL,
					chosen ? " (one the shooters take a seat in)" : "");
			}
		}
		if (hosting && !places_surveyed)
			survey_places(true, players - 1);
		if (hosting)
			place_by_vehicles(1000 + k * 16 + (long)(c / VARIED_TRY), shooter, true);
		unsigned int t = c % VARIED_TRY;
		if (own == shooter && !seated)
		{
			face_nearest_vehicle(own, local_index, true);
			if (t >= VARIED_TRY_PRESS && t < VARIED_TRY_LET_GO)
				pad->analog[2] = 255;
		}
		else if (own == shooter && !in_gunner_seat(player_unit(own, NULL)) && t >= VARIED_TRY_PRESS &&
			t < VARIED_TRY_LET_GO && c + VARIED_TRY < FIRE_SEAT_TO)
		{
			/* a seat that does not fire (a driver's or a passenger's): out
			   again, for the next try's place */
			pad->analog[2] = 255;
		}
		return;
	}
	if (!cycle)
		return;
	if (c < FIRE_FROM)
	{
		if (hosting && !cycle->placed && shooter_unit != NONE && shooter_parent != NONE)
			cycle->placed = place_before_vehicle(shooter, shooter_parent);
		return;
	}
	if (c < FIRE_LEAVE_TO)
	{
		bool firing = c < FIRE_TO;
		if (cycle->objects_start < 0)
		{
			/* the fire's start: the shooter's seat and the others' state */
			cycle->vehicle = shooter_unit != NONE ? shooter_parent : NONE;
			cycle->gunner = cycle->vehicle == NONE ? 0 :
				(in_gunner_seat(shooter_unit) ? 1 : 0) | (gunner_seat_occupant(cycle->vehicle) == shooter_unit ? 2 : 0);
			cycle->objects_start = g_object_headers ? g_object_headers->actual_count : 0;
			cycle->objects_most = cycle->objects_start;
			for (long i = 0; i < SAMPLED_PLAYERS; i++)
			{
				long unit_index = i == shooter ? NONE : player_unit(i, NULL);
				real shield = 0.0f, body = 0.0f;
				if (unit_index == NONE || !unit_vitality(unit_index, &shield, &body))
					continue;
				cycle->units[i] = unit_index;
				cycle->shield_start[i] = cycle->shield_least[i] = shield;
				cycle->body_start[i] = cycle->body_least[i] = body;
			}
		}
		if (firing)
		{
			cycle->fire_frames++;
			if (shooter_unit != NONE && shooter_parent != NONE)
				cycle->sat_frames++;
			if (cycle->vehicle != NONE && vehicle_barrel_firing(cycle->vehicle))
				cycle->shot_frames++;
		}
		if (g_object_headers && g_object_headers->actual_count > cycle->objects_most)
			cycle->objects_most = g_object_headers->actual_count;
		/* until the seat is left: shots still on their way */
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
		{
			if (cycle->units[i] == NONE || cycle->killed[i])
				continue;
			real shield = 0.0f, body = 0.0f;
			if (player_unit(i, NULL) != cycle->units[i] || !unit_vitality(cycle->units[i], &shield, &body))
			{
				cycle->killed[i] = 1;
				continue;
			}
			if (shield < cycle->shield_least[i])
				cycle->shield_least[i] = shield;
			if (body < cycle->body_least[i])
				cycle->body_least[i] = body;
		}
		if (own == shooter && seated)
		{
			if (firing)
			{
				aim_at_target(own, local_index, &cycle->target);
				pad->analog[7] = 255;
			}
			else if (c < FIRE_TO + 700)
				pad->analog[2] = 255;
		}
		if (c >= FIRE_TO + 500 && !cycle->judged)
		{
			/* half a second after the trigger is let go (the shots have
			   landed): a gunner that held the trigger in a seat for the
			   whole fire and hurt nobody leaves that vehicle out from now
			   on, unless it is the last one with a weapon. Each copy judges
			   by its own record; the hurts it sees are the host's (the
			   client check) */
			cycle->judged = 1;
			bool hurt = false;
			for (long i = 0; i < SAMPLED_PLAYERS; i++)
				hurt = hurt || fire_hurt(cycle, i);
			long armed[MAXIMUM_VEHICLES];
			if (cycle->vehicle != NONE && (cycle->gunner & 2) && cycle->sat_frames == cycle->fire_frames && !hurt &&
				find_vehicles(armed, true) > 1 && silent_count < MAXIMUM_VEHICLES)
			{
				silent_vehicles[silent_count++] = cycle->vehicle;
				printf("%svehicle 0x%lx: its gunner held the trigger through the fire (a barrel firing in %ld of %ld frames) "
					"and hurt nobody: left out of the later cycles\n", who, (unsigned long)cycle->vehicle,
					cycle->shot_frames, cycle->fire_frames);
			}
		}
	}
}

/* a cycle as this copy saw it, one line */
static void fire_report(long k, const s_fire_cycle *cycle)
{
	printf("%svehicle fire, cycle %ld: shooter %ld ", who, k, cycle->shooter);
	if (cycle->vehicle == NONE)
		printf("had no seat when the fire began");
	else
		printf("sat in vehicle 0x%lx (%s gunner's seat, %s the vehicle's gunner) for %ld of %ld frames of the fire",
			(unsigned long)cycle->vehicle, (cycle->gunner & 1) ? "a" : "not a", (cycle->gunner & 2) ? "and" : "not",
			cycle->sat_frames, cycle->fire_frames);
	printf("; objects %ld, at most %ld; a barrel firing in %ld frames", cycle->objects_start, cycle->objects_most,
		cycle->shot_frames);
	if (cycle->target != NONE)
		printf(" (this copy's shooter aimed at player %ld)", cycle->target);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (cycle->units[i] == NONE)
			continue;
		printf("; player %ld shield %.2f to %.2f, body %.2f to %.2f%s", i, cycle->shield_start[i],
			cycle->shield_least[i], cycle->body_start[i], cycle->body_least[i], cycle->killed[i] ? ", killed" : "");
	}
	printf("\n");
}

/* ---- voice (PORT_TEST_VOICE 1): every copy has the scripted
   headset on its first port (PORT_ONLINE_HEADSET 0, online_host.h), and
   the copies talk through the game's own voice code: the engine hands
   the game a talker's frames (LocalChatDataReady 0x555f0), the game
   routes and queues them (voice_send_local_chat_data 0x53a20), its network carries
   them with its packets (network_observer_channel_write_voice 0x765c0, voice_receive_packet
   0x54810), and the far end's game hands them to its engine for the
   talker it registered (voice_update_remote_talker 0x54410,
   voice_xhv_submit_packet 0x553b0). The frames carry numbers, so a copy
   knows how many of a talker's frames it heard and how many were lost.

   In the lobby, once every member is in and the host's game counts them
   all as connected, every copy talks at once for VOICE_LOBBY_TALK and
   listens VOICE_LOBBY_LISTEN more; every frame must play in its talker's
   order (the engine puts relayed frames back in order). The host then
   records and plays a voice message through the game's own voice mail
   calls (voice_mail_on_the_host). In the map the
   players take turns of VOICE_TURN of game time, in the order of their
   slots (the same on every copy, by the game's tick count): the turn's
   player talks from VOICE_TALK_FROM to VOICE_TALK_TO and is quiet for the
   rest. For each turn a copy keeps what its headset gave or what it
   heard, how far the talker's unit was from its own player's, and in how
   many of its frames the game itself took the talker as talking
   (voice_player_is_speaking 0x53750, the test behind the game's talker marks).

   In a game the voice goes by distance: the talker's own copy sends its
   frames to the players within the motion sensor's range and 1.5 more
   (voice_player_settings_update_proximity 0x57080; the range is the hud globals', g_hud_tag_settings). So
   the gamepads rest after the walk, and the host puts the other players
   at a distance from each turn's talker when the turn begins: in the
   first round (a turn each) they stay where they are, in the second they
   stand VOICE_EDGE inside that distance, in the third VOICE_EDGE outside
   it, and so on in turn (or 1.5 or 3 farther from it, where the level has
   no level ground that near it). A copy must hear a talker that stays
   inside and must hear nothing of one that stays outside.

   With PORT_TEST_RADIO 1, in a game of teams, the talker of a round
   outside holds the white button while it talks, and a moment before and
   after. The game then sends its voice to its whole team, however far away
   (voice_observer_update_talk_button 0x57620 reads the button, voice_observer_update_local_talkers 0x57360 names
   the players), and to nobody else: a copy whose player is on the talker's
   team must hear it, and one whose player is not must hear nothing. Whether
   two players are of one team is the game's own answer (voice_players_on_same_side
   0x57270). Everybody starts on the first team, so with three machines or
   more the last client takes the second once the session has teams
   (radio_other_team). The lobby's screen stops the countdown when there are
   more teams than the map's entry in the level tables takes, so the map
   comes from the tables. */

bool voice_player_is_speaking(long player);
bool voice_players_on_same_side(long player, long other);
dword voice_get_local_player_mask(void);
dword voice_get_player_mask(void);
long voice_get_current_member_value(void);

enum
{
	VOICE_LOBBY_TALK = 4000,
	VOICE_LOBBY_LISTEN = 1500,
	VOICE_TURN = 8000,
	VOICE_TALK_FROM = 1000,
	VOICE_TALK_TO = 5000,
	VOICE_TURNS = 24,
	VOICE_RADIO_AROUND = 300	/* the white button goes down this long before a talk, and up after */
};
static const real VOICE_EDGE = 1.0f;
static const real VOICE_MARGIN = 0.25f;
/* how far a place must be from every other player and from every place
   given before it in the same turn (two listeners were often
   put on nearly the same spot, 0.31 to 1.84 apart) */
static const real VOICE_APART = 2.0f;

static bool voice_asked;
static bool voice_radio;	/* PORT_TEST_RADIO */
static bool voice_radio_down;	/* this copy's gamepad holds the white button now */

/* whether this copy is the one whose player takes the second team */
static bool radio_alone(void)
{
	return voice_radio && members_expected > 2 && who[1] != 'h' &&
		port_link_test_setting_number("PORT_TEST_CLIENT", 1) == members_expected - 1;
}

/* how far a talker's voice goes in a game, as voice_player_settings_update_proximity 0x57080 has
   it: the motion sensor's range (8 without the hud globals) and 1.5 */
static real voice_reach(void)
{
	return (g_hud_tag_settings ? g_hud_tag_settings->motion_sensor_range : 8.0f) + 1.5f;
}

/* a mark: what the headset had given and heard when it was set */
struct s_voice_mark
{
	unsigned int given;
	port_voice_heard heard[SAMPLED_PLAYERS];
};

static void voice_mark(s_voice_mark *mark)
{
	mark->given = port_voice_captured(0);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		/* the frames a talker's game did not send this copy since its last
		   one here are not lost ones */
		port_voice_heard_anew((unsigned int)i);
		port_voice_heard_from((unsigned int)i, &mark->heard[i]);
	}
}

/* what was heard from a talker since a mark */
struct s_voice_heard
{
	unsigned int frames;	/* the talker's frames */
	unsigned int lost;	/* numbers missing between them */
	unsigned int swapped;	/* frames that came after a later one */
	unsigned int changed;	/* frames that are not the headset's */
	unsigned int first;	/* the first and the last number, when there is a frame */
	unsigned int last;
	unsigned int behind;	/* the most numbers and milliseconds a frame out of order came */
	unsigned int late;	/* behind the last one (since the copy began) */
};

static void voice_since(const s_voice_mark *mark, long talker, s_voice_heard *heard)
{
	port_voice_heard now;
	memset(&now, 0, sizeof(now));
	port_voice_heard_from((unsigned int)talker, &now);
	const port_voice_heard *then = &mark->heard[talker];
	heard->frames = now.frames - then->frames;
	heard->lost = now.lost - then->lost;
	heard->swapped = now.out_of_order - then->out_of_order;
	heard->changed = now.unknown - then->unknown;
	heard->first = now.first;
	heard->last = now.last;
	heard->behind = now.behind;
	heard->late = now.late;
	/* a frame that came after a later one was counted as missing when the
	   later one came */
	if (heard->lost >= heard->swapped)
		heard->lost -= heard->swapped;
}

/* the lobby's copies wait for each other before they talk: each client
   says it is ready with the file "NAME-voice-ready", and the host says
   when, with the file "voice-lobby" */
static void voice_wait_in_the_lobby(const char *directory)
{
	bool hosting = who[1] == 'h';
	/* every copy first waits until its own game has every member's player
	   among the voice players, its own among them, and counts every member
	   as connected (the mask the routing sends by, voice_routing_build_route 0x565c0;
	   on a slow or lossy link a client's game gets the session's
	   updates later, and talks to nobody until then), and says so; the
	   host waits for them all */
	dword everyone = (1 << members_expected) - 1;
	unsigned int waited = port_link_test_milliseconds();
	while (((voice_get_player_mask() & everyone) != everyone || !voice_get_local_player_mask() ||
		(voice_get_current_member_value() & everyone) != everyone) &&
		port_link_test_milliseconds() - waited < 10000)
	{
		frame();
		pace();
	}
	printf("%svoice: this copy's game has players %04lx, its own %04lx, and members %04lx connected, %u ms after the lobby's wait began\n", who,
		(unsigned long)voice_get_player_mask(), (unsigned long)voice_get_local_player_mask(),
		(unsigned long)voice_get_current_member_value(), port_link_test_milliseconds() - waited);
	check((voice_get_player_mask() & everyone) == everyone && voice_get_local_player_mask() != 0,
		"voice: this copy's game has every member's player before the talk (voice_get_player_mask 0x54b10)");
	check((voice_get_current_member_value() & everyone) == everyone,
		"voice: and counts every member as connected (voice_get_current_member_value 0x54ac0)");
	if (hosting)
	{
		for (long k = 1; k < members_expected; k++)
		{
			char name[32];
			if (k == 1)
				strcpy(name, "client-voice-ready");
			else
				sprintf(name, "client%ld-voice-ready", k);
			while (!file_there(directory, numbered(name)) && port_link_test_milliseconds() - waited < 30000)
			{
				frame();
				pace();
			}
		}
		printf("%svoice: every copy is ready to talk, %u ms after the lobby's wait began\n", who, port_link_test_milliseconds() - waited);
		tell(directory, numbered("voice-lobby"));
	}
	else
	{
		tell(directory, numbered(client_file("voice-ready")));
		while (!file_there(directory, numbered("voice-lobby")) && port_link_test_milliseconds() - waited < 30000)
		{
			frame();
			pace();
		}
	}
}

/* the sound headset in the lobby (PORT_TEST_SPEAK, milliseconds): the
   host's microphone is a sound file, which it speaks for that long; every
   other copy must hear it through its own game. What its earpiece wrote
   is compared with the file by system_link_game_test.py.

   A client with PORT_TEST_SPEAKERS has no headset. In the
   lobby its game routes a remote talker by voice_player_settings_update_passive (0x57960):
   the local player's route is 1, a headset, only when the player has one
   (voice_read_enabled_mask, voice_route_apply_port_state 0x57d60), so with none it is 2,
   the radio, and voice_talker_apply_routes (0x57eb0) gives the talker bins 0 to 2
   on port 4, the speakers, and priority 0 there; the profile's "voice
   through TV" (port state 1, the default 0 here) gives the same, and only
   port state 3 gives none. So the copy must see the talker on at the
   speakers, the host side must feed them the talk (port_voice_speakers_fed),
   and the voice source must have played it all by the end of the listen
   (port_voice_speakers_held 0): it holds what it was fed until the sound
   device's mixer takes it (sound_voice_mix). The script compares the
   copy's whole sound output (speakers.wav) with the file as well. */
static long speak_milliseconds;
static bool speakers_asked;
/* a client: the player its game took as the talker in the lobby */
static long speak_lobby_talker = NONE;

static void speak_in_the_lobby(const char *directory)
{
	if (!speak_milliseconds)
		return;
	bool hosting = who[1] == 'h';
	voice_wait_in_the_lobby(directory);
	step("voice: the host speaks in the lobby");
	bool speakers = speakers_asked && !hosting;
	if (speakers)
		check(g_voice_xhv.initialized && !g_voice_xhv.communicator_present[0],
			"voice: this copy has no headset, and the game's voice is up (voice_xhv_create 0x55810)");
	else
		check(g_voice_xhv.initialized && g_voice_xhv.communicator_present[0],
			"voice: the game has this copy's headset (voice_xhv_create 0x55810 reads it from the engine)");
	dword all = voice_get_player_mask(), local = voice_get_local_player_mask();
	long talker = NONE, marked = 0, count = 0;
	/* the speakers: each player's frames fed before the talk, the frames
	   of the copy that found it on, and the most the voice source held */
	unsigned int fed_before[SAMPLED_PLAYERS], held_most[SAMPLED_PLAYERS];
	long on_frames[SAMPLED_PLAYERS];
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		fed_before[i] = port_voice_speakers_fed((unsigned int)i);
		held_most[i] = 0;
		on_frames[i] = 0;
	}
	s_voice_mark mark;
	voice_mark(&mark);
	unsigned int start = port_link_test_milliseconds(), now = start;
	if (hosting)
		port_voice_talk(0, 1);
	for (; now - start < (unsigned int)speak_milliseconds + VOICE_LOBBY_LISTEN; now = port_link_test_milliseconds())
	{
		if (now - start >= (unsigned int)speak_milliseconds)
			port_voice_talk(0, 0);
		frame();
		pace();
		count++;
		for (long i = 0; !hosting && i < SAMPLED_PLAYERS; i++)
		{
			if ((all & (1 << i)) && !(local & (1 << i)) && voice_player_is_speaking(i))
			{
				marked++;
				talker = i;
			}
			if (port_voice_speakers_on((unsigned int)i))
				on_frames[i]++;
			if (port_voice_speakers_held((unsigned int)i) > held_most[i])
				held_most[i] = port_voice_speakers_held((unsigned int)i);
		}
	}
	if (hosting)
	{
		printf("%svoice: the microphone gave %u frames in %ld ms of talk\n", who, port_voice_captured(0) - mark.given, speak_milliseconds);
		check(port_voice_captured(0) > mark.given, "voice: the host's microphone has something to say");
		return;
	}
	port_voice_heard heard;
	memset(&heard, 0, sizeof(heard));
	if (talker != NONE)
		port_voice_heard_from((unsigned int)talker, &heard);
	speak_lobby_talker = talker;
	/* with no headset the copy's frames are counted as not the scripted
	   headset's (port_voice_hear), since the sound headset is not there to
	   take them: those are the talk's frames */
	unsigned int got = speakers ? heard.frames + heard.unknown : heard.frames;
	printf("%svoice: the %s got %u frames from player %ld (%u given up); the game took it as talking in %ld of %ld frames\n", who,
		speakers ? "engine" : "earpiece", got, talker, heard.lost, marked, count);
	check(talker != NONE && got > 0, "voice: this copy hears the host speak, and its game takes it as talking");
	if (talker == NONE)
		return;
	unsigned int fed = port_voice_speakers_fed((unsigned int)talker) - fed_before[talker];
	unsigned int held = port_voice_speakers_held((unsigned int)talker);
	printf("%sspeakers: the game had player %ld on them in %ld of %ld frames (on at the end: %d); %u of its frames were fed to "
		"the voice source, which held at most %u samples and holds %u at the end\n", who, talker, on_frames[talker], count,
		port_voice_speakers_on((unsigned int)talker), fed, held_most[talker], held);
	if (!speakers)
		return;
	check(on_frames[talker] > 0, "speakers: with no headset the game plays the talker on the speakers (port 4's priority 0, voice_talker_apply_routes 0x57eb0)");
	check(fed > 0 && fed >= got,
		"speakers: every frame of the talk is fed to the sound device's voice source, decoded (sound_voice_feed)");
	check(held_most[talker] > 0 && held == 0,
		"speakers: and the voice source has played it all by the end (its mixer takes it: sound_voice_mix)");
}

/* the lobby: every copy talks at once and must hear every other member */
static void voice_in_the_lobby(const char *directory)
{
	if (!voice_asked)
		return;
	voice_wait_in_the_lobby(directory);
	step("voice: every copy talks in the lobby");
	dword local = voice_get_local_player_mask(), all = voice_get_player_mask();
	printf("%svoice in the lobby: the game's voice mode %ld, players %04lx, this copy's %04lx, headset %d\n", who,
		g_voice_globals.mode, (unsigned long)all, (unsigned long)local, (int)g_voice_xhv.communicator_present[0]);
	check(g_voice_xhv.initialized && g_voice_xhv.communicator_present[0],
		"voice: the game has this copy's headset (voice_xhv_create 0x55810 reads it from the engine)");
	s_voice_mark mark;
	voice_mark(&mark);
	long count = 0, marked[SAMPLED_PLAYERS] = {0, 0, 0, 0}, late[SAMPLED_PLAYERS] = {0, 0, 0, 0}, late_count = 0;
	unsigned int start = port_link_test_milliseconds(), now = start;
	port_voice_talk(0, 1);
	for (; now - start < VOICE_LOBBY_TALK + VOICE_LOBBY_LISTEN; now = port_link_test_milliseconds())
	{
		if (now - start >= VOICE_LOBBY_TALK)
			port_voice_talk(0, 0);
		frame();
		pace();
		if (now - start < VOICE_LOBBY_TALK)
		{
			count++;
			for (long i = 0; i < SAMPLED_PLAYERS; i++)
				marked[i] += voice_player_is_speaking(i);
		}
		else if (now - start >= VOICE_LOBBY_TALK + 1000)
		{
			late_count++;
			for (long i = 0; i < SAMPLED_PLAYERS; i++)
				late[i] += voice_player_is_speaking(i);
		}
	}
	port_voice_talk(0, 0);
	local = voice_get_local_player_mask();
	all = voice_get_player_mask();
	unsigned int given = port_voice_captured(0) - mark.given;
	long others = 0, heard_from = 0, shown = 0, still = 0;
	unsigned int changed = 0, swapped = 0, held = 0;
	printf("%svoice in the lobby: %ld frames of the game, players %04lx, this copy's %04lx; its headset gave %u frames\n", who, count,
		(unsigned long)all, (unsigned long)local, given);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (!(all & (1 << i)))
			continue;
		still += late[i];
		if (local & (1 << i))
		{
			printf("%s  player %ld (this copy's): the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after\n",
				who, i, marked[i], count, late[i], late_count);
			check(marked[i] * 2 > count, "voice: the game takes this copy's own player as talking while its headset talks (voice_player_is_speaking 0x53750)");
			continue;
		}
		s_voice_heard heard;
		voice_since(&mark, i, &heard);
		printf("%s  player %ld: heard %u frames, numbers %u to %u (%u missing between them, %u after a later one, %u changed); the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after\n",
			who, i, heard.frames, heard.first, heard.last, heard.lost, heard.swapped, heard.changed, marked[i], count, late[i], late_count);
		if (heard.swapped)
			printf("%s  player %ld: a frame out of order came at most %u numbers and %u ms after a later one\n", who, i, heard.behind, heard.late);
		port_voice_order order;
		memset(&order, 0, sizeof(order));
		port_voice_order_of((unsigned int)i, &order);
		printf("%s  player %ld: the engine held %u frames for an earlier one, dropped %u, gave up %u numbers, in %u runs\n",
			who, i, order.held, order.late, order.given_up, order.runs);
		held += order.held;
		others++;
		changed += heard.changed;
		swapped += heard.swapped;
		if (heard.frames * 10 > (unsigned int)(VOICE_LOBBY_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9)
			heard_from++;
		if (marked[i] * 2 > count)
			shown++;
	}
	check(given * 10 > (unsigned int)(VOICE_LOBBY_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9,
		"voice: the engine hands the game this copy's frames (more than nine in ten of a frame every 20 ms)");
	if (others != members_expected - 1 || heard_from != others)
		printf("%sstop: voice in the lobby: this copy heard %ld of %ld other members\n", who, heard_from, others);
	check(others == members_expected - 1 && heard_from == others,
		"voice: this copy hears every other member in the lobby (more than nine in ten of each one's frames)");
	check(changed == 0, "voice: no frame comes changed");
	if (held)
		printf("%svoice in the lobby: the engine put %u frames back in their talker's order\n", who, held);
	check(swapped == 0, "voice: every frame plays in its talker's order (the engine's order, online_native.cpp)");
	check(shown == others, "voice: the game takes every other member as talking while it talks (the engine's IsTalking, 0x551c0)");
	check(still == 0, "voice: a second after the talk the game takes nobody as talking");
}

/* ---- muting (PORT_TEST_MUTE 1, with the voice) ----

   The game mutes one player for another by the mute list of the account
   the second is signed in with, which the online service keeps: the
   command (online_mutelist_add 0x58c10) does nothing without the service,
   so in a system link game, on a console too, nobody can be muted from a
   menu. The rule itself is the network code's, though: a copy marks who
   its players muted (voice_update_local_talker 0x541a0), sends the marks with its
   player's record, and neither of the two hears the other
   (voice_player_values_update 0x55990, voice_route_apply_port_state 0x57d60). So here the first
   client gets a list as the service would have given it, with the host's
   player on it. What a system link player can do is to turn the profile's
   voice output off, which the settings screen passes on by voice_set_port_state
   0x54fc0: then the player hears nobody and nobody hears it.

   Four parts in the lobby, each with every copy talking at once: the host
   muted, the list empty again, the client's voice off, and on again. The
   host is then muted once more, for the voice turns in the map. */

struct s_online_mutelist_globals
{
	long startup_task;
	long tasks[4];
	XONLINE_MUTELISTUSER users[4][MAX_MUTELISTUSERS];
	long user_counts[4];
};
extern s_online_mutelist_globals g_online_mutelist_globals;
bool voice_test_mute_mask(long port, long bit);
dword voice_get_port_flags(long port);
void voice_set_port_state(long controller_index, long voice_through_tv);
long voice_get_member_index(void);
void *voice_get_players(void);

enum
{
	MUTE_PARTS = 4,
	MUTE_SETTLE = 3000,	/* for the marks to reach every copy with the players' records, which take up to two seconds */
	MUTE_TALK = 2500,
	MUTE_LISTEN = 1000,
	MUTE_PART = MUTE_SETTLE + MUTE_TALK + MUTE_LISTEN + 500,
	VOICE_OUTPUT_OFF = 3	/* the last item of the settings screen's list */
};
static bool mute_asked;
static long muted_in_the_map = NONE;	/* on the first client: the host's player */

/* whether one of the two muted the other, as this copy's game has it */
static bool muted_pair(long a, long b)
{
	return voice_test_mute_mask(a, b) || voice_test_mute_mask(b, a);
}

/* the player's voice output is off, as this copy's game has it (what
   voice_port_flag1 0x53b90 reads) */
static bool voice_is_off(long player)
{
	return (voice_get_port_flags(player) >> 1 & 1) != 0;
}

/* the list of a controller's account: the player, or nobody. The
   game reads it in its next frame, and only for a player signed in with an
   account (the slot's flag). It would ask the online service too whether
   that account may talk, and there is none: so the caller takes the flag
   back after that frame (mute_list_read), and the marks stay */
static void mute_list_read(long controller = 0)
{
	g_player_slots[controller].is_live_user = false;
}

static void mute_list(long player, long controller = 0)
{
	s_network_session_player *players = (s_network_session_player *)voice_get_players();
	g_player_slots[controller].is_live_user = true;
	memset(g_online_mutelist_globals.users[controller], 0, sizeof(g_online_mutelist_globals.users[0]));
	g_online_mutelist_globals.user_counts[controller] = 0;
	if (player != NONE && players)
	{
		memcpy(&g_online_mutelist_globals.users[controller][0], &players[player], 12);
		g_online_mutelist_globals.user_counts[controller] = 1;
	}
}

static long only_bit(dword mask)
{
	for (long i = 0; i < 16; i++)
		if (mask & (1 << i))
			return mask == (dword)(1 << i) ? i : NONE;
	return NONE;
}

static void voice_muting_in_the_lobby(const char *directory)
{
	static const char *const parts[MUTE_PARTS] = {"the first client mutes the host", "nobody is muted", "the first client's voice output is off",
		"and on again"};
	if (!voice_asked || !mute_asked)
		return;
	step("voice: muting in the lobby");
	bool muter = who[1] != 'h' && port_link_test_setting_number("PORT_TEST_CLIENT", 1) == 1;
	dword all = voice_get_player_mask();
	long own = only_bit(voice_get_local_player_mask()), host_member = voice_get_member_index(), host_player = NONE;
	s_network_session_player *players = (s_network_session_player *)voice_get_players();
	for (long i = 0; players && i < SAMPLED_PLAYERS; i++)
		if ((all & (1 << i)) && players[i].member_index == host_member)
			host_player = i;
	check(own != NONE && host_player != NONE, "mute: this copy knows its own player and the host's");
	if (own == NONE || host_player == NONE)
		return;
	/* one clock for all: the host says when the first part begins */
	char file[1024];
	unsigned int begin = 0;
	path(file, directory, numbered("mute-from"));
	if (who[1] == 'h')
	{
		begin = port_link_test_shared_milliseconds() + 1000;
		check(port_link_test_write(file, &begin, sizeof(begin)) == 0, "mute: the host says when");
	}
	unsigned int waited = port_link_test_milliseconds();
	while (!begin && port_link_test_milliseconds() - waited < 10000)
	{
		frame();
		pace();
		if (port_link_test_read(file, &begin, sizeof(begin)) != sizeof(begin))
			begin = 0;
	}
	check(begin != 0, "mute: every copy knows when");
	long state = g_voice_globals.port_states[0];
	for (long part = 0; begin && part < MUTE_PARTS; part++)
	{
		unsigned int from = begin + (unsigned int)part * MUTE_PART;
		while ((int)(port_link_test_shared_milliseconds() - from) < 0)
		{
			frame();
			pace();
		}
		if (muter && part < 2)
		{
			mute_list(part == 0 ? host_player : NONE);
			frame();
			mute_list_read();
		}
		if (muter && part >= 2)
			voice_set_port_state(0, part == 2 ? (long)VOICE_OUTPUT_OFF : state);
		s_voice_mark mark;
		bool marked_yet = false;
		long count = 0, shown[SAMPLED_PLAYERS] = {0, 0, 0, 0};
		unsigned int now = 0;
		while (now < MUTE_SETTLE + MUTE_TALK + MUTE_LISTEN)
		{
			if (now >= MUTE_SETTLE && !marked_yet)
			{
				marked_yet = true;
				voice_mark(&mark);
			}
			bool talking = now >= MUTE_SETTLE && now < MUTE_SETTLE + MUTE_TALK;
			port_voice_talk(0, talking);
			frame();
			pace();
			for (long i = 0; talking && i < SAMPLED_PLAYERS; i++)
				shown[i] += voice_player_is_speaking(i);
			count += talking;
			now = port_link_test_shared_milliseconds() - from;
		}
		port_voice_talk(0, 0);
		if (!marked_yet)
		{
			check(false, "mute: the copy had frames in every part");
			continue;
		}
		long who_muted = NONE, muters = 0, off = 0, right = 0, others = 0;
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
			if (all & (1 << i))
			{
				if (i != host_player && voice_test_mute_mask(i, host_player))
				{
					who_muted = i;
					muters++;
				}
				off += voice_is_off(i);
			}
		printf("%smuting part %ld, %s: this copy's player %ld, the host's %ld; %ld player(s) muted the host (%ld), %ld with the voice off\n", who,
			part, parts[part], own, host_player, muters, who_muted, off);
		check(muters == (part == 0) && off == (part == 2), "mute: this copy's game has the marks of the part, and no others");
		check(part != 0 || (who_muted == own) == muter, "mute: and knows who muted the host");
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
		{
			if (i == own || !(all & (1 << i)))
				continue;
			s_voice_heard heard;
			voice_since(&mark, i, &heard);
			bool silent = muted_pair(own, i) || voice_is_off(own) || voice_is_off(i);
			bool as_it_should = silent ? heard.frames == 0 && shown[i] == 0 :
				heard.frames * 10 > (unsigned int)(MUTE_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9 && shown[i] * 2 > count;
			printf("%s  player %ld: %s: heard %u frames of %d; the game took it as talking in %ld of %ld frames%s\n", who, i,
				silent ? "must be silent" : "must be heard", heard.frames, MUTE_TALK / PORT_VOICE_FRAME_MILLISECONDS, shown[i], count,
				as_it_should ? "" : " - NOT as it should be");
			others++;
			right += as_it_should;
		}
		check(others == members_expected - 1 && right == others,
			"mute: this copy hears nothing of who is muted for it or has muted it, and of who has the voice off, and hears all others");
	}
	if (muter)
		muted_in_the_map = host_player;
	frames(1000, NULL);
}

/* voice mail on the host after the lobby's talk, through the game's own
   calls in the order the voice message screen makes them
   (c_voice_message_record_screen, voice_message_record_screen.cpp: v18 0x2c9285 gives
   the port the voice mail mode, record 0x2c9532, stop_recording 0x2c95ac,
   play 0x2c961d, stop_playing 0x2c9677, v2 0x2c93a7 gives the mode back)
   and the send list's test of the message (voice_data_is_wave 0x53db0,
   c_xbox_live_message_send_list::send 0x2b7e69). The screen itself needs
   Xbox Live; its calls do not. */
void voice_set_port_mode(long port, long mode);
long voice_get_port_mode(long port);
bool __stdcall voice_mail_is_active(long port);
void voice_record_voice_mail(long port, dword maximum_time, dword buffer_size, byte *buffer, dword *size, dword *duration);
void voice_mail_stop_if_present(long port);
void voice_play_voice_mail(long port, const long *data, long size);
void voice_mail_stop(long port);
bool voice_data_is_wave(const long *data, long size);
void voice_do_work(void);

enum
{
	VOICE_MAIL_TALK = 1500,
	VOICE_MAIL_STOP_AFTER = 300
};

/* a headset keeps so many frames for a program that does not ask
   (PORT_VOICE_BACKLOG, online_host.c); older ones are gone, and their
   numbers with them. voice_stalled counts how many that may be, by the
   frames of the game that took longer: on a busy machine some do */
static unsigned int voice_stalled;

static void voice_frames_for(unsigned int milliseconds, bool while_active)
{
	unsigned int start = port_link_test_milliseconds(), last = start;
	voice_stalled = 0;
	while (port_link_test_milliseconds() - start < milliseconds && (!while_active || voice_mail_is_active(0)))
	{
		frame();
		pace();
		unsigned int now = port_link_test_milliseconds(), waited = (now - last) / PORT_VOICE_FRAME_MILLISECONDS;
		if (waited >= PORT_VOICE_BACKLOG)
			voice_stalled += waited - PORT_VOICE_BACKLOG + 1;
		last = now;
	}
}

static void voice_mail_on_the_host(void)
{
	if (!voice_asked)
		return;
	step("voice mail: the voice message screen's calls on port 0");
	static byte message[0x499a];   /* the size of the message's buffer, g_voice_message_data */
	dword size = 0, duration = 0;
	long mode = voice_get_port_mode(0);
	voice_set_port_mode(0, 3);
	check(voice_get_port_mode(0) == 3, "voice mail: the port takes the voice mail mode 3 (voice_set_port_mode 0x537b0)");
	memset(message, 0, sizeof(message));
	voice_record_voice_mail(0, 15000, sizeof(message), message, &size, &duration);
	check(voice_mail_is_active(0), "voice mail: the game records (voice_xhv_record_voice_mail 0x55520 marks the port)");
	unsigned int captured = port_voice_captured(0);
	port_voice_talk(0, 1);
	voice_frames_for(VOICE_MAIL_TALK, false);
	port_voice_talk(0, 0);
	unsigned int recorded = port_voice_captured(0) - captured, stalled = voice_stalled;
	/* stop_recording 0x2c95ac: the stop, then its wait */
	voice_mail_stop_if_present(0);
	unsigned int waited = port_link_test_milliseconds();
	while (voice_mail_is_active(0) && port_link_test_milliseconds() - waited < 1000)
		voice_do_work();
	printf("%svoice mail: %u frames recorded, %u at most lost to frames of the game that took too long; the game has %lu ms and %lu bytes, the message %s\n",
		who, recorded, stalled,
		(unsigned long)duration, (unsigned long)size, voice_data_is_wave((const long *)message, (long)size) ? "a RIFF file" : "not a RIFF file");
	check(!voice_mail_is_active(0) && (recorded + stalled) * 10 > (unsigned int)(VOICE_MAIL_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9 &&
		duration == recorded * PORT_VOICE_FRAME_MILLISECONDS && size == 44 + recorded * PORT_VOICE_HEADSET_SIZE,
		"voice mail: the stop ends the recording at once, and the game has its time and size (VoiceMailDataReady 0x55640)");
	check(voice_data_is_wave((const long *)message, (long)size), "voice mail: the message is one the send list takes (voice_data_is_wave 0x53db0)");
	/* play 0x2c961d, to the end */
	port_voice_heard before, after;
	port_voice_heard_anew(PORT_VOICE_MAIL_EAR);
	memset(&before, 0, sizeof(before));
	port_voice_heard_from(PORT_VOICE_MAIL_EAR, &before);
	unsigned int start = port_link_test_milliseconds();
	voice_play_voice_mail(0, (const long *)message, (long)size);
	check(voice_mail_is_active(0), "voice mail: the game plays it (voice_xhv_play_voice_mail 0x554c0 marks the port)");
	voice_frames_for(duration + 2000, true);
	unsigned int took = port_link_test_milliseconds() - start;
	memset(&after, 0, sizeof(after));
	port_voice_heard_from(PORT_VOICE_MAIL_EAR, &after);
	printf("%svoice mail: the headset played %u frames (%u missing, %u out of order, %u changed, %u on the speakers) in %u ms\n", who,
		after.frames - before.frames, after.lost - before.lost, after.out_of_order - before.out_of_order, after.unknown - before.unknown,
		after.speakers - before.speakers, took);
	check(!voice_mail_is_active(0) && after.frames - before.frames == recorded && after.lost - before.lost <= stalled &&
		after.out_of_order == before.out_of_order && after.unknown == before.unknown && after.speakers == before.speakers,
		"voice mail: port 0's headset plays every frame in order, and the game sees the play end (VoiceMailStopped 0x55680)");
	/* stop_playing 0x2c9677, part of the way */
	before = after;
	voice_play_voice_mail(0, (const long *)message, (long)size);
	voice_frames_for(VOICE_MAIL_STOP_AFTER, false);
	voice_mail_stop(0);
	voice_frames_for(200, false);
	memset(&after, 0, sizeof(after));
	port_voice_heard_from(PORT_VOICE_MAIL_EAR, &after);
	check(!voice_mail_is_active(0) && after.frames > before.frames && after.frames - before.frames < recorded,
		"voice mail: a play stopped part of the way stops (voice_mail_stop 0x53940)");
	voice_set_port_mode(0, mode);
	check(voice_get_port_mode(0) == mode, "voice mail: the port has its mode back (v2 0x2c93a7)");
}

/* a turn in the map, as one copy saw it */
struct s_voice_turn
{
	bool begun;
	long talker;
	long frames;		/* this copy's frames while the talker talked */
	long marked;		/* of them, those in which the game took the talker as talking */
	long quiet;		/* its frames a second and more after the talk */
	long marked_quiet;	/* of them, those in which the game still did */
	unsigned int given;	/* the talker's own copy: frames its headset gave */
	s_voice_heard heard;	/* any other copy: what it heard of the talker */
	real nearest;		/* how far the talker's unit was from this copy's own player's */
	real farthest;
	long mode;		/* the game's voice mode in the talk's last frame */
	bool radio;		/* the talker holds the white button */
	bool one_team;		/* the talker and this copy's own player are of one team */
	bool muted;		/* one of the two muted the other */
	s_voice_mark mark;
};

static s_voice_turn voice_turns[VOICE_TURNS];
static long voice_turn_count;

/* whether a place is VOICE_APART from every player but the one to be put
   there and the talker, and from the places given before it in this turn */
static bool voice_place_apart(long player, long talker, const real *target, real given[][3], long given_count)
{
	for (long j = 0; j < SAMPLED_PLAYERS; j++)
	{
		real there[3];
		if (j != player && j != talker && player_unit_position(j, there) &&
			separation(there, target) < VOICE_APART)
			return false;
	}
	for (long k = 0; k < given_count; k++)
		if (separation(given[k], target) < VOICE_APART)
			return false;
	return true;
}

/* the host, when a turn of a placed round begins: every other player on
   foot is put VOICE_EDGE inside the talker's reach or VOICE_EDGE outside
   it, on the ground, unless it stands there already. The place is on the
   far side of the talker from where the player is, or else a sixteenth
   of a turn at a time round from there, the first with level ground at
   that distance; when no direction has any, the same again 1.5 and then
   3 farther from the reach's edge. A move of a client's player holds on
   both copies only when it is longer than 3 (README.md), so a nearer
   place is not taken; and no place is taken within VOICE_APART of
   another player (the talker aside, who is the wanted distance away) or
   of a place given before it in this turn, nor in a kill volume
   (kill_volume_at) */
static void voice_place(long talker, bool inside)
{
	static const int turns[16] = {0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6, -6, 7, -7, 8};
	real centre[3];
	real given[SAMPLED_PLAYERS][3];
	long given_count = 0;
	long parent = NONE;
	if (player_unit(talker, &parent) == NONE || parent != NONE || !player_unit_position(talker, centre))
	{
		printf("%svoice: the talker, player %ld, has no unit on foot: nobody is moved\n", who, talker);
		return;
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real at[3];
		long unit_index = i == talker ? NONE : player_unit(i, &parent);
		if (unit_index == NONE || parent != NONE || !player_unit_position(i, at))
			continue;
		real now = separation(centre, at);
		real edge = voice_reach() + (inside ? -VOICE_EDGE : VOICE_EDGE);
		if (fabsf(now - edge) <= VOICE_MARGIN)
		{
			printf("%svoice: player %ld stands %.2f from the talker, player %ld, as wanted (%.2f)\n", who, i, now, talker, edge);
			continue;
		}
		double heading = atan2((double)(centre[1] - at[1]), (double)(centre[0] - at[0])) + (double)i * 0.35;
		bool placed = false;
		long killing = 0;
		real killing_at[3] = {0.0f, 0.0f, 0.0f};
		long killing_volume = NONE;
		for (int try_index = 0; try_index < 3 * 16 && !placed; try_index++)
		{
			real wanted = edge + (real)(try_index / 16) * (inside ? -1.5f : 1.5f);
			double angle = heading + (double)turns[try_index % 16] * 0.3926991;
			real across = wanted, z = centre[2];
			point3f place;
			/* the ground there may be higher or lower: twice, the distance
			   across that makes the whole distance the wanted one */
			for (int pass = 0; pass < 3; pass++)
			{
				place.x = centre[0] + (real)cos(angle) * across;
				place.y = centre[1] + (real)sin(angle) * across;
				if (!ground_at(place.x, place.y, centre[2] + 2.0f, &z) && !ground_at(place.x, place.y, centre[2] - 2.0f, &z))
				{
					across = -1.0f;
					break;
				}
				real rise = z - centre[2];
				if (fabsf(rise) >= wanted)
				{
					across = -1.0f;
					break;
				}
				across = sqrtf(wanted * wanted - rise * rise);
			}
			if (across < 0.0f)
				continue;
			place.x = centre[0] + (real)cos(angle) * across;
			place.y = centre[1] + (real)sin(angle) * across;
			real ground = z;
			if (!ground_at(place.x, place.y, z + 0.5f, &ground) || fabsf(ground - z) > 0.3f)
				continue;
			/* no edge beside it: a unit put at an edge stands with its
			   middle over the drop (a slope of up to a third is taken) */
			bool level = true;
			for (int corner = 0; corner < 4 && level; corner++)
			{
				real beside = ground;
				level = ground_at(place.x + ((corner & 1) ? 0.4f : -0.4f), place.y + ((corner & 2) ? 0.4f : -0.4f), ground + 0.5f,
					&beside) && fabsf(beside - ground) <= 0.35f;
			}
			if (!level)
				continue;
			place.z = ground;
			real target[3] = {place.x, place.y, place.z};
			if (fabsf(separation(centre, target) - wanted) > VOICE_MARGIN || separation(at, target) < 3.5f ||
				!voice_place_apart(i, talker, target, given, given_count))
				continue;
			long volume = kill_volume_at(target);
			if (volume != NONE)
			{
				if (!killing++)
				{
					memcpy(killing_at, target, sizeof(killing_at));
					killing_volume = volume;
				}
				continue;
			}
			given[given_count][0] = target[0];
			given[given_count][1] = target[1];
			given[given_count][2] = target[2];
			given_count++;
			vector3f forward;
			forward.i = -(real)cos(angle);
			forward.j = -(real)sin(angle);
			forward.k = 0.0f;
			place.z = ground + 0.3f;
			object_detach_by_type(unit_index);
			object_set_position_and_axes(unit_index, &place, &forward, g_real_math_up3d, NULL, false);
			printf("%svoice: player %ld is put %.2f from the talker, player %ld (it stood %.2f from it), at (%.3f %.3f %.3f) at game time %ld\n",
				who, i, wanted, talker, now, place.x, place.y, ground, g_game_time_globals ? g_game_time_globals->game_time : -1L);
			placed = true;
		}
		if (killing)
			printf("%svoice: %ld places for player %ld were in a kill volume and not taken, the first at (%.3f %.3f %.3f) in trigger volume %ld\n",
				who, killing, i, killing_at[0], killing_at[1], killing_at[2], killing_volume);
		if (!placed)
			printf("%svoice: no level ground %s the reach of the talker, player %ld, for player %ld: it stays %.2f from it\n", who,
				inside ? "inside" : "outside", talker, i, now);
	}
}

/* where the game takes a player's voice from (voice_proximity_object in
   network_voice.cpp): its unit, or the one it had before (its body, until
   it has a new one; offset 0x30 of the player's datum); false when it has
   neither */
static bool voice_position(long player_index, real *position)
{
	long object = player_unit(player_index, NULL);
	if (object == NONE && g_player_records)
	{
		byte *player = datum_get_absolute_inlined(g_player_records, player_index);
		object = player ? *(long *)(player + 0x30) : NONE;
	}
	if (!object_data(object))
		return false;
	point3f world;
	object_get_world_position(object, &world);
	position[0] = world.x;
	position[1] = world.y;
	position[2] = world.z;
	return true;
}

/* a frame of the turns: this copy's headset talks in its own player's
   turn, the host places the others when a turn of a placed round begins,
   and the turn's counts go on */
static void voice_frame(long own, bool placing)
{
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	long players = members_expected;
	voice_radio_down = false;
	if (muted_in_the_map != NONE && own != NONE)
	{
		/* the mark is there from the frame after this one */
		if (!voice_test_mute_mask(own, muted_in_the_map))
			mute_list(muted_in_the_map);
		else
			mute_list_read();
	}
	if (ticks < 300 || own == NONE)
	{
		port_voice_talk(0, 0);
		return;
	}
	long turn_ticks = VOICE_TURN * 30 / 1000;
	long k = (ticks - 300) / turn_ticks;
	unsigned int c = (unsigned int)((ticks - 300) % turn_ticks) * 1000 / 30;
	long talker = k % players;
	bool talking = c >= VOICE_TALK_FROM && c < VOICE_TALK_TO;
	bool radio = voice_radio && k / players > 0 && ((k / players) & 1) == 0;	/* a round outside */
	port_voice_talk(0, talker == own && talking);
	voice_radio_down = radio && talker == own && c + VOICE_RADIO_AROUND >= VOICE_TALK_FROM && c < VOICE_TALK_TO + VOICE_RADIO_AROUND;
	if (k >= VOICE_TURNS)
		return;
	s_voice_turn *turn = &voice_turns[k];
	if (!turn->begun)
	{
		memset(turn, 0, sizeof(*turn));
		turn->begun = true;
		turn->talker = talker;
		turn->radio = radio;
		turn->nearest = 1.0e9f;
		turn->farthest = -1.0f;
		voice_mark(&turn->mark);
		if (k + 1 > voice_turn_count)
			voice_turn_count = k + 1;
		long round = k / players;
		if (placing && round > 0)
			voice_place(talker, (round & 1) != 0);
	}
	if (talking)
	{
		real a[3], b[3];
		turn->frames++;
		turn->marked += voice_player_is_speaking(talker);
		turn->mode = g_voice_globals.mode;
		if (talker != own)
			turn->one_team = voice_players_on_same_side(own, talker);
		if (talker != own && muted_pair(own, talker))
			turn->muted = true;
		if (talker != own && voice_position(own, a) && voice_position(talker, b))
		{
			real d = separation(a, b);
			if (d < turn->nearest)
				turn->nearest = d;
			if (d > turn->farthest)
				turn->farthest = d;
		}
	}
	else if (c >= VOICE_TALK_TO + 1000)
	{
		turn->quiet++;
		turn->marked_quiet += voice_player_is_speaking(talker);
	}
	if (talker == own)
		turn->given = port_voice_captured(0) - turn->mark.given;
	else if (talker < SAMPLED_PLAYERS)
		voice_since(&turn->mark, talker, &turn->heard);
}

/* the turns, one line each, and what they must show (with the gamepads'
   actions nobody is placed, and the distances are what the play makes of
   them) */
static void voice_report(long own, bool placed)
{
	long own_turns = 0, own_given = 0, own_marked = 0, other_turns = 0, still = 0;
	unsigned int changed = 0, swapped = 0;
	long inside = 0, inside_heard = 0, inside_shown = 0, outside = 0, outside_silent = 0, missing = 0;
	long mates = 0, mates_heard = 0, mates_shown = 0, others = 0, others_silent = 0;
	long muted = 0, muted_near = 0, muted_silent = 0;
	const unsigned int talk_frames = (VOICE_TALK_TO - VOICE_TALK_FROM) / PORT_VOICE_FRAME_MILLISECONDS;
	real reach = voice_reach();
	printf("%svoice in the map: a talker's voice goes %.2f (the motion sensor's range %.2f and 1.5, voice_player_settings_update_proximity 0x57080)\n", who,
		reach, reach - 1.5f);
	for (long k = 0; k < voice_turn_count; k++)
	{
		const s_voice_turn *turn = &voice_turns[k];
		/* a turn cut short by the end of the frames is not counted */
		bool whole = turn->frames * 1000 >= (VOICE_TALK_TO - VOICE_TALK_FROM) * 20 && turn->quiet > 0;
		if (!turn->begun)
			continue;
		if (turn->talker == own)
		{
			printf("%svoice turn %ld: this copy's player %ld talks: its headset gave %u frames; the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after; voice mode %ld%s\n",
				who, k, turn->talker, turn->given, turn->marked, turn->frames, turn->marked_quiet, turn->quiet, turn->mode,
				whole ? "" : " (cut short)");
			if (whole)
			{
				own_turns++;
				own_given += turn->given * 10 > talk_frames * 9;
				own_marked += turn->marked * 2 > turn->frames;
			}
		}
		else
		{
			const char *where = turn->farthest < 0.0f ? "a unit missing" : turn->farthest <= reach - VOICE_MARGIN ? "inside" :
				turn->nearest >= reach + VOICE_MARGIN ? "outside" : "at the edge";
			char apart[64];
			if (turn->farthest < 0.0f)
				strcpy(apart, "no distance known");
			else
				sprintf(apart, "%.2f to %.2f from this copy's player", turn->nearest, turn->farthest);
			printf("%svoice turn %ld: player %ld talks, %s (%s): heard %u frames (%u missing between them, %u after a later one, %u changed); the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after; voice mode %ld%s\n",
				who, k, turn->talker, apart, where, turn->heard.frames, turn->heard.lost, turn->heard.swapped, turn->heard.changed,
				turn->marked, turn->frames, turn->marked_quiet, turn->quiet, turn->mode, whole ? "" : " (cut short)");
			if (turn->radio)
				printf("%svoice turn %ld: player %ld talked by radio; this copy's player is %s its team\n", who, k, turn->talker,
					turn->one_team ? "of" : "not of");
			changed += turn->heard.changed;
			swapped += turn->heard.swapped;
			if (whole)
			{
				other_turns++;
				if (turn->muted)
				{
					muted++;
					muted_near += where[0] == 'i';
					muted_silent += turn->heard.frames == 0 && turn->marked == 0;
				}
				else if (where[0] == 'i')
				{
					inside++;
					inside_heard += turn->heard.frames * 10 > talk_frames * 9;
					inside_shown += turn->marked * 2 > turn->frames;
				}
				else if (where[0] == 'o' && turn->radio && turn->one_team)
				{
					mates++;
					mates_heard += turn->heard.frames * 10 > talk_frames * 9;
					mates_shown += turn->marked * 2 > turn->frames;
				}
				else if (where[0] == 'o' && turn->radio)
				{
					others++;
					others_silent += turn->heard.frames == 0 && turn->marked == 0;
				}
				else if (where[0] == 'o')
				{
					outside++;
					outside_silent += turn->heard.frames == 0 && turn->marked == 0;
				}
				else if (turn->farthest < 0.0f)
					missing++;
			}
		}
		if (whole)
			still += turn->marked_quiet;
	}
	printf("%svoice in the map: %ld whole turns of this copy's player and %ld of the others: %ld with the talker inside its reach (heard in %ld, taken as talking in %ld) and %ld with it outside (silent in %ld)\n",
		who, own_turns, other_turns, inside, inside_heard, inside_shown, outside, outside_silent);
	printf("%svoice in the map: %ld whole turns of the others with a unit missing (the talker's or this copy's player's: no distance known, so neither inside nor outside)\n",
		who, missing);
	check(own_turns > 0 && other_turns > 0, "voice: the map's frames hold a whole turn of this copy's player and one of another");
	check(own_given == own_turns, "voice: in each of its turns the engine hands the game this copy's frames (more than nine in ten)");
	check(own_marked == own_turns, "voice: and the game takes this copy's own player as talking (voice_player_is_speaking 0x53750)");
	if (swapped)
		printf("%svoice in the map: %u frames came after a later one\n", who, swapped);
	check(changed == 0, "voice: no frame comes changed");
	check(swapped == 0, "voice: every frame plays in its talker's order");
	check(still == 0, "voice: a second after a talk the game takes its talker as quiet again");
	if (inside_heard != inside || inside_shown != inside)
		printf("%sstop: voice in the map: a talker inside its reach was not heard (%ld of %ld turns heard)\n", who, inside_heard, inside);
	check(inside_heard == inside,
		"voice: this copy hears a talker that stays inside its reach (more than nine in ten of its frames)");
	check(inside_shown == inside, "voice: and the game takes that talker as talking (the engine's IsTalking, 0x551c0)");
	check(outside_silent == outside, "voice: this copy hears nothing of a talker that stays outside its reach (voice_player_settings_update_proximity 0x57080)");
	if (mute_asked)
	{
		bool one_of_them = who[1] == 'h' || port_link_test_setting_number("PORT_TEST_CLIENT", 1) == 1;
		printf("%svoice between a player and the one it muted: %ld whole turns, %ld of them inside the reach, silent in %ld\n", who, muted,
			muted_near, muted_silent);
		check((muted > 0) == one_of_them, "mute: in the map too the marks are between the first client's player and the host's");
		check(muted_silent == muted, "mute: and this copy hears nothing of a talker it muted or that muted it, near or far");
	}
	if (voice_radio)
	{
		printf("%svoice by radio, out of reach: %ld whole turns of this copy's team (heard in %ld, taken as talking in %ld), %ld of others (silent in %ld)\n",
			who, mates, mates_heard, mates_shown, others, others_silent);
		check((mates > 0 || radio_alone()) && (others > 0 || members_expected < 3) && (mates == 0 || !radio_alone()),
			"radio: the turns hold talkers by radio out of reach, of this copy's team and, with three machines or more, of the other");
		check(mates_heard == mates && mates_shown == mates,
			"radio: this copy hears its own team's talker at any distance, and the game takes it as talking (voice_observer_update_local_talkers 0x57360)");
		check(others_silent == others, "radio: this copy hears nothing of another team's talker by radio");
	}
	else if (placed && other_turns >= 3 * (members_expected - 1) && !(mute_asked && members_expected == 2))
		check(inside > 0 && outside > 0, "voice: the turns hold a talker inside its reach and one outside it");
}

/* ---- the talk in the map (with PORT_TEST_SPEAK and no
   gamepad actions): once the map's frames have run SPEAK_MAP_PLACE ms the
   gamepads rest, the host puts every other player on foot VOICE_EDGE
   inside its own voice's reach (voice_place), and from SPEAK_MAP_FROM ms
   it speaks the sound file again; every client follows the talk as in
   the lobby, for the file's length and VOICE_LOBBY_LISTEN after. In a
   game the game routes a remote talker by voice_talker_update_active_routes (0x56df0): one
   in reach is heard by its place (route 3: voice_talker_set_speaker_mix 0x58590 gives
   port 4 the bins from the talker's place, voice_observer_compute_mix_bins 0x586f0), a
   teammate by the team's radio (route 1, a headset; with no headset it
   is 2, bins 0 to 2 on port 4: voice_route_apply_port_state 0x57d60). So the copy with
   no headset (PORT_TEST_SPEAKERS) must have the talker on at the
   speakers with the bins the game gave, the talk fed to the voice source,
   and all of it played by the end; the others print what they had. The
   host may find no level ground inside its reach for a player (then it
   stays where it is), so a copy judges by where its player stood while
   the host talked, as the voice turns do: inside the reach, those
   checks; outside it, nothing of the talk may be fed to the speakers or
   held there (the talker's game sends a listener out of reach nothing);
   at the edge, only the line. The map's frames must run SPEAK_MAP_FROM
   ms, the file and the listen, or the talk is left out */
enum { SPEAK_MAP_PLACE = 10000, SPEAK_MAP_FROM = 12000 };
/* the walk before the talk or the voice turns (safe_walk, below): the
   frames it let the stick go at a drop, and whether it said so */
static long safe_walk_held;
static bool safe_walk_told;
struct s_speak_map
{
	bool wanted;
	bool placed;
	bool begun;
	bool ended;
	long frames;		/* this copy's frames from the talk's start to the listen's end */
	long marked[SAMPLED_PLAYERS];	/* of them, those in which the game took the player as talking */
	long on_frames[SAMPLED_PLAYERS];	/* those in which the game had the player on the speakers */
	unsigned int held_most[SAMPLED_PLAYERS];
	unsigned int held_end[SAMPLED_PLAYERS];
	unsigned int fed[SAMPLED_PLAYERS];	/* frames fed to the speakers over the talk and listen */
	unsigned int given;	/* the host: frames its microphone gave */
	real nearest;		/* a client: how far the lobby's talker was from its own player while it talked */
	real farthest;
	s_voice_mark mark;
};
static s_speak_map speak_map;

static void speak_map_begin(long seconds, long acting)
{
	memset(&speak_map, 0, sizeof(speak_map));
	speak_map.wanted = speak_milliseconds > 0 && !acting &&
		seconds * 1000 >= SPEAK_MAP_FROM + speak_milliseconds + VOICE_LOBBY_LISTEN;
	speak_map.nearest = 1.0e9f;
	speak_map.farthest = -1.0f;
}

static void speak_map_frame(long own, bool hosting, unsigned int milliseconds)
{
	if (!speak_map.wanted || speak_map.ended)
		return;
	if (hosting && !speak_map.placed && milliseconds >= SPEAK_MAP_PLACE && own != NONE)
	{
		/* the host's player needs a unit on foot to be talked round: it
		   waits for one (a respawn) until the talk begins */
		long parent = NONE;
		if ((player_unit(own, &parent) != NONE && parent == NONE) || milliseconds >= SPEAK_MAP_FROM - 200)
		{
			speak_map.placed = true;
			if (safe_walk_held)
				printf("%sthe walk let the stick go in %ld frames at a drop\n", who, safe_walk_held);
			step("voice: the host puts the others inside its reach, to talk in the map");
			voice_place(own, true);
		}
	}
	if (milliseconds < SPEAK_MAP_FROM)
		return;
	unsigned int into = milliseconds - SPEAK_MAP_FROM;
	if (!speak_map.begun)
	{
		speak_map.begun = true;
		step("voice: the host speaks in the map");
		voice_mark(&speak_map.mark);
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
			speak_map.fed[i] = port_voice_speakers_fed((unsigned int)i);
	}
	if (hosting)
		port_voice_talk(0, into < (unsigned int)speak_milliseconds);
	if (into >= (unsigned int)speak_milliseconds + VOICE_LOBBY_LISTEN)
	{
		speak_map.ended = true;
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
		{
			speak_map.fed[i] = port_voice_speakers_fed((unsigned int)i) - speak_map.fed[i];
			speak_map.held_end[i] = port_voice_speakers_held((unsigned int)i);
		}
		speak_map.given = port_voice_captured(0) - speak_map.mark.given;
		return;
	}
	speak_map.frames++;
	real a[3], b[3];
	if (!hosting && into < (unsigned int)speak_milliseconds && speak_lobby_talker != NONE && own != NONE &&
		voice_position(own, a) && voice_position(speak_lobby_talker, b))
	{
		real d = separation(a, b);
		if (d < speak_map.nearest)
			speak_map.nearest = d;
		if (d > speak_map.farthest)
			speak_map.farthest = d;
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (i == own)
			continue;
		speak_map.marked[i] += voice_player_is_speaking(i);
		speak_map.on_frames[i] += port_voice_speakers_on((unsigned int)i) != 0;
		unsigned int held = port_voice_speakers_held((unsigned int)i);
		if (held > speak_map.held_most[i])
			speak_map.held_most[i] = held;
	}
}

static void speak_map_report(long own, bool hosting)
{
	if (!speak_map.wanted)
		return;
	if (!speak_map.ended)
	{
		/* the map's frames ended first (a slow copy): nothing to judge */
		printf("%svoice in the map: the talk did not end within the map's frames (%ld frames of it)\n", who, speak_map.frames);
		return;
	}
	if (hosting)
	{
		printf("%svoice in the map: the microphone gave %u frames in %ld ms of talk\n", who, speak_map.given, speak_milliseconds);
		check(speak_map.given > 0, "voice: the host's microphone has something to say in the map");
		return;
	}
	/* the talker: the lobby's, or else the player the game took as
	   talking most */
	long talker = speak_lobby_talker;
	for (long i = 0; talker == NONE && i < SAMPLED_PLAYERS; i++)
		if (i != own && speak_map.marked[i] > 0 && (talker == NONE || speak_map.marked[i] > speak_map.marked[talker]))
			talker = i;
	real reach = voice_reach();
	const char *where = speak_map.farthest < 0.0f ? "no distance known" : speak_map.farthest <= reach - VOICE_MARGIN ? "inside" :
		speak_map.nearest >= reach + VOICE_MARGIN ? "outside" : "at the edge";
	if (talker == NONE)
	{
		printf("%svoice in the map: the game took nobody as talking in %ld frames, and had no talker in the lobby\n", who,
			speak_map.frames);
		if (speakers_asked)
			check(false, "speakers: the game takes the host as talking (in the lobby or the map)");
		return;
	}
	s_voice_heard heard;
	voice_since(&speak_map.mark, talker, &heard);
	unsigned int got = speakers_asked ? heard.frames + heard.changed : heard.frames;
	unsigned int bins[PORT_VOICE_SPEAKER_BINS];
	int volumes[PORT_VOICE_SPEAKER_BINS];
	unsigned int count = port_voice_speakers_bins((unsigned int)talker, bins, volumes);
	char list[160] = "";
	for (unsigned int k = 0; k < count && k < PORT_VOICE_SPEAKER_BINS; k++)
		sprintf(list + strlen(list), "%s%u at %d", k ? ", " : "", bins[k], volumes[k]);
	char apart[80];
	if (speak_map.farthest < 0.0f)
		strcpy(apart, "no distance known");
	else
		sprintf(apart, "%.2f to %.2f away while it talked, %s its voice's %.2f", speak_map.nearest, speak_map.farthest, where, reach);
	printf("%svoice in the map: the %s got %u frames from player %ld (%s); the game took it as talking in %ld of %ld frames\n",
		who, speakers_asked ? "engine" : "earpiece", got, talker, apart, speak_map.marked[talker], speak_map.frames);
	printf("%sspeakers in the map: the game had player %ld on them in %ld of %ld frames, with its last bins %u (%s); %u of its frames were fed to the voice source, which held at most %u samples and holds %u at the end\n",
		who, talker, speak_map.on_frames[talker], speak_map.frames, count, count ? list : "none", speak_map.fed[talker],
		speak_map.held_most[talker], speak_map.held_end[talker]);
	if (!speakers_asked || where[0] == 'a' || where[0] == 'n')
		return;
	if (where[0] == 'o')
	{
		check(speak_map.fed[talker] == 0 && speak_map.held_end[talker] == 0,
			"speakers: a talker that stays outside the copy's reach in the map is not fed to the speakers, nor held there (voice_player_settings_update_proximity 0x57080)");
		return;
	}
	check(got > 0, "speakers: this copy hears the host speak in the map, and its game takes it as talking");
	check(speak_map.on_frames[talker] > 0 && count > 0,
		"speakers: in the map the game plays the talker on the speakers, with bins it gives (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix 0x58590)");
	check(speak_map.fed[talker] > 0 && speak_map.fed[talker] >= got,
		"speakers: every frame of the talk in the map is fed to the voice source, decoded (sound_voice_feed)");
	check(speak_map.held_most[talker] > 0 && speak_map.held_end[talker] == 0,
		"speakers: and the voice source has played it all by the end (sound_voice_mix, at the game's bins)");
}

/* ---- the betrayal boot's requests: when a dead player's action has X (action flag 2) inside the
   boot window (game_engine_has_betrayal_prompt 0x162c50), players_update_spawns_and_actions 0x14d3a0 sets
   flag 0x200 in that player's flags word (+2) and asks to boot the
   betrayer (game_engine_boot_player 0x162d00, or player_betrayal_record_boot's
   request to the host). The gamepads press X only while their own player
   is alive, so no copy should see the flag go on: each frame in the map
   looks at the first four players' flags on every copy (the host also
   sees each client's player there) and counts the times it does. The
   same function sets flag 0x400 when the dead player's X is up inside
   the window (and only an X press there clears it), so that flag's first
   rise in a game shows the window opened for that player: counted too,
   to show whether a run tested the gate at all */
static long boot_requests;
static long boot_windows;
static bool boot_flag_on[SAMPLED_PLAYERS];
static bool boot_window_on[SAMPLED_PLAYERS];
static void look_for_boot_requests(void)
{
	if (!g_player_records)
		return;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		byte *player = datum_get_absolute_inlined(g_player_records, i);
		word flags = player ? *(word *)(player + 2) : 0;
		bool on = (flags & 0x200) != 0, window = (flags & 0x400) != 0;
		if (on && !boot_flag_on[i])
		{
			boot_requests++;
			printf("%sa betrayal boot's request: player %ld's flag 0x200 went on (players_update_spawns_and_actions 0x14d3a0), game time %ld\n",
				who, i, g_game_time_globals ? g_game_time_globals->game_time : -1L);
		}
		if (window && !boot_window_on[i])
		{
			boot_windows++;
			printf("%sa betrayal boot's window opened for player %ld, the X button up (flag 0x400), game time %ld\n",
				who, i, g_game_time_globals ? g_game_time_globals->game_time : -1L);
		}
		boot_flag_on[i] = on;
		boot_window_on[i] = window;
	}
}

/* this copy's gamepad for a frame that many milliseconds into the map: the
   walk, and after ten seconds the actions when they are asked for (the
   client's half a second behind the host's; the varied ones by the game
   time on every copy) */
/* the host's walk when the talk in the map is wanted: the
   talker must still have its unit when the talk begins. From some of its
   first places on map A the walk took the host's player off a ledge to
   its death (2 runs of 4); it came back only after the talk
   had begun, so the host moved nobody and the talk in the map was not
   tested. So in such a run the host's player faces the world's x axis
   from the walk's first push on (the game's call for a local player's
   facing, as the seat tries use it, made every frame, so a new unit
   faces it too), which makes the stick's directions known on the map:
   its forward the world's x, its right the world's -y. The stick is let
   go in every frame whose step would end more than WALK_DROP below the
   ground under the player, or over no ground; the player stands there
   until the stick's next direction leads somewhere safe.
   The voice turns (--voice, with no gamepad actions) need it
   on every copy: each player talks in its turn and is placed round the
   other talkers, and a player that died in the walk has no unit for a
   turn or more (a turn with a unit missing is counted neither inside the
   talker's reach nor outside it), so there every copy's walk, the
   host's and the clients', keeps off drops this way.
   Two more rules are for a host that begins in a nook, whose stick would
   be let go in most of its walk's frames: the ray from 1 above the player that
   looks for the ground ahead finds nothing when it starts inside a wall
   or a step up, which stops the player and does it no harm, so then a
   ray from WALK_HIGH above decides, and ground that it finds at 1 or
   more above the player's is a wall or a step, not a drop; and when the
   player has gone less than WALK_LEAST in all by WALK_GIVE_UP ms into
   the walk, the safe walk lets go of it for the rest of the walk, which
   goes on as before (a line says so), since the walk is checked too. */
#define WALK_AHEAD 1.2f
#define WALK_DROP 1.0f
#define WALK_HIGH 3.0f
#define WALK_LEAST 2.0f
#define WALK_GIVE_UP 7000u
static bool safe_walk_off;	/* it let go for the rest of the walk */
static bool safe_walk_begun;
static real safe_walk_last[3];	/* the player's place at the last frame */
static real safe_walk_path;	/* how far the player went in the walk */

static void safe_walk(long own, long local_index, unsigned int milliseconds, s_pad_state *pad)
{
	real at[3], here, there;
	long parent = NONE;
	if (safe_walk_off || own == NONE || local_index == NONE || player_unit(own, &parent) == NONE || parent != NONE ||
		!player_unit_position(own, at))
		return;
	if (safe_walk_begun)
		safe_walk_path += separation(safe_walk_last, at);
	safe_walk_begun = true;
	memcpy(safe_walk_last, at, sizeof(safe_walk_last));
	if (pad->left_x == 0 && pad->left_y == 0)
		return;
	if (milliseconds >= WALK_GIVE_UP && safe_walk_path < WALK_LEAST)
	{
		safe_walk_off = true;
		printf("%sthe walk found no safe way on: player %ld went %.2f in %u ms, to (%.3f %.3f %.3f), the stick let go in %ld frames; it walks on as before\n",
			who, own, safe_walk_path, milliseconds, at[0], at[1], at[2], safe_walk_held);
		return;
	}
	vector3f forward;
	forward.i = 1.0f;
	forward.j = 0.0f;
	forward.k = 0.0f;
	player_control_point_view(local_index, &forward);
	real dx = pad->left_y > 0 ? 1.0f : pad->left_y < 0 ? -1.0f : 0.0f;
	real dy = pad->left_x > 0 ? -1.0f : pad->left_x < 0 ? 1.0f : 0.0f;
	real ax = at[0] + dx * WALK_AHEAD, ay = at[1] + dy * WALK_AHEAD, high = 0.0f;
	if (!ground_at(at[0], at[1], at[2], &here))
		here = at[2];
	bool found = ground_at(ax, ay, at[2], &there);
	if (found && there >= here - WALK_DROP)
		return;
	if (!found && ground_at(ax, ay, at[2] + WALK_HIGH - 1.0f, &high) && high >= at[2] + 1.0f)
		return;	/* a wall or a step up */
	pad->left_x = 0;
	pad->left_y = 0;
	if (!safe_walk_told)
	{
		char why[64];
		if (found)
			sprintf(why, "a drop of %.2f", here - there);
		else
			strcpy(why, "no ground within 4 below");
		printf("%sthe walk lets the stick go at a drop: player %ld at (%.3f %.3f %.3f), the step %s (%.1f %.1f): %s %s\n",
			who, own, at[0], at[1], at[2], dx > 0 ? "forward" : dx < 0 ? "back" : dy < 0 ? "right" : "left", dx, dy, why,
			voice_asked ? "(the voice turns need every player's unit)" : "(the talk in the map needs the talker's unit)");
	}
	safe_walk_told = true;
	safe_walk_held++;
}

static void pad_frame(unsigned int milliseconds, bool hosting, long acting)
{
	s_pad_state pad;
	memset(&pad, 0, sizeof(pad));
	long local_index = NONE, parent = NONE;
	long own = own_player(&local_index);
	/* alive: the player has a unit (a dead one has none until it comes
	   back: players_update_spawns_and_actions takes X from such a player as its betrayal
	   boot's request) */
	bool alive = own != NONE && player_unit(own, &parent) != NONE;
	if (acting == 3)
		note_vehicle_places();
	if (acting == 3 && milliseconds >= 10000)
	{
		unsigned int c = varied_phase();
		bool seated = alive && parent != NONE, asks = false;
		if (c >= VARIED_SEAT_FROM && c < VARIED_SEAT_TO)
		{
			/* which try this is, counted from the game's start: one a
			   VARIED_TRY */
			long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
			long this_try = (ticks - 300) / (VARIED_CYCLE * 30 / 1000) * 16 + (long)((c - VARIED_SEAT_FROM) / VARIED_TRY) + 1;
			long window = (ticks - 300) / (VARIED_CYCLE * 30 / 1000);
			if (window != seat_window)
			{
				if (seat_window != NONE)
					close_seat_window();
				seat_window = window;
			}
			unsigned int t = (c - VARIED_SEAT_FROM) % VARIED_TRY;
			bool pressing = t >= VARIED_TRY_PRESS && t < VARIED_TRY_LET_GO;
			if (hosting && !places_surveyed)
				survey_places(false, port_link_test_setting_number("PORT_TEST_MEMBERS", 2) - 1);
			if (hosting)
				place_by_free_vehicles(this_try);
			count_vehicle_riders();
			long faced = NONE;
			if (alive && !seated)
				faced = face_seat_vehicle(own, local_index);
			asks = faced != NONE;
			seat_check_frame(own, this_try, pressing && asks && !seated, faced, seated);
			if (seated && seat_try_last == this_try)
				seat_try_vehicle = NONE;	/* it sat: the try stands */
			if (pressing && asks && seat_try_last != this_try)
			{
				seat_tries++;
				seat_try_last = this_try;
				seat_try_vehicle = faced;
				long k = first_place_of(faced);
				if (k != NONE)
					window_tries_at[k]++;
			}
			else if (pressing && seat_try_last == this_try && seat_try_vehicle != NONE && !seated &&
				(!alive || !seat_vehicle_free(seat_try_vehicle)))
			{
				/* the vehicle of the try's first press went to another
				   player (or left its place, or this copy's player died)
				   before this copy's player sat: the try no longer met
				   every condition */
				seat_tries--;
				seat_lost++;
				seat_lost_to = vehicle_rider(seat_try_vehicle);
				long k = first_place_of(seat_try_vehicle);
				if (k != NONE && window_tries_at[k] > 0)
					window_tries_at[k]--;
				seat_try_vehicle = NONE;
			}
			else if (pressing && alive && !seated && !asks && seat_wait_last != this_try && seat_try_last != this_try)
			{
				seat_waits++;
				seat_wait_last = this_try;
			}
			else if (pressing && !alive && seat_dead_last != this_try)
			{
				seat_dead++;
				seat_dead_last = this_try;
			}
		}
		pad_varied(c, seated, asks, &pad);
	}
	else if (acting == 4 && milliseconds >= 10000)
		pad_fire(hosting, &pad);
	else if (acting == 2 && milliseconds >= 10000)
	{
		/* one way without end: the host forward, the client to the right */
		if (hosting)
			pad.left_y = 32767;
		else
			pad.left_x = 32767;
	}
	else if (acting && milliseconds >= 10000)
		pad_actions(milliseconds - 10000 + (hosting ? 0 : 15500), &pad);
	else if ((voice_asked && milliseconds >= 10000) || (speak_map.wanted && milliseconds >= SPEAK_MAP_PLACE))
		;	/* the voice turns, and the talk in the map: the players stand where the host puts them */
	else if (hosting)
	{
		host_stick(milliseconds, &pad);
		if (speak_map.wanted || (voice_asked && !acting))
			safe_walk(own, local_index, milliseconds, &pad);
	}
	else
	{
		client_stick(milliseconds, &pad);
		if (voice_asked && !acting)
			safe_walk(own, local_index, milliseconds, &pad);
	}
	/* X only while this copy's own player is alive (a dead player's X asks for the betrayal boot) */
	if (!alive)
		pad.analog[2] = 0;
	if (voice_radio_down)
		pad.analog[5] = 255;	/* white */
	port_gamepad_set_state(0, pad.buttons, pad.analog, pad.left_x, pad.left_y, pad.right_x, pad.right_y);
}

static void pad_release(void)
{
	s_pad_state pad;
	memset(&pad, 0, sizeof(pad));
	port_gamepad_set_state(0, pad.buttons, pad.analog, 0, 0, 0, 0);
}

/* the player a second stick moves: the one that went farthest across among
   those that are not the walker, if it went more than 1; or NONE */
static long second_walker(const s_host_samples *samples, long walker)
{
	long second = NONE;
	real most = 1.0f;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real d = i == walker ? 0.0f : walked(samples, i, false);
		if (d > most)
		{
			most = d;
			second = i;
		}
	}
	return second;
}

/* both copies, once the map is loaded: frames for the seconds asked for
   (PORT_TEST_MAP_SECONDS, 10 by default), in which the game time must
   advance; the host walks its player on the ground, and the client must
   see it walk there where the host has it; the client walks its own player
   with its own stick (PORT_TEST_CLIENT_STICK, 1 by default; 0 leaves it
   out), and the host must see that one walk too; the
   players no stick moves must stand */
static void in_the_map(const char *directory)
{
	bool hosting = who[1] == 'h';
	bool client_walks = port_link_test_setting_number("PORT_TEST_CLIENT_STICK", 1) != 0;
	long acting = port_link_test_setting_number("PORT_TEST_ACTIONS", 0);
	bool has_pad = hosting || client_walks;
	long own = own_player();
	long objects_before = -1, objects_most = -1;
	long seconds = port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 10);
	if (seconds < 1)
		seconds = 1;
	if (hosting || client_walks)
		port_gamepad_connect(0);
	memset(placed_try, 0, sizeof(placed_try));
	memset(placed_count, 0, sizeof(placed_count));
	vehicles_seen = 0;
	first_count = 0;
	boot_requests = boot_windows = 0;
	memset(boot_flag_on, 0, sizeof(boot_flag_on));
	memset(boot_window_on, 0, sizeof(boot_window_on));
	seat_tries = seat_waits = seat_dead = seat_lost = 0;
	memset(beside_refused, 0, sizeof(beside_refused));
	memset(front_ways_refused, 0, sizeof(front_ways_refused));
	beside_unplaced = front_unplaced = 0;
	refused_volume = NONE;
	places_surveyed = false;
	survey_beside = survey_front = 0;
	kill_edge_done = false;
	kill_edge_vehicle = NONE;
	seat_given_try = NONE;
	seat_given_count = 0;
	memset(vehicle_puts, 0, sizeof(vehicle_puts));
	memset(vehicle_ridden, 0, sizeof(vehicle_ridden));
	memset(window_ridden, 0, sizeof(window_ridden));
	memset(window_tries_at, 0, sizeof(window_tries_at));
	seat_window = unentered_vehicle = NONE;
	unentered_tries = unentered_windows = unentered_counted = 0;
	memset(counted_at, 0, sizeof(counted_at));
	check_try = NONE;
	seat_check_end();
	checks_printed_sat = game_refused_tries = game_offered_tries = 0;
	safe_walk_held = 0;
	safe_walk_told = false;
	safe_walk_off = false;
	safe_walk_begun = false;
	safe_walk_path = 0.0f;
	seat_try_last = seat_wait_last = seat_dead_last = NONE;
	seat_try_vehicle = seat_lost_to = NONE;
	memset(voice_turns, 0, sizeof(voice_turns));
	voice_turn_count = 0;
	speak_map_begin(seconds, acting);
	memset(&own_fire, 0, sizeof(own_fire));
	fire_listed = false;
	silent_count = 0;
	for (long k = 0; k < FIRE_CYCLES; k++)
		own_fire.cycles[k].shooter = NONE;
	own_samples.count = 0;
	own_samples.walker = NONE;
	own_samples.walker_on_ground = 0;
	own_samples.second = NONE;
	own_samples.second_on_ground = 0;
	long before = g_game_time_globals ? g_game_time_globals->game_time : -1;
	world_status("in the map");
	unsigned int start = port_link_test_milliseconds(), shown = start;
	while (port_link_test_milliseconds() - start < (unsigned int)seconds * 1000)
	{
		if (has_pad)
			pad_frame(port_link_test_milliseconds() - start, hosting, acting);
		frame();
		sample_players();
		look_for_boot_requests();
		pace();
		if (own == NONE)
			own = own_player();
		if (voice_asked)
			voice_frame(own, hosting && !acting);
		speak_map_frame(own, hosting, port_link_test_milliseconds() - start);
		if (acting && g_object_headers && port_link_test_milliseconds() - start >= 10000)
		{
			/* the objects when the actions begin, and the most at any
			   frame after */
			if (objects_before < 0)
				objects_before = g_object_headers->actual_count;
			if (g_object_headers->actual_count > objects_most)
				objects_most = g_object_headers->actual_count;
		}
		if (port_link_test_milliseconds() - shown >= (acting ? 1000u : 5000u))
		{
			shown = port_link_test_milliseconds();
			world_status("in the map");
		}
	}
	if (has_pad)
		pad_release();
	if (voice_asked || speak_map.wanted)
		port_voice_talk(0, 0);
	world_status("in the map, at the end");
	long after = g_game_time_globals ? g_game_time_globals->game_time : -1;
	printf("%sin the map: game time %ld ticks, then %ld after %ld s of frames\n", who, before, after, seconds);
	check(after > before, "the game runs in the map (the game time advances, g_game_time_globals)");
	printf("%sthe streams: %ld active at most; %ld frame(s) found one naming other message types\n", who,
		streams_active_most, streams_other_frames);
	check(streams_active_most > 0 && streams_other_frames == 0,
		"each stream network_stream_allocate 0x82150 hands out names the message types g_network_runtime_objects.collection by its address");
	printf("%sthe betrayal boot's requests seen on this copy: %ld (its windows seen opening: %ld)\n", who, boot_requests,
		boot_windows);
	check(boot_requests == 0,
		"no player asks for the game's betrayal boot (players_update_spawns_and_actions 0x14d3a0, flag 0x200): the gamepads press X only while their own player is alive");
	none_hangs();
	printf("%sthis copy's own player is %ld (g_local_player_assignments)\n", who, own);
	if (voice_asked && seconds > 10 + 2 * VOICE_TURN / 1000)
	{
		if (!acting)
			printf("%sthe walk before the voice turns let the stick go in %ld frames at a drop\n", who, safe_walk_held);
		voice_report(own, !acting);
	}
	speak_map_report(own, hosting);
	if ((acting == 1 || acting == 3 || acting == 4) && has_pad && seconds > 13)
	{
		printf("%sthe actions: %ld objects when they began, %ld at most after\n", who, objects_before, objects_most);
		check(objects_before >= 0 && objects_most > objects_before,
			"the game makes objects while the gamepad acts (more at some frame than when the actions began: shots, a grenade)");
	}
	if (acting == 3 && has_pad && seconds > 33)
	{
		/* the seats (the first seat window ends 33 s into the map): on a
		   map that has a vehicle, this copy's own player must have sat in
		   one */
		long own_seat = 0;
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
		{
			real rode = 0.0f;
			long sat = seated_samples(&own_samples, i, &rode);
			if (sat)
				printf("%splayer %ld sat in a vehicle for %ld samples and went %.3f across in it; it was put beside one %ld times\n",
					who, i, sat, rode, placed_count[i]);
			if (i == own)
				own_seat = sat;
		}
		printf("%sthe vehicles: %ld on this copy when the gamepads asked for a seat\n", who, vehicles_seen);
		printf("%sthe seat tries: %ld with this copy's player alive and seatless beside a vehicle nobody rode, near its first place and low, the X button down; %ld alive and seatless with no such vehicle beside it, and %ld dead, the X button up in both\n",
			who, seat_tries, seat_waits, seat_dead);
		if (seat_lost)
			printf("%sthe seat tries lost: %ld that met every condition at their first press, then the vehicle went to another player (the last to player %ld; -1: nobody, it left its place or this copy's player died) before this copy's player sat; not counted above\n",
				who, seat_lost, seat_lost_to);
		if (hosting)
		{
			place_rules_report();
			seat_vehicles_report();
			seat_entries_report();
		}
		/* the try under way when the seat windows ended, and the game's own
		   verdict on the tries with no seat (seat_check_frame) */
		seat_check_end();
		if (game_refused_tries || game_offered_tries)
			printf("%sthe seat-entry test on this copy's tries with no seat: in %ld the game's own test (vehicle_seat_is_in_reach and vehicle_seat_can_take_unit) let its player into no seat in any frame with X down, in %ld it did in some frame\n",
				who, game_refused_tries, game_offered_tries);
		/* the tries at a vehicle no player got into in its window, while
		   another was ridden in it: set apart (close_seat_window) */
		if (seat_window != NONE)
			close_seat_window();
		seat_window = NONE;
		if (unentered_tries)
		{
			byte *object = object_data(first_vehicles[unentered_vehicle]);
			printf("%sthe seat tries at a vehicle no player got into in that seat window, while another was ridden in it: %ld in %ld windows (the first at vehicle 0x%lx, first at (%.3f %.3f %.3f), its up now %.2f); not counted as misses\n",
				who, unentered_tries, unentered_windows, (unsigned long)first_vehicles[unentered_vehicle],
				first_places[unentered_vehicle][0], first_places[unentered_vehicle][1], first_places[unentered_vehicle][2],
				object ? ((const real *)(object + 0x7c))[2] : 0.0f);
		}
		if (unentered_counted)
			printf("%sthe seat tries at a vehicle no player got into in a seat window in which no vehicle was ridden: %ld, counted\n",
				who, unentered_counted);
		long counted_tries = seat_tries - unentered_tries;
		if (vehicles_seen > 0)
		{
			if (!own_seat && counted_tries)
			{
				printf("%sstop: this copy's player %ld got no seat in a vehicle in %ld tries that met every condition\n", who, own, counted_tries);
				for (long k = 0; k < first_count; k++)
					if (counted_at[k])
					{
						byte *object = object_data(first_vehicles[k]);
						printf("%s  %ld of them at vehicle 0x%lx (first at (%.3f %.3f %.3f), ridden in %ld frames of the tries, its up now %.2f)\n",
							who, counted_at[k], (unsigned long)first_vehicles[k], first_places[k][0], first_places[k][1],
							first_places[k][2], vehicle_ridden[k], object ? ((const real *)(object + 0x7c))[2] : 0.0f);
					}
			}
			else if (!own_seat)
				printf("%sthis copy's player %ld had no try that met every condition at a vehicle some player got into in that window: no miss is counted\n", who, own);
			check(own_seat > 0 || counted_tries == 0,
				"this copy's own player takes a seat in a vehicle with its gamepad, if it had a try that met every condition (alive and seatless beside a free low vehicle near its first place, the X button held; tries at a vehicle no player got into in that window, while another was ridden in it, set apart)");
		}
	}
	if (acting == 4)
		for (long k = 0; k < own_fire.count; k++)
			if (own_fire.cycles[k].shooter != NONE)
				fire_report(k, &own_fire.cycles[k]);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long units = 0;
		real fell = fallen(&own_samples, i, &units);
		if (units)
			printf("%splayer %ld: %ld units, went %.3f across (%.3f of it on the ground), fell %.3f\n", who, i, units,
				walked(&own_samples, i, false), walked(&own_samples, i, true), fell);
	}
	if (hosting)
	{
		/* the player the host's stick moves: the host's own, if it went
		   more than 1 across, on the ground or in the air (without an own
		   player, the one that went farthest) */
		real most = 1.0f;
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
		{
			real d = walked(&own_samples, i, false);
			if (d > most && (own == NONE || own >= SAMPLED_PLAYERS || i == own))
			{
				most = d;
				own_samples.walker = i;
			}
		}
		if (own_samples.walker == NONE)
			printf("%sstop: the host's player does not move with the host's stick (it did not go more than 1 across)\n", who);
		check(own_samples.walker != NONE, "the host's player moves with its gamepad's stick (it goes more than 1 across)");
		if (own_samples.walker != NONE)
		{
			long units = 0;
			real ground = walked(&own_samples, own_samples.walker, true);
			real fell = fallen(&own_samples, own_samples.walker, &units);
			own_samples.walker_on_ground = (long)(ground * 100.0f);
			if (ground <= 2.0f)
				printf("%sstop: the host's player moves with the stick but does not walk on the ground: %.3f of its %.3f "
					"across is on the ground, and its %ld units fell %.3f in all (they fall through the ground)\n",
					who, ground, most, units, fell);
			check(ground > 2.0f, "the host's player walks on the ground with its stick (more than 2 across on steps that do not fall)");
			if (client_walks)
			{
				/* the clients' players: every other player with a unit
				   must walk, by its own machine's stick, which reaches
				   the host only through the game's own networking */
				long with_unit = 0, walking = 0;
				for (long i = 0; i < SAMPLED_PLAYERS; i++)
				{
					long other_units = 0;
					real other_fell = fallen(&own_samples, i, &other_units);
					if (i == own_samples.walker || !other_units)
						continue;
					++with_unit;
					real across = walked(&own_samples, i, false);
					real other_ground = walked(&own_samples, i, true);
					printf("%sa client's player %ld went %.3f across on the host (%.3f of it on the ground), %ld unit(s), %ld step(s) of more than 0.5, fell %.3f\n",
						who, i, across, other_ground, units_had[i], other_units - 1, other_fell);
					if (across > 1.0f && other_ground > 1.0f && (units_had[i] == 1 || acting || voice_asked || speak_map.wanted))
					{
						++walking;
						if (own_samples.second == NONE)
						{
							own_samples.second = i;
							own_samples.second_on_ground = (long)(other_ground * 100.0f);
						}
					}
					else if (across <= 1.0f)
						printf("%sstop: a client's stick does not move its player on the host (player %ld did not go more than 1 across here)\n", who, i);
					else
						printf("%sstop: a client's player moves on the host but does not walk on the ground there, or its unit is replaced (player %ld)\n", who, i);
				}
				if (!with_unit)
					printf("%sstop: no other player has a unit on the host\n", who);
				check(with_unit > 0 && walking == with_unit,
					"the host sees every client's player walk with that client's stick (each other player goes more than 1 across on the ground, on its one unit)");
			}
			else
			{
				long others = 0;
				bool stand = others_stand(&own_samples, own_samples.walker, NONE, &others);
				if (!others)
					printf("%sno other player has a unit, so none is checked for standing\n", who);
				else if (!stand)
					printf("%sstop: a player no stick moves does not stand on the ground (it drops half a unit or more, or its unit is replaced)\n", who);
				check(stand, "the players no stick moves stand on the ground (each keeps its one unit and drops less than 0.5)");
			}
		}
		if (acting == 4 && has_pad && seconds > 40)
		{
			/* the fire from the vehicles: a cycle counts when its shooter
			   sat in a vehicle when the fire began and for some of it, and
			   fired when the vehicle's weapon had a barrel firing */
			long sat = 0, fired = 0, hurt = 0;
			for (long k = 0; k < own_fire.count; k++)
			{
				const s_fire_cycle *cycle = &own_fire.cycles[k];
				if (cycle->shooter == NONE || cycle->vehicle == NONE || !cycle->sat_frames)
					continue;
				++sat;
				if (cycle->shot_frames)
					++fired;
				for (long i = 0; i < SAMPLED_PLAYERS; i++)
					if (fire_hurt(cycle, i))
					{
						++hurt;
						break;
					}
			}
			printf("%sthe vehicle fire: %ld cycles, %ld with the shooter in a seat, %ld of those fired, %ld hurt another player; "
				"%ld vehicles on this copy\n", who, own_fire.count, sat, fired, hurt, vehicles_seen);
			place_rules_report();
			if (vehicles_seen > 0)
			{
				check(sat > 0 && fired > 0, "a cycle's shooter takes a seat in a vehicle with its gamepad and fires from it (a barrel of its weapon fires)");
				check(hurt > 0, "a player who fires from a vehicle's seat hurts another player (a shield or body goes down, or it is killed)");
			}
			if (kill_edge_vehicle != NONE)
				check(beside_refused[PLACE_KILL_VOLUME] + front_ways_refused[PLACE_KILL_VOLUME] > 0,
					"with a vehicle moved to a kill volume's edge, the host refuses a place in the kill volume (beside the vehicle or in front of it)");
			char fire_file[1024];
			path(fire_file, directory, numbered("host-fire"));
			check(port_link_test_write(fire_file, &own_fire, (int)sizeof(own_fire)) == 0, "the host's fire cycles are written for the client");
		}
		char file[1024];
		path(file, directory, numbered("host-samples"));
		int size = (int)(sizeof(own_samples) - sizeof(own_samples.samples) +
			own_samples.count * sizeof(own_samples.samples[0]));
		check(port_link_test_write(file, &own_samples, size) == 0, "the host's samples are written for the client");
		return;
	}
	/* this copy's own, for a script that measures how far apart the two
	   copies have the players (PORT_TEST_KEEP_SAMPLES, poor_network_test.py) */
	if (port_link_test_setting_number("PORT_TEST_KEEP_SAMPLES", 0) != 0)
	{
		char own_file[1024];
		path(own_file, directory, numbered(client_file("samples")));
		check(port_link_test_write(own_file, &own_samples, (int)(sizeof(own_samples) - sizeof(own_samples.samples) +
			own_samples.count * sizeof(own_samples.samples[0]))) == 0, "this copy's samples are written");
	}
	/* the client: the host's samples, written once its frames in the map
	   are done (30 s at most) */
	unsigned int wait = port_link_test_milliseconds();
	while (!file_there(directory, numbered("host-samples")) && port_link_test_milliseconds() - wait < 30000)
		frames(200, NULL);
	char file[1024];
	path(file, directory, numbered("host-samples"));
	int size = port_link_test_read(file, &host_samples, sizeof(host_samples));
	bool have = size >= (int)(sizeof(host_samples) - sizeof(host_samples.samples)) &&
		host_samples.count >= 0 && host_samples.count <= MAXIMUM_SAMPLES &&
		size >= (int)(sizeof(host_samples) - sizeof(host_samples.samples) +
			host_samples.count * sizeof(host_samples.samples[0]));
	check(have, "the host's samples arrive (host-samples)");
	if (!have)
		return;
	if (acting == 4 && has_pad && seconds > 40)
	{
		/* the hurt the host saw from the vehicles' fire, here: the same
		   player hurt in the same cycle (the host's damage reaches this
		   copy through the game's own networking) */
		char fire_file[1024];
		path(fire_file, directory, numbered("host-fire"));
		int fire_size = port_link_test_read(fire_file, &host_fire, sizeof(host_fire));
		bool fire_have = fire_size == (int)sizeof(host_fire) && host_fire.count >= 0 && host_fire.count <= FIRE_CYCLES;
		check(fire_have, "the host's fire cycles arrive (host-fire)");
		long host_hurt = 0, seen_hurt = 0;
		for (long k = 0; fire_have && k < host_fire.count && k < own_fire.count; k++)
			for (long i = 0; i < SAMPLED_PLAYERS; i++)
			{
				if (!fire_hurt(&host_fire.cycles[k], i))
					continue;
				++host_hurt;
				bool here = fire_hurt(&own_fire.cycles[k], i);
				if (here)
					++seen_hurt;
				printf("%scycle %ld: the host saw player %ld hurt (shield %.2f to %.2f, body %.2f to %.2f%s); here %s\n", who, k, i,
					host_fire.cycles[k].shield_start[i], host_fire.cycles[k].shield_least[i],
					host_fire.cycles[k].body_start[i], host_fire.cycles[k].body_least[i],
					host_fire.cycles[k].killed[i] ? ", killed" : "", here ? "too" : "not");
			}
		printf("%sthe vehicle fire: the host saw %ld hurts, this copy %ld of them\n", who, host_hurt, seen_hurt);
		check(seen_hurt == host_hurt, "the client sees every hurt the host saw from the vehicles' fire (the same player, the same cycle)");
	}
	/* the game state the host sends: every player's unit where the host
	   has it */
	long all_common = 0, all_near = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long common = 0, near = 0;
		real worst = 0.0f;
		compare_with_host(i, &common, &near, &worst);
		if (common)
			printf("%splayer %ld against the host: %ld samples with a unit on both, %ld within 0.25 of the host's path, the farthest %.3f\n",
				who, i, common, near, worst);
		all_common += common;
		all_near += near;
	}
	check(all_common > 0, "the players' units are here as on the host (samples with a unit on both)");
	check(all_near * 10 >= all_common * 9,
		"the client has the players where the host has them (within 0.25 of the host's path, a quarter second either side, at nine in ten samples)");
	long walker = host_samples.walker;
	if (walker == NONE)
	{
		printf("%sstop: the host's player did not move (the host says why), so the client cannot see it move\n", who);
		check(false, "the client sees the host's player move with the stick");
		return;
	}
	real seen = walked(&own_samples, walker, false);
	printf("%sthe host's player %ld went %.3f across on the host and %.3f here (%.2f and %.3f of it on the ground)\n",
		who, walker, walked(&host_samples, walker, false), seen, host_samples.walker_on_ground / 100.0f,
		walked(&own_samples, walker, true));
	check(seen > 1.0f, "the client sees the host's player move with the stick (more than 1 across here too)");
	/* and walk: on the ground here as on the host, and as far */
	real seen_ground = walked(&own_samples, walker, true);
	real host_ground = host_samples.walker_on_ground / 100.0f;
	if (seen_ground <= 2.0f)
	{
		long units = 0;
		real fell = fallen(&own_samples, walker, &units);
		printf("%sstop: the client sees the host's player move but not walk on the ground: %.3f of its %.3f across "
			"is on the ground here (%.2f on the host), and its %ld units fell %.3f in all\n",
			who, seen_ground, seen, host_ground, units, fell);
	}
	check(seen_ground > 2.0f, "the client sees the host's player walk on the ground (more than 2 across on steps that do not fall, here too)");
	check(host_ground > 2.0f && seen_ground * 4.0f >= host_ground * 3.0f,
		"the client has the walk the host made (on the ground here, at least three quarters of the host's)");
	/* the client's own player, walked with the client's stick: it must
	   move here, and the host must have seen the same player walk */
	long mine = NONE;
	if (client_walks)
	{
		/* the client's own player, if it is not the host's and went more
		   than 1 across (without an own player, the second that moved) */
		if (own != NONE && own < SAMPLED_PLAYERS)
			mine = own != walker && walked(&own_samples, own, false) > 1.0f ? own : NONE;
		else
			mine = second_walker(&own_samples, walker);
		if (mine == NONE)
			printf("%sstop: the client's stick does not move its own player here (player %ld did not go more than 1 across, or it is the host's)\n", who, own);
		check(mine != NONE, "the client's player moves with the client's stick (its own player goes more than 1 across here)");
		if (mine != NONE)
		{
			long my_units = 0;
			real my_ground = walked(&own_samples, mine, true);
			real my_fell = fallen(&own_samples, mine, &my_units);
			real host_has = walked(&host_samples, mine, true);
			printf("%sthe client's player %ld went %.3f across here (%.3f of it on the ground), %ld units, fell %.3f; the host has it %.3f on the ground\n",
				who, mine, walked(&own_samples, mine, false), my_ground, my_units, my_fell, host_has);
			check(my_ground > 1.0f && (my_units == 1 || acting || voice_asked || speak_map.wanted),
				"the client's player walks on the client's ground (more than 1 across on steps that do not fall, on its one unit)");
			if (host_has <= 1.0f)
				printf("%sstop: the host did not see the client's player walk (%.3f on the ground there)\n", who, host_has);
			check(host_has > 1.0f && host_has * 4.0f >= my_ground * 3.0f,
				"the host has the walk the client made (the same player, on the ground there, at least three quarters of the client's)");
			if (acting == 3 && seconds > 33)
			{
				real rode_here = 0.0f, rode_there = 0.0f;
				long here = seated_samples(&own_samples, mine, &rode_here);
				long there = seated_samples(&host_samples, mine, &rode_there);
				printf("%sthe client's player %ld sat in a vehicle for %ld samples here (%.3f across) and %ld on the host (%.3f across)\n",
					who, mine, here, rode_here, there, rode_there);
				check((here > 0) == (there > 0), "the host has the client's player in a seat when the client has it there (and not when it has not)");
			}
		}
		return;
	}
	long others = 0;
	bool stand = others_stand(&own_samples, walker, NONE, &others);
	if (!others)
		printf("%sno other player has a unit here, so none is checked for standing\n", who);
	else if (!stand)
		printf("%sstop: a player no stick moves does not stand on the client's ground (it drops half a unit or more, or its unit is replaced)\n", who);
	check(stand, "the players no stick moves stand on the client's ground too (each keeps its one unit and drops less than 0.5)");
}

/* the pause menu's way to end a game for everyone (mp_pause_game.cpp's
   quit, when the player leads the session): it asks the session for the
   end, the host's in-game state then finishes the game (0x6ea20,
   game_finish 0x1388e0), and when the finish countdown is done the
   session goes to its post-game mode */
bool session_party_request_game_end(void);
/* the post-game screens' way back to the lobby, for the session's leader
   (postgame_statistics.cpp, network_session_screens.cpp): the session's mode goes back
   to 1, and the post-game state (0x6f050) hands over to the pre-game one */
void session_party_return_to_lobby(void);
static bool back_in_the_menu;

/* both copies, after a game's end (PORT_TEST_SECOND_GAME, 1 by
   default): the host leaves the post-game state as its screen does; both
   wait for the pre-game state, 30 s at most */
static bool to_the_lobby(void)
{
	bool hosting = who[1] == 'h';
	if (hosting)
	{
		step("host: back to the lobby (session_party_return_to_lobby 0x19a942)");
		session_party_return_to_lobby();
	}
	unsigned int start = port_link_test_milliseconds();
	while (g_session_lifecycle_state.state != 1 && port_link_test_milliseconds() - start < 30000)
	{
		frame();
		pace();
	}
	session_status("in the lobby again");
	status("in the lobby again");
	if (g_session_lifecycle_state.state != 1)
		printf("%sstop: the session's states do not return to the pre-game state after the post-game one (owner state %ld)\n",
			who, g_session_lifecycle_state.state);
	check(g_session_lifecycle_state.state == 1, "the session's states return to the lobby after the game (the pre-game state, 1)");
	return g_session_lifecycle_state.state == 1;
}

/* both copies, after the frames in the map (PORT_TEST_END_GAME, 1 by default): the host ends the game as its pause
   menu does; both then run frames until the session's states have left
   the game and the main menu's map is loaded again, 90 s at most */
static void end_of_game(const char *directory)
{
	/* after the host has gone, the member the session made its host */
	c_network_game_session *own_session = session();
	bool hosting = vanish_asked == VANISH_HOST ? own_session && own_session->state == 5 : who[1] == 'h';
	if (g_session_lifecycle_state.state != 3)
		step("the game has ended by itself");
	else if (hosting)
	{
		step("the host ends the game");
		bool asked = session_party_request_game_end();
		check(asked, "the host ends the game as its pause menu does (session_party_request_game_end 0x19a1bd)");
		tell(directory, numbered("ending"));
	}
	else
		step("the client waits for the game's end");
	unsigned int start = port_link_test_milliseconds(), shown = 0;
	long last_state = -1, last_owner = -1, last_type = -1, last_left = -2;
	bool left = false, menu_again = false;
	unsigned int menu_at = 0;
	while (port_link_test_milliseconds() - start < 90000)
	{
		frame();
		pace();
		c_network_game_session *s = session();
		long ticks_left = g_current_game_options && g_current_game_options->finish_countdown_started ? g_current_game_options->finish_ticks_left : -1;
		bool counting = (ticks_left > 0) != (last_left > 0);
		if ((s && (s->state != last_state || s->type != last_type)) || g_session_lifecycle_state.state != last_owner || counting ||
			port_link_test_milliseconds() - shown >= 5000)
		{
			if ((s && (s->state != last_state || s->type != last_type)) || g_session_lifecycle_state.state != last_owner)
				step("the session's state changes");
			last_state = s ? s->state : -1;
			last_type = s ? s->type : -1;
			last_owner = g_session_lifecycle_state.state;
			last_left = ticks_left;
			shown = port_link_test_milliseconds();
			printf("%safter the game: finish countdown %ld ticks left, map '%.48s' loaded %d\n", who, ticks_left,
				g_current_game_options ? g_current_game_options->name : "", g_current_game_options ? (int)g_current_game_options->is_running : -1);
			session_status("after the game");
			status("after the game");
		}
		if (g_session_lifecycle_state.state != 3)
			left = true;
		if (left && !menu_again && g_current_game_options && g_current_game_options->is_running && strstr(g_current_game_options->name, "mainmenu"))
		{
			menu_again = true;
			menu_at = port_link_test_milliseconds();
			step("the main menu's map is loaded again");
		}
		/* five more seconds of frames in the lobby */
		if (menu_again && port_link_test_milliseconds() - menu_at >= 5000)
			break;
	}
	session_status("after the game, at the end");
	status("after the game, at the end");
	if (!left)
		printf("%sstop: the session's states stay in the game after the host asked for its end\n", who);
	check(left, "the session's states leave the game after the host ends it (0x6ea20)");
	if (left && !menu_again)
		printf("%sstop: the game is over but the main menu's map is not loaded again within 90 s\n", who);
	check(menu_again, "the main menu's map is loaded again after the game");
	back_in_the_menu = left && menu_again;
	c_network_game_session *s = session();
	check(s != NULL && s->member_count == members_expected, "the session still has its members after the game");
	fflush(NULL);
}

/* a machine that goes without a word in the middle of the game (PORT_TEST_VANISH: 1 the last client, 2 the host): after the frames
   in the map its program just ends, as when a console is switched off.
   The others run frames until their game has noticed, then a while more.
   Their session has timeouts of its own for that, and when the host is
   the one that went, the session chooses a new host among the members
   left (network_session_update_host_transition 0x61e00 and the states around it: session state 5
   is the host's, 3 a client's). */
enum
{
	VANISH_LIMIT = 90000,
	VANISH_AFTER = 8000,
	VANISH_TICKS = 90	/* of the 240 in VANISH_AFTER: the new host's world may take seconds to join */
};

/* this copy is the one that goes */
static bool vanishing(void)
{
	if (vanish_asked == VANISH_HOST)
		return who[1] == 'h';
	return vanish_asked == VANISH_CLIENT && port_link_test_setting_number("PORT_TEST_CLIENT", 1) == members_expected - 1;
}

static void vanish(const char *directory)
{
	step("this machine goes without a word");
	if (who[1] != 'h')
		tell(directory, client_file("done"));
	tell(directory, "vanished");
	printf("%s%d of %d checks pass\n", who, checks - failures, checks);
	fflush(NULL);
	port_link_test_exit(failures != 0);
}

/* the others: true when the game they were in goes on, or, with only one
   player left, when the game has ended it by itself (its finish countdown,
   game_finish 0x1388e0, 210 ticks) */
static bool after_a_vanish(const char *directory)
{
	unsigned int start = port_link_test_milliseconds(), gone = 0, noticed = 0, shown = 0;
	long last_state = -1, last_owner = -1, last_count = -1, longest = 0;
	long time_before = g_game_time_globals ? g_game_time_globals->game_time : -1, time_noticed = -1;
	/* the ticks the clock ran after the session noticed, and how often it
	   went back to 0: a client that joins the new host's world begins its
	   game anew (0x18e700, called by the world's code: every system's map
	   begin, the clock's 0x1465b0 among them), so its clock starts over
	   while the world's block numbers go on */
	long time_last = -1, ran_on = 0, restarts = 0;
	step("a machine goes: frames until the game notices");
	while (port_link_test_milliseconds() - start < VANISH_LIMIT)
	{
		unsigned int before = port_link_test_milliseconds();
		frame();
		long took = (long)(port_link_test_milliseconds() - before);
		if (took > longest)
			longest = took;
		pace();
		unsigned int now = port_link_test_milliseconds();
		if (!gone && file_there(directory, "vanished"))
			gone = now;
		c_network_game_session *s = session();
		if (s && (s->state != last_state || g_session_lifecycle_state.state != last_owner || s->member_count != last_count || now - shown >= 5000))
		{
			last_state = s->state;
			last_owner = g_session_lifecycle_state.state;
			last_count = s->member_count;
			shown = now;
			printf("%safter the machine went (%u ms): session state %ld, members %ld, this one %ld, owner state %ld, game time %ld, map '%.48s'\n",
				who, gone ? now - gone : 0, s->state, s->member_count, s->current_member, g_session_lifecycle_state.state,
				g_game_time_globals ? g_game_time_globals->game_time : -1L, g_current_game_options ? g_current_game_options->name : "");
			world_status("after the machine went");
		}
		if (!noticed && gone && s && s->member_count == members_expected - 1 && (s->state == 5 || s->state == 3))
		{
			noticed = now;
			time_noticed = g_game_time_globals ? g_game_time_globals->game_time : -1;
			step("the session has one member less");
		}
		if (noticed && g_game_time_globals)
		{
			long time = g_game_time_globals->game_time;
			if (time_last >= 0 && time < time_last)
				restarts++;
			else if (time_last >= 0)
				ran_on += time - time_last;
			time_last = time;
		}
		if ((noticed && now - noticed >= VANISH_AFTER) || (g_session_lifecycle_state.state != 3 && now - start > 1000))
			break;
	}
	c_network_game_session *s = session();
	long time_after = g_game_time_globals ? g_game_time_globals->game_time : -1;
	session_status("after the machine went, at the end");
	status("after the machine went, at the end");
	printf("%sthe machine that went: noticed after %u ms; game time %ld when it went, %ld when noticed, %ld at the end (%ld ticks run since, the clock started over %ld times); the longest frame %ld ms\n", who,
		noticed && gone ? noticed - gone : 0, time_before, time_noticed, time_after, ran_on, restarts, longest);
	if (!noticed)
		printf("%sstop: the session does not leave out the machine that went (members %ld, session state %ld, owner state %ld)\n", who,
			s ? s->member_count : -1L, s ? s->state : -1L, g_session_lifecycle_state.state);
	check(noticed != 0, "the session leaves out the machine that went (one member less, this one its host or a client)");
	bool alone = members_expected == 2;
	if (alone)
		printf("%sone player is left: the game %s by itself\n", who, g_session_lifecycle_state.state == 4 ? "ended" : "did not end");
	check(g_session_lifecycle_state.state == (alone ? 4 : 3) && ran_on >= VANISH_TICKS,
		"the game goes on without it (the game time advances), and ends by itself when one player is left");
	check(restarts == 0 || (vanish_asked == VANISH_HOST && restarts == 1 && s && s->state == 3), "the clock starts over only on a client that joins the new host's world");
	if (s && s->state == 5 && who[1] != 'h')
		printf("%sthis machine is the session's host now\n", who);
	members_expected--;
	return g_session_lifecycle_state.state == 3 || (alone && g_session_lifecycle_state.state == 4);
}

/* every copy, before the first game's end: the machine that is to go goes,
   and the others play on; true when there is a game to end */
static bool without_the_vanished(const char *directory)
{
	if (!vanish_asked || game_number != 1)
		return true;
	if (vanishing())
		vanish(directory);
	return after_a_vanish(directory);
}

/* a machine that comes when the game is on (PORT_TEST_LATE):
   the last client waits at its main menu until the others have had their
   frames in the map. It then searches and joins as before, loads the map
   and gets the world as it is from the host, which the game sends it whole
   before it goes on with the blocks (0x862e0). The host walks its player
   once more and the late one its own, and the two compare their samples as
   after any walk, by the machine's clock. */
enum
{
	LATE_LIMIT = 120000,
	LATE_WALK = 10000
};

static bool late_one(void)
{
	return late_asked && who[1] != 'h' && port_link_test_setting_number("PORT_TEST_CLIENT", 1) == port_link_test_setting_number("PORT_TEST_MEMBERS", 2) - 1;
}

/* the players with a unit in the last sample */
static long players_with_units(void)
{
	long count = 0;
	if (own_samples.count)
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
			count += (own_samples.samples[own_samples.count - 1].unit_mask >> i) & 1;
	return count;
}

/* the copies that were there before */
static void late_comer_arrives(const char *directory)
{
	bool hosting = who[1] == 'h', in_map = false;
	unsigned int start = port_link_test_milliseconds(), shown = 0, walking = 0;
	long last_count = -1, least = -1;
	long before = session() ? session()->member_count : -1;
	if (hosting)
	{
		/* not before every copy has counted the members it has now */
		unsigned int wait = port_link_test_milliseconds();
		for (long k = 1; k < members_expected; k++)
		{
			char name[32];
			sprintf(name, k == 1 ? "client-late-ready" : "client%ld-late-ready", k);
			while (!file_there(directory, name) && port_link_test_milliseconds() - wait < 30000)
				frames(100, NULL);
		}
		step("a machine may join the game now");
		tell(directory, "late-now");
	}
	else
		tell(directory, client_file("late-ready"));
	samples_by_clock = true;
	own_samples.count = 0;
	members_expected++;
	if (hosting)
		port_gamepad_connect(0);
	while (port_link_test_milliseconds() - start < LATE_LIMIT && !file_there(directory, "late-walked") && g_session_lifecycle_state.state == 3)
	{
		unsigned int now = port_link_test_milliseconds();
		if (!in_map && file_there(directory, "late-in-map"))
		{
			in_map = true;
			walking = now;
			own_samples.count = 0;
			step("the late client is in the map");
		}
		if (in_map && hosting)
			pad_frame(now - walking < 9000 ? now - walking : 0, true, 0);
		frame();
		sample_players();
		pace();
		if (in_map && (least < 0 || players_with_units() < least))
			least = players_with_units();
		if (!in_map && own_samples.count > MAXIMUM_SAMPLES / 2)
			own_samples.count = 0;
		c_network_game_session *s = session();
		if (s && (s->member_count != last_count || now - shown >= 5000))
		{
			last_count = s->member_count;
			shown = now;
			printf("%sa late client (%u ms): session state %ld, members %ld, owner state %ld\n", who, now - start, s->state,
				s->member_count, g_session_lifecycle_state.state);
			world_status("a late client");
		}
	}
	if (hosting)
		pad_release();
	c_network_game_session *s = session();
	session_status("with the late client");
	world_status("with the late client");
	printf("%sthe late client: members %ld before and %ld now; players with a unit %ld\n", who, before, s ? s->member_count : -1L,
		players_with_units());
	check(s && before == members_expected - 1 && s->member_count == members_expected, "the late client joins the session while its game is on");
	check(g_session_lifecycle_state.state == 3 && file_there(directory, "late-walked"), "the game goes on while the late client joins and walks");
	check(players_with_units() == members_expected, "the late client's player has a unit here, beside everyone else's");
	if (hosting)
	{
		long own = own_player();
		own_samples.walker = own;
		own_samples.walker_on_ground = own != NONE && own < SAMPLED_PLAYERS ? (long)(walked(&own_samples, own, true) * 100.0f) : 0;
		char file[1024];
		path(file, directory, "late-samples");
		int size = (int)(sizeof(own_samples) - sizeof(own_samples.samples) + own_samples.count * sizeof(own_samples.samples[0]));
		check(port_link_test_write(file, &own_samples, size) == 0, "the host's samples are written for the late client");
	}
	samples_by_clock = false;
}

/* the late client itself, from its join to its walk: true when it is in
   the game */
static bool arrive_late(const char *directory)
{
	unsigned int start = port_link_test_milliseconds(), shown = 0, in_map = 0;
	long last_state = -1, last_owner = -1, own = NONE;
	samples_by_clock = true;
	own_samples.count = 0;
	step("the late client: frames until it is in the map with a unit");
	while (port_link_test_milliseconds() - start < LATE_LIMIT - 30000)
	{
		frame();
		pace();
		unsigned int now = port_link_test_milliseconds();
		c_network_game_session *s = session();
		if (s && (s->state != last_state || g_session_lifecycle_state.state != last_owner || now - shown >= 5000))
		{
			last_state = s->state;
			last_owner = g_session_lifecycle_state.state;
			shown = now;
			session_status("joining late");
			status("joining late");
			world_status("joining late");
		}
		if (g_session_lifecycle_state.state != 3 || !g_current_game_options || !g_current_game_options->is_running || strstr(g_current_game_options->name, "mainmenu"))
			continue;
		if (!in_map)
		{
			in_map = now;
			step("the map is loaded");
			/* the gamepad now, as the others' when their map is loaded:
			   a signed-in player without one gets the game's message,
			   which then takes the gamepad's presses */
			port_gamepad_connect(0);
		}
		real place[3];
		own = own_player();
		if (own != NONE && own < SAMPLED_PLAYERS && player_unit_position(own, place))
			break;
	}
	bool here = own != NONE && own < SAMPLED_PLAYERS;
	printf("%sthe late client: the map after %u ms, its player %ld with a unit after %u ms\n", who, in_map ? in_map - start : 0, own,
		port_link_test_milliseconds() - start);
	check(in_map != 0, "the late client reaches the game (owner state 3) with the map loaded");
	check(here, "the late client's own player has a unit");
	if (!here)
		return in_map != 0;
	tell(directory, "late-in-map");
	start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < LATE_WALK)
	{
		pad_frame(port_link_test_milliseconds() - start, false, 0);
		frame();
		sample_players();
		pace();
	}
	pad_release();
	world_status("the late client, after its walk");
	tell(directory, "late-walked");
	unsigned int wait = port_link_test_milliseconds();
	while (!file_there(directory, "late-samples") && port_link_test_milliseconds() - wait < 30000)
		frames(200, NULL);
	char file[1024];
	path(file, directory, "late-samples");
	int size = port_link_test_read(file, &host_samples, sizeof(host_samples));
	int head = (int)(sizeof(host_samples) - sizeof(host_samples.samples));
	bool have = size >= head && host_samples.count >= 0 && host_samples.count <= MAXIMUM_SAMPLES &&
		size >= (int)(head + host_samples.count * sizeof(host_samples.samples[0]));
	check(have, "the host's samples arrive (late-samples)");
	long all_common = 0, all_near = 0, together = 0;
	for (long i = 0; have && i < SAMPLED_PLAYERS; i++)
	{
		long common = 0, near = 0;
		real worst = 0.0f;
		compare_with_host(i, &common, &near, &worst);
		if (common)
		{
			together++;
			printf("%splayer %ld against the host: %ld samples with a unit on both, %ld within 0.25 of the host's path, the farthest %.3f\n",
				who, i, common, near, worst);
		}
		all_common += common;
		all_near += near;
	}
	check(together == members_expected, "the late client has a unit for every player the host has one for");
	check(all_common > 0 && all_near * 10 >= all_common * 9,
		"the late client has the players where the host has them (within 0.25 of the host's path, a quarter second either side, at nine in ten samples)");
	long walker = have ? host_samples.walker : NONE;
	if (walker != NONE && walker < SAMPLED_PLAYERS)
	{
		real seen = walked(&own_samples, walker, true);
		printf("%sthe host's player %ld walked %.3f on the ground here, %.2f on the host; this one's own %ld %.3f here, %.3f on the host\n", who,
			walker, seen, host_samples.walker_on_ground / 100.0f, own, walked(&own_samples, own, true), walked(&host_samples, own, true));
		check(seen > 2.0f, "the late client sees the host's player walk (more than 2 across on the ground)");
	}
	check(have && walked(&own_samples, own, true) > 1.0f && walked(&host_samples, own, true) > 1.0f,
		"the late client's player walks with its stick, here and on the host (more than 1 across on the ground)");
	samples_by_clock = false;
	return true;
}

/* both copies: from the start of the countdown to the map, as far as the
   game goes */
/* the player goes to the second team as a left or right on the lobby's
   screen has it (set_team_choice_open 0x250cda): the slot's team at +0x1fc, and
   player_slot_send_session_record 0x18fe9e tells the session. That screen does it only once
   the session has teams (bit 0 of its data's +0x48) */
void player_slot_send_session_record(long index);
byte *network_session_interface_get_data_4db0(void);

static void radio_other_team(void)
{
	static bool done;
	byte *data = network_session_interface_get_data_4db0();
	if (done || !radio_alone() || !data || !(data[0x48] & 1))
		return;
	done = true;
	*(long *)((byte *)g_player_slots + 0x1fc) = 1;
	player_slot_send_session_record(0);
	step("radio: this copy's player takes the second team (player_slot_send_session_record 0x18fe9e)");
}

static void to_the_map(const char *directory, unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds(), shown = 0;
	long last_state = -1, last_owner = -1;
	while (port_link_test_milliseconds() - start < limit)
	{
		frame();
		pace();
		radio_other_team();
		c_network_game_session *s = session();
		if (s && (s->state != last_state || g_session_lifecycle_state.state != last_owner ||
			port_link_test_milliseconds() - shown >= 5000))
		{
			if (s->state != last_state || g_session_lifecycle_state.state != last_owner)
				step("the session's state changes");
			last_state = s->state;
			last_owner = g_session_lifecycle_state.state;
			shown = port_link_test_milliseconds();
			session_status("session");
			status("game");
		}
		if (g_current_game_options && g_current_game_options->is_running && !strstr(g_current_game_options->name, "mainmenu"))
		{
			step("the map is loaded");
			tell(directory, numbered(who[1] == 'h' ? "host-loaded" : client_file("loaded")));
			in_the_map(directory);
			break;
		}
	}
	session_status("at the end");
	status("at the end");
	bool ending = port_link_test_setting_number("PORT_TEST_END_GAME", 1) != 0 &&
		g_session_lifecycle_state.state == 3 && g_current_game_options && g_current_game_options->is_running && !strstr(g_current_game_options->name, "mainmenu");
	c_network_game_session *s = session();
	bool ready = s != NULL && s->member_count > 0;
	for (long i = 0; s && i < s->member_count && i < 16; i++)
		ready = ready && s->members[i].map_status > 2;
	long own_progress = 0;
	long own = network_session_interface_get_value_90(&own_progress);
	check(own > 2, "this machine has the map (network_session_interface_update_map_status 0x65340: 3 copied or open, 4 loaded)");
	check(ready, "every member reports the map (status 3 or 4), as the host's pre-game state needs (0x6e410)");
	if (!ready)
		printf("%sstop: the members do not have the map (own status %ld); the copy (cache_copy_advance 0x2141f0) is in state %ld with %s buffer, and the texture cache it borrows from has %ld pages (they come with a map's load, 0x12c1e0), so the countdown restarts at 1 (0x6e410)\n",
			who, own, g_cache_copy_globals.state, g_cache_copy_globals.buffer ? "a" : "no", g_texture_cache_physical_memory ? g_texture_cache_physical_memory->page_count : -1L);
	check(g_session_lifecycle_state.state == 3, "the session states reach the game (the in-game state, 3)");
	check(g_current_game_options && g_current_game_options->is_running && !strstr(g_current_game_options->name, "mainmenu"), "the map is loaded");
	fflush(NULL);
	if (ending && late_asked && game_number == 1)
		late_comer_arrives(directory);
	if (ending && without_the_vanished(directory))
		end_of_game(directory);
}

static bool map_from_tables;
static const char *given_map_path = NULL;

static int host(const char *directory, long map_id)
{
	who = "(host) ";
	leave_out_main_menu = direct_way_in;
	start_up();
	if (!main_menu_first())
		return 1;
	stand_in_memory_stage();
	frames(300, NULL);
	sign_in();
	frames(300, NULL);
	step("host: network_session_manager_host_online 0x591f0");
	check(network_session_manager_host_online(), "network_session_manager_host_online 0x591f0 hosts a session");
	c_network_game_session *hosted = NULL;
	for (int i = 0; i < 120 && !network_session_manager_get_hosted_session(&hosted); i++)
	{
		frame();
		pace();
	}
	check(hosted != NULL, "the session is hosted (0x59840)");
	if (!hosted)
		return 1;
	session_status("hosted");
	tell(directory, "hosting");
	step("host: waiting for the client to join (60 s at most)");
	unsigned int start = port_link_test_milliseconds();
	while (hosted->member_count < members_expected && port_link_test_milliseconds() - start < 60000)
	{
		frame();
		pace();
	}
	printf("%sthe session has %ld members (%ld expected)\n", who, hosted->member_count, members_expected);
	check(hosted->member_count == members_expected, "every client joins: the session has its members");
	session_status("joined");
	if (hosted->member_count < members_expected)
		return 1;
	frames(500, NULL);
	if (voice_asked || speak_milliseconds)
	{
		/* a second for every member's headset to reach the others with its
		   player's properties. Then the host's game sends voice to the
		   members its own member's record counts as connected (the mask
		   voice_get_current_member_value reads, the routing's eligible
		   members in voice_routing_build_route 0x565c0), which the session fills in
		   about 1.8 s after the last join; what is said before goes to
		   nobody, so the talk waits for it */
		frames(1000, NULL);
		long everyone = (1 << members_expected) - 1;
		unsigned int waited = port_link_test_milliseconds();
		while ((voice_get_current_member_value() & everyone) != everyone && port_link_test_milliseconds() - waited < 10000)
		{
			frame();
			pace();
		}
		printf("%svoice: the host's game counts members %04lx as connected, %u ms after its second of frames\n", who,
			(unsigned long)voice_get_current_member_value(), port_link_test_milliseconds() - waited);
		check((voice_get_current_member_value() & everyone) == everyone,
			"voice: the host's game counts every member as connected (the members its voice goes to)");
		voice_in_the_lobby(directory);
		voice_mail_on_the_host();
		voice_muting_in_the_lobby(directory);
		speak_in_the_lobby(directory);
	}
	/* the map, as the lobby's map choice does (session_lobby_set_map 0x19a6f2):
	   its path from the level tables (level_get_scenario_path 0x19c970) */
	step("host: the map (level_get_scenario_path 0x19c970, network_session_interface_set_value4d08 0x63f60)");
	/* the level tables are filled from the main menu's map: without it
	   level_find_multiplayer_map 0x19c5f0 reads a null table, so the test is given
	   the map's name unless asked to look it up */
	if (map_from_tables && map_id == 0)
		map_id = level_first_multiplayer_map();	/* the first */
	const char *map_path = map_from_tables ? level_get_scenario_path(NONE, map_id) : given_map_path;
	printf("%sthe map: id %ld, path '%s' (%s)\n", who, map_id, map_path ? map_path : "(none)",
		map_from_tables ? "from the level tables" : "given by the test");
	/* with the main menu loaded, the level tables are filled: their
	   first multiplayer map id (level_first_multiplayer_map 0x19c580) and whether the
	   lobby's lookup names a path for it */
	if (!map_from_tables && !leave_out_main_menu)
	{
		long first = level_first_multiplayer_map();
		const char *listed = first != NONE ? level_get_scenario_path(NONE, first) : NULL;
		printf("%sthe level tables: first multiplayer map id %ld, %s path\n", who, first, listed ? "with a" : "no");
		check(listed != NULL, "the level tables are filled (level_first_multiplayer_map 0x19c580, level_get_scenario_path 0x19c970)");
	}
	if (!map_path)
		return 1;
	check(network_session_interface_set_value4d08(NONE, map_id, map_path), "the session takes the map");
	/* the variant, as the lobby's variant choice does (0x19987f: a default
	   variant of type 0, game_variant_initialize_defaults 0x19d220, then network_session_interface_set_variant) */
	step("host: the game variant (game_variant_initialize_defaults 0x19d220, network_session_interface_set_variant 0x64060)");
	static s_game_variant variant;
	long variant_type = port_link_test_setting_number("PORT_TEST_VARIANT", 0);
	printf("%sthe variant: a default one of type %ld\n", who, variant_type);
	game_variant_initialize_defaults(&variant, variant_type);
	/* a run longer than the default game's 8 minutes: its time limit in
	   seconds, 0 for none (PORT_TEST_TIME_LIMIT) */
	variant.round_time_limit = port_link_test_setting_number("PORT_TEST_TIME_LIMIT", variant.round_time_limit);
	check(network_session_interface_set_variant(&variant), "the session takes the variant");
	frames(1000, NULL);
	session_status("map and variant set");
	step("host: the countdown (network_session_interface_start_countdown 0x64900, 5 s)");
	check(network_session_interface_start_countdown(0, true, 5, 0), "the countdown starts");
	to_the_map(directory, 30000);
	if (port_link_test_setting_number("PORT_TEST_SECOND_GAME", 1) != 0 && back_in_the_menu && to_the_lobby())
	{
		/* a second game on the same map and variant, as a lobby that
		   starts its countdown again */
		frames(2000, NULL);
		game_number = 2;
		session_status("before the second game");
		step("host: the countdown again (network_session_interface_start_countdown 0x64900, 5 s)");
		check(network_session_interface_start_countdown(0, true, 5, 0), "the countdown starts again");
		to_the_map(directory, 30000);
	}
	/* a client's session ends with the host's: frames until every client
	   is done */
	unsigned int wait = port_link_test_milliseconds();
	for (long k = 1; k < members_expected; k++)
	{
		char name[32];
		if (k == 1)
			strcpy(name, "client-done");
		else
			sprintf(name, "client%ld-done", k);
		while (!file_there(directory, name) && port_link_test_milliseconds() - wait < 60000)
			frames(200, NULL);
	}
	return 0;
}

static int client(const char *directory)
{
	sprintf(who_buffer, "(%.16s) ", client_name);
	who = who_buffer;
	leave_out_main_menu = direct_way_in;
	start_up();
	if (!main_menu_first())
	{
		tell(directory, client_file("done"));
		return 1;
	}
	stand_in_memory_stage();
	frames(300, NULL);
	sign_in();
	unsigned int start = port_link_test_milliseconds();
	while (!file_there(directory, "hosting") && port_link_test_milliseconds() - start < 60000)
		frames(100, NULL);
	check(file_there(directory, "hosting"), "the host hosts within 60 s");
	if (late_one())
	{
		step("the late client: waits until the others' game is on");
		start = port_link_test_milliseconds();
		while (!file_there(directory, "late-now") && port_link_test_milliseconds() - start < 180000)
			frames(100, NULL);
		check(file_there(directory, "late-now"), "the others are in the game within 180 s");
	}
	session_search_menu_open(false);
	long index = NONE;
	start = port_link_test_milliseconds();
	while (index == NONE && port_link_test_milliseconds() - start < 10000)
	{
		frame();
		pace();
		index = session_search_menu_next(NONE);
	}
	check(index != NONE, "the host's session is on the system link list within 10 s");
	if (index == NONE)
		return 1;
	step("client: joins (session_search_menu_join 0x199c47)");
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_session_lifecycle_state.state_joining;
	session_search_menu_join(index);
	start = port_link_test_milliseconds();
	while (joining->join_result == 0 && port_link_test_milliseconds() - start < 10000)
	{
		frame();
		pace();
	}
	printf("%sthe join ended with %ld\n", who, joining->join_result);
	check(joining->join_result == 2, "the join succeeds (2)");
	session_status("joined");
	tell(directory, "joined");
	if (late_one())
	{
		if (arrive_late(directory) && port_link_test_setting_number("PORT_TEST_END_GAME", 1) != 0 && without_the_vanished(directory))
			end_of_game(directory);
	}
	else
	{
		voice_in_the_lobby(directory);
		voice_muting_in_the_lobby(directory);
		speak_in_the_lobby(directory);
		to_the_map(directory, 30000);
	}
	if (port_link_test_setting_number("PORT_TEST_SECOND_GAME", 1) != 0 && back_in_the_menu && to_the_lobby())
	{
		game_number = 2;
		to_the_map(directory, 60000);
	}
	tell(directory, client_file("done"));
	return 0;
}

/* full_house_test.cpp is this file with another main */
#ifndef PORT_FULL_HOUSE_TEST
extern "C" int __cdecl system_link_game_test_main(int argc, char **argv) __asm__("main");

extern "C" int __cdecl system_link_game_test_main(int argc, char **argv)
{
	const char *usage = "usage: system_link_game_test host DIR MAP_ID NAME|tables [direct], client DIR [direct], or menu DIR\n";
	if (argc < 3)
	{
		printf("%s", usage);
		return 2;
	}
	port_link_test_report_faults();
	members_expected = port_link_test_setting_number("PORT_TEST_MEMBERS", 2);
	if (members_expected < 2 || members_expected > 4)
		members_expected = 2;
	voice_asked = port_link_test_setting_number("PORT_TEST_VOICE", 0) != 0;
	voice_radio = voice_asked && port_link_test_setting_number("PORT_TEST_RADIO", 0) != 0;
	mute_asked = voice_asked && port_link_test_setting_number("PORT_TEST_MUTE", 0) != 0;
	speak_milliseconds = voice_asked ? 0 : port_link_test_setting_number("PORT_TEST_SPEAK", 0);
	speakers_asked = speak_milliseconds && port_link_test_setting_number("PORT_TEST_SPEAKERS", 0) != 0;
	vanish_asked = port_link_test_setting_number("PORT_TEST_VANISH", 0);
	late_asked = port_link_test_setting_number("PORT_TEST_LATE", 0) != 0;
	long client_number = port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	if (client_number >= 2 && client_number <= 3)
	{
		sprintf(client_name_buffer, "client%ld", client_number);
		client_name = client_name_buffer;
	}
	/* the copies that are there first expect one member less until it comes */
	if (late_asked && !(strcmp(argv[1], "client") == 0 && client_number == members_expected - 1))
		members_expected--;
	if (strcmp(argv[1], "menu") == 0)
		menu(argv[2]);
	else if (strcmp(argv[1], "host") == 0 && argc > 4)
	{
		map_from_tables = strcmp(argv[4], "tables") == 0;
		given_map_path = argv[4];
		direct_way_in = argc > 5 && strcmp(argv[5], "direct") == 0;
		host(argv[2], atoi(argv[3]));
	}
	else if (strcmp(argv[1], "client") == 0)
	{
		direct_way_in = argc > 3 && strcmp(argv[3], "direct") == 0;
		client(argv[2]);
	}
	else
	{
		printf("%s", usage);
		return 2;
	}
	port_net_lag lag;
	port_net_lag_counts(&lag);
	if (lag.read)
		printf("%sthe worse link (PORT_ONLINE_LAG): %u datagrams came, %u of them dropped, %u overtook an earlier one\n", who,
			lag.read, lag.dropped, lag.overtaken);
	printf("%s%d of %d checks pass\n", who, checks - failures, checks);
	fflush(NULL);
	port_link_test_exit(failures != 0);
	return failures != 0;
}
#endif

#endif
