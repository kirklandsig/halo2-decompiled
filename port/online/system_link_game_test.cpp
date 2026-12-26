/* port: a system link game through the game's own code, from the lobby to
   its end and back. Each copy is a whole-game
   image from port/link.py with the native networking (--online-native),
   with the game's maps on its d: drive (HALO2_PORT_DRIVE_D, the user's own
   copy; system_link_game_test.py passes it through and never writes it).
   What is here is the way to the map and back; what happens on it is in the
   headers this file includes, one for each subject.

   The start-up is the game's own, whole: program_run 0x12190 as far as
   its main loop (render_device_show_blank_frame 0x12420, the graphics device
   and the video settings; physical_memory_reserve_game_range 0x12b400, the
   physical memory; program_initialize 0x12000, the utility drive, the async
   worker, the preferences, the fonts, the game state, the rasterizer, sound),
   then main_loop_run_until_exit 0x12b690 as far as its loop
   (main_frame_timing_reset 0x12b070, the frame clock; game_start_subsystems
   0x137c20, all 68 subsystems).

   A frame is one pass of the main loop, main_loop_run_frame 0x12b450, in its
   order, without its last but one call, render_draw_and_present_frame 0x223240,
   which draws the frame and waits for the vertical blank. The test waits for
   that blank itself, by the game's own wait (main_time_wait_for_vblank
   0x12b2e0, on the count the port's graphics device advances 60 times a
   second), after sleeping until it is nearly due: the game asks for a frame
   every second blank, and main_time_advance_frame 0x12b0e0 gives each frame
   that long, so the game runs at its own speed (30 ticks a second; a test that
   slept 16 ms a frame would run the game twice as fast).

   Every copy goes the game's own way in: the first pass asks for the main
   menu (main_menu_request 0x18f1c0) and main_perform_pending_map_change
   0x18e810 loads it, with its loading screen. "menu" stops there. "host" and
   "client" go on by the steps the game's own screens would take, by the
   game's own functions:
   1. the main menu's memory stage makes the message streams. Each one the game
      hands out names the message types g_network_runtime_objects.collection by
      its address (network_message_stream_allocate 0x82150): every frame from
      here on looks at them, and each game's frames in the map end with one
      check. The connections keep the game's own clients
      (c_link_connection_own_client, with the eight slots of retail's table at
      0x450d40);
   2. controller 0 signs in with a new profile, as the profile screens do
      (player_profile_initialize 0x1a07b0, player_slot_set_profile
      0x18fb34), so the session interface has a local user
      (network_session_interface_allocate_user 0x64610);
   3. the host hosts a system link session (network_session_manager_host_system_link
      0x591f0); the client finds it on the system link list and joins it as
      the network squad browser does (session_search_menu_open 0x199b33,
      session_search_menu_next 0x199b6a, session_search_menu_join 0x199c47);
   4. the host sets the session's map (network_session_interface_set_map_selection
      0x63f60; the lobby takes the path from the level tables,
      level_get_scenario_path 0x19c970, which only the main menu's map fills;
      the test is given the map's name unless asked to look it up, since the
      game makes a map's file d:\maps\NAME.map from a path's last part,
      s_map_name 0x214db0, and checks that the tables are filled) and a default
      game variant of type 0 (game_variant_initialize_defaults 0x19d220,
      network_session_interface_set_variant 0x64060), as the lobby's choices do;
   5. the host starts the countdown (network_session_interface_start_countdown
      0x64900); the session states then need every member to have the map
      (network_session_interface_update_map_status 0x65340 reports it, the
      pre-game state 0x6e410 waits for it) before they take both copies through
      the start of the game (start-game 0x6e500, in-game 0x6eb90, which launches
      the game, network_session_start_game 0x6ec80) and the main loop loads the
      map (main_perform_pending_map_change); then frames in the map
      (PORT_TEST_MAP_SECONDS, 10 s by default), in which the game time must
      advance. Each copy samples every player's unit position each frame. Every
      copy walks its own player (the first of its local players,
      g_local_player_assignments) with port/runtime's scripted gamepad (slot 0):
      the host's walk reaches the clients as game state, and a client's stick
      reaches the host only through the game's own networking. The host checks
      that its player walks on the ground and that every other player walks
      there too, and writes its samples ("host-samples"); each client checks
      that it has the players where the host has them, that it sees the host's
      player walk on the ground as far as the host has it walk, that its own
      player walks on its ground, and that the host has that walk too. With
      PORT_TEST_ACTIONS 1 every gamepad also presses its buttons and triggers in
      a cycle after ten seconds (jump, fire, grenade, melee, reload, weapon
      switch, crouch), and the game must make objects while they act; with 2
      every player walks one way without end (off an edge, on most maps: death
      and respawn);
   6. the host ends the game for everyone as the pause menu's choice does
      (session_party_request_game_end 0x19a1bd; PORT_TEST_END_GAME, 1 by
      default): the game's own finish countdown (game_finish 0x1388e0, 210
      ticks), then the session's post-game state on every copy (owner state 4,
      session type 5), the main menu's map loaded again, and the members kept;
   7. the host takes the session back to the lobby as the post-game
      screens do (session_party_return_to_lobby 0x19a942; PORT_TEST_SECOND_GAME,
      1 by default): owner state 1 and session type 1 on every copy; then steps
      4 to 6 once more, a second game with the same members.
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
   (late_comer_arrives). With PORT_TEST_VANISH 1
   the last client's program just ends after its frames in the map, and
   with 2 the host's: the others' game must go on without it, and one of
   the clients become the host, before the game is ended (vanish).
   With PORT_TEST_KILL_EDGE 1 and the fire the host moves the
   fire's first vehicle to a kill volume's edge before the first cycle,
   and must refuse places in the volume (kill_edge_move).

   Settings (system_link_game_test.py sets them from its options):
   PORT_TEST_MAP_SECONDS, PORT_TEST_VARIANT (the default variant's type,
   0 to 6), PORT_TEST_TIME_LIMIT (network_away_test.py's, for a long run),
   PORT_TEST_ACTIONS, PORT_TEST_END_GAME,
   PORT_TEST_SECOND_GAME, PORT_TEST_VOICE, PORT_TEST_RADIO, PORT_TEST_MUTE,
   PORT_TEST_SPEAK, PORT_TEST_SPEAKERS, PORT_TEST_LATE, PORT_TEST_VANISH,
   PORT_TEST_KILL_EDGE, PORT_TEST_KEEP_SAMPLES (poor_network_test.py's: a
   client leaves its samples in DIR too, as "NAME-samples"),
   PORT_TEST_MEMBERS (how many machines the session has, 2 to 4) and
   PORT_TEST_CLIENT (which client a copy is, 1 to 3: its name is "client",
   "client2" or "client3").

   Usage (system_link_game_test.py runs it): system_link_game_test menu DIR,
   system_link_game_test host DIR MAP_ID PATH|tables, or system_link_game_test
   client DIR. The host names the map by its id and its name or path ("tables"
   looks the path up as the lobby does). The copies share DIR: the host writes
   "hosting" there once it hosts, "ending" when it ends a game, and its
   samples; a client writes "joined" once it has joined and "NAME-done" at its
   end; and each writes "host-loaded" or "NAME-loaded" when its map loads (the
   second game's files end in "-2"); with the voice, a client writes
   "NAME-voice-ready" once its game has every member's player, and the host
   "voice-lobby" when every copy is to talk; a machine that goes writes
   "vanished"; and for a client that comes late the others write
   "NAME-late-ready", the host "late-now" and its samples "late-samples", and
   the client itself "late-in-map" and "late-walked". */

