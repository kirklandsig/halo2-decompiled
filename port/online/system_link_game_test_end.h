/* The system link game test checks how a game ends and how the players
   return to the lobby. Start at end_of_game and then to_the_lobby.
   without_the_vanished tests what happens when a machine stops without
   warning during a game. For a client that joins a game in progress, start
   at late_comer_arrives on the other machines and arrive_late on the client.
   Part of system_link_game_test.cpp. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_END_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_END_H

static bool back_in_the_menu;	/* a game has ended, and the main menu's map is loaded again */

/* the host: frames until every client has left its file of that name (what
   happened, as client_file has it), or the milliseconds are over */
static void wait_for_the_clients(const char *directory, const char *what, unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds();
	for (long k = 1; k < members_expected; k++)
	{
		char name[48];
		client_event_file(name, k, what);
		while (!file_there(directory, name) && port_link_test_milliseconds() - start < milliseconds)
			frames(100, NULL);
	}
}

/* every copy, after a game's end: the host leaves the post-game state as its
   screen does, and all wait 30 s at most for the lobby's; whether it came */
static bool to_the_lobby(void)
{
	bool hosting = this_is_the_host();
	if (hosting)
	{
		step("host: back to the lobby (session_party_return_to_lobby 0x19a942)");
		session_party_return_to_lobby();
	}
	unsigned int start = port_link_test_milliseconds();
	while (g_session_lifecycle_state.state != _session_manager_state_pre_game && port_link_test_milliseconds() - start < 30000)
	{
		frame();
		pace();
	}
	session_status("in the lobby again");
	status("in the lobby again");
	if (g_session_lifecycle_state.state != _session_manager_state_pre_game)
		printf("%sstop: the session's states do not return to the pre-game state after the post-game one (owner state %ld)\n",
			who, g_session_lifecycle_state.state);
	check(g_session_lifecycle_state.state == _session_manager_state_pre_game, "the session's states return to the lobby after the game (the pre-game state, 1)");
	return g_session_lifecycle_state.state == _session_manager_state_pre_game;
}

/* Returns true and sets game_number to 2 if a second game is requested
   and this copy returns through the main menu to the lobby. Otherwise
   it leaves the game number unchanged. */
static bool return_for_second_game(void)
{
	if (!port_link_test_setting_number("PORT_TEST_SECOND_GAME", 1) || !back_in_the_menu || !to_the_lobby())
		return false;
	game_number = 2;
	return true;
}

/* every copy, after the frames in the map: the host ends the game as its pause
   menu does. The game then counts down 210 ticks (game_finish 0x1388e0), the
   session's states leave it, and the main menu's map is loaded again. All run
   frames until five seconds after that, 90 s at most */
