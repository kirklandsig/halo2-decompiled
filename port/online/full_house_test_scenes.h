/* port: Tests how a full house fills its lobby and keeps playing when a
   machine leaves, goes to sleep or gets booted.
   Start at full_house in full_house_test.cpp, the only file that includes
   this one. PORT_TEST_SCENE selects the scene. only_joins runs the repeated
   joins. For a game, follow fill_the_lobby, lobby_to_the_map and then
   somebody_leaves. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_SCENES_H
#define PORT_ONLINE_FULL_HOUSE_TEST_SCENES_H

/* Lets the script put this copy's PC to sleep, and then shows for half a minute
   what became of its game. The script holds the program and takes its network away
   once the file NAME-tired is there. A gap of two seconds between two frames shows
   that it did. The copy waits a minute for that. */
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

/* Waits for each machine to write its file for the event named by what.
   Start at machine from and stop before machine to. The host is machine 0.
   All machines share one time limit in milliseconds. Return silently
   when it expires. */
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

/* how many are in the house */
struct s_house_size
{
	long members;
	long players;
};

/* Subtract one departing machine and all its local players from the expected counts. */
static void remove_member(s_house_size *size)
{
	size->members--;
	size->players -= locals;
}

/* the host makes the session and leaves its identifier for the others */
static void open_the_house(const char *directory)
{
	check(network_session_manager_host_system_link(), "a session is hosted (network_session_manager_host_system_link 0x591f0)");
	frames(1000, NULL);
	byte key[16];
	long key_index, local;
	char file[1024];
	path(file, directory, "hosting");
	check(network_session_get_key(session(), &house_id, key, &key_index, &local) &&
		port_link_test_write(file, &house_id, sizeof(house_id)) == 0, "the session has an identifier, and it is written");
}

/* a client waits for the host's word */
static void look_for_the_house(const char *directory)
{
	unsigned int start = port_link_test_milliseconds();
	char file[1024];
	path(file, directory, "hosting");
	while (!house_id_known && port_link_test_milliseconds() - start < 60000)
	{
		frames(100, NULL);
		house_id_known = port_link_test_read(file, &house_id, sizeof(house_id)) == sizeof(house_id);
	}
}

/* up to a minute for the other machines to come, and then every
   machine's guests; true when the lobby has everybody */
static bool fill_the_lobby(const char *directory, const s_house_size *size)
{
	unsigned int start = port_link_test_milliseconds();
	while (session()->member_count < size->members && port_link_test_milliseconds() - start < 60000)
		frames(100, NULL);
	if (locals > 1)
		sign_in_controllers(1, locals);
	bool full = wait_for_house_size(size->members, size->players);
	check(full, "the lobby has every machine and every player");
	session_status("the lobby");
	tell(directory, client_file("in-lobby"));
	return full;
}

/* Makes the host leave the lobby or game. Returns false on the host,
   which is done. The other copies adjust the expected counts and run
   frames for up to a minute while the session settles under a new leader.
   They return true even if time runs out. The caller checks the session. */
static bool the_leader_leaves(bool hosting, s_house_size *size, const char *what)
{
	if (hosting)
	{
		check(leave_the_house(), "the host is out of the session and at its main menu");
		frames(5000, NULL);
		return false;
	}
	remove_member(size);
	unsigned int start = port_link_test_milliseconds();
	while (!(session()->member_count == size->members &&
		(session()->state == _network_session_state_hosting || session()->state == _network_session_state_established)) &&
		port_link_test_milliseconds() - start < 60000)
	{
		frame();
		pace();
	}
	printf("%sthe leader left the %s: noticed after %u ms, session state %ld (5 leads), owner state %ld\n", who, what,
		port_link_test_milliseconds() - start, session()->state, g_session_lifecycle_state.state);
	return true;
}

/* the member that leaves the game, or whose PC sleeps, and then joins it again;
   false when it does not get back in */
static bool leave_and_come_back(const char *directory, long machines)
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
		return false;
	if (locals > 1)
		sign_in_controllers(1, locals);
	tell(directory, "back");
	return true;
}

/* the betrayer's copy, once its play has ended: a dialog says that it was booted
   and waits for A, and then the main menu comes. Nothing keeps it from joining the
   same game again: it does, and leaves by itself */
