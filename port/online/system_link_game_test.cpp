/* port: a system link game started through the game's own code, as far as
   two copies of the port get into loading it. Each copy is a whole-game
   image from port/link.py with the native networking (--online-native),
   with the game's maps on its d: drive (HALO2_PORT_DRIVE_D, the user's own
   copy; system_link_game_test.py passes it through and never writes it).
   port/online/README.md lists where the copies stop, in order, and why.

   The start-up is the game's own, whole: function_12190 0x12190 as far as
   its main loop (function_12420 0x12420, the graphics device and the video
   settings; function_12b400 0x12b400, the physical memory;
   function_12000 0x12000, the utility drive, the async worker, the
   preferences, the fonts, the game state, the rasterizer, sound), then
   function_12b690 0x12b690 as far as its loop (function_12b070 0x12b070,
   the frame clock; function_137c20 0x137c20, all 68 subsystems).

   A frame is one pass of the main loop, function_12b450 0x12b450, in its
   order, without its last but one call, function_223240 0x223240, which
   draws the frame and waits for the vertical blank. The test waits for
   that blank itself, by the game's own wait (main_time_wait_for_vblank
   0x12b2e0, on the count the port's graphics device advances 60 times a
   second), after sleeping until it is nearly due: the game asks for a
   frame every second blank, and function_12b0e0 0x12b0e0 gives each frame
   that long, so the game runs at its own speed (30 ticks a second; before
   round 231 the test slept 16 ms a frame and the game ran twice as fast).

   "menu" is the game's own way in: the first pass asks for the main menu
   (function_18f1c0 0x18f1c0) and function_18e810 0x18e810 loads it. Since
   the game source made 0x4670f8 the vertex format field of g_4670ec[0]
   (2026-12-12), the load goes through: its loading screen draws text and
   the main menu's map loads whole.

   "host" and "client" load the main menu the same way first, with the user
   interface's update (function_1479c3 0x1479c3); "direct" leaves out the
   main menu's request and that update (round 228's way, while the main
   menu's load stopped), and the test then makes the memory stage and the
   interface heap itself. Then both take the steps the game's own screens
   would take, by the game's own functions:
   1. the join's stand-ins, as system_link_test.cpp has them (its head
      comment says why): the streams' message types, checked again after
      each map's load (a stage that builds the connections anew drops
      them); with "direct", also the network's memory stage
      (function_81780 0x81780; with a map, the stage table runs it) and
      the user interface heap (function_1a474c 0x1a474c). The connections
      keep the game's own clients: since 2026-12-12 the game source gives
      their class (c_base_450d40) the eight slots of retail's table at
      0x450d40, so the eight-slot stand-in of rounds 228 to 230 is gone;
   2. controller 0 signs in with a new profile, as the profile screens do
      (player_profile_initialize 0x1a07b0, player_slot_set_profile
      0x18fb34), so the session interface has a local user (function_64610
      0x64610);
   3. the host hosts a system link session (network_session_manager_host_online
      0x591f0); the client finds it on the system link list and joins it as
      the network squad browser does (function_199b33 0x199b33,
      function_199b6a 0x199b6a, function_199c47 0x199c47);
   4. the host sets the session's map (network_session_interface_set_value4d08
      0x63f60; the lobby takes the path from the level tables, function_19c970
      0x19c970, which only the main menu's map fills; the test is given
      the map's name unless asked to look it up, since the game makes a
      map's file d:\maps\NAME.map from a path's last part, s_map_name
      0x214db0, and checks that the tables are filled) and a
      default game variant of type 0
      (function_19d220 0x19d220, function_64060 0x64060), as the lobby's
      choices do;
   5. the host starts the countdown (network_session_interface_start_countdown
      0x64900); the session states then need every member to have the map
      (function_065340 0x65340 reports it, the pre-game state 0x6e410 waits
      for it) before they take both copies through the start of the game
      (start-game 0x6e500, in-game 0x6eb90, which launches the game,
      function_06ec80 0x6ec80) and the main loop loads the map
      (function_18e810); then frames in the map (PORT_TEST_MAP_SECONDS,
      10 s by default), in which the game time must advance. Each copy
      samples every player's unit position each frame; the host walks its
      player with port/runtime's scripted gamepad (slot 0) and checks that
      it walks on the ground and that the players the stick does not move
      stand, and writes its samples ("host-samples"); the client checks
      that it has the players where the host has them, that it sees the
      host's player walk on the ground as far as the host has it walk, and
      that the other players stand on its ground too: the game state the
      host sends, arriving and applied (the game runs distributed, so it
      is not the host's inputs that arrive).
   Each copy prints the session's state, its members' map status, its own
   map status and the map copy's state (function_2141f0 0x2141f0) as it
   goes, and a "stop:" line where it stops.

   Usage (system_link_game_test.py runs it): system_link_game_test menu DIR,
   or system_link_game_test host DIR MAP_ID PATH|tables [direct], or
   system_link_game_test client DIR [direct]. The host names the map by its
   id and its name or path ("tables" looks the path up as the lobby does).
   The two copies share DIR: the host writes "hosting" there once it
   hosts, the client "joined" once it has joined and "client-done" at its
   end, and each "host-loaded" or "client-loaded" if its map loads. */

