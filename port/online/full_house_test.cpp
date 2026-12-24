/* port: a full house: a system link game of up to 16 copies of the game
   with up to four players each (split screen), and up to 16 players in
   all, which is the most a session takes. full_house_test.py builds it and
   runs the copies, each in a network of its own.

   It is the system link game test (system_link_game_test.cpp, included
   here whole: its start-up, frame, sign-in, join and end of a game) with
   another main. The differences: each copy signs in PORT_TEST_LOCAL
   controllers (1 to 4) with a profile each, the first before it looks for
   the session and the others in the lobby, as their players press START
   there (the game's main menu takes one signed-in player and no more,
   c_main_menu_screen::v19 0x230b32); every one of them has a gamepad that walks, jumps, shoots and throws grenades, so players die
   and come back; and somebody leaves, by the call the pause menu's quit
   (mp_pause_game_quit_confirmed 0x232c9e) and the lobby's (session_lobby_begin_leave
   0x199e3c) make, as PORT_TEST_SCENE says:

     0  nobody: the game goes on to its own end (PORT_TEST_TIME_LIMIT
        seconds, the game's own 8 minutes without it), and the host takes
        everybody back to the lobby
     1  the last client leaves in the middle of the game, waits at its main
        menu, joins the game again and is in it at its end
     2  the host leaves in the middle of the game: the session makes one of
        the others its host, and that one ends the game
     3  the host leaves in the lobby: the new host starts the game, and
        ends it
     4  no game: for PORT_TEST_MAP_SECONDS seconds each client joins the
        host's lobby and leaves it, again and again, and says how many
        joins held, how long they took and what the others ended with (2
        is a join that held), with PORT_TEST_REST milliseconds between
        two tries. A failed join fails no check: how many a bad network
        costs is what the scene measures
     5  as 1, but the last client does not leave: its PC goes to sleep.
        The script stops the program and takes its network away once it
        has written NAME-tired, and goes on with both after a while. It
        looks at what became of its game, leaves what is left of it, and
        joins again

   After the frames in the map each copy writes where it had every player
   (DIR/NAME-samples: the count, a word with bits for the players of this
   copy, three words more, then the samples: the game time, the wall clock,
   a word with bits for the players with a unit, a word unused, and 16
   places). After the game each copy writes what its results screen shows
   (DIR/NAME-results, a line of text for each player): the script compares
   them.

   Usage: full_house_test host|client DIR MAP_ID PATH (a client has the map
   too: it may lead later). The settings are the game test's PORT_TEST_MEMBERS, _CLIENT,
   _MAP_SECONDS and _TIME_LIMIT and the two above. */

#define PORT_FULL_HOUSE_TEST
#include "system_link_game_test.cpp"

#ifdef PORT_ONLINE_NATIVE

void session_lobby_leave_both(bool close);
void session_lobby_begin_leave(long controller);
long session_party_machine_count(void);
void player_slot_sign_out(long index);

/* what the results screen shows (postgame_statistics_build_rows 0x232d77 makes it as the
   game ends; the record it comes from goes when the main menu's map loads) */
#include "postgame_statistics_storage.h"
extern long g_postgame_player_count;	/* the players on it */
extern long g_postgame_statistics_game_type;	/* the game's type */

enum
{
	PLAYERS = 16,
	HOUSE_SAMPLES = 6000,	/* one in three frames: ten minutes */
	SCENE_WHOLE = 0,
	SCENE_CLIENT_LEAVES = 1,
	SCENE_HOST_LEAVES = 2,
	SCENE_LOBBY = 3,
	SCENE_JOINS = 4,
	SCENE_SLEEPS = 5
};

struct s_house_sample
{
	long game_time;
	unsigned int clock;
	long unit_mask;
	long unused;
	real position[PLAYERS][3];
};

static struct
{
	long count;
	long own_mask;
	long unused[3];
	s_house_sample samples[HOUSE_SAMPLES];
} house;

static long scene;
static long locals = 1;
static long house_frames;
static real house_path[PLAYERS];	/* how far each player went on foot here, in steps of less than 2 */
static real house_last[PLAYERS][3];
static long house_seen[PLAYERS];	/* the frames it had a unit */
static long house_units[PLAYERS];	/* how many units it had, one after another */
static long house_unit[PLAYERS];
static long house_most;			/* the most players with a unit in one frame */

