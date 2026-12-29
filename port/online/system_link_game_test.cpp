/* port: a system link game through the game's own code, from the lobby through
   the map to its end and back. The program is the whole game with this test in
   the place of its start-up. It runs as a host and one to three clients, and
   once more as a copy that loads the main menu alone, with
   the user's own maps. Each copy checks what it sees. The host and clients
   also share files to check what the others see.

   Start at system_link_game_test_main. It reads the settings and calls menu,
   host or client. Those functions guide a copy through the menu or through
   a game and back. The headers cover startup and frames (_run.h), what the
   players do in the map (one header per subject), the checks after play
   (_map.h) and the end of the game (_end.h).

   The way goes by the functions that the game's own screens call:
   1. the whole start-up, and frames until the main menu's map is loaded. The copy
      that is a "menu" goes no farther;
   2. controller 0 signs in with a new profile: the session needs a local user;
   3. the host hosts a session, and each client finds it on the system link list
      and joins it. When it is asked for, everybody talks in the lobby;
   4. the host chooses the map and the kind of game and starts the countdown;
   5. once every member has the map the game starts, and every copy loads it;
   6. the frames in the map, and the checks of them;
   7. the host ends the game, and the main menu's map is loaded again;
   8. the host takes everybody back to the lobby and starts another countdown.
      The second game uses the same map and variant and repeats steps 5 to 7
      with the remaining members.
   A copy says how its session stands as it goes. It reports failed checks with
   "FAIL:" and gives more detail about some failures in a line with "stop:".

   Usage: system_link_game_test menu DIR
          system_link_game_test host DIR MAP_ID NAME|tables
          system_link_game_test client DIR
   NAME is the map's; "tables" looks MAP_ID up in the game's level tables, as the
   lobby does. DIR is the folder the copies share.
   Each copy needs native networking (port/link.py --online-native) and the
   user's maps on drive D. HALO2_PORT_DRIVE_D can name the folder that contains
   the maps folder or a disc image. It defaults to the d folder under the port root.

   Settings (0, or what is said, when they are not given):
   PORT_TEST_MEMBERS       how many machines the session has, 2 to 4 (2)
   PORT_TEST_CLIENT        which client a copy is, 1 to 3 (1): its name is
                           "client", "client2" or "client3"
   PORT_TEST_MAP_SECONDS   how long the frames in the map last (10)
   PORT_TEST_VARIANT       the kind of game, 0 to 6
   PORT_TEST_TIME_LIMIT    the game's time limit in seconds, 0 for none (the
                           kind's own)
   PORT_TEST_ACTIONS       what the gamepads do after the first ten seconds of walking
                           0 keeps the players walking unless the voice test or
                           scheduled talk holds them in place
                           1 uses the eight pressure-sensitive buttons in turn
                           (pad_actions), 2 moves in one direction without end,
                           3 runs the varied cycle (_actions.h), 4 tests vehicle
                           fire (_fire.h)
   PORT_TEST_KILL_EDGE     with the vehicle fire: the host tries to move a vehicle
                           to the edge of a place that kills (_kill_volumes.h)
   PORT_TEST_END_GAME      0 skips step 7 and what follows. It also skips the
                           host's invitation to the late client and the test
                           of a machine leaving without warning (1).
                           Keep this on with PORT_TEST_LATE or the late client
                           waits for an invitation that never comes.
   PORT_TEST_SECOND_GAME   0 leaves out step 8 (1)
   PORT_TEST_VOICE         everybody talks in the lobby with the scripted headset.
                           In the map, eight-second turns start after ten seconds
                           of game time. Speech starts one second into each turn
                           (_voice.h, _voice_map.h)
   PORT_TEST_RADIO         with PORT_TEST_VOICE: the talker holds the white button
                           in the third round of turns and every other round after
                           that, regardless of distance
   PORT_TEST_MUTE          with PORT_TEST_VOICE: the first client mutes the host
                           (_mute.h)
   PORT_TEST_SPEAK         the host speaks a sound file for this many milliseconds
                           with the sound headset (_voice.h, _voice_map.h).
                           PORT_TEST_VOICE turns this setting off.
   PORT_TEST_SPEAKERS      with PORT_TEST_SPEAK: a client checks that it has no
                           headset and plays the talk on its speakers. Configure
                           the headset separately.
   PORT_TEST_LATE          the last client joins when the game is on (_end.h)
   PORT_TEST_VANISH        after the frames in the map a machine goes without a
                           word: 1 the last client, 2 the host (_end.h)
   PORT_TEST_KEEP_SAMPLES  a client leaves its samples in DIR too

   The copies share these files in DIR. CLIENT stands for "client",
   "client2" or "client3". Files for the second game end in "-2".
   hosting                 the host has a session
   CLIENT-voice-ready      a client finishes its checks for players and connections
   voice-lobby             the host tells everyone to talk
   mute-from               the host says when the mute test in the lobby begins
   host-loaded, CLIENT-loaded   a copy has the map loaded
   host-samples, CLIENT-samples   a copy's player positions in the first 8192 frames at most
   host-fire               what the host sees of the vehicle fire
   vanished                a machine leaves without warning
   CLIENT-late-ready       a client is ready for the late client
   late-now                the host invites the late client
   late-in-map, late-walked   how far the late client gets
   late-samples            the host's samples of that walk
   CLIENT-done             a client finishes */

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
#include "player_slots.h"