#ifdef PORT_ONLINE_NATIVE

#include "unknown_11c920.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "main_globals.h"
#include "cache_copy_globals.h"
#include "saved_game_storage.h"
#include "async.h"
#include "unknown_059ad0.h"
#include "unknown_058ee0.h"
#include "unknown_058dd0.h"
#include "unknown_0820f0.h"
#include "unknown_0662e0.h"
#include "unknown_19d220.h"
#include "player_profile_storage.h"
#include "network_lifecycle.h"
#include "physical_memory.h"
#include "counters_storage.h"
#include "player_queries.h"
#include "data_array.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* the start-up (function_12190's and function_12b690's own calls) */
bool function_12420();
void function_12b400();
bool function_12000();
void function_12b070(void);
void function_137c20(void);

/* one pass of the main loop: function_12b450's calls, as its file
   declares them */
void function_2237d4(void);
void __stdcall function_18f1c0(long reason);
void function_18e810(void);
bool function_12bad0(void);
void function_12ba30(void);
void function_12ba90(void);
void function_12bd40(void);
void function_12bb20(void);
void function_12bbd0(void);
void function_124380(char const *name);
void function_12bdf0(void);
void function_124950(void);
void function_217c40(void);
struct s_save_list_2164c0;
void function_2164c0(long memory_unit, s_save_list_2164c0 *list);
void function_121120(void);
void font_cache_update(void);
long function_120bf0(void);
bool function_2141f0(void);
void map_load_request_update(void);
real function_12b0e0(void);
void __stdcall function_1479c3(real elapsed);
void function_155f80(bool synchronous);
class c_class_93590;
void network_link_receive(c_class_93590 *link);
void function_8df50(void);
void function_680f0(void);
void function_59940(void);
bool function_68250(void);
void function_146660(real seconds, real *elapsed, long *ticks_due);
void __stdcall function_1870a0(real arg_0, real arg_1);
void game_loop_run_ticks(long arg_1, real *arg_2);
void function_8dfc0(void);
void game_loop_frame_update(real arg_1);
void function_1554b0(real elapsed);
void __stdcall function_16f280(real dt);
void function_222a70(real seconds);
void function_125b40(void);
void function_681e0(void);
void rumble_clear_all(void);
extern long g_4ed294;
extern bool g_4ed39d;
extern void *g_51ea14;
extern bool g_510819;
extern bool g_509340;
extern bool g_4d8ba0;
extern c_class_93590 *g_510560;
#define g_4e28f0 (async_globals.tasks_added)

extern "C" {
void __attribute__((cdecl)) port_link_test_sleep(int milliseconds);
unsigned int __attribute__((cdecl)) port_link_test_milliseconds(void);
int __attribute__((cdecl)) port_link_test_write(const char *path, const void *data, int size);
int __attribute__((cdecl)) port_link_test_read(const char *path, void *data, int size);
void __attribute__((cdecl)) port_link_test_exit(int status);
void __attribute__((cdecl)) port_link_test_report_faults(void);
}

static int failures;
static int checks;
static const char *who = "";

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
	step("start-up: function_12420 0x12420");
	check(function_12420(), "function_12420 0x12420 (the graphics device) succeeds");
	function_12b400();
	step("start-up: function_12000 0x12000");
	check(function_12000(), "function_12000 0x12000 (the game's start-up) succeeds");
	main_globals.unknown28 = 1;
	function_12b070();
	step("start-up: function_137c20 0x137c20 (the 68 subsystems)");
	function_137c20();
	step("start-up done");
}

