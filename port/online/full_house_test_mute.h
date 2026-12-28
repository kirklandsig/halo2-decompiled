/* port: muting where several players share a PC, in the full house
   (PORT_TEST_MUTE 1, with the talk). full_house_test.cpp includes this file
   and nothing else does.

   The first player of each PC has the headset; its guests hear the others on
   the speakers, which everybody at that PC hears. The game's rule
   (voice_route_apply_port_output 0x57d60): of two players of whom one has
   muted the other neither hears the other; and a talker that anybody at the
   PC has muted does not come from its speakers. A talker's frames go to the
   PC as long as one player there may hear them (voice_recipient_masks_update
   0x55990), so what the headset and the speakers leave out is decided there.

   Three parts in the lobby, each with every headset talking at once: the
   first client's own player mutes the host's; then its first guest does, and
   its player hears the host again; then nobody. The list of the online account
   is written as the service would have given it (mute_list,
   system_link_game_test_mute.h). Every copy holds what its headset and its
   speakers did with each talker against the rule, by the marks its own game
   has. The first mute is made once more for the map, where the turns of talk
   are judged by it too (house_voice_frame). */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_MUTE_H
#define PORT_ONLINE_FULL_HOUSE_TEST_MUTE_H

enum
{
	HOUSE_MUTE_PARTS = 3,
	HOUSE_MUTE_LEAD_MS = 1500,
	HOUSE_MUTE_TIMEOUT_MS = 15000
};
static bool house_mutes;	/* PORT_TEST_MUTE */

/* Returns true if this copy has a headset and neither player has muted the other. */
static bool mute_headset_plays(long talker)
{
	return house_own_talker != NONE && !muted_pair(house_own_talker, talker);
}

/* The speakers play a talker if a guest can hear them and nobody here has muted them. */
static bool mute_speakers_play(long talker)
{
	dword here = voice_get_local_player_mask();
	bool plays = false;
	for (long i = 0; i < PLAYERS; i++)
	{
		if (!(here >> i & 1))
			continue;
		if (voice_player_is_muted(i, talker))
			return false;
		plays = plays || (i != house_own_talker && !muted_pair(i, talker));
	}
	return plays;
}

/* on the first client: the mute of a part, by its player in part 0, by its
   guest in part 1, by nobody in part 2 */
static void house_mute(long part, long host_player)
{
	for (long controller = 0; controller < 2; controller++)
		mute_list(part == controller ? host_player : NONE, controller);
	frame();
	mute_list_read(0);
	mute_list_read(1);
}

/* Share the start time for the three parts, returning 0 on timeout.
   The 15 seconds include file setup. Unlike the voice turns, muting needs
   no readiness files, and the caller checks the time and host player together. */
static unsigned int house_mute_from(const char *directory, bool hosting)
{
	char file[1024];
	unsigned int begin = 0, waited = port_link_test_milliseconds();
	path(file, directory, "mute-from");
	if (hosting)
	{
		begin = port_link_test_shared_milliseconds() + HOUSE_MUTE_LEAD_MS;
		check(port_link_test_write(file, &begin, sizeof(begin)) == 0, "mute: the host says when");
	}
	while (!begin && port_link_test_milliseconds() - waited < HOUSE_MUTE_TIMEOUT_MS)
	{
		frame();
		pace();
		if (port_link_test_read(file, &begin, sizeof(begin)) != sizeof(begin))
			begin = 0;
	}
	return begin;
}

/* what a copy had of a part: each talker's frames before it, and the looks at
   the speakers, in all and those that had the talker on them */
struct s_house_mute_part
{
	port_voice_heard mark[PLAYERS];
	long looks, loud[PLAYERS];
};