#ifdef PORT_ONLINE_NATIVE

#include "system_link_game_test_run.h"
#include "system_link_game_test_walk.h"
#include "system_link_game_test_actions.h"
#include "system_link_game_test_places.h"
#include "system_link_game_test_seats.h"
#include "system_link_game_test_fire.h"
#include "system_link_game_test_seat_entry.h"
#include "system_link_game_test_fire_places.h"
#include "system_link_game_test_kill_volumes.h"
#include "system_link_game_test_fire_pad.h"
#include "system_link_game_test_voice.h"
#include "system_link_game_test_mute.h"
#include "system_link_game_test_voice_map.h"
#include "system_link_game_test_map.h"
#include "system_link_game_test_end.h"

static void menu(void)
{
	who = "(menu) ";
	start_up();
	status("after start-up");
	if (main_menu_first())
		frames(3000, NULL);
}

/* the player goes to the second team as a left or right on the lobby's
   screen has it (set_team_choice_open 0x250cda): the slot's team at +0x1fc, and
   player_slot_send_session_record 0x18fe9e tells the session. That screen does
   it only once the session has teams (bit 0 of its data's +0x48) */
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

/* both copies: from the start of the countdown to the map, as far as the
   game goes */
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
		if (map_is_loaded())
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
		g_session_lifecycle_state.state == 3 && map_is_loaded();
	c_network_game_session *s = session();
	bool ready = s != NULL && s->member_count > 0;
	for (long i = 0; s && i < s->member_count && i < 16; i++)
		ready = ready && s->members[i].properties.map_load_status > 2;
	long own_progress = 0;
	long own = network_session_interface_get_map_load_status(&own_progress);
	check(own > 2, "this machine has the map (network_session_interface_update_map_status 0x65340: 3 copied or open, 4 loaded)");
	check(ready, "every member reports the map (status 3 or 4), as the host's pre-game state needs (0x6e410)");
	if (!ready)
		printf("%sstop: the members do not have the map (own status %ld); the copy (cache_copy_advance 0x2141f0) is in state %ld with %s buffer, and the texture cache it borrows from has %ld pages (they come with a map's load, 0x12c1e0), so the countdown restarts at 1 (0x6e410)\n",
			who, own, g_cache_copy_globals.state, g_cache_copy_globals.buffer ? "a" : "no", g_texture_cache_physical_memory ? g_texture_cache_physical_memory->page_count : -1L);
	check(g_session_lifecycle_state.state == 3, "the session states reach the game (the in-game state, 3)");
	check(map_is_loaded(), "the map is loaded");
	fflush(NULL);
	if (ending && late_asked && game_number == 1)
		late_comer_arrives(directory);
	if (ending && without_the_vanished(directory))
		end_of_game(directory);
}