/* host and client load the main menu first, as the game does, unless
   asked to leave it out ("direct", round 228's way while the main menu's
   load stopped): then the frames leave out its request and the interface's
   update, whose screens need the main menu's interface data */
static bool leave_out_main_menu;
static bool direct_way_in;

/* the join's stand-ins, once on, are put back after each map's load */
static bool stand_ins_on;
static void stand_ins_after_load(void);

/* the end of a frame, as function_223240 0x223240 ends it: the vertical
   blank the frame asked for (function_12b0e0 0x12b0e0 keeps it, one more
   than the wait's target, in g_4e6398); sleeps until the blank count
   (g_485ab0, which the port's graphics device advances) is that close,
   then waits as the game does (main_time_wait_for_vblank 0x12b2e0, which
   spins); at most 100 ms, after which it does not wait */
void main_time_wait_for_vblank(void);
extern s_connection_counter g_4e6398;
static void pace(void)
{
	for (int i = 0; i < 50; i++)
	{
		__int64 now = *(__int64 volatile *)&g_485ab0;
		__int64 asked = *(__int64 volatile *)&g_4e6398;
		if (now >= asked - 1)
		{
			main_time_wait_for_vblank();
			return;
		}
		port_link_test_sleep(2);
	}
}

/* function_12b450 0x12b450, in its order, without function_223240 */
static void frame(void)
{
	if (main_globals.unknown2a[0])
	{
		main_globals.unknown2a[0] = false;
		function_2237d4();
	}
	if (g_4ed294 != 2 && g_4ed294 != 5 && !g_4ed39d && !leave_out_main_menu)
		function_18f1c0(0);
	function_18e810();
	stand_ins_after_load();
	if (main_globals.unknown72)
		function_12bad0();
	if (main_globals.unknown6f)
		function_12ba30();
	if (main_globals.reset_map)
		function_12ba90();
	if (main_globals.switch_structure_bsp)
		function_12bd40();
	if (main_globals.save_map)
		function_12bb20();
	if (main_globals.quit_game)
		function_12bbd0();
	if (main_globals.field_5 && g_4e6948 && g_4e6948->flag1120)
	{
		function_124380(main_globals.field_6_2);
		main_globals.field_5 = false;
	}
	if (main_globals.unknown76)
		function_12bdf0();
	function_124950();
	function_217c40();
	if (g_55c14d && g_51ea14 && (g_55c150 & 1))
	{
		function_2164c0(0, (s_save_list_2164c0 *)((byte *)g_51ea14 + 0xbef8));
		g_55c150 &= ~1;
	}
	if (g_510819)
		function_121120();
	font_cache_update();
	g_4e28f0 = function_120bf0();
	if (g_55b4f0.done)
		function_2141f0();
	map_load_request_update();
	if (!g_509340)
	{
		real elapsed = 0.0f;
		long ticks = 0;
		real dt = function_12b0e0();
		real seconds = g_509340 ? 0.0f : dt;

		/* the interface's update needs the main menu's interface data
		   (its screens open on the session's changes) */
		if (!leave_out_main_menu)
			function_1479c3(dt);
		function_155f80(false);
		if (g_4d8ba0)
		{
			g_510548 = true;
			g_51054c = GetTickCount();
			network_link_receive(g_510560);
			g_510548 = false;
			g_51054c = GetTickCount();
		}
		function_8df50();
		function_680f0();
		function_59940();
		if (function_68250())
		{
			function_146660(seconds, &elapsed, &ticks);
			function_1870a0(seconds, elapsed);
			game_loop_run_ticks(ticks, &elapsed);
			function_8dfc0();
			game_loop_frame_update(elapsed);
			function_1554b0(seconds);
			function_16f280(seconds);
			function_222a70(seconds);
		}
		else
		{
			function_681e0();
			function_8dfc0();
			rumble_clear_all();
		}
		/* function_223240 (drawing, the vertical blank) left out */
		function_125b40();
	}
}

static unsigned int last_status;

/* one line on the game's state: its options, the pending change, the
   session states */
