/* port: Tests who can hear whom in a system link lobby when a player mutes
   another player or turns voice output off. Start at voice_muting_in_the_lobby.
   The first client saves the host's player number so it can mute the host
   again in the map. full_house_test.cpp includes this file too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_MUTE_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_MUTE_H

#include "online_mutelist.h"

/* ---- muting (PORT_TEST_MUTE 1, with the voice) ----

   The game keeps no list of muted players of its own: it reads the one of the
   account a player is signed in with, and the menu's command works only with the
   online service (online_mutelist_add 0x58c10). So in a system link game nobody
   can be muted from a menu, just as on a console. What follows from a list is the
   network code's, though. A copy marks whom its players muted
   (voice_update_local_talker 0x541a0), the marks go to the others with its
   player's record, and neither of the two hears the other
   (voice_recipient_masks_update 0x55990, voice_route_apply_port_output 0x57d60).
   So the first client gets a list here, as the service would have given it, with
   the host's player on it.

   What a system link player can do is to turn the profile's voice output off
   (voice_set_port_output 0x54fc0). Then it hears nobody and nobody hears it.

   Four parts in the lobby, each with every copy talking at once: the host muted,
   the list empty again, the client's voice output off, and on again. For the
   turns in the map the host is muted once more. */

#include "network_player_limits.h"
#include "network_voice_state.h"

bool voice_player_is_muted(long listener_player, long talker_player);
dword voice_get_session_player_flags(long player_index);
void voice_set_port_output(long controller_index, long output);
long voice_get_host_member(void);
void *voice_get_players(void);

/* the parts, and a part's milliseconds */
enum
{
	MUTE_HOST,		/* the first client mutes the host */
	MUTE_NOBODY,
	MUTE_OUTPUT_OFF,	/* the first client's voice output is off */
	MUTE_OUTPUT_ON,
	MUTE_PARTS,

	MUTE_START_DELAY_MS = 1000,
	MUTE_START_TIMEOUT_MS = 10000,
	MUTE_SETTLE = 3000,	/* until every copy has the marks: they come with the players' records, up to two seconds later */
	MUTE_TALK = 2500,
	MUTE_LISTEN = 1000,
	MUTE_GAP_MS = 500,	/* from the end of listening to the next part */
	MUTE_PART = MUTE_SETTLE + MUTE_TALK + MUTE_LISTEN + MUTE_GAP_MS
};
static bool mute_asked;
static long muted_in_the_map = NONE;	/* on the first client: the host's player */

/* whether one of two players muted the other, as this copy's game has it */
static bool muted_pair(long a, long b)
{
	return voice_player_is_muted(a, b) || voice_player_is_muted(b, a);
}

/* whether a player's voice output is off, as this copy's game has it */
static bool voice_is_off(long player)
{
	return (voice_get_session_player_flags(player) >> _voice_player_turned_off_bit & 1) != 0;
}

/* Sets the controller's mute list to contain just player, or clears it
   if player is NONE. The game reads the list in the next frame only
   if the local player has a signed-in account. This function sets the
   local controller's account flag. The caller must call mute_list_done
   for the same controller after that frame to clear the flag. */
static void set_mute_list(long player, long controller = 0)
{
	s_network_session_player *players = (s_network_session_player *)voice_get_players();
	g_player_slots[controller].live = true;
	memset(g_online_mutelist_globals.users[controller], 0, sizeof(g_online_mutelist_globals.users[0]));
	g_online_mutelist_globals.user_counts[controller] = 0;
	if (player != NONE && players)
	{
		/* a player's record begins with its account's number, as a list's entry does */
		memcpy(&g_online_mutelist_globals.users[controller][0], &players[player], sizeof(XUID));
		g_online_mutelist_globals.user_counts[controller] = 1;
	}
}

/* Clears the controller's account flag, which set_mute_list set. Call it once the
   game has read the list. The mute marks stay. While the flag is set the game
   checks whether the account may talk. Without the flag there is no such check,
   and a system link player can talk (voice_port_can_talk 0x536b0) */
static void mute_list_done(long controller = 0)
{
	g_player_slots[controller].live = false;
}

/* Returns the player number if exactly one bit is set in the mask and it
   is one of bits 0 through 15. Otherwise returns NONE. */
static long only_bit(dword mask)
{
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		if (mask & (1 << i))
			return mask == (dword)(1 << i) ? i : NONE;
	return NONE;
}

/* Returns the shared start time for lobby muting, or zero on timeout.
   The host writes the time to this game's mute-from file. The ten-second
   wait starts after file setup. house_mute_from includes setup in its
   timeout and leaves the final check to its caller. */