/* the copy that goes as far as the main menu */
static void menu(void)
{
	who = "(menu) ";
	start_up();
	status("after start-up");
	if (main_menu_first())
		frames(3000, NULL);
}

/* Puts this copy's player on the second team, once, as the lobby's screen does
   (set_team_choice_open 0x250cda). Does nothing until the session has teams, and
   nothing at all unless this is the last client of a game with the radio and two
   or more clients (radio_alone). play_one_game calls it in each frame
   while waiting for the map. */
static void radio_other_team(void)
{
	static bool done;
	const s_game_variant *variant = (const s_game_variant *)network_session_interface_get_game_variant();
	if (done || !radio_alone() || !variant || !variant->teams_enabled)
		return;
	done = true;
	((s_player_slot_view *)g_player_slots)->team = 1;
	player_slot_send_session_record(0);
	step("radio: this copy's player takes the second team (player_slot_send_session_record 0x18fe9e)");
}

/* Plays one game on the host or on a client. Waits for the map, runs the frames
   in it (in_the_map), checks how far the session came, and then lets the late
   client in, a machine vanish and the game end, as the settings ask.
   limit: how many milliseconds to wait for the map, including any time a client
   waits for the host to start the countdown */
static void play_one_game(const char *directory, unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds(), shown = 0;
	long last_session_state = -1, last_lifecycle_state = -1;

	/* frames until the map is loaded, with a line whenever something changes and
	   every 5 s */
	while (port_link_test_milliseconds() - start < limit)
	{
		frame();
		pace();
		radio_other_team();
		c_network_game_session *s = session();
		bool changed = s && (s->state != last_session_state || g_session_lifecycle_state.state != last_lifecycle_state);
		if (s && (changed || port_link_test_milliseconds() - shown >= 5000))
		{
			if (changed)
				step("the session's state changes");
			last_session_state = s->state;
			last_lifecycle_state = g_session_lifecycle_state.state;
			shown = port_link_test_milliseconds();
			session_status("session");
			status("game");
		}
		if (map_is_loaded())
		{
			step("the map is loaded");
			tell(directory, numbered(this_is_the_host() ? "host-loaded" : client_file("loaded")));
			in_the_map(directory);
			break;
		}
	}

	/* how far the game went */
	session_status("at the end");
	status("at the end");
	bool ending = port_link_test_setting_number("PORT_TEST_END_GAME", 1) != 0 &&
		g_session_lifecycle_state.state == _session_manager_state_in_game && map_is_loaded();
	c_network_game_session *s = session();
	bool ready = s != NULL && s->member_count > 0;
	for (long i = 0; s && i < s->member_count && i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		ready = ready && s->members[i].properties.map_load_status >= _map_load_status_ready;
	long own_progress = 0;
	long own = network_session_interface_get_map_load_status(&own_progress);
	check(own >= _map_load_status_ready, "this machine has the map (network_session_interface_update_map_status 0x65340: 3 copied or open, 4 loaded)");
	check(ready, "every member reports the map (status 3 or 4), as the host's pre-game state needs (0x6e410)");
	if (!ready)
		printf("%sstop: the members do not have the map (own status %ld); the copy (cache_copy_advance 0x2141f0) is in state %ld with %s buffer, and the texture cache it borrows from has %ld pages (they come with a map's load, 0x12c1e0), so the countdown restarts at 1 (0x6e410)\n",
			who, own, g_cache_copy_globals.state, g_cache_copy_globals.buffer ? "a" : "no", g_texture_cache_physical_memory ? g_texture_cache_physical_memory->page_count : -1L);
	check(g_session_lifecycle_state.state == _session_manager_state_in_game, "the session states reach the game (the in-game state, 3)");
	check(map_is_loaded(), "the map is loaded");
	fflush(NULL);

	/* who comes late, who goes without a word, and the end */
	if (ending && late_asked && game_number == 1)
		late_comer_arrives(directory);
	if (ending && without_the_vanished(directory))
		end_of_game();
}

/* the map: "tables" was asked for, or the name that was given */
static bool map_from_tables;
static const char *given_map_path = NULL;

/* Hosts a session and waits up to 60 seconds for the initial clients to join.
   Returns true if the session has at least the expected number of members.
   The check requires exactly that many. A late client does not count yet. */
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

/* The host's part of the talk in the lobby. Waits ten seconds at most until its
   game counts every member as connected. Then it runs the voice test, the voice
   mail, the mute test and the spoken file. Each of these returns at once when
   its setting is off.
   The host checks connections before voice_wait_in_the_lobby starts its
   own deadlines for players, connections and the clients' ready files. */
static void talk_in_the_lobby(const char *directory)
{
	/* a second for the others to hear of every member's headset. Then the talk
	   waits until the host's game counts every member as connected, some 1.8 s
	   after the last join: it sends no voice to one that it does not count */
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

/* the host gives the session its map, as the lobby's map choice does
   (session_lobby_set_map 0x19a6f2); true when there is a path, even if the session refuses it. The lobby takes the
   map's path from the level tables, which the main menu's map fills. The test is
   mostly given the map's name instead: the game makes its file's name of a path's
   last part alone (d:\maps\NAME.map) */
static bool take_the_map(long map_id)
{
	step("host: the map (level_get_scenario_path 0x19c970, network_session_interface_set_map_selection 0x63f60)");
	/* With the tables, 0 stands for the lowest multiplayer map ID other than NONE. */
	if (map_from_tables && map_id == 0)
		map_id = level_first_multiplayer_map();
	const char *map_path = map_from_tables ? level_get_scenario_path(NONE, map_id) : given_map_path;
	printf("%sthe map: id %ld, path '%s' (%s)\n", who, map_id, map_path ? map_path : "(none)",
		map_from_tables ? "from the level tables" : "given by the test");
	/* the tables are looked at all the same: they must name a first map */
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

/* the host gives the session its kind of game, as the lobby's choice does
   (session_lobby_set_variant 0x19a728): the kind's default variant */
static void take_the_variant(void)
{
	step("host: the game variant (game_variant_initialize_defaults 0x19d220, network_session_interface_set_variant 0x64060)");
	static s_game_variant variant;
	long variant_type = port_link_test_setting_number("PORT_TEST_VARIANT", 0);
	printf("%sthe variant: a default one of type %ld\n", who, variant_type);
	game_variant_initialize_defaults(&variant, variant_type);
	/* the default game ends after 8 minutes: a longer run needs another limit */
	variant.round_time_limit = port_link_test_setting_number("PORT_TEST_TIME_LIMIT", variant.round_time_limit);
	check(network_session_interface_set_variant(&variant), "the session takes the variant");
}

/* Requests a five-second countdown on the host and runs play_one_game, which ends
   the game if requested and possible. The map has 30 seconds to load. announcement is the step that is
   printed, and expected says what the check of the countdown's start wants. */
static void start_host_countdown(const char *directory, const char *announcement, const char *expected)
{
	step(announcement);
	check(network_session_interface_request_countdown_change(0, true, 5, _countdown_delay_none), expected);
	play_one_game(directory, 30000);
}

/* Signs in the host, gathers the clients in the lobby, selects the map
   and variant, and starts one or two games. The host waits for the clients
   to finish because ending its session would end theirs too. */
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
	start_host_countdown(directory, "host: the countdown (network_session_interface_request_countdown_change 0x64900, 5 s)",
		"the countdown starts");
	if (return_for_second_game())
	{
		/* a second game on the same map, by the same variant */
		frames(2000, NULL);
		session_status("before the second game");
		start_host_countdown(directory, "host: the countdown again (network_session_interface_request_countdown_change 0x64900, 5 s)",
			"the countdown starts again");
	}
	/* a client's session would end with the host's */
	wait_for_the_clients(directory, "done", 60000);
}

/* Waits for the host's session and, for a late client, the invitation.
   A timeout records a failed check but still allows a search. */
static void wait_to_join(const char *directory)
{
	unsigned int start = port_link_test_milliseconds();
	while (!file_there(directory, "hosting") && port_link_test_milliseconds() - start < 60000)
		frames(100, NULL);
	check(file_there(directory, "hosting"), "the host hosts within 60 s");
	if (joins_late)
	{
		/* the others first have all their frames in the map */
		unsigned int limit = 170000 + (unsigned int)port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 10) * 1000;
		step("the late client: waits until the others' game is on");
		start = port_link_test_milliseconds();
		while (!file_there(directory, "late-now") && port_link_test_milliseconds() - start < limit)
			frames(100, NULL);
		check(file_there(directory, "late-now"), "the others are in the game within 170 s and their time in the map");
	}
}

/* Opens the system link list and returns its first session or NONE after ten seconds. */
static long find_host_session(void)
{
	session_search_menu_open(false);
	long index = NONE;
	unsigned int start = port_link_test_milliseconds();
	while (index == NONE && port_link_test_milliseconds() - start < 10000)
	{
		frame();
		pace();
		index = session_search_menu_next(NONE);
	}
	check(index != NONE, "the host's session is on the system link list within 10 s");
	return index;
}

/* Requests a join and waits up to ten seconds for its result. Closes the list
   and reports the result even if the join is still pending. */
static void join_host_session(long index)
{
	step("client: joins (session_search_menu_join 0x199c47)");
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_session_lifecycle_state.state_joining;
	session_search_menu_join(index);
	unsigned int start = port_link_test_milliseconds();
	while (joining->join_result == _session_join_result_pending && port_link_test_milliseconds() - start < 10000)
	{
		frame();
		pace();
	}
	session_search_menu_close();           /* as the list's screen does when the player leaves it for the lobby */
	printf("%sthe join ended with %ld\n", who, joining->join_result);
	check(joining->join_result == _session_join_result_joined, "the join succeeds (2)");
	session_status("joined");
}

/* Plays from the lobby or enters a game in progress, then plays a second game if requested. */
static void play_client_games(const char *directory)
{
	if (joins_late)
	{
		if (arrive_late(directory) && port_link_test_setting_number("PORT_TEST_END_GAME", 1) != 0 && without_the_vanished(directory))
			end_of_game();
	}
	else
	{
		voice_in_the_lobby(directory);
		voice_muting_in_the_lobby(directory);
		speak_in_the_lobby(directory);
		play_one_game(directory, 30000);
	}
	if (return_for_second_game())
		play_one_game(directory, 60000);
}

/* Runs one client and tells the host when it finishes, even if the menu
   or search fails. A client that leaves without warning sends the same
   signal in vanish before it exits. */
static void client(const char *directory)
{
	sprintf(who_buffer, "(%.16s) ", client_name);
	who = who_buffer;
	start_up();
	if (main_menu_first())
	{
		frames(300, NULL);
		sign_in();
		wait_to_join(directory);
		long index = find_host_session();
		if (index != NONE)
		{
			join_host_session(index);
			play_client_games(directory);
		}
	}
	tell(directory, client_file("done"));
}

extern "C" int __cdecl system_link_game_test_main(int argc, char **argv) __asm__("main");

extern "C" int __cdecl system_link_game_test_main(int argc, char **argv)
{
	/* what is asked of this copy */
	const char *usage = "usage: system_link_game_test host DIR MAP_ID NAME|tables, client DIR, or menu DIR\n";
	if (argc < 3)
	{
		printf("%s", usage);
		return 2;
	}
	port_link_test_report_faults();
	const long session_size = port_link_test_setting_number("PORT_TEST_MEMBERS", 2);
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
	set_initial_members(session_size, strcmp(argv[1], "client") == 0, client_number);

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

	/* what is said at the end */
	port_net_lag lag;
	port_net_lag_counts(&lag);
	if (lag.read)
		printf("%sthe worse link (PORT_ONLINE_LAG): %u datagrams came, %u of them dropped, %u overtook an earlier one\n", who,
			lag.read, lag.dropped, lag.overtaking);
	report_checks_and_exit();
	return failures != 0;
}

#endif