static void status(const char *label)
{
	s_game_options_view *options = g_4e6948;
	printf("%s%s: options %s state %ld loaded %d name '%.40s'; change pending %d; session owner state %ld\n",
		who, label, options ? "set" : "null", options ? options->state : -1L,
		options ? (int)options->flag1120 : -1, options ? options->name : "",
		(int)g_4ed39d, g_527330.initialized ? g_527330.state : -1L);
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
	return g_4e6948 && g_4e6948->flag1120 && strstr(g_4e6948->name, "mainmenu") != NULL;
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
	check(loaded, "the main menu is loaded within 30 s (function_18f1c0 0x18f1c0, function_18e810 0x18e810)");
	if (loaded)
		frames(3000, NULL);
	return 0;
}

/* ---- the join's stand-ins, as system_link_test.cpp has them (its head
   comment says why; the memory stage runs with a map's stage, which the
   test leaves out with the main menu) ---- */

void __stdcall function_81780(long stage);
void __stdcall function_1a474c(long stage);

static void stand_in_memory_stage(void)
{
	/* with the main menu loaded, its stage has run the table (the memory
	   stage and the interface heap): only the streams are stood in */
	if (leave_out_main_menu)
	{
		function_81780(1);
		/* and the user interface heap, the stage's too (the join test makes
		   it before the system link list; here the sign-in's dialog needs it) */
		function_1a474c(1);
	}
	stand_ins_on = true;
	if (leave_out_main_menu)
		printf("%sjoin stand-in: the memory stage function_81780(1) and the interface heap function_1a474c(1), %ld connections with the game's own clients\n",
			who, g_4d87d0);
	else
		printf("%sjoin: the main menu's stage made %ld connections, with the game's own clients\n",
			who, g_4d87d0);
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
	check(loaded, "the main menu is loaded within 30 s (function_18f1c0 0x18f1c0, function_18e810 0x18e810)");
	return loaded;
}

static void stand_in_streams(void)
{
	for (long i = 0; i < g_4d87d0; i++)
	{
		s_network_stream_header *stream = network_stream_get(i);
		if (stream->unknown0c == (void *)0x528588)
			stream->unknown0c = &g_528000.collection;
	}
}

/* a map's load may run the stage table again (function_18ef00 0x18ef00);
   function_81780 0x81780 then builds the connections and their streams
   anew. Once the stand-ins are on, each frame checks the streams right
   after the load (function_18e810 0x18e810), before the network's update
   uses them */
static void stand_ins_after_load(void)
{
	if (!stand_ins_on)
		return;
	stand_in_streams();
}

/* ---- the game's functions the steps call, as their files declare them ---- */

struct s_player_profile_settings;
void __stdcall player_slot_set_profile(long index, s_player_profile_settings *settings, long profile_index);
void player_profile_initialize(s_player_profile *profile, long type);
bool network_session_interface_get_user_xuid(long index, XUID *xuid);
bool network_session_manager_host_online(void);
bool network_session_manager_get_hosted_session(c_class_58d20 **session);
void function_199b33(bool flag);
long function_199b6a(long start);
void function_199c47(long index);
const char *function_19c970(long campaign_id, long map_id);
long function_19c580();
bool network_session_interface_set_value4d08(long value4d08, long value4d0c, const char *string);
bool __stdcall function_64060(s_game_variant *variant);
bool network_session_interface_start_countdown(long user_index, bool start, long countdown, long mode);
long network_session_interface_get_members_status(long *progress);
long map_location_get(char const *map_name);
extern s_physical_object *g_4e6464;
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

static void tell(const char *directory, const char *name)
{
	char file[1024];
	path(file, directory, name);
	port_link_test_write(file, name, (int)strlen(name));
}

/* the session the session manager keeps first (g_527330.session_a) */
static c_class_58d20 *session(void)
{
	return g_527330.initialized ? (c_class_58d20 *)g_527330.session_a : NULL;
}

/* one line on the session: its state and type (the mode), members and
   their map status, players, the countdown, the map and the kind */
