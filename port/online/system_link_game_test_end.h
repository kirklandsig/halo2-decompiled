/* port: the system link game test's ends (system_link_game_test.cpp): the
   game's end and the way back to the lobby, a machine that goes in the
   middle of the game, and one that comes late */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_END_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_END_H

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

/* both copies, after the frames in the map (PORT_TEST_END_GAME, 1 by default):
   the host ends the game as its pause menu does; both then run frames until the
   session's states have left the game and the main menu's map is loaded again,
   90 s at most */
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
		long ticks_left = g_current_game && g_current_game->finish_countdown_started ? g_current_game->finish_ticks_left : -1;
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
				g_current_game ? g_current_game->map_path : "", g_current_game ? (int)g_current_game->is_running : -1);
			session_status("after the game");
			status("after the game");
		}
		if (g_session_lifecycle_state.state != 3)
			left = true;
		if (left && !menu_again && menu_is_loaded())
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

/* a machine that goes without a word in the middle of the game
   (PORT_TEST_VANISH: 1 the last client, 2 the host): after the frames in the
   map its program just ends, as when a console is switched off. The others run
   frames until their game has noticed, then a while more. Their session has
   timeouts of its own for that, and when the host is the one that went, the
   session chooses a new host among the members left
   (network_session_update_host_transition 0x61e00 and the states around it:
   session state 5 is the host's, 3 a client's). */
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
				g_game_time_globals ? g_game_time_globals->game_time : -1L, g_current_game ? g_current_game->map_path : "");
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
		check(port_link_test_write(file, &own_samples, samples_size(&own_samples)) == 0, "the host's samples are written for the late client");
	}
	samples_by_clock = false;
}

/* the late client itself, from its join until its player has a unit in the map:
   the player, or NONE. in_map: whether the map was loaded */
static long late_one_arrives(bool *in_map)
{
	unsigned int start = port_link_test_milliseconds(), shown = 0, loaded = 0;
	long last_state = -1, last_owner = -1, own = NONE;
	bool here = false;
	step("the late client: frames until it is in the map with a unit");
	while (!here && port_link_test_milliseconds() - start < LATE_LIMIT - 30000)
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
		if (g_session_lifecycle_state.state != 3 || !map_is_loaded())
			continue;
		if (!loaded)
		{
			loaded = now;
			step("the map is loaded");
			/* the gamepad now, as the others' when their map is loaded:
			   a signed-in player without one gets the game's message,
			   which then takes the gamepad's presses */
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

/* the host's samples of the walks, once they are there: whether they came whole */
static bool late_samples_arrive(const char *directory)
{
	unsigned int wait = port_link_test_milliseconds();
	while (!file_there(directory, "late-samples") && port_link_test_milliseconds() - wait < 30000)
		frames(200, NULL);
	char file[1024];
	path(file, directory, "late-samples");
	int size = port_link_test_read(file, &host_samples, sizeof(host_samples));
	int head = (int)(sizeof(host_samples) - sizeof(host_samples.samples));
	return size >= head && host_samples.count >= 0 && host_samples.count <= MAXIMUM_SAMPLES && size >= samples_size(&host_samples);
}

/* where the late client had the players, its own among them, beside where the
   host had them */
static void late_one_compares(long own, bool have)
{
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
}

/* the late client from its join to the end of its walk: true when it is in the
   game */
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
	bool have = late_samples_arrive(directory);
	check(have, "the host's samples arrive (late-samples)");
	late_one_compares(own, have);
	samples_by_clock = false;
	return true;
}

#endif