static bool leads(void)
{
	c_network_game_session *s = session();
	return s && s->state == 5;
}

static bool map_is_loaded(void)
{
	return g_current_game_options && g_current_game_options->is_running && !strstr(g_current_game_options->name, "mainmenu");
}

/* the controllers from first to last - 1 sign in, each with a new profile */
static void sign_in_controllers(long first, long last)
{
	static s_player_profile profiles[4];
	printf("%sstep: sign-in: a new profile for controllers %ld to %ld\n", who, first, last - 1);
	for (long i = first; i < last; i++)
	{
		player_profile_initialize(&profiles[i], 0);
		player_slot_set_profile(i, (s_player_profile_settings *)&profiles[i], NONE);
	}
	long users = 0;
	for (long i = 0; i < 4; i++)
	{
		XUID xuid;
		users += network_session_interface_get_user_xuid(i, &xuid);
	}
	check(users == last, "every controller so far has a local user");
}

/* what each gamepad does: runs in turns of two seconds, turning, and from
   ten seconds on jumps, shoots and throws, every one at another time. The
   X button stays up: a dead player's would ask for the betrayal boot */
static void house_pads(unsigned int now)
{
	long machine = who[1] == 'h' ? 0 : port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	for (long i = 0; i < locals; i++)
	{
		unsigned int t = now + (unsigned int)(machine * 4 + i) * 1700;
		s_pad_state pad;
		memset(&pad, 0, sizeof(pad));
		host_stick(1000 + t, &pad);
		pad.right_x = (t / 3000) % 2 ? 9000 : -7000;
		if (now >= 10000)
		{
			unsigned int c = t % 8000;
			if (c < 300)
				pad.analog[0] = 255;			/* a jump */
			if (c >= 1000 && c < 4000)
				pad.analog[7] = 255;			/* fire */
			if (c >= 5000 && c < 5300)
				pad.analog[6] = 255;			/* a grenade */
			if (c >= 6000 && c < 6300)
				pad.analog[1] = 255;			/* a blow */
		}
		port_gamepad_set_state((int)i, pad.buttons, pad.analog, pad.left_x, pad.left_y, pad.right_x, pad.right_y);
	}
}

static void house_pads_still(void)
{
	unsigned char none[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	for (long i = 0; i < locals; i++)
		port_gamepad_set_state((int)i, 0, none, 0, 0, 0, 0);
}

static void house_sample(void)
{
	bool keep = house_frames++ % 3 == 0 && house.count < HOUSE_SAMPLES;
	s_house_sample *sample = &house.samples[keep ? house.count : 0];
	long mask = 0, count = 0;
	real places[PLAYERS][3];
	memset(places, 0, sizeof(places));
	for (long i = 0; i < PLAYERS; i++)
	{
		if (!player_unit_position(i, places[i]))
			continue;
		mask |= 1 << i;
		count++;
		long unit = player_unit(i, NULL);
		if (house_seen[i]++ && unit == house_unit[i])
		{
			real d = separation(places[i], house_last[i]);
			if (d < 2.0f)
				house_path[i] += d;
		}
		else
			house_units[i]++;
		house_unit[i] = unit;
		memcpy(house_last[i], places[i], sizeof(places[i]));
	}
	if (count > house_most)
		house_most = count;
	if (g_local_player_assignments)
		for (long i = 0; i < 4; i++)
			if (g_local_player_assignments->entries[i] != NONE)
				house.own_mask |= 1 << (g_local_player_assignments->entries[i] & 15);
	if (!keep)
		return;
	sample->game_time = g_game_time_globals ? g_game_time_globals->game_time : NONE;
	sample->clock = port_link_test_shared_milliseconds();
	sample->unit_mask = mask;
	memcpy(sample->position, places, sizeof(places));
	house.count++;
}

/* the session has so many members with so many players, 15 s at most */
static bool house_is(long members, long players)
{
	unsigned int start = port_link_test_milliseconds();
	c_network_game_session *s;
	for (;;)
	{
		s = session();
		if (s && s->member_count == members && s->player_count == players)
			break;
		if (port_link_test_milliseconds() - start >= 15000)
			break;
		frame();
		pace();
	}
	printf("%sthe session: %ld member(s) of %ld, %ld player(s) of %ld, state %ld, after %u ms\n", who,
		s ? s->member_count : -1L, members, s ? s->player_count : -1L, players, s ? s->state : -1L,
		port_link_test_milliseconds() - start);
	fflush(NULL);
	return s && s->member_count == members && s->player_count == players;
}

/* this copy leaves, as the quit of the menus does; true once it is out of
   the session and at its main menu */
static bool leave_the_house(void)
{
	step("leaves");
	house_pads_still();
	/* the main menu takes one signed-in player: the others sign out first
	   (player_slot_sign_out 0x190d4b). In a game the flag says that the player
	   meant to leave: without it the game would show that the connection
	   was lost, and wait for a press */
	for (long i = 1; i < locals; i++)
		player_slot_sign_out(i);
	session_lobby_begin_leave(0);
	if (g_session_lifecycle_state.state == 3)
		g_session_lobby_state.leave_was_chosen = true;
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < 60000 && !(session()->state == 0 && g_session_lifecycle_state.state != 3 && menu_is_loaded()))
	{
		frame();
		pace();
	}
	session_status("after leaving");
	status("after leaving");
	printf("%sout of the session and at the main menu after %u ms\n", who, port_link_test_milliseconds() - start);
	return session()->state == 0 && g_session_lifecycle_state.state != 3 && menu_is_loaded();
}