static void session_status(const char *label)
{
	c_class_58d20 *s = session();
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
		printf(" %ld/%ld", s->members[i].unknown88, s->members[i].unknown8c);
	printf("), all %ld at %ld%%, players %ld, countdown %d %ld, map %ld %ld '%.48s', kind %ld; owner state %ld\n",
		members_status, progress, s->player_count, (int)s->flag49a8, s->value49ac, first, second,
		name ? (const char *)name : "", s->value4dac, g_527330.state);
	/* this machine's own map status (function_065340 0x65340 sets it each
	   pass), the map's place in the cache (0x213f10), and the copy's state
	   and queue (g_55b4f0) */
	long own_progress = 0;
	long own = network_session_interface_get_value_90(&own_progress);
	printf("%s%s: own map status %ld at %ld%%, location %ld; copy state %ld done %d result %ld task %ld '%.40s'; requests '%.40s' %ld, '%.40s' %ld\n",
		who, label, own, own_progress, name && name[0] ? map_location_get((const char *)name) : -1L,
		g_55b4f0.state, (int)g_55b4f0.done, g_55b4f0.result, g_55b4f0.task, g_55b4f0.path,
		g_55b4f0.requests[0].map_name, g_55b4f0.requests[0].priority, g_55b4f0.requests[1].map_name,
		g_55b4f0.requests[1].priority);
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
	check(signed_in(), "the session interface has a local user (function_64610 0x64610)");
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
	long unit_mask;		/* bit i: player i has a unit */
	real position[SAMPLED_PLAYERS][3];
};

/* what the host hands the client after its frames in the map (the file
   host-samples in the shared folder) */
struct s_host_samples
{
	long count;
	long walker;		/* the player whose unit the host's stick moved, or NONE */
	long walker_on_ground;	/* how far (hundredths) it walked on the ground */
	s_player_sample samples[MAXIMUM_SAMPLES];
};

static s_host_samples own_samples;
static s_host_samples host_samples;

/* the position of a player's unit (the object's position at 0x64, as the
   object code reads it: unknown_0b7740.cpp); false when the player slot is
   free or has no unit */
static bool player_unit_position(long player_index, real *position)
{
	if (!g_4e8c24 || !g_4e0300)
		return false;
	byte *player = datum_get_absolute_inlined(g_4e8c24, player_index);
	if (!player)
		return false;
	byte *header = datum_get_inlined(g_4e0300, ((s_player_datum *)player)->unit_index);
	byte *object = header ? *(byte **)(header + 8) : NULL;
	if (!object)
		return false;
	memcpy(position, object + 0x64, sizeof(real) * 3);
	return true;
}

/* the game's collision ray (0x1697c0, as bipeds.cpp declares it); its
   result starts with the kind of surface hit and the fraction of the ray,
   then the point (s_biped_collision, bipeds.cpp) */
struct s_collision_result_1697c0;
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);

/* each player's unit when last sampled, to see a new one */
static long sampled_units[SAMPLED_PLAYERS] = {NONE, NONE, NONE, NONE};

/* the ground under a player's new unit: a ray from half a unit above its
   position to 20 below, with the flags of the biped's footstep probe
   (0x84000d, bipeds.cpp) and, the unit left out, of its standing probe
   (0x800001) */
static void ground_under(long player_index, long unit_index, const real *position)
{
	static const long flags[2] = {0x84000d, 0x800001};
	printf("%splayer %ld has a new unit 0x%lx at (%.3f %.3f %.3f) at game time %ld:", who, player_index,
		(unsigned long)unit_index, position[0], position[1], position[2], g_510c54 ? g_510c54->game_time : -1L);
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
		bool hit = function_1697c0(flags[k], &start, &down, unit_index, NONE, (s_collision_result_1697c0 *)&result);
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
	s_player_sample *sample = &own_samples.samples[own_samples.count++];
	memset(sample, 0, sizeof(*sample));
	sample->game_time = g_510c54 ? g_510c54->game_time : NONE;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long unit_index = NONE;
		if (player_unit_position(i, sample->position[i]))
		{
			sample->unit_mask |= 1 << i;
			unit_index = ((s_player_datum *)datum_get_absolute_inlined(g_4e8c24, i))->unit_index;
			if (unit_index != sampled_units[i])
				ground_under(i, unit_index, sample->position[i]);
		}
		sampled_units[i] = unit_index;
	}
}