/* everybody talks from FROM on, by the shared clock */
static void house_mute_talk(unsigned int from, s_house_mute_part *seen)
{
	memset(seen, 0, sizeof(*seen));
	for (long k = 0; k < house_talker_count; k++)
		house_mark(house_talkers[k], &seen->mark[house_talkers[k]]);
	port_voice_talk(0, 1);
	while ((int)(port_link_test_shared_milliseconds() - (from + MUTE_TALK)) < 0)
	{
		frame();
		pace();
		if ((int)(port_link_test_shared_milliseconds() - (from + MUTE_LISTEN)) < 0)
			continue;		/* Give the first speech time to arrive before checking the speakers. */
		seen->looks++;
		for (long k = 0; k < house_talker_count; k++)
			seen->loud[house_talkers[k]] += port_voice_speakers_on((unsigned int)house_talkers[k]) != 0;
	}
	port_voice_talk(0, 0);
	house_frames_until(from + MUTE_TALK + MUTE_LISTEN);
}

/* Returns true if both the headset and the speakers follow the mute rule.
   When the headset should play the talker, the frames played plus the
   loss allowance must exceed 90 percent of the expected frames.
   When the speakers should play the talker, the talker must be on in
   more than 90 percent of the speaker checks. An output that should
   be silent must never play the talker. */
static bool house_mute_is_right(long part, const char *words, long talker, const s_house_mute_part *seen)
{
	const unsigned int most = MUTE_TALK / PORT_VOICE_FRAME_MILLISECONDS;
	const port_voice_heard *then = &seen->mark[talker];
	bool headset = mute_headset_plays(talker), speakers = mute_speakers_play(talker);
	port_voice_heard now;
	memset(&now, 0, sizeof(now));
	port_voice_heard_from((unsigned int)talker, &now);
	unsigned int came = now.frames - then->frames, played = came - (now.off[0] - then->off[0]);
	bool good = (headset ? (played + house_loss_allowance) * 10 > most * 9 : played == 0) &&
		(speakers ? seen->loud[talker] * 10 > seen->looks * 9 : seen->loud[talker] == 0);
	printf("%smuting with guests, part %ld, %s: player %ld: %u frames came of %u, the headset played %u (%s), the speakers had it in %ld of %ld "
		"looks (%s)%s\n", who, part, words, talker, came, most, played, headset ? "is to" : "is not to", seen->loud[talker], seen->looks,
		speakers ? "are to" : "are not to", good ? "" : " - NOT as it should be");
	return good;
}

/* the three parts in the lobby */
static void house_muting_in_the_lobby(const char *directory, bool hosting)
{
	static const char *const parts[HOUSE_MUTE_PARTS] = {"the first client's player mutes the host's", "its guest does", "nobody does"};
	if (!house_mutes)
		return;
	step("voice: muting with guests in the lobby");
	bool muter = original_machine == 1;
	/* which talker is the host's player */
	house_find_talkers();
	s_network_session_player *players = (s_network_session_player *)voice_get_players();
	long host_player = NONE;
	for (long k = 0; players && k < house_talker_count; k++)
		if (players[house_talkers[k]].member_index == voice_get_host_member())
			host_player = house_talkers[k];
	unsigned int begin = house_mute_from(directory, hosting);
	check(begin != 0 && host_player != NONE, "mute: every copy knows when, and which player is the host's");
	if (!begin || host_player == NONE)
		return;
	for (long part = 0; part < HOUSE_MUTE_PARTS; part++)
	{
		unsigned int from = begin + (unsigned int)part * MUTE_PART;
		house_frames_until(from);
		if (muter)
			house_mute(part, host_player);
		house_frames_until(from + MUTE_SETTLE);
		s_house_mute_part seen;
		house_mute_talk(from + MUTE_SETTLE, &seen);
		long right = 0, others = 0, silent = 0;
		for (long k = 0; k < house_talker_count; k++)
		{
			long talker = house_talkers[k];
			if (talker == house_own_talker)
				continue;
			others++;
			right += house_mute_is_right(part, parts[part], talker, &seen);
			silent += !mute_headset_plays(talker) || !mute_speakers_play(talker);
		}
		check(others == house_talker_count - 1 && right == others, "mute: with guests, the headset and the speakers play each talker by the game's rule");
		/* a guest has no headset to talk with, so its mute takes nobody's voice from the host */
		if (muter || hosting)
			check((silent > 0) == (part < (muter ? 2 : 1)), "mute: and somebody is silent here while one of the two is muted, and nobody after it");
	}
	if (muter)
		house_mute(0, host_player);
	frames(MUTE_SETTLE, NULL);
}

#endif
