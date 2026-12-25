/* port: the system link game test: a player who mutes another.
   full_house_test.cpp includes it too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_MUTE_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_MUTE_H

/* ---- muting (PORT_TEST_MUTE 1, with the voice) ----

   The game mutes one player for another by the mute list of the account
   the second is signed in with, which the online service keeps: the
   command (online_mutelist_add 0x58c10) does nothing without the service,
   so in a system link game, on a console too, nobody can be muted from a
   menu. The rule itself is the network code's, though: a copy marks who
   its players muted (voice_update_local_talker 0x541a0), sends the marks with its
   player's record, and neither of the two hears the other
   (voice_player_values_update 0x55990, voice_route_apply_port_state 0x57d60).
   So here the first client gets a list as the service would have given it, with
   the host's player on it. What a system link player can do is to turn the
   profile's voice output off, which the settings screen passes on by
   voice_set_port_state 0x54fc0: then the player hears nobody and nobody hears
   it.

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
bool voice_player_is_muted(long port, long bit);
dword voice_get_session_player_flags(long port);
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
	return voice_player_is_muted(a, b) || voice_player_is_muted(b, a);
}

/* the player's voice output is off, as this copy's game has it (what
   voice_player_has_disabled_voice 0x53b90 reads) */
static bool voice_is_off(long player)
{
	return (voice_get_session_player_flags(player) >> 1 & 1) != 0;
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

/* when the first part begins: one clock for all, and the host says it */
static unsigned int muting_begins(const char *directory)
{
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
	return begin;
}

/* what this copy heard in one part: since when, how many frames of talk it
   saw, and in how many the game took each player as talking */
struct s_mute_part
{
	s_voice_mark mark;
	long count;
	long shown[SAMPLED_PLAYERS];
};

/* a part's frames: everybody talks after a while, and is quiet again; false
   when this copy had no frame of it */
static bool muting_talk(unsigned int from, s_mute_part *heard)
{
	bool marked_yet = false;
	memset(heard, 0, sizeof(*heard));
	unsigned int now = 0;
	while (now < MUTE_SETTLE + MUTE_TALK + MUTE_LISTEN)
	{
		if (now >= MUTE_SETTLE && !marked_yet)
		{
			marked_yet = true;
			voice_mark(&heard->mark);
		}
		bool talking = now >= MUTE_SETTLE && now < MUTE_SETTLE + MUTE_TALK;
		port_voice_talk(0, talking);
		frame();
		pace();
		for (long i = 0; talking && i < SAMPLED_PLAYERS; i++)
			heard->shown[i] += voice_player_is_speaking(i);
		heard->count += talking;
		now = port_link_test_shared_milliseconds() - from;
	}
	port_voice_talk(0, 0);
	return marked_yet;
}

/* the marks of the part, and no others */
static void check_mute_marks(long part, const char *what, bool muter, dword all, long own, long host_player)
{
	long who_muted = NONE, muters = 0, off = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
		if (all & (1 << i))
		{
			if (i != host_player && voice_player_is_muted(i, host_player))
			{
				who_muted = i;
				muters++;
			}
			off += voice_is_off(i);
		}
	printf("%smuting part %ld, %s: this copy's player %ld, the host's %ld; %ld player(s) muted the host (%ld), %ld with the voice off\n", who,
		part, what, own, host_player, muters, who_muted, off);
	check(muters == (part == 0) && off == (part == 2), "mute: this copy's game has the marks of the part, and no others");
	check(part != 0 || (who_muted == own) == muter, "mute: and knows who muted the host");
}

static void check_mute_silence(const s_mute_part *part, dword all, long own)
{
	long right = 0, others = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (i == own || !(all & (1 << i)))
			continue;
		s_voice_heard heard;
		voice_since(&part->mark, i, &heard);
		bool silent = muted_pair(own, i) || voice_is_off(own) || voice_is_off(i);
		bool as_it_should = silent ? heard.frames == 0 && part->shown[i] == 0 :
			heard.frames * 10 > (unsigned int)(MUTE_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9 && part->shown[i] * 2 > part->count;
		printf("%s  player %ld: %s: heard %u frames of %d; the game took it as talking in %ld of %ld frames%s\n", who, i,
			silent ? "must be silent" : "must be heard", heard.frames, MUTE_TALK / PORT_VOICE_FRAME_MILLISECONDS, part->shown[i], part->count,
			as_it_should ? "" : " - NOT as it should be");
		others++;
		right += as_it_should;
	}
	check(others == members_expected - 1 && right == others,
		"mute: this copy hears nothing of who is muted for it or has muted it, and of who has the voice off, and hears all others");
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
	unsigned int begin = muting_begins(directory);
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
		s_mute_part heard;
		if (!muting_talk(from, &heard))
		{
			check(false, "mute: the copy had frames in every part");
			continue;
		}
		check_mute_marks(part, parts[part], muter, all, own, host_player);
		check_mute_silence(&heard, all, own);
	}
	if (muter)
		muted_in_the_map = host_player;
	frames(1000, NULL);
}

#endif