static real separation(const real *a, const real *b)
{
	real dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
	return (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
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

/* the players the host's stick does not move: each must keep the one unit
   it has and drop less than half a unit in all, which is a unit that
   stands (one that falls through the ground drops until it is removed and
   replaced by a new one); others is how many such players have a unit */
static bool others_stand(const s_host_samples *samples, long walker, long *others)
{
	bool stand = true;
	*others = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long units = 0;
		real fell = fallen(samples, i, &units);
		if (i == walker || !units)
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

/* the game time and the length of a tick (g_510c54), and the simulation
   world (g_4cf77c, unknown_067e10.h): the game's mode
   (g_4e6948, 2/3 a synchronous client/host, 4/5 a distributed
   client/host), the world's state (function_68c00 0x68c00 maps the
   modes to 3, 2, 5, 4) and step (4 when it runs, function_68250 0x68250),
   the next block's number (unknown28, function_684e0 0x684e0), the blocks
   a client has queued from the host (function_6ab90 0x6ab90), the number
   of the last one it queued (unknown1210) and how many it has taken
   (unknown120c, function_6ac30 0x6ac30), and each view's type, state and
   whether it is established */
static void world_status(const char *label)
{
	c_class_6a600 *world = (c_class_6a600 *)g_4cf77c;
	if (!world)
		return;
	printf("%s%s: game time %ld (ticks of %.4f s), mode %d, world state %ld step %ld, next block %ld, queued %ld, last queued %ld, taken %ld, views %ld",
		who, label, g_510c54 ? g_510c54->game_time : -1L, g_510c54 ? g_510c54->rate : 0.0f,
		g_4e6948 ? (int)g_4e6948->mode : -1,
		world->state, world->unknown18, world->unknown28, world->block_count, world->unknown1210,
		world->unknown120c, world->view_count);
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

/* the host's stick: still for the first second, then forward, right, back
   and left, two seconds each, over and over */
static void host_stick(unsigned int milliseconds)
{
	static const short directions[4][2] = {{0, 32767}, {32767, 0}, {0, -32767}, {-32767, 0}};
	static const unsigned char analog[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	short x = 0, y = 0;
	if (milliseconds >= 1000)
	{
		long phase = (long)((milliseconds - 1000) / 2000) % 4;
		x = directions[phase][0];
		y = directions[phase][1];
	}
	port_gamepad_set_state(0, 0, analog, x, y, 0, 0);
}

/* both copies, once the map is loaded: frames for the seconds asked for
   (PORT_TEST_MAP_SECONDS, 10 by default), in which the game time must
   advance; the host walks its player on the ground, and the client must
   see it walk there where the host has it; the other players must stand */
static void in_the_map(const char *directory)
{
	bool hosting = who[1] == 'h';
	long seconds = port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 10);
	if (seconds < 1)
		seconds = 1;
	if (hosting)
		port_gamepad_connect(0);
	own_samples.count = 0;
	own_samples.walker = NONE;
	own_samples.walker_on_ground = 0;
	long before = g_510c54 ? g_510c54->game_time : -1;
	world_status("in the map");
	unsigned int start = port_link_test_milliseconds(), shown = start;
	while (port_link_test_milliseconds() - start < (unsigned int)seconds * 1000)
	{
		if (hosting)
			host_stick(port_link_test_milliseconds() - start);
		frame();
		sample_players();
		pace();
		if (port_link_test_milliseconds() - shown >= 5000)
		{
			shown = port_link_test_milliseconds();
			world_status("in the map");
		}
	}
	if (hosting)
		host_stick(0);
	world_status("in the map, at the end");
	long after = g_510c54 ? g_510c54->game_time : -1;
	printf("%sin the map: game time %ld ticks, then %ld after %ld s of frames\n", who, before, after, seconds);
	check(after > before, "the game runs in the map (the game time advances, g_510c54)");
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
		/* the player the host's stick moves: the one that went farthest
		   across, on the ground or in the air */
		real most = 1.0f;
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
		{
			real d = walked(&own_samples, i, false);
			if (d > most)
			{
				most = d;
				own_samples.walker = i;
			}
		}
		if (own_samples.walker == NONE)
			printf("%sstop: no player moves with the host's stick (none went more than 1 across)\n", who);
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
			long others = 0;
			bool stand = others_stand(&own_samples, own_samples.walker, &others);
			if (!others)
				printf("%sno other player has a unit, so none is checked for standing\n", who);
			else if (!stand)
				printf("%sstop: a player the stick does not move does not stand on the ground (it drops half a unit or more, or its unit is replaced)\n", who);
			check(stand, "the players the host's stick does not move stand on the ground (each keeps its one unit and drops less than 0.5)");
		}
		char file[1024];
		path(file, directory, "host-samples");
		int size = (int)(sizeof(own_samples) - sizeof(own_samples.samples) +
			own_samples.count * sizeof(own_samples.samples[0]));
		check(port_link_test_write(file, &own_samples, size) == 0, "the host's samples are written for the client");
		return;
	}
	/* the client: the host's samples, written once its frames in the map
	   are done (30 s at most) */
	unsigned int wait = port_link_test_milliseconds();
	while (!file_there(directory, "host-samples") && port_link_test_milliseconds() - wait < 30000)
		frames(200, NULL);
	char file[1024];
	path(file, directory, "host-samples");
	int size = port_link_test_read(file, &host_samples, sizeof(host_samples));
	bool have = size >= (int)(sizeof(host_samples) - sizeof(host_samples.samples)) &&
		host_samples.count >= 0 && host_samples.count <= MAXIMUM_SAMPLES &&
		size >= (int)(sizeof(host_samples) - sizeof(host_samples.samples) +
			host_samples.count * sizeof(host_samples.samples[0]));
	check(have, "the host's samples arrive (host-samples)");
	if (!have)
		return;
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
	long others = 0;
	bool stand = others_stand(&own_samples, walker, &others);
	if (!others)
		printf("%sno other player has a unit here, so none is checked for standing\n", who);
	else if (!stand)
		printf("%sstop: a player the host's stick does not move does not stand on the client's ground (it drops half a unit or more, or its unit is replaced)\n", who);
	check(stand, "the players the host's stick does not move stand on the client's ground too (each keeps its one unit and drops less than 0.5)");
}

/* both copies: from the start of the countdown to the map, as far as the
   game goes */
static void to_the_map(const char *directory, unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds(), shown = 0;
	long last_state = -1, last_owner = -1;
	while (port_link_test_milliseconds() - start < limit)
	{
		frame();
		stand_in_streams();
		pace();
		c_class_58d20 *s = session();
		if (s && (s->state != last_state || g_527330.state != last_owner ||
			port_link_test_milliseconds() - shown >= 5000))
		{
			if (s->state != last_state || g_527330.state != last_owner)
				step("the session's state changes");
			last_state = s->state;
			last_owner = g_527330.state;
			shown = port_link_test_milliseconds();
			session_status("session");
			status("game");
		}
		if (g_4e6948 && g_4e6948->flag1120 && !strstr(g_4e6948->name, "mainmenu"))
		{
			step("the map is loaded");
			tell(directory, who[1] == 'h' ? "host-loaded" : "client-loaded");
			in_the_map(directory);
			break;
		}
	}
	session_status("at the end");
	status("at the end");
	c_class_58d20 *s = session();
	bool ready = s != NULL && s->member_count > 0;
	for (long i = 0; s && i < s->member_count && i < 16; i++)
		ready = ready && s->members[i].unknown88 > 2;
	long own_progress = 0;
	long own = network_session_interface_get_value_90(&own_progress);
	check(own > 2, "this machine has the map (function_065340 0x65340: 3 copied or open, 4 loaded)");
	check(ready, "every member reports the map (status 3 or 4), as the host's pre-game state needs (0x6e410)");
	if (!ready)
		printf("%sstop: the members do not have the map (own status %ld); the copy (function_2141f0 0x2141f0) is in state %ld with %s buffer, and the texture cache it borrows from has %ld pages (they come with a map's load, 0x12c1e0), so the countdown restarts at 1 (0x6e410)\n",
			who, own, g_55b4f0.state, g_55b4f0.buffer ? "a" : "no", g_4e6464 ? g_4e6464->page_count : -1L);
	check(g_527330.state == 3, "the session states reach the game (the in-game state, 3)");
	check(g_4e6948 && g_4e6948->flag1120 && !strstr(g_4e6948->name, "mainmenu"), "the map is loaded");
	fflush(NULL);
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
	c_class_58d20 *hosted = NULL;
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
	while (hosted->member_count < 2 && port_link_test_milliseconds() - start < 60000)
	{
		frame();
		stand_in_streams();
		pace();
	}
	check(hosted->member_count == 2, "the client joins: two members");
	session_status("joined");
	if (hosted->member_count < 2)
		return 1;
	frames(500, NULL);
	/* the map, as the lobby's map choice does (function_19a6f2 0x19a6f2):
	   its path from the level tables (function_19c970 0x19c970) */
	step("host: the map (function_19c970 0x19c970, network_session_interface_set_value4d08 0x63f60)");
	/* the level tables are filled from the main menu's map: without it
	   function_19c5f0 0x19c5f0 reads a null table, so the test is given
	   the map's name unless asked to look it up */
	const char *map_path = map_from_tables ? function_19c970(NONE, map_id) : given_map_path;
	printf("%sthe map: id %ld, path '%s' (%s)\n", who, map_id, map_path ? map_path : "(none)",
		map_from_tables ? "from the level tables" : "given by the test");
	/* with the main menu loaded, the level tables are filled: their
	   first multiplayer map id (function_19c580 0x19c580) and whether the
	   lobby's lookup names a path for it */
	if (!map_from_tables && !leave_out_main_menu)
	{
		long first = function_19c580();
		const char *listed = first != NONE ? function_19c970(NONE, first) : NULL;
		printf("%sthe level tables: first multiplayer map id %ld, %s path\n", who, first, listed ? "with a" : "no");
		check(listed != NULL, "the level tables are filled (function_19c580 0x19c580, function_19c970 0x19c970)");
	}
	if (!map_path)
		return 1;
	check(network_session_interface_set_value4d08(NONE, map_id, map_path), "the session takes the map");
	/* the variant, as the lobby's variant choice does (0x19987f: a default
	   variant of type 0, function_19d220 0x19d220, then function_64060) */
	step("host: the game variant (function_19d220 0x19d220, function_64060 0x64060)");
	static s_game_variant variant;
	function_19d220(&variant, 0);
	check(function_64060(&variant), "the session takes the variant");
	frames(1000, NULL);
	session_status("map and variant set");
	step("host: the countdown (network_session_interface_start_countdown 0x64900, 5 s)");
	check(network_session_interface_start_countdown(0, true, 5, 0), "the countdown starts");
	to_the_map(directory, 30000);
	/* the client's session ends with the host's: frames until it is done */
	unsigned int wait = port_link_test_milliseconds();
	while (!file_there(directory, "client-done") && port_link_test_milliseconds() - wait < 30000)
		frames(200, NULL);
	return 0;
}

static int client(const char *directory)
{
	who = "(client) ";
	leave_out_main_menu = direct_way_in;
	start_up();
	if (!main_menu_first())
	{
		tell(directory, "client-done");
		return 1;
	}
	stand_in_memory_stage();
	frames(300, NULL);
	sign_in();
	unsigned int start = port_link_test_milliseconds();
	while (!file_there(directory, "hosting") && port_link_test_milliseconds() - start < 60000)
		frames(100, NULL);
	check(file_there(directory, "hosting"), "the host hosts within 60 s");
	function_199b33(false);
	long index = NONE;
	start = port_link_test_milliseconds();
	while (index == NONE && port_link_test_milliseconds() - start < 10000)
	{
		frame();
		pace();
		index = function_199b6a(NONE);
	}
	check(index != NONE, "the host's session is on the system link list within 10 s");
	if (index == NONE)
		return 1;
	step("client: joins (function_199c47 0x199c47)");
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_527330.state_joining;
	function_199c47(index);
	stand_in_streams();
	start = port_link_test_milliseconds();
	while (joining->unknown104 == 0 && port_link_test_milliseconds() - start < 10000)
	{
		frame();
		stand_in_streams();
		pace();
	}
	printf("%sthe join ended with %ld\n", who, joining->unknown104);
	check(joining->unknown104 == 2, "the join succeeds (2)");
	session_status("joined");
	tell(directory, "joined");
	to_the_map(directory, 30000);
	tell(directory, "client-done");
	return 0;
}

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
	printf("%s%d of %d checks pass\n", who, checks - failures, checks);
	fflush(NULL);
	port_link_test_exit(failures != 0);
	return failures != 0;
}

#endif