/* finds the session and asks to join it with every local user: how the
   join ended (2 when it held), or NONE when the session was not on the
   list within 15 s; found and took are the milliseconds of the two steps */
static long try_to_join(unsigned int *found, unsigned int *took)
{
	*took = 0;
	session_search_menu_open(false);
	long index = NONE;
	unsigned int start = port_link_test_milliseconds();
	while (index == NONE && port_link_test_milliseconds() - start < 15000)
	{
		frame();
		pace();
		index = session_search_menu_next(NONE);
	}
	*found = port_link_test_milliseconds() - start;
	if (index == NONE)
		return NONE;
	start = port_link_test_milliseconds();
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_session_lifecycle_state.state_joining;
	session_search_menu_join(index);
	while (joining->join_result == 0 && port_link_test_milliseconds() - start < 20000)
	{
		frame();
		pace();
	}
	*took = port_link_test_milliseconds() - start;
	return joining->join_result;
}

static bool join_the_house(void)
{
	unsigned int found, took;
	long end = try_to_join(&found, &took);
	printf("%sfound the session after %u ms; the join ended with %ld after %u ms\n", who, found, end, took);
	check(end != NONE, "the session is on the system link list within 15 s");
	check(end == 2, "the join succeeds (2)");
	return end == 2;
}

/* this copy is in no session: the state a join starts from */
static bool on_its_own(unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < limit && !(session()->state == 0 && g_session_lifecycle_state.state == 0))
	{
		frame();
		pace();
	}
	return session()->state == 0 && g_session_lifecycle_state.state == 0;
}

/* scene 4, a client: joins and leaves until the time is over */
static void join_again_and_again(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds(), longest = 0, all = 0;
	long tries = 0, held = 0, unseen = 0, stuck = 0;
	/* where datagrams are lost, a leaver's last word can be: the host then
	   keeps its channel for some seconds, and a join that comes meanwhile
	   fails */
	unsigned int rest = (unsigned int)port_link_test_setting_number("PORT_TEST_REST", 12000);
	while (port_link_test_milliseconds() - start < milliseconds)
	{
		unsigned int found, took, now = port_link_test_milliseconds();
		long end = try_to_join(&found, &took);
		if (end == NONE)
		{
			unseen++;
			continue;
		}
		tries++;
		printf("%stry %ld at %u ms: found after %u ms, ended with %ld after %u ms; members %ld\n", who, tries, now - start, found, end,
			took, session()->member_count);
		fflush(NULL);
		if (end == 2)
		{
			held++;
			all += took;
			if (took > longest)
				longest = took;
			frames(500, NULL);
			session_lobby_leave_both(session_party_machine_count() <= 1);
		}
		if (!on_its_own(20000))
			stuck++;
		frames(rest, NULL);
	}
	printf("%sjoins: %ld of %ld held, %u ms each on the average, %u ms at most; %ld time(s) no session on the list for 15 s\n", who,
		held, tries, held ? all / (unsigned int)held : 0, longest, unseen);
	check(held > 0, "a join holds");
	check(stuck == 0, "after every one the copy is on its own again");
}

