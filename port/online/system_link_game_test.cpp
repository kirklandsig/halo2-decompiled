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
      its address (network_message_stream_allocate 0x82150): every frame looks at them once the stage has run,
      and each game's frames in the map end with one check. The connections
      keep the game's own clients (c_link_connection_own_client, with the eight slots of
      retail's table at 0x450d40);
   2. controller 0 signs in with a new profile, as the profile screens do
      (player_profile_initialize 0x1a07b0, player_slot_set_profile
      0x18fb34), so the session interface has a local user (network_session_interface_allocate_user
      0x64610);
   3. the host hosts a system link session (network_session_manager_host_system_link
      0x591f0); the client finds it on the system link list and joins it as
      the network squad browser does (session_search_menu_open 0x199b33,
      session_search_menu_next 0x199b6a, session_search_menu_join 0x199c47);
   4. the host sets the session's map (network_session_interface_set_map_selection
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
      walk too.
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
   PORT_TEST_ACTIONS, PORT_TEST_END_GAME,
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

/* the streams' message types: network_message_stream_allocate 0x82150 stores the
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
		s_network_stream_header *stream = network_message_stream_get(i);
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
bool network_session_manager_host_system_link(void);
bool network_session_manager_get_hosted_session(c_network_game_session **session);
void session_search_menu_open(bool flag);
long session_search_menu_next(long start);
void session_search_menu_join(long index);
const char *level_get_scenario_path(long campaign_id, long map_id);
long level_first_multiplayer_map();
bool network_session_interface_set_map_selection(long campaign_id, long map_id, const char *string);
bool __stdcall network_session_interface_set_variant(s_game_variant *variant);
bool network_session_interface_start_countdown(long user_index, bool start, long countdown, long mode);
long network_session_interface_get_members_status(long *progress);
long map_location_get(char const *map_name);
extern s_physical_object *g_texture_cache_physical_memory;
long network_session_interface_get_map_load_status(long *value94);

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
		s->get_map_selection(&first, &second, &name);
	long progress = 0;
	long members_status = network_session_interface_get_members_status(&progress);
	printf("%s%s: session state %ld mode %ld, members %ld (map status", who, label, s->state, s->session_mode,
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

#include "system_link_game_test_walk.h"
#include "system_link_game_test_actions.h"
#include "system_link_game_test_places.h"
#include "system_link_game_test_seats.h"
#include "system_link_game_test_fire.h"
#include "system_link_game_test_seat_entry.h"
#include "system_link_game_test_kill_volumes.h"
#include "system_link_game_test_fire_pad.h"
#include "system_link_game_test_voice.h"
#include "system_link_game_test_mute.h"
#include "system_link_game_test_voice_map.h"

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

/* the host: every other player with a unit must walk, by its own machine's
   stick, which reaches the host only through the game's own networking */
