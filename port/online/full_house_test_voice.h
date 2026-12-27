/* port: Tests voice in the full house when PORT_TEST_VOICE is 1.
   Start at house_voice_in_the_lobby for the lobby test. For play in the
   map, see s_house_turn here and house_voice_frame in full_house_test_voice_map.h.
   full_house_test.cpp and full_house_plans_test.cpp include this file.

   The headset's frames carry numbers (online_host.h), so a copy knows how
   many of a talker's frames came. In the lobby the talkers take turns, in
   the order of their player slots, which is the same on every copy, and
   everybody else must hear more than nine in ten of each one's frames, less
   what the network loses; then all talk at once, as a full house does.

   In the map one talks at a time, or two with four or more talkers. The game
   sends a live player's voice to those within its reach
   (voice_player_settings_update_proximity 0x57080), and between two that are
   dead on the same side at any distance (voice_player_settings_get_game_recipients 0x56bd0). So
   each copy uses the positions it sees to estimate how long a talker is
   surely in reach of a local player and how long it may be in reach.
   house_turn_ends checks how much speech arrives against those estimates.
   It allows for timing differences and lost frames. The turns use the
   shared clock because the game clock starts over when a copy joins a
   new host's world. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_VOICE_H
#define PORT_ONLINE_FULL_HOUSE_TEST_VOICE_H

bool voice_player_is_alive(long player_index);
long voice_read_enabled_mask(void);

/* milliseconds */
enum
{
	/* in the lobby: a talker talks for so long in a turn of its own, and then all of them together */
	HOUSE_TURN_TALK = 1500,
	HOUSE_TURN = 2300,
	HOUSE_CROWD_TALK = 4000,
	HOUSE_CROWD = 5500,

	/* in the map: a turn, and in it the talk of its two */
	HOUSE_MAP_TURN = 6000,
	HOUSE_MAP_QUIET = 500,	/* the talk begins so long into the turn */
	HOUSE_MAP_TALK = 4000,
	HOUSE_MAP_LATE = 400,	/* a copy that looks for the first time later than this into a turn does not judge it */
	HOUSE_MAP_FROM = 5000,	/* nor one it first sees sooner than this into its play */
	HOUSE_RADIO_EARLY = 300,	/* the white button goes down so long before the first word, */
	HOUSE_RADIO_LATE = 200,		/* and up so long after the last */
	HOUSE_SURE_AFTER = 500,	/* in reach for so long: the frames come by now */
	HOUSE_MAYBE_AFTER = 1000	/* out of reach for so long: none comes any more */
};
static const real HOUSE_EDGE = 1.5f;	/* a runner covers half of it in the time a frame takes */

static bool house_talks;		/* PORT_TEST_VOICE */
static long house_talkers[PLAYERS];	/* the players with a headset, in their slots' order */
static long house_talker_count;
static long house_own_talker = NONE;
static unsigned int house_clock;	/* when the talk in the lobby began: the turns in the map count from it */
static unsigned int house_play_from;	/* when this copy's play began */

/* a turn in the map, and what this copy saw of its two talkers */
struct s_house_turn
{
	long turn;
	long talker[2];
	port_voice_heard mark[2];
	unsigned int sure_since[2];	/* the talker has been surely in reach since then, or 0 */
	unsigned int sure[2];	/* milliseconds of speech after the talker stays surely in reach long enough */
	unsigned int maybe[2];	/* milliseconds when speech may arrive, including quiet time */
	unsigned int last;
	bool radio;		/* the talkers hold the white button (a game of teams, every second turn) */
	bool cut[2];		/* the talker was dead at some point in the turn */
	bool mate[2];		/* one of this copy's players is of the talker's team */
	bool near[2];		/* the talker was, or may have been, in reach without the radio */
	real least[2];		/* and came so near at the nearest, by this copy's places */
};
static s_house_turn house_turn;
static unsigned int house_maybe_until[PLAYERS];	/* by player: so long its talk may still come here, whoever's turn it is */
static bool house_turn_known;	/* house_turn is the turn under way */
static bool house_turn_on;	/* and this copy judges it */
static long house_turns_judged;		/* includes turns where no speech arrived */
static unsigned int house_loss_allowance;	/* so many frames of a turn may be lost (--loss: datagrams get lost) */
static long house_turns_near;		/* of the turns judged those with the talker surely in reach for half a second and more, */
static long house_turns_far;		/* with the talker never in reach, */
static long house_turns_radio;		/* and with a talker of the own team heard by radio alone, never near */
static bool house_radio_down;		/* this copy's first gamepad holds the white button now */
static long house_turns_wrong;		/* turns with too much or too little speech, or with changed or out-of-order frames */
static unsigned int house_ms_sure, house_ms_heard, house_ms_far_heard;	/* of all turns: surely in reach; heard; heard of a talker never in reach */