/* frames until the map is loaded and the game is on */
static bool into_the_map(unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < limit && !(g_session_lifecycle_state.state == 3 && map_is_loaded()))
	{
		frame();
		pace();
	}
	bool there = g_session_lifecycle_state.state == 3 && map_is_loaded();
	printf("%sinto the map: %s after %u ms\n", who, there ? "there" : "not there", port_link_test_milliseconds() - start);
	check(there, "the map is loaded and the session is in the game");
	for (long i = 0; there && i < locals; i++)
		port_gamepad_connect((int)i);
	return there;
}

/* plays for so many seconds, or until the game is over by itself */
static void play_the_house(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds(), shown = start, longest = 0;
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	while (port_link_test_milliseconds() - start < milliseconds && g_session_lifecycle_state.state == 3)
	{
		unsigned int before = port_link_test_milliseconds();
		house_pads(before - start);
		frame();
		house_sample();
		if (port_link_test_milliseconds() - before > longest)
			longest = port_link_test_milliseconds() - before;
		pace();
		if (port_link_test_milliseconds() - shown >= 10000)
		{
			shown = port_link_test_milliseconds();
			c_network_game_session *s = session();
			printf("%splaying for %u s: members %ld, players %ld, with a unit at once %ld at most, game time %ld\n", who,
				(shown - start) / 1000, s ? s->member_count : -1L, s ? s->player_count : -1L, house_most,
				g_game_time_globals ? g_game_time_globals->game_time : -1L);
			fflush(NULL);
		}
	}
	house_pads_still();
	unsigned int took = port_link_test_milliseconds() - start;
	printf("%splayed for %u ms: %ld ticks of the game, the longest frame %u ms; owner state %ld\n", who, took,
		(g_game_time_globals ? g_game_time_globals->game_time : 0) - ticks, longest, g_session_lifecycle_state.state);
	fflush(NULL);
}

static void forget_the_walks(void)
{
	house.count = house.own_mask = 0;
	house_most = 0;
	memset(house_path, 0, sizeof(house_path));
	memset(house_seen, 0, sizeof(house_seen));
	memset(house_units, 0, sizeof(house_units));
}

/* every player had a unit here and went somewhere */
static void house_walks(const char *directory, long players)
{
	long there = 0, walked_ones = 0;
	printf("%sthe players here (units, how far on foot):", who);
	for (long i = 0; i < PLAYERS; i++)
		if (house_seen[i])
		{
			there++;
			walked_ones += house_path[i] > 1.0f;
			printf(" %ld%s: %ld, %.0f;", i, house.own_mask >> i & 1 ? " (own)" : "", house_units[i], house_path[i]);
		}
	printf(" %ld at once at most\n", house_most);
	check(there >= players && house_most >= players, "every player of the session has a unit here, all at once in some frame");
	check(walked_ones >= players, "and every one of them walks here");
	char file[1024];
	path(file, directory, client_file("samples"));
	check(port_link_test_write(file, &house, (int)(sizeof(house) - sizeof(house.samples) + house.count * sizeof(house.samples[0]))) == 0,
		"this copy's samples are written");
}

/* the results of the game as this copy's results screen shows them: a line
   for each player with its identifier, name, score, place, the four
   numbers of its row, its medals, and how often it killed each of the
   others in the rows' order */
