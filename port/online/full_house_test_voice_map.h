/* port: Check how much speech reaches each copy during play in a full house.
   Start at house_voice_frame for each frame and house_turn_ends for the checks.
   full_house_test_voice.h describes the turns. full_house_test.cpp and
   full_house_plans_test.cpp include this file. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_VOICE_MAP_H
#define PORT_ONLINE_FULL_HOUSE_TEST_VOICE_MAP_H

enum
{
	HOUSE_TURN_SHORTFALL_MS = 200,
	HOUSE_TURN_EXCESS_MS = 400,
	HOUSE_TURN_MIN_REACH_MS = 500	/* to count a nearby or radio turn */
};

static const real HOUSE_DISTANCE_LIMIT = 1000.0f;	/* nearest distance reported if no closer pair was measured */

/* On nonradio turns only the speakers should play nearby speech. The test
   compares received frames with frames excluded from the first headset. */
static long house_turns_with_unexpected_headset_frames;

/* Returns how many of the talker's frames came while the game had the talker off this
   copy's first headset: muted, or near by and for the speakers alone. */
static unsigned int house_frames_off(long talker)
{
	return voice_heard_now(talker).off[0];
}

/* Checks each other talker separately at the end of a turn.
   This copy must hear at least nine tenths of the time the talker is
   surely in reach, less 200 ms and the allowance for network losses.
   It may hear at most 400 ms more than the time the talker may be in reach.
   If that time is zero, house_voice_report requires silence.
   Any changed or out-of-order frame fails the check. */
static void house_turn_ends(void)
{
	for (int t = 0; house_turn_judged && t < 2; t++)
	{
		long talker = house_turn.talker[t];
		unsigned int frames_heard, spoiled;  /* spoiled counts frames even when the log gives received speech in ms */
		if (talker == NONE || talker == house_own_talker)
			continue;
		house_talk_since(&house_turn.mark[t], talker, &frames_heard, &spoiled);
		unsigned int heard = frames_heard * PORT_VOICE_FRAME_MILLISECONDS, sure = house_turn.sure[t], maybe = house_turn.maybe[t];
		unsigned int shortfall_ms = house_loss_allowance * PORT_VOICE_FRAME_MILLISECONDS + HOUSE_TURN_SHORTFALL_MS;
		bool right = (heard + shortfall_ms) * 10 >= sure * 9 && heard <= maybe + HOUSE_TURN_EXCESS_MS && spoiled == 0;
		bool long_enough = sure >= HOUSE_TURN_MIN_REACH_MS;
		house_turns_judged++;
		house_turns_near += long_enough;
		house_turns_far += maybe == 0;
		house_turns_radio += house_turn.radio && house_turn.mate[t] && !house_turn.near[t] && long_enough && heard > 0;
		house_turns_wrong += !right;
		house_ms_sure += sure;
		house_ms_heard += heard;
		if (maybe == 0)
			house_ms_far_heard += heard;
		if (!house_turn.radio && house_frames_off(talker) - house_turn.mark[t].off[0] != frames_heard)
			house_turns_with_unexpected_headset_frames++;
		if (!right || (maybe == 0 && heard))
			printf("%svoice turn %ld: player %ld: %u ms of speech arrived, %u frame%s spoiled; surely in reach for %u ms, perhaps for %u, "
				"%.1f away at the nearest\n", who, house_turn.turn, talker, heard, spoiled, spoiled == 1 ? "" : "s", sure, maybe, house_turn.least[t]);
	}
	house_turn_judged = false;
}

/* Starts a turn and returns true if it finds at least one talker.
   The talkers still take their turn if seen is false. This copy skips
   the checks for a turn whose start it misses. */