static void end_of_game(void)
{
	/* after the host has gone, the member the session made its host */
	c_network_game_session *own_session = session();
	bool hosting = vanish_asked == VANISH_HOST ? own_session && own_session->state == _network_session_state_hosting : this_is_the_host();
	if (g_session_lifecycle_state.state != _session_manager_state_in_game)
		step("the game has ended by itself");
	else if (hosting)
	{
		step("the host ends the game");
		bool asked = session_party_request_game_end();
		check(asked, "the host ends the game as its pause menu does (session_party_request_game_end 0x19a1bd)");
	}
	else
		step("the client waits for the game's end");

	/* Report changes in session state, session mode or owner state.
	   Also report when the countdown starts or stops and every 5 seconds. */
	unsigned int start = port_link_test_milliseconds(), shown = 0;
	long last_state = -1, last_owner = -1, last_session_mode = -1, last_ticks_left = -1;
	bool left_the_game = false, menu_again = false;
	unsigned int menu_at = 0;
	while (port_link_test_milliseconds() - start < 90000)
	{
		frame();
		pace();
		c_network_game_session *s = session();
		long ticks_left = g_current_game && g_current_game->finish_countdown_started ? g_current_game->finish_ticks_left : -1;
		bool countdown_changed = (ticks_left > 0) != (last_ticks_left > 0);
		bool state_changed = (s && (s->state != last_state || s->session_mode != last_session_mode)) ||
			g_session_lifecycle_state.state != last_owner;
		if (state_changed || countdown_changed || port_link_test_milliseconds() - shown >= 5000)
		{
			if (state_changed)
				step("the session's state changes");
			last_state = s ? s->state : -1;
			last_session_mode = s ? s->session_mode : -1;
			last_owner = g_session_lifecycle_state.state;
			last_ticks_left = ticks_left;
			shown = port_link_test_milliseconds();
			printf("%safter the game: finish countdown %ld ticks left, map '%.48s' loaded %d\n", who, ticks_left,
				g_current_game ? g_current_game->map_path : "", g_current_game ? (int)g_current_game->is_running : -1);
			session_status("after the game");
			status("after the game");
		}
		if (g_session_lifecycle_state.state != _session_manager_state_in_game)
			left_the_game = true;
		if (left_the_game && !menu_again && menu_is_loaded())
		{
			menu_again = true;
			menu_at = port_link_test_milliseconds();
			step("the main menu's map is loaded again");
		}
		if (menu_again && port_link_test_milliseconds() - menu_at >= 5000)
			break;
	}

	session_status("after the game, at the end");
	status("after the game, at the end");
	if (!left_the_game)
		printf("%sstop: the session's states stay in the game after the host asked for its end\n", who);
	check(left_the_game, "the session's states leave the game after the host ends it (0x6ea20)");
	if (left_the_game && !menu_again)
		printf("%sstop: the game is over but the main menu's map is not loaded again within 90 s\n", who);
	check(menu_again, "the main menu's map is loaded again after the game");
	back_in_the_menu = left_the_game && menu_again;
	c_network_game_session *s = session();
	check(s != NULL && s->member_count == members_expected, "the session still has its members after the game");
	fflush(NULL);
}

/* ---- a machine that goes without a word (PORT_TEST_VANISH): after the frames in
   the map the program of the last client, or of the host, just ends, as when a
   console is switched off. The others run frames until their session leaves it
   out, by its own timeouts, and then for a while more. When it was the host, the
   session makes one of the others its host
   (network_session_update_host_transition 0x61e00). ---- */
enum
{
	VANISH_LIMIT = 90000,	/* milliseconds, for the session to notice */
	VANISH_AFTER = 8000,	/* and how long the others play on */
	VANISH_TICKS = 90	/* the least the game runs in that time, of 240: the new host's world may take seconds to join */
};

/* this copy is the one that goes */
static bool vanishing(void)
{
	if (vanish_asked == VANISH_HOST)
		return this_is_the_host();
	return vanish_asked == VANISH_CLIENT && this_is_the_last_client();
}

/* Reports this copy's checks and exits with failure if any check failed. */
static void report_checks_and_exit(void)
{
	printf("%s%d of %d checks pass\n", who, checks - failures, checks);
	fflush(NULL);
	port_link_test_exit(failures != 0);
}

/* Signals the other copies before this one exits without leaving the session. */
static void vanish(const char *directory)
{
	step("this machine goes without a word");
	if (!this_is_the_host())
		tell(directory, client_file("done"));
	tell(directory, "vanished");
	report_checks_and_exit();
}

/* What this copy records of the loss of a machine. gone is when it sees the
   file "vanished". It sets noticed once it sees that file and its session
   has one member less and is hosting or established. Both are milliseconds
   on this machine, and 0 until then. The three times are the
   game's ticks, or -1 while not known. From noticed on, ran_on counts the ticks
   that ran and restarts counts how often the game's clock started over.
   The two clocks can disagree: the game's may restart after a host change. */
struct s_machine_loss
{
	unsigned int gone, noticed;
	long longest;		/* longest frame in milliseconds */
	long time_before, time_noticed, time_last;
	long ran_on, restarts;
};