static bool map_from_tables;
static const char *given_map_path = NULL;

/* the host hosts, and every client joins it */
static bool host_a_session(const char *directory)
{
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
		return false;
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
	return hosted->member_count >= members_expected;
}

/* the voice in the lobby, once the game sends it to everybody */
static void talk_in_the_lobby(const char *directory)
{
	/* a second for every member's headset to reach the others with its
	   player's properties. Then the host's game sends voice to the
	   members its own member's record counts as connected (the mask
	   voice_get_connected_members reads, the routing's eligible
	   members in voice_routing_build_route 0x565c0), which the session fills in
	   about 1.8 s after the last join; what is said before goes to
	   nobody, so the talk waits for it */
	frames(1000, NULL);
	long everyone = (1 << members_expected) - 1;
	unsigned int waited = port_link_test_milliseconds();
	while ((voice_get_connected_members() & everyone) != everyone && port_link_test_milliseconds() - waited < 10000)
	{
		frame();
		pace();
	}
	printf("%svoice: the host's game counts members %04lx as connected, %u ms after its second of frames\n", who,
		(unsigned long)voice_get_connected_members(), port_link_test_milliseconds() - waited);
	check((voice_get_connected_members() & everyone) == everyone,
		"voice: the host's game counts every member as connected (the members its voice goes to)");
	voice_in_the_lobby(directory);
	voice_mail_on_the_host();
	voice_muting_in_the_lobby(directory);
	speak_in_the_lobby(directory);
}