static bool house_turn_begins(long turn, bool seen, unsigned int now)
{
	memset(&house_turn, 0, sizeof(house_turn));
	house_turn_known = true;
	house_turn_judged = seen;
	house_turn.turn = turn;
	if (!house_find_talkers())
	{
		house_turn.talker[0] = house_turn.talker[1] = NONE;
		house_turn_judged = false;
		return false;
	}
	house_turn.last = now;
	house_turn.radio = objective_teams && (turn & 1);
	house_turn.talker[0] = house_talkers[turn % house_talker_count];
	house_turn.talker[1] = house_talker_count >= 4 ? house_talkers[(turn + house_talker_count / 2) % house_talker_count] : NONE;
	for (int t = 0; t < 2; t++)
		if (house_turn.talker[t] != NONE)
			house_mark(house_turn.talker[t], &house_turn.mark[t]);
	house_turn.least[0] = house_turn.least[1] = HOUSE_DISTANCE_LIMIT;
	return true;
}

/* Allow speech already on its way to arrive after the talker leaves reach.
   Keep the deadline nonzero even when the clock wraps. */
static void house_allow_late_speech(long talker, unsigned int now)
{
	house_maybe_until[talker] = (now + HOUSE_MAYBE_AFTER) | 1;
}

/* Sets sure and maybe to say whether a local player is definitely or
   possibly in reach of the talker, using the positions this copy sees.
   Muted pairs do not count. A pair with an unknown position or two dead
   players counts as possible but gives no distance.
   Returns the shortest distance measured, or 1000 if none is smaller.
   Speech may still arrive for a while afterward (house_maybe_until). */
static real house_in_reach(long talker, unsigned int now, bool *sure, bool *maybe)
{
	real there[3], here[3], least = HOUSE_DISTANCE_LIMIT;
	bool known = voice_position(talker, there), talker_lives = voice_player_is_alive(talker);
	*sure = *maybe = false;
	for (long i = 0; i < PLAYERS; i++)
	{
		if (!(house_samples.own_mask >> i & 1) || muted_pair(i, talker))
			continue;
		bool lives = voice_player_is_alive(i);
		if (!known || !voice_position(i, here) || (!lives && !talker_lives))
		{
			*maybe = true;
			continue;
		}
		real apart = separation(there, here);
		if (apart < least)
			least = apart;
		if (lives && talker_lives && player_unit(i, NULL) != NONE && player_unit(talker, NULL) != NONE && apart < voice_reach() - HOUSE_EDGE)
			*sure = true;
		if (apart < voice_reach() + HOUSE_EDGE)
			*maybe = true;
	}
	if (*maybe)
		house_allow_late_speech(talker, now);
	return least;
}

/* Adds the milliseconds since the last frame (passed) to the estimates
   for talker t. The minimum counts only speech after the talker stays
   surely in reach for HOUSE_SURE_AFTER milliseconds. The maximum counts
   even quiet time while speech may arrive, including the allowance for
   speech already on its way. */
static void house_reach_adds_up(int t, unsigned int now, unsigned int passed, bool talking)
{
	bool sure, maybe;
	long talker = house_turn.talker[t];
	real apart = house_in_reach(talker, now, &sure, &maybe);
	if (apart < house_turn.least[t])
		house_turn.least[t] = apart;
	house_turn.near[t] = house_turn.near[t] || maybe;
	house_turn.cut[t] = house_turn.cut[t] || !voice_player_is_alive(talker);
	/* by radio a talker that lives has its whole team, however far
	   (voice_observer_update_talk_button 0x57620,
	   voice_observer_update_local_talkers 0x57360) */
	for (long i = 0; house_turn.radio && i < PLAYERS; i++)
		if ((house_samples.own_mask >> i & 1) && !muted_pair(i, talker) && voice_players_on_same_side(i, talker))
		{
			house_turn.mate[t] = true;
			house_allow_late_speech(talker, now);
			sure = sure || (!house_turn.cut[t] && voice_player_is_alive(i));
		}
	if (!sure)
		house_turn.sure_since[t] = 0;
	else if (!house_turn.sure_since[t])
		house_turn.sure_since[t] = marked(now);
	if (talking && house_turn.sure_since[t] && now - house_turn.sure_since[t] >= HOUSE_SURE_AFTER)
		house_turn.sure[t] += passed;
	if (house_maybe_until[talker] && (int)(house_maybe_until[talker] - now) > 0)
		house_turn.maybe[t] += passed;
}