/* Counts ticks since the session dropped the missing member. A client joining
   the new host's world restarts the map and clock (main_restart_current_map
   calls game_time_globals_initialize). The world's block numbers continue. */
static void count_ticks_after_loss(s_machine_loss &loss, long time)
{
	if (loss.time_last >= 0)
	{
		if (time < loss.time_last)
			loss.restarts++;
		else
			loss.ran_on += time - loss.time_last;
	}
	loss.time_last = time;
}

/* Runs frames until VANISH_AFTER has passed since the session noticed the loss,
   and records in loss what it sees. It stops earlier if the session leaves the
   in-game state after the first second. It gives up after VANISH_LIMIT. */
static void play_after_loss(const char *directory, s_machine_loss &loss)
{
	unsigned int start = port_link_test_milliseconds(), shown = 0;
	long last_state = -1, last_owner = -1, last_count = -1;
	loss.time_before = game_ticks();
	loss.time_noticed = loss.time_last = -1;
	step("a machine goes: frames until the game notices");
	while (port_link_test_milliseconds() - start < VANISH_LIMIT)
	{
		unsigned int before = port_link_test_milliseconds();
		frame();
		long took = (long)(port_link_test_milliseconds() - before);
		if (took > loss.longest)
			loss.longest = took;
		pace();
		unsigned int now = port_link_test_milliseconds();
		if (!loss.gone && file_there(directory, "vanished"))
			loss.gone = now;
		c_network_game_session *s = session();
		if (s && (s->state != last_state || g_session_lifecycle_state.state != last_owner || s->member_count != last_count || now - shown >= 5000))
		{
			last_state = s->state;
			last_owner = g_session_lifecycle_state.state;
			last_count = s->member_count;
			shown = now;
			printf("%safter the machine went (%u ms): session state %ld, members %ld, this one %ld, owner state %ld, game time %ld, map '%.48s'\n",
				who, loss.gone ? now - loss.gone : 0, s->state, s->member_count, s->local_member_index, g_session_lifecycle_state.state,
				game_ticks(), g_current_game ? g_current_game->map_path : "");
			world_status("after the machine went");
		}
		if (!loss.noticed && loss.gone && s && s->member_count == members_expected - 1 &&
			(s->state == _network_session_state_hosting || s->state == _network_session_state_established))
		{
			loss.noticed = now;
			loss.time_noticed = game_ticks();
			step("the session has one member less");
		}
		if (loss.noticed && g_game_time_globals)
			count_ticks_after_loss(loss, g_game_time_globals->game_time);
		if ((loss.noticed && now - loss.noticed >= VANISH_AFTER) ||
			(g_session_lifecycle_state.state != _session_manager_state_in_game && now - start > 1000))
			break;
	}
}

/* Checks membership, progress and restarts and lowers the expected member
   count. Returns true if the session can proceed to the end of the game. */
static bool check_machine_loss(const s_machine_loss &loss)
{
	c_network_game_session *s = session();
	long time_after = game_ticks();
	session_status("after the machine went, at the end");
	status("after the machine went, at the end");
	printf("%sthe machine that went: noticed after %u ms; game time %ld when it went, %ld when noticed, %ld at the end (%ld ticks run since, the clock started over %ld times); the longest frame %ld ms\n", who,
		loss.noticed && loss.gone ? loss.noticed - loss.gone : 0, loss.time_before, loss.time_noticed, time_after, loss.ran_on, loss.restarts, loss.longest);
	if (!loss.noticed)
		printf("%sstop: the session does not leave out the machine that went (members %ld, session state %ld, owner state %ld)\n", who,
			s ? s->member_count : -1L, s ? s->state : -1L, g_session_lifecycle_state.state);
	check(loss.noticed != 0, "the session leaves out the machine that went (one member less, this one its host or a client)");
	bool alone = members_expected == 2;
	if (alone)
		printf("%sone player is left: the game %s by itself\n", who, g_session_lifecycle_state.state == _session_manager_state_post_game ? "ended" : "did not end");
	check(g_session_lifecycle_state.state == (alone ? _session_manager_state_post_game : _session_manager_state_in_game) && loss.ran_on >= VANISH_TICKS,
		"the game goes on without it (the game time advances), and ends by itself when one player is left");
	check(loss.restarts == 0 || (vanish_asked == VANISH_HOST && loss.restarts == 1 && s && s->state == _network_session_state_established),
		"the clock starts over only on a client that joins the new host's world");
	if (s && s->state == _network_session_state_hosting && !this_is_the_host())
		printf("%sthis machine is the session's host now\n", who);
	members_expected--;
	return g_session_lifecycle_state.state == _session_manager_state_in_game ||
		(alone && g_session_lifecycle_state.state == _session_manager_state_post_game);
}