/* the session takes the map; false when there is none */
static bool take_the_map(long map_id)
{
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
	   first multiplayer map id (level_first_multiplayer_map 0x19c580) and
	   whether the lobby's lookup names a path for it */
	if (!map_from_tables)
	{
		long first = level_first_multiplayer_map();
		const char *listed = first != NONE ? level_get_scenario_path(NONE, first) : NULL;
		printf("%sthe level tables: first multiplayer map id %ld, %s path\n", who, first, listed ? "with a" : "no");
		check(listed != NULL, "the level tables are filled (level_first_multiplayer_map 0x19c580, level_get_scenario_path 0x19c970)");
	}
	if (!map_path)
		return false;
	check(network_session_interface_set_map_selection(NONE, map_id, map_path), "the session takes the map");
	return true;
}

static void take_the_variant(void)
{
	/* the variant, as the lobby's variant choice does (0x19987f: a default
	   variant of type 0, game_variant_initialize_defaults 0x19d220, then
	   network_session_interface_set_variant) */
	step("host: the game variant (game_variant_initialize_defaults 0x19d220, network_session_interface_set_variant 0x64060)");
	static s_game_variant variant;
	long variant_type = port_link_test_setting_number("PORT_TEST_VARIANT", 0);
	printf("%sthe variant: a default one of type %ld\n", who, variant_type);
	game_variant_initialize_defaults(&variant, variant_type);
	/* a run longer than the default game's 8 minutes: its time limit in
	   seconds, 0 for none (PORT_TEST_TIME_LIMIT) */
	variant.round_time_limit = port_link_test_setting_number("PORT_TEST_TIME_LIMIT", variant.round_time_limit);
	check(network_session_interface_set_variant(&variant), "the session takes the variant");
}

/* a client's session ends with the host's: frames until every client is done */
static void wait_for_the_clients(const char *directory)
{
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
}

static void host(const char *directory, long map_id)
{
	who = "(host) ";
	start_up();
	if (!main_menu_first())
		return;
	frames(300, NULL);
	sign_in();
	frames(300, NULL);
	if (!host_a_session(directory))
		return;
	frames(500, NULL);
	if (voice_asked || speak_milliseconds)
		talk_in_the_lobby(directory);
	if (!take_the_map(map_id))
		return;
	take_the_variant();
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
	wait_for_the_clients(directory);
}

static void client(const char *directory)
{
	sprintf(who_buffer, "(%.16s) ", client_name);
	who = who_buffer;
	start_up();
	if (!main_menu_first())
	{
		tell(directory, client_file("done"));
		return;
	}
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
		return;
	step("client: joins (session_search_menu_join 0x199c47)");
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_session_lifecycle_state.state_joining;
	session_search_menu_join(index);
	start = port_link_test_milliseconds();
	while (joining->join_result == 0 && port_link_test_milliseconds() - start < 10000)
	{
		frame();
		pace();
	}
	session_search_menu_close();           /* as the list's screen does when the player leaves it for the lobby */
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
}

extern "C" int __cdecl system_link_game_test_main(int argc, char **argv) __asm__("main");

extern "C" int __cdecl system_link_game_test_main(int argc, char **argv)
{
	const char *usage = "usage: system_link_game_test host DIR MAP_ID NAME|tables, client DIR, or menu DIR\n";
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
		menu();
	else if (strcmp(argv[1], "host") == 0 && argc > 4)
	{
		map_from_tables = strcmp(argv[4], "tables") == 0;
		given_map_path = argv[4];
		host(argv[2], atoi(argv[3]));
	}
	else if (strcmp(argv[1], "client") == 0)
		client(argv[2]);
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