static void put_out_as_a_betrayer(const char *directory)
{
	unsigned int start = port_link_test_milliseconds();
	enum { BOOTED_DIALOG = 0xb9 };	/* session_lobby.cpp's _dialog_booted_from_session */
	const unsigned char a_button[8] = {255, 0, 0, 0, 0, 0, 0, 0}, none[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	bool told = false;
	step("this copy's player is put out of the game");
	tell(directory, client_file("booted"));
	while (port_link_test_milliseconds() - start < 60000 && !back_at_main_menu())
	{
		told = told || window_manager_window_has_dialog(_window_channel_dialog, k_window_channel_shared_window, BOOTED_DIALOG);
		port_gamepad_set_state(0, 0, told && port_link_test_milliseconds() % 1000 < 200 ? a_button : none, 0, 0, 0, 0);
		frame();
		pace();
	}
	house_pads_still();
	printf("%sout of the session and at the main menu after %u ms; session state %ld, owner state %ld\n", who,
		port_link_test_milliseconds() - start, session()->state, g_session_lifecycle_state.state);
	check(told, "a dialog tells the betrayer that it was booted");
	check(session()->state == _network_session_state_none && menu_is_loaded(), "and is at its main menu once A is pressed");
	frames(3000, NULL);
	if (join_the_house())
		check(leave_the_house(), "it joins again, and leaves");
	tell(directory, client_file("played"));
	tell(directory, client_file("done"));
}

/* Plays on while the member that left is away, and checks that the game goes on.
   It waits up to a minute for the session to lose that member and writes
   NAME-one-less, for which the leaver waits. Then it plays until the file "back" is
   there or the game is over, for two minutes at most. members counts the one that
   left too. */
static void play_on_without_one(const char *directory, long members)
{
	enum { PLAY_TICK_THRESHOLD = 3 * 30 };	/* more than three seconds of game time */
	long before = game_ticks();
	unsigned int start = port_link_test_milliseconds();
	while (session()->member_count != members - 1 && port_link_test_milliseconds() - start < 60000)
	{
		house_pads(port_link_test_milliseconds() - start);
		frame();
		pace();
	}
	printf("%sa member left: noticed after %u ms\n", who, port_link_test_milliseconds() - start);
	check(session()->member_count == members - 1 && g_session_lifecycle_state.state == _session_manager_state_in_game, "the game goes on without the member that left");
	tell(directory, client_file("one-less"));
	start = port_link_test_milliseconds();
	while (!file_there(directory, "back") && g_session_lifecycle_state.state == _session_manager_state_in_game && port_link_test_milliseconds() - start < 120000)
	{
		if (session()->member_count == members - 1 && port_link_test_milliseconds() - start > 2000)
			objective_stayed &= voice_get_player_mask();
		house_pads(port_link_test_milliseconds() - start);
		frame();
		if (objective_looks())
			objective_frame();
		pace();
	}
	check(game_ticks() > before + PLAY_TICK_THRESHOLD, "the game's time goes on");
}

/* Checks that this copy has a connection to every other member. Two clients say
   nothing to each other in a game, so it could go on without one, until the host
   leaves */
static void check_connections(void)
{
	const c_network_game_session *s = session();
	bool connected = true;
	for (long i = 0; i < s->member_count; i++)
	{
		const s_network_session_member_state *member = &s->member_states[i];
		if (i != s->local_member_index)
			connected = connected && member->has_channel &&
				(s->observer->channels[member->channel_index].flags & _network_observer_channel_connected_flag);
	}
	check(connected, "this copy is connected to every other member of the session");
}

/* the game after somebody left or came back. stayed: this copy was in it all the
   time, and its players keep their points */
static void play_again(const char *directory, long players, bool stayed)
{
	reset_play_records();
	objective_anew(stayed);
	play_the_house(SECOND_PLAY);
	check_connections();
	house_voice_report();
	finish_play_report(directory, players);
	objective_ends(directory);
}

/* scene 4, in place of a game: every client joins the host and leaves it, again
   and again */
static void only_joins(const char *directory, bool hosting, long machines, unsigned int milliseconds)
{
	if (hosting)
	{
		wait_for_files(directory, "done", 1, machines, milliseconds + 60000);
		check(wait_for_house_size(1, locals), "the host is alone in its session at the end");
		return;
	}
	join_again_and_again(milliseconds);
	tell(directory, client_file("done"));
}

/* Runs the enabled lobby voice and mute tests, handles a departing host
   and starts the game on the current host. Returns true when this copy
   enters the game and loads the map. Returns false if this copy leaves
   the lobby as host or the game and map are not ready within a minute. */
static bool lobby_to_the_map(const char *directory, bool hosting, bool last, s_house_size *size, long map_id, const char *map_path)
{
	house_voice_in_the_lobby(directory, hosting, size->members);
	house_muting_in_the_lobby(directory, hosting);
	frames(3000, NULL);
	if (scene == SCENE_LOBBY)
	{
		if (!the_leader_leaves(hosting, size, "lobby"))
			return false;
		check(wait_for_house_size(size->members, size->players), "the lobby goes on without the machine that left");
		frames(5000, NULL);
	}
	if (port_link_test_setting_number("PORT_TEST_LACKS", 0))
		one_lacks_the_map(map_id, map_path, last);
	if (leads())
		start_the_game(map_id, map_path);
	return into_the_map(60000);
}

/* the scene's own part, after the first play: somebody leaves, sleeps or is
   booted, and the others play on. False on a copy that is done */
static bool somebody_leaves(const char *directory, bool hosting, bool last, long machines, s_house_size *size)
{
	bool stayed = true;
	if (scene == SCENE_CLIENT_LEAVES || scene == SCENE_SLEEPS)
	{
		stayed = !last;
		if (!last)
			play_on_without_one(directory, size->members);
		else if (!leave_and_come_back(directory, machines))
			return false;
		check(wait_for_house_size(size->members, size->players), "the member that left is back with its players");
	}
	else if (scene == SCENE_HOST_LEAVES)
	{
		if (!the_leader_leaves(hosting, size, "game"))
			return false;
		check(wait_for_house_size(size->members, size->players) && g_session_lifecycle_state.state == _session_manager_state_in_game,
			"the game goes on without the host that left");
		/* a client's world joins the new host's before its players have units */
		frames(8000, NULL);
	}
	else if (scene == SCENE_BOOT)
	{
		if (g_session_lifecycle_state.state != _session_manager_state_in_game)
		{
			put_out_as_a_betrayer(directory);
			return false;
		}
		remove_member(size);
		check(wait_for_house_size(size->members, size->players), "the betrayer's machine is out of the game, and the others are in it");
	}
	else
		return true;
	play_again(directory, size->players, stayed);
	return true;
}

#endif