static void check_clients_walk(long acting)
{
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

/* a client: its own player, walked with its own stick, must move here, and the
   host must have seen the same player walk */
static void check_own_walk(long walker, long own, long acting, long seconds)
{
	long mine = NONE;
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
}

/* what the copy counts and keeps of one game in the map, from the start */
static void map_anew(long seconds, long acting)
{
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
}

/* on a map that has a vehicle this copy's own player must have sat in one */
static void check_own_seat(long own, long own_seat)
{
	long counted_tries = seat_tries - unentered_tries;
	if (!vehicles_seen)
		return;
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

/* what became of the seats, after the first seat window at the least (33 s
   into the map) */
static void check_seats(long own, bool hosting)
{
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
	check_own_seat(own, own_seat);
}

/* the host: the player its stick moves is its own, if it went more than 1
   across, on the ground or in the air (without an own player, the one that went
   farthest) */
static void check_host_walk(long own, long acting)
{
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
		check_clients_walk(acting);
	}
}

/* the host: the fire from the vehicles. A cycle counts when its shooter sat in
   a vehicle when the fire began and for some of it, and fired when the
   vehicle's weapon had a barrel firing */
static void check_host_fire(const char *directory)
{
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

/* a client: the hurt the host saw from the vehicles' fire, here: the same player
   hurt in the same cycle (the host's damage reaches this copy through the
   game's own networking) */
static void check_client_fire(const char *directory)
{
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

/* a client: the game state the host sends, every player's unit where the host
   has it */
static void check_places(void)
{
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
}

/* a client: the host's player walks here as it does on the host; the player, or
   NONE */
static long check_seen_walk(void)
{
	long walker = host_samples.walker;
	if (walker == NONE)
	{
		printf("%sstop: the host's player did not move (the host says why), so the client cannot see it move\n", who);
		check(false, "the client sees the host's player move with the stick");
		return NONE;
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
	return walker;
}

/* both copies, once the map is loaded: frames for the seconds asked for
   (PORT_TEST_MAP_SECONDS, 10 by default), in which the game time must
   advance; the host walks its player on the ground, and the client must
   see it walk there where the host has it; the client walks its own player
   with its own stick, and the host must see that one walk too */
static void in_the_map(const char *directory)
{
	bool hosting = who[1] == 'h';
	long acting = port_link_test_setting_number("PORT_TEST_ACTIONS", 0);
	long own = own_player();
	long objects_before = -1, objects_most = -1;
	long seconds = port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 10);
	if (seconds < 1)
		seconds = 1;
	port_gamepad_connect(0);
	map_anew(seconds, acting);
	long before = g_game_time_globals ? g_game_time_globals->game_time : -1;
	world_status("in the map");
	unsigned int start = port_link_test_milliseconds(), shown = start;
	while (port_link_test_milliseconds() - start < (unsigned int)seconds * 1000)
	{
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
		"each stream network_message_stream_allocate 0x82150 hands out names the message types g_network_runtime_objects.collection by its address");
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
	if ((acting == 1 || acting == 3 || acting == 4) && seconds > 13)
	{
		printf("%sthe actions: %ld objects when they began, %ld at most after\n", who, objects_before, objects_most);
		check(objects_before >= 0 && objects_most > objects_before,
			"the game makes objects while the gamepad acts (more at some frame than when the actions began: shots, a grenade)");
	}
	if (acting == 3 && seconds > 33)
		check_seats(own, hosting);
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
		check_host_walk(own, acting);
		if (acting == 4 && seconds > 40)
			check_host_fire(directory);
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
	if (acting == 4 && seconds > 40)
		check_client_fire(directory);
	check_places();
	long walker = check_seen_walk();
	if (walker != NONE)
		check_own_walk(walker, own, acting, seconds);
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
	long last_state = -1, last_owner = -1, last_session_mode = -1, last_left = -2;
	bool left = false, menu_again = false;
	unsigned int menu_at = 0;
	while (port_link_test_milliseconds() - start < 90000)
	{
		frame();
		pace();
		c_network_game_session *s = session();
		long ticks_left = g_current_game_options && g_current_game_options->finish_countdown_started ? g_current_game_options->finish_ticks_left : -1;
		bool counting = (ticks_left > 0) != (last_left > 0);
		if ((s && (s->state != last_state || s->session_mode != last_session_mode)) || g_session_lifecycle_state.state != last_owner || counting ||
			port_link_test_milliseconds() - shown >= 5000)
		{
			if ((s && (s->state != last_state || s->session_mode != last_session_mode)) || g_session_lifecycle_state.state != last_owner)
				step("the session's state changes");
			last_state = s ? s->state : -1;
			last_session_mode = s ? s->session_mode : -1;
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
				who, gone ? now - gone : 0, s->state, s->member_count, s->local_member_index, g_session_lifecycle_state.state,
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
byte *network_session_interface_get_game_variant(void);

static void radio_other_team(void)
{
	static bool done;
	byte *data = network_session_interface_get_game_variant();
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
	long own = network_session_interface_get_map_load_status(&own_progress);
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
	step("host: network_session_manager_host_system_link 0x591f0");
	check(network_session_manager_host_system_link(), "network_session_manager_host_system_link 0x591f0 hosts a session");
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
	step("host: the map (level_get_scenario_path 0x19c970, network_session_interface_set_map_selection 0x63f60)");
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
	check(network_session_interface_set_map_selection(NONE, map_id, map_path), "the session takes the map");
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