static unsigned int muting_begins(const char *directory)
{
	char file[1024];
	unsigned int begin = 0;
	path(file, directory, numbered("mute-from"));
	if (this_is_the_host())
	{
		begin = port_link_test_shared_milliseconds() + MUTE_START_DELAY_MS;
		check(port_link_test_write(file, &begin, sizeof(begin)) == 0, "mute: the host says when");
	}
	unsigned int waited = port_link_test_milliseconds();
	while (!begin && port_link_test_milliseconds() - waited < MUTE_START_TIMEOUT_MS)
	{
		frame();
		pace();
		if (port_link_test_read(file, &begin, sizeof(begin)) != sizeof(begin))
			begin = 0;
	}
	check(begin != 0, "mute: every copy knows when");
	return begin;
}

/* what this copy heard in one part */
struct s_mute_part
{
	s_voice_mark mark;		/* as the talk began */
	long count;			/* the game's frames while everybody talked */
	long shown[SAMPLED_PLAYERS];	/* and in how many of them it took each player as talking */
};

/* the frames of a part, which begins at from: MUTE_SETTLE of silence, the talk,
   and the listen. False when this copy had no frame after the silence */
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

/* Checks how many players mute the host and how many have voice output
   off on this copy. Exactly one player mutes the host in MUTE_HOST.
   Exactly one has voice output off in MUTE_OUTPUT_OFF. Each count
   must be zero in every other part.
   In MUTE_HOST it also checks that this copy's player mutes the host
   if and only if this copy is the first client.
   muter says whether this is the first client. all is the player mask.
   own and host_player identify this copy's player and the host's player. */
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
	check(muters == (part == MUTE_HOST) && off == (part == MUTE_OUTPUT_OFF), "mute: this copy's game has the marks of the part, and no others");
	check(part != MUTE_HOST || (who_muted == own) == muter, "mute: and knows who muted the host");
}

/* Checks that this copy heard every other player that the marks let it hear, and
   nothing of the rest. A player counts as heard if more than nine tenths of its
   voice frames came and the game took it as talking in more than half of the
   game's frames */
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
			more_than_nine_tenths(heard.frames, MUTE_TALK) && part->shown[i] * 2 > part->count;
		printf("%s  player %ld: %s: heard %u frames of %d; the game took it as talking in %ld of %ld frames%s\n", who, i,
			silent ? "must be silent" : "must be heard", heard.frames, MUTE_TALK / PORT_VOICE_FRAME_MILLISECONDS, part->shown[i], part->count,
			as_it_should ? "" : " - NOT as it should be");
		others++;
		right += as_it_should;
	}
	check(others == members_expected - 1 && right == others,
		"mute: this copy hears nothing of who is muted for it or has muted it, and of who has the voice off, and hears all others");
}

/* Runs the four parts in the lobby and checks each one. The host and the clients
   all call it. It does nothing without PORT_TEST_VOICE and PORT_TEST_MUTE.
   In each part the first client sets its mute list or its voice output, and then
   everybody talks. At the end the first client keeps the host's player in
   muted_in_the_map, for the turns in the map */
static void voice_muting_in_the_lobby(const char *directory)
{
	static const char *const parts[MUTE_PARTS] = {"the first client mutes the host", "nobody is muted", "the first client's voice output is off",
		"and on again"};
	if (!voice_asked || !mute_asked)
		return;
	step("voice: muting in the lobby");

	/* who is who */
	bool muter = !this_is_the_host() && port_link_test_setting_number("PORT_TEST_CLIENT", 1) == 1;
	dword all = voice_get_player_mask();
	long own = only_bit(voice_get_local_player_mask()), host_member = voice_get_host_member(), host_player = NONE;
	s_network_session_player *players = (s_network_session_player *)voice_get_players();
	for (long i = 0; players && i < SAMPLED_PLAYERS; i++)
		if ((all & (1 << i)) && players[i].member_index == host_member)
			host_player = i;
	check(own != NONE && host_player != NONE, "mute: this copy knows its own player and the host's");
	if (own == NONE || host_player == NONE)
		return;

	/* each part: the first client does what is its to do, and everybody talks */
	unsigned int begin = muting_begins(directory);
	long output_before = g_voice_globals.port_outputs[0];
	for (long part = 0; begin && part < MUTE_PARTS; part++)
	{
		unsigned int from = begin + (unsigned int)part * MUTE_PART;
		while ((int)(port_link_test_shared_milliseconds() - from) < 0)
		{
			frame();
			pace();
		}
		if (muter && part < MUTE_OUTPUT_OFF)
		{
			set_mute_list(part == MUTE_HOST ? host_player : NONE);
			frame();
			mute_list_done();
		}
		if (muter && part >= MUTE_OUTPUT_OFF)
			voice_set_port_output(0, part == MUTE_OUTPUT_OFF ? (long)_voice_output_off : output_before);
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