/* Runs the remaining copies after a loss. Returns true in game, or in the
   post-game state with one player left. Failed checks are recorded separately. */
static bool after_a_vanish(const char *directory)
{
	s_machine_loss loss = {};
	play_after_loss(directory, loss);
	return check_machine_loss(loss);
}

/* Tests the loss of a machine before the first game ends. The chosen
   copy exits and the others play on. Returns true if the test is skipped,
   if the session is still in the game, or if the lone player reaches the
   post-game state. Failed checks are recorded separately. */
static bool without_the_vanished(const char *directory)
{
	if (!vanish_asked || game_number != 1)
		return true;
	if (vanishing())
		vanish(directory);
	return after_a_vanish(directory);
}

/* ---- a machine that comes when the game is on (PORT_TEST_LATE): the last client
   waits at its main menu until the others have had their frames in the map. It
   then finds the session and joins it as any client, loads the map and gets the
   world from the host as it is. The host walks its player once more, the late one
   its own, and the late one compares its samples with the host's. Both go by the
   clock that the copies share, since a late client counts its ticks from 0. ---- */
enum
{
	LATE_LIMIT = 120000,	/* milliseconds, for the late one to come and walk */
	LATE_ARRIVE_LIMIT = 90000,	/* milliseconds from joining to getting a unit */
	LATE_WALK = 10000,
	LATE_HOST_WALK = 9000	/* the host's stick stops first: pad_frame then gets time 0, at which the stick stands still */
};

static bool joins_late;

/* Sets joins_late and members_expected for the start of the run. If a late join
   is asked for, joins_late is true on the last client alone. The late client
   expects the full session when it joins. The others expect one member fewer
   at first. A session size outside 2 to 4 counts as 2. */