static void write_results(const char *directory)
{
	static char text[0x4000];
	long count = g_postgame_player_count;
	int at = sprintf(text, "type %ld\n", g_postgame_statistics_game_type);
	for (long i = 0; i < count && i < PLAYERS; i++)
	{
		const s_postgame_player *row = &g_postgame_players[i];
		const unsigned char *identifier = (const unsigned char *)&row->id;
		at += sprintf(text + at, "player ");
		for (unsigned k = 0; k < sizeof(row->id); k++)
			at += sprintf(text + at, "%02x", identifier[k]);
		at += sprintf(text + at, " name ");
		for (int k = 0; k < 32 && row->name[k]; k++)
			text[at++] = row->name[k] > ' ' && row->name[k] < 127 ? (char)row->name[k] : '_';
		at += sprintf(text + at, " score ");
		for (int k = 0; k < 16 && row->team_name[k]; k++)
			text[at++] = row->team_name[k] > ' ' && row->team_name[k] < 127 ? (char)row->team_name[k] : '_';
		at += sprintf(text + at, " place %d numbers %ld %ld %ld %ld medals %ld %08lx against", row->standing, row->kills, row->times_killed,
			row->assisted_kills, row->self_kills, row->medal_count, (unsigned long)row->medals);
		for (long other = 0; other < count && other < PLAYERS; other++)
			at += sprintf(text + at, " %ld", row->values[other]);
		text[at++] = '\n';
	}
	printf("%sthe results: %ld player(s)\n", who, count);
	check(count > 0, "this copy shows the game's results once the game is over");
	char file[1024];
	path(file, directory, client_file("results"));
	check(port_link_test_write(file, text, at) == 0, "and they are written");
}

/* the leader's map, variant and countdown, as the lobby sets them */
static bool start_the_game(long map_id, const char *map_path)
{
	step("the leader: the map, the variant and the countdown");
	bool ok = network_session_interface_set_value4d08(NONE, map_id, map_path);
	static s_game_variant variant;
	game_variant_initialize_defaults(&variant, 0);
	long limit = port_link_test_setting_number("PORT_TEST_TIME_LIMIT", -1);
	if (limit >= 0)
		variant.round_time_limit = limit;
	printf("%sthe game's time limit: %ld s\n", who, (long)variant.round_time_limit);
	ok = network_session_interface_set_variant(&variant) && ok;
	frames(1000, NULL);
	ok = network_session_interface_start_countdown(0, true, 5, 0) && ok;
	check(ok, "the session takes the map, the variant and the countdown");
	return ok;
}

/* the game's end: the leader asks for it, unless it is over by itself;
   then everybody goes back to the lobby together */
static void end_the_house(const char *directory, long members, long players, bool by_itself)
{
	if (by_itself)
		check(g_session_lifecycle_state.state != 3, "the game ends by itself, at its time limit");
	else if (leads())
	{
		step("the leader ends the game");
		check(session_party_request_game_end(), "the leader ends the game as its pause menu does (session_party_request_game_end 0x19a1bd)");
	}
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < 90000 && !(g_session_lifecycle_state.state != 3 && menu_is_loaded()))
	{
		frame();
		pace();
	}
	printf("%sthe game is over and the main menu's map loaded after %u ms; owner state %ld\n", who,
		port_link_test_milliseconds() - start, g_session_lifecycle_state.state);
	check(g_session_lifecycle_state.state != 3 && menu_is_loaded(), "the game is over and the main menu's map is loaded again");
	frames(5000, NULL);
	check(house_is(members, players), "the session still has its members and players after the game");
	write_results(directory);
	if (leads())
	{
		step("the leader: back to the lobby (session_party_return_to_lobby 0x19a942)");
		session_party_return_to_lobby();
	}
	start = port_link_test_milliseconds();
	while (g_session_lifecycle_state.state != 1 && port_link_test_milliseconds() - start < 30000)
	{
		frame();
		pace();
	}
	check(g_session_lifecycle_state.state == 1, "the session is back in the lobby");
	check(house_is(members, players), "with its members and players");
}

/* the PC of this copy sleeps: the script holds the program and takes its
   network away once the file is there. Awake again, half a minute of
   frames shows what became of its game */
static void sleep_and_wake(const char *directory)
{
	step("the PC goes to sleep");
	house_pads_still();
	unsigned int start = port_link_test_milliseconds(), last_frame = start, longest = 0;
	tell(directory, client_file("tired"));
	while (longest < 2000 && port_link_test_milliseconds() - start < 60000)
	{
		frame();
		pace();
		unsigned int now = port_link_test_milliseconds();
		if (now - last_frame > longest)
			longest = now - last_frame;
		last_frame = now;
	}
	check(longest >= 2000, "the script put this copy to sleep");
	printf("%sslept for %u ms\n", who, longest);
	long state = -2, owner = -2, count = -2;
	start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < 30000)
	{
		c_network_game_session *s = session();
		if (!s || s->state != state || g_session_lifecycle_state.state != owner || s->member_count != count)
		{
			state = s ? s->state : -1;
			owner = g_session_lifecycle_state.state;
			count = s ? s->member_count : -1;
			printf("%s%u ms after waking: session state %ld (5 leads), members %ld, owner state %ld (3 in the game)\n", who,
				port_link_test_milliseconds() - start, state, count, owner);
			fflush(NULL);
		}
		frame();
		pace();
	}
}