/* how many of a talker's frames came with a good check word since its mark,
   and how many came changed or late */
static void house_talk_since(const port_voice_heard *then, long talker, unsigned int *frames, unsigned int *spoiled)
{
	port_voice_heard now;
	memset(&now, 0, sizeof(now));
	port_voice_heard_from((unsigned int)talker, &now);
	*frames = now.frames - then->frames;
	*spoiled = now.unknown - then->unknown + (now.out_of_order - then->out_of_order);
}

/* what came of a talker so far, to count from; its next frame begins a new run */
static void house_mark(long talker, port_voice_heard *mark)
{
	port_voice_heard_anew((unsigned int)talker);
	port_voice_heard_from((unsigned int)talker, mark);
}

/* frames until the clock that every copy shares has come so far */
static void house_frames_until(unsigned int clock)
{
	while ((int)(port_link_test_shared_milliseconds() - clock) < 0)
	{
		frame();
		pace();
	}
}

/* who has a headset now; the mask of them all */
static dword house_find_talkers(void)
{
	dword talkers = (dword)voice_read_enabled_mask() & voice_get_player_mask();
	house_talker_count = 0;
	house_own_talker = NONE;
	for (long i = 0; i < PLAYERS; i++)
		if (talkers & (1 << i))
		{
			house_talkers[house_talker_count++] = i;
			if (voice_get_local_player_mask() & (1 << i))
				house_own_talker = i;
		}
	return talkers;
}

/* until this copy's game has every headset and counts every machine as
   connected (the members its voice goes to), or 15 seconds pass */
static void house_wait_for_headsets(long machines)
{
	dword everyone = (1 << machines) - 1, talkers = 0;
	unsigned int start = port_link_test_milliseconds();
	do
	{
		frame();
		pace();
		talkers = house_find_talkers();
	}
	while ((house_talker_count != machines || ((dword)voice_get_connected_members() & everyone) != everyone) &&
		port_link_test_milliseconds() - start < 15000);
	printf("%svoice: %ld player(s) with a headset (%04lx), this copy's %ld, %ld machine(s), after %u ms\n", who, house_talker_count,
		(unsigned long)talkers, house_own_talker, machines, port_link_test_milliseconds() - start);
	check(house_talker_count == machines && house_own_talker != NONE, "voice: this copy's game has the headset of every machine");
}

/* the clock at which the talk begins, which the host tells the others after
   waiting up to 30 seconds for all to be ready; or 0 */
static unsigned int house_agree_when(const char *directory, bool hosting, long machines)
{
	char file[1024];
	unsigned int begin = 0, start;
	tell(directory, client_file("voice-ready"));
	path(file, directory, "voice-from");
	if (hosting)
	{
		wait_for_files(directory, "voice-ready", 0, machines, 30000);
		begin = port_link_test_shared_milliseconds() + 1500;
		check(port_link_test_write(file, &begin, sizeof(begin)) == 0, "voice: the host says when the talk begins");
	}
	start = port_link_test_milliseconds();
	while (!begin && port_link_test_milliseconds() - start < 45000)
	{
		frame();
		pace();
		if (port_link_test_read(file, &begin, sizeof(begin)) != sizeof(begin))
			begin = 0;
	}
	check(begin != 0, "voice: every copy knows when");
	return begin;
}