static void set_initial_members(long session_size, bool client, long client_number)
{
	if (session_size < 2 || session_size > 4)
		session_size = 2;
	joins_late = late_asked && client && client_number == session_size - 1;
	members_expected = session_size;
	if (late_asked && !joins_late)
		members_expected--;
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

/* Checks on each original copy that the late client joins, gets a unit
   and finishes its walk while the game continues. The host invites the
   client, walks its own player and writes its samples for the client. */
static void late_comer_arrives(const char *directory)
{
	bool hosting = this_is_the_host(), in_map = false;
	unsigned int start = port_link_test_milliseconds(), shown = 0, walking = 0;
	long last_count = -1;
	long before = session() ? session()->member_count : -1;

	/* it may come once every original copy has counted its members or the host's 30-second wait ends */
	if (hosting)
	{
		wait_for_the_clients(directory, "late-ready", 30000);
		step("a machine may join the game now");
		tell(directory, "late-now");
	}
	else
		tell(directory, client_file("late-ready"));

	/* the frames; the samples of the walk begin when the late one is in the map */
	samples_by_clock = true;
	own_samples.count = 0;
	members_expected++;
	if (hosting)
		port_gamepad_connect(0);
	while (port_link_test_milliseconds() - start < LATE_LIMIT && !file_there(directory, "late-walked") &&
		g_session_lifecycle_state.state == _session_manager_state_in_game)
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
			pad_frame(now - walking < LATE_HOST_WALK ? now - walking : 0, true, 0);
		frame();
		sample_players();
		pace();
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

	/* what came of it */
	c_network_game_session *s = session();
	session_status("with the late client");
	world_status("with the late client");
	printf("%sthe late client: members %ld before and %ld now; players with a unit %ld\n", who, before, s ? s->member_count : -1L,
		players_with_units());
	check(s && before == members_expected - 1 && s->member_count == members_expected, "the late client joins the session while its game is on");
	check(g_session_lifecycle_state.state == _session_manager_state_in_game && file_there(directory, "late-walked"), "the game goes on while the late client joins and walks");
	check(players_with_units() == members_expected, "the late client's player has a unit here, beside everyone else's");
	if (hosting)
	{
		long own = own_player();
		own_samples.walker = own;
		own_samples.walker_on_ground = own != NONE && own < SAMPLED_PLAYERS ? (long)(walked(&own_samples, own, true) * 100.0f) : 0;
		check(write_samples(directory, "late-samples"), "the host's samples are written for the late client");
	}
	samples_by_clock = false;
}

/* the late client, from its join until its player has a unit in the map: the
   player, or NONE when it gets none in the time. in_map: whether the map was
   loaded */
static long late_one_arrives(bool *in_map)
{
	unsigned int start = port_link_test_milliseconds(), shown = 0, loaded = 0;
	long last_state = -1, last_owner = -1, own = NONE;
	bool here = false;
	step("the late client: frames until it is in the map with a unit");
	while (!here && port_link_test_milliseconds() - start < LATE_ARRIVE_LIMIT)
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
		if (g_session_lifecycle_state.state != _session_manager_state_in_game || !map_is_loaded())
			continue;
		if (!loaded)
		{
			loaded = now;
			step("the map is loaded");
			/* a signed-in player with no gamepad would now get the
			   game's message, which takes the presses to come */
			port_gamepad_connect(0);
		}
		real place[3];
		own = own_player();
		here = own != NONE && own < SAMPLED_PLAYERS && player_unit_position(own, place);
	}
	printf("%sthe late client: the map after %u ms, its player %ld with a unit after %u ms\n", who, loaded ? loaded - start : 0, own,
		port_link_test_milliseconds() - start);
	*in_map = loaded != 0;
	return here ? own : NONE;
}

/* the late client walks, once it has told the others that it is there */
static void late_one_walks(const char *directory)
{
	unsigned int start = port_link_test_milliseconds();
	tell(directory, "late-in-map");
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
}

/* Checks the late client's samples against the host's. Every player has a unit
   on both. At least nine in ten common samples across all players are near
   the host's paths. If the host names a valid walker, the client checks
   that player walks here. The late client's own player walks here and
   on the host.
   own: the late client's player. have: the host's samples came */
static void late_one_compares(long own, bool have)
{
	long all_common = 0, all_near = 0;
	long together = have ? compare_player_paths(&all_common, &all_near) : 0;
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
}

/* Runs the late client's checks from joining the game through its walk.
   Returns true if the client reaches the in-game state with the map loaded.
   This can be true even if its player never gets a unit. In that case the
   unit check fails and the client skips the walk. */
static bool arrive_late(const char *directory)
{
	bool in_map = false;
	samples_by_clock = true;
	own_samples.count = 0;
	long own = late_one_arrives(&in_map);
	check(in_map, "the late client reaches the game (owner state 3) with the map loaded");
	check(own != NONE, "the late client's own player has a unit");
	if (own == NONE)
		return in_map;
	late_one_walks(directory);
	bool have = read_host_samples(directory, "late-samples");
	check(have, "the host's samples arrive (late-samples)");
	late_one_compares(own, have);
	samples_by_clock = false;
	return true;
}

#endif