/* waits until the machines from to to - 1 (the host is 0) have written
   their file of that name */
static void wait_for_files(const char *directory, const char *what, long from, long to, unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds();
	for (long k = from; k < to; k++)
	{
		char name[48];
		if (k == 0)
			sprintf(name, "host-%.24s", what);
		else if (k == 1)
			sprintf(name, "client-%.24s", what);
		else
			sprintf(name, "client%ld-%.24s", k, what);
		while (!file_there(directory, name) && port_link_test_milliseconds() - start < limit)
			frames(100, NULL);
	}
}

static void full_house(const char *directory, bool hosting, long map_id, const char *map_path)
{
	long client_number = hosting ? 0 : port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	long machines = members_expected, members = machines, players = members * locals;
	unsigned int seconds = (unsigned int)port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 60);
	bool last = client_number == members - 1;
	start_up();
	if (!main_menu_first())
		return;
	stand_in_memory_stage();
	frames(300, NULL);
	sign_in_controllers(0, 1);
	frames(300, NULL);
	if (hosting)
	{
		check(network_session_manager_host_online(), "a session is hosted (network_session_manager_host_online 0x591f0)");
		frames(1000, NULL);
		tell(directory, "hosting");
	}
	else
	{
		unsigned int start = port_link_test_milliseconds();
		while (!file_there(directory, "hosting") && port_link_test_milliseconds() - start < 60000)
			frames(100, NULL);
		if (scene == SCENE_JOINS)
		{
			join_again_and_again(seconds * 1000);
			tell(directory, client_file("done"));
			return;
		}
		if (!join_the_house())
			return;
	}
	if (scene == SCENE_JOINS)
	{
		wait_for_files(directory, "done", 1, machines, seconds * 1000 + 60000);
		check(house_is(1, locals), "the host is alone in its session at the end");
		return;
	}
	/* the others come one after another: up to a minute for all */
	unsigned int start = port_link_test_milliseconds();
	while (session()->member_count < members && port_link_test_milliseconds() - start < 60000)
		frames(100, NULL);
	if (locals > 1)
		sign_in_controllers(1, locals);
	bool full = house_is(members, players);
	check(full, "the lobby has every machine and every player");
	session_status("the lobby");
	tell(directory, client_file("in-lobby"));
	if (!full)
		return;
	wait_for_files(directory, "in-lobby", 0, machines, 30000);
	frames(3000, NULL);

	if (scene == SCENE_LOBBY)
	{
		if (hosting)
		{
			check(leave_the_house(), "the host is out of the session and at its main menu");
			frames(5000, NULL);
			return;
		}
		members--;
		players -= locals;
		start = port_link_test_milliseconds();
		while (!(session()->member_count == members && (session()->state == 5 || session()->state == 3)) &&
			port_link_test_milliseconds() - start < 60000)
		{
			frame();
			pace();
		}
		printf("%sthe leader left the lobby: noticed after %u ms, session state %ld (5 leads)\n", who,
			port_link_test_milliseconds() - start, session()->state);
		check(house_is(members, players), "the lobby goes on without the machine that left");
		frames(5000, NULL);
	}

	if (leads())
		start_the_game(map_id, map_path);
	if (!into_the_map(60000))
		return;
	forget_the_walks();
	bool whole = scene == SCENE_WHOLE;
	play_the_house(whole ? 900000 : seconds * 1000);
	house_walks(directory, players);

	if (scene == SCENE_CLIENT_LEAVES || scene == SCENE_SLEEPS)
	{
		long before = g_game_time_globals ? g_game_time_globals->game_time : 0;
		if (last)
		{
			if (scene == SCENE_SLEEPS)
				sleep_and_wake(directory);
			check(leave_the_house(), "the member that left is out of the session and at its main menu");
			/* the leaver's last word can be lost on the way: the host then
			   keeps its channel for some seconds, and a join that comes
			   meanwhile fails */
			frames(15000, NULL);
			wait_for_files(directory, "one-less", 0, machines - 1, 60000);
			step("the member that left joins again");
			if (!join_the_house() || !into_the_map(60000))
				return;
			if (locals > 1)
				sign_in_controllers(1, locals);
			tell(directory, "back");
		}
		else
		{
			start = port_link_test_milliseconds();
			while (session()->member_count != members - 1 && port_link_test_milliseconds() - start < 60000)
			{
				house_pads(port_link_test_milliseconds() - start);
				frame();
				pace();
			}
			printf("%sa member left: noticed after %u ms\n", who, port_link_test_milliseconds() - start);
			check(session()->member_count == members - 1 && g_session_lifecycle_state.state == 3, "the game goes on without the member that left");
			tell(directory, client_file("one-less"));
			start = port_link_test_milliseconds();
			while (!file_there(directory, "back") && g_session_lifecycle_state.state == 3 && port_link_test_milliseconds() - start < 120000)
			{
				house_pads(port_link_test_milliseconds() - start);
				frame();
				pace();
			}
			check(g_game_time_globals && g_game_time_globals->game_time > before + 90, "the game's time goes on");
		}
		check(house_is(members, players), "the member that left is back with its players");
		forget_the_walks();
		play_the_house(20000);
		house_walks(directory, players);
	}
	else if (scene == SCENE_HOST_LEAVES)
	{
		if (hosting)
		{
			check(leave_the_house(), "the host is out of the session and at its main menu");
			frames(5000, NULL);
			return;
		}
		members--;
		players -= locals;
		start = port_link_test_milliseconds();
		while (!(session()->member_count == members && (session()->state == 5 || session()->state == 3)) &&
			port_link_test_milliseconds() - start < 60000)
		{
			frame();
			pace();
		}
		printf("%sthe leader left the game: noticed after %u ms, session state %ld (5 leads), owner state %ld\n", who,
			port_link_test_milliseconds() - start, session()->state, g_session_lifecycle_state.state);
		check(house_is(members, players) && g_session_lifecycle_state.state == 3, "the game goes on without the host that left");
		/* a client's world joins the new host's before its players have units */
		frames(8000, NULL);
		forget_the_walks();
		play_the_house(20000);
		house_walks(directory, players);
	}
	if (!whole)
	{
		tell(directory, client_file("played"));
		wait_for_files(directory, "played", machines - members, machines, 60000);
	}
	end_the_house(directory, members, players, whole);
	tell(directory, client_file("done"));
	if (leads())
		wait_for_files(directory, "done", machines - members, machines, 60000);
}