/* gives each talker a turn in the lobby and checks that this copy hears each
   of the others. Returns how many of their frames came changed or late. */
static unsigned int house_talk_in_turns(unsigned int begin, long machines)
{
	const int whole = HOUSE_TURN_TALK / PORT_VOICE_FRAME_MILLISECONDS;
	long heard = 0, others = 0;
	unsigned int least = ~0u, spoiled_in_all = 0;
	for (long k = 0; k < house_talker_count; k++)
	{
		unsigned int from = begin + (unsigned int)k * HOUSE_TURN, frames_heard, spoiled;
		bool mine = house_talkers[k] == house_own_talker;
		port_voice_heard mark;
		house_frames_until(from);
		house_mark(house_talkers[k], &mark);
		port_voice_talk(0, mine);
		house_frames_until(from + HOUSE_TURN_TALK);
		port_voice_talk(0, 0);
		house_frames_until(from + HOUSE_TURN - 100);
		if (mine)
			continue;
		house_talk_since(&mark, house_talkers[k], &frames_heard, &spoiled);
		others++;
		spoiled_in_all += spoiled;
		if (frames_heard < least)
			least = frames_heard;
		if ((frames_heard + house_loss_allowance) * 10 > (unsigned int)whole * 9)
			heard++;
		else
			printf("%svoice: player %ld alone: %u frames came of %d\n", who, house_talkers[k], frames_heard, whole);
	}
	printf("%svoice in the lobby, one after another: %ld of %ld others heard, %u frames of %d at the least\n", who, heard, others,
		others ? least : 0, whole);
	check(others == machines - 1 && heard == others, "voice: in the lobby this copy hears every other talker (more than nine in ten frames, but for what the network loses)");
	return spoiled_in_all;
}

/* Makes everyone talk at once and checks that this copy hears at least
   one frame from every other talker. Returns the total number of their
   frames that arrive changed or out of order. */
static unsigned int house_talk_together(unsigned int from)
{
	port_voice_heard marks[PLAYERS];
	unsigned int came[PLAYERS], spoiled_in_all = 0;
	long count = 0;
	house_frames_until(from);
	for (long k = 0; k < house_talker_count; k++)
		house_mark(house_talkers[k], &marks[k]);
	port_voice_talk(0, 1);
	house_frames_until(from + HOUSE_CROWD_TALK);
	port_voice_talk(0, 0);
	house_frames_until(from + HOUSE_CROWD);
	for (long k = 0; k < house_talker_count; k++)
	{
		unsigned int spoiled, frames_heard;
		if (house_talkers[k] == house_own_talker)
			continue;
		house_talk_since(&marks[k], house_talkers[k], &frames_heard, &spoiled);
		spoiled_in_all += spoiled;
		/* into its place in came, which goes from the fewest to the most */
		long at = count++;
		for (; at > 0 && came[at - 1] > frames_heard; at--)
			came[at] = came[at - 1];
		came[at] = frames_heard;
	}
	if (count)
		printf("%svoice in the lobby, all %ld at once: of each other's %d frames %u came at the least, %u in the middle, %u at the most\n", who,
			house_talker_count, HOUSE_CROWD_TALK / PORT_VOICE_FRAME_MILLISECONDS, came[0], came[count / 2], came[count - 1]);
	check(count > 0 && came[0] > 0, "voice: with everybody talking at once this copy hears each of them");
	return spoiled_in_all;
}

static void house_voice_in_the_lobby(const char *directory, bool hosting, long machines)
{
	if (!house_talks)
		return;
	step("voice: the talkers take turns in the lobby");
	house_wait_for_headsets(machines);
	unsigned int begin = house_agree_when(directory, hosting, machines), spoiled;
	if (!begin)
		return;
	house_clock = begin;
	spoiled = house_talk_in_turns(begin, machines);
	spoiled += house_talk_together(begin + (unsigned int)house_talker_count * HOUSE_TURN);
	check(spoiled == 0, "voice: no frame comes changed or after a later one");
}

#endif