/* a frame in the map: the turn's one or two talkers talk, and this copy follows
   how near they are to its players */
static void house_voice_frame(void)
{
	house_radio_down = false;
	if (!house_talks || !house_clock)
		return;
	/* where in the turns it is; and a new one begins */
	unsigned int now = port_link_test_milliseconds(), clock = port_link_test_shared_milliseconds() - house_clock;
	long turn = (long)(clock / HOUSE_MAP_TURN);
	unsigned int into = clock % HOUSE_MAP_TURN;
	if (!house_turn_known || turn != house_turn.turn)
	{
		house_turn_ends();
		if (!house_turn_begins(turn, into <= HOUSE_MAP_LATE && now - house_play_from >= HOUSE_MAP_FROM, now))
			return;
	}
	/* this copy's own talk: on a radio turn it holds the button from before
	   its first word to after its last, less than the ten seconds the game lets it be held */
	bool talking = into >= HOUSE_MAP_QUIET && into < HOUSE_MAP_QUIET + HOUSE_MAP_TALK;
	bool own_turn = house_turn.talker[0] == house_own_talker || house_turn.talker[1] == house_own_talker;
	port_voice_talk(0, talking && own_turn);
	house_radio_down = house_turn.radio && own_turn && into >= HOUSE_MAP_QUIET - HOUSE_RADIO_EARLY &&
		into < HOUSE_MAP_QUIET + HOUSE_MAP_TALK + HOUSE_RADIO_LATE;
	/* the others': whether each is in reach of one of this copy's players */
	unsigned int passed = now - house_turn.last;
	house_turn.last = now;
	for (int t = 0; t < 2; t++)
		if (house_turn.talker[t] != NONE && house_turn.talker[t] != house_own_talker)
			house_reach_adds_up(t, now, passed, talking);
	/* who talks next may have been near until just before its turn: the call is
	   made for house_maybe_until, which it keeps up to date */
	for (long k = 0; k < house_talker_count; k++)
	{
		bool sure, maybe;
		if (house_talkers[k] != house_own_talker && house_talkers[k] != house_turn.talker[0] && house_talkers[k] != house_turn.talker[1])
			house_in_reach(house_talkers[k], now, &sure, &maybe);
	}
}

/* the play is over: the checks of all its turns, which are counted anew after it */
static void house_voice_report(void)
{
	if (!house_talks)
		return;
	/* the turn the end cut short is not judged */
	house_turn_judged = house_turn_known = false;
	port_voice_talk(0, 0);
	printf("%svoice in the map: %ld turns of others, with the talker surely in reach in %ld and never in reach in %ld; %ld NOT as they should be; "
		"%u ms surely in reach, %u ms came\n", who, house_turns_judged, house_turns_near, house_turns_far, house_turns_wrong, house_ms_sure, house_ms_heard);
	check(house_turns_judged > 0, "voice: the game held whole turns of other talkers");
	check(house_turns_wrong == 0, "voice: this copy heard who was in reach and nobody who was not");
	check(house_ms_far_heard == 0, "voice: and not one frame of a talker that was never in reach");
	check(house_turns_with_unexpected_headset_frames == 0,
		"voice: who talks near by comes from the speakers, and not from the headset as well");
	house_turns_with_unexpected_headset_frames = 0;
	if (objective_teams)
		printf("%svoice by radio: a talker of the own team that was never near was heard in %ld turns\n", who, house_turns_radio);
	house_turns_judged = house_turns_near = house_turns_far = house_turns_wrong = house_turns_radio = 0;
	house_ms_sure = house_ms_heard = house_ms_far_heard = 0;
}

#endif