extern "C" int __cdecl full_house_test_main(int argc, char **argv) __asm__("main");

extern "C" int __cdecl full_house_test_main(int argc, char **argv)
{
	bool hosting = argc > 4 && strcmp(argv[1], "host") == 0;
	if (!hosting && !(argc > 4 && strcmp(argv[1], "client") == 0))
	{
		printf("usage: full_house_test host|client DIR MAP_ID PATH\n");
		return 2;
	}
	port_link_test_report_faults();
	members_expected = port_link_test_setting_number("PORT_TEST_MEMBERS", 2);
	locals = port_link_test_setting_number("PORT_TEST_LOCAL", 1);
	scene = port_link_test_setting_number("PORT_TEST_SCENE", SCENE_WHOLE);
	if (members_expected < 2 || locals < 1 || locals > 4 || members_expected * locals > PLAYERS)
		return 2;
	long client_number = port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	if (hosting)
		client_name = "host";
	else if (client_number >= 2)
	{
		sprintf(client_name_buffer, "client%ld", client_number);
		client_name = client_name_buffer;
	}
	sprintf(who_buffer, "(%.16s) ", client_name);
	who = who_buffer;
	full_house(argv[2], hosting, atoi(argv[3]), argv[4]);
	printf("%s%d of %d checks pass\n", who, checks - failures, checks);
	fflush(NULL);
	port_link_test_exit(failures != 0);
	return failures != 0;
}

#endif
