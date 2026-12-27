/* port: This file tests voice mail and speech in the map in a system link game.
   Start with voice_mail_on_the_host for recording and playback. For turns of
   speech, voice_frame collects the observations and voice_report checks them.
   For the sound file that the host speaks, follow speak_map_begin,
   speak_map_frame and speak_map_report.
   system_link_game_test_voice.h explains the tests and what they need.
   full_house_test.cpp includes this file too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_VOICE_MAP_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_VOICE_MAP_H

/* ---- voice mail ----
   After the lobby's talk the host records a message and plays it. The screen for
   voice messages needs the online service, but the calls it makes do not. So the
   test makes them in the screen's order (voice_message_record_screen.cpp), and
   holds the message against what the list for sending asks of one
   (voice_data_is_wave 0x53db0) */
void voice_set_port_mode(long port, long mode);
long voice_get_port_mode(long port);
bool __stdcall voice_mail_is_active(long port);
void voice_record_voice_mail(long port, dword maximum_time, dword buffer_size, byte *buffer, dword *size, dword *duration);
void voice_mail_stop_if_present(long port);
void voice_play_voice_mail(long port, const long *data, long size);
void voice_mail_stop(long port);
bool voice_data_is_wave(const long *data, long size);
void voice_do_work(void);

enum
{
	VOICE_MAIL_TALK = 1500,		/* milliseconds */
	VOICE_MAIL_STOP_AFTER = 300
};

/* A headset keeps PORT_VOICE_BACKLOG frames for a program that does not ask for
   them, and older ones are gone, their numbers too. This is how many may have
   gone so in voice_frames_for: on a busy machine some of the game's frames take
   that long */
static unsigned int voice_stalled;

/* frames of the game for so many milliseconds; while_active: or until the voice
   mail has ended */
static void voice_frames_for(unsigned int milliseconds, bool while_active)
{
	unsigned int start = port_link_test_milliseconds(), last = start;
	voice_stalled = 0;
	while (port_link_test_milliseconds() - start < milliseconds && (!while_active || voice_mail_is_active(0)))
	{
		frame();
		pace();
		unsigned int now = port_link_test_milliseconds(), waited = (now - last) / PORT_VOICE_FRAME_MILLISECONDS;
		if (waited >= PORT_VOICE_BACKLOG)
			voice_stalled += waited - PORT_VOICE_BACKLOG + 1;
		last = now;
	}
}

static void voice_mail_on_the_host(void)
{
	if (!voice_asked)
		return;
	step("voice mail: the voice message screen's calls on port 0");
	static byte message[0x499a];   /* as large as the screen's, g_voice_message_data */
	dword size = 0, duration = 0;
	long mode = voice_get_port_mode(0);
	voice_set_port_mode(0, _voice_port_voice_mail);
	check(voice_get_port_mode(0) == _voice_port_voice_mail, "voice mail: the port takes the voice mail mode 3 (voice_set_port_mode 0x537b0)");

	/* the recording: a talk, its stop, and the wait for the stop */
	memset(message, 0, sizeof(message));
	voice_record_voice_mail(0, 15000, sizeof(message), message, &size, &duration);
	check(voice_mail_is_active(0), "voice mail: the game records (voice_xhv_record_voice_mail 0x55520 marks the port)");
	unsigned int captured = port_voice_captured(0);
	port_voice_talk(0, 1);
	voice_frames_for(VOICE_MAIL_TALK, false);
	port_voice_talk(0, 0);
	unsigned int recorded = port_voice_captured(0) - captured, stalled = voice_stalled;
	voice_mail_stop_if_present(0);
	unsigned int waited = port_link_test_milliseconds();
	while (voice_mail_is_active(0) && port_link_test_milliseconds() - waited < 1000)
		voice_do_work();
	printf("%svoice mail: %u frames recorded, %u at most lost to frames of the game that took too long; the game has %lu ms and %lu bytes, the message %s\n",
		who, recorded, stalled,
		(unsigned long)duration, (unsigned long)size, voice_data_is_wave((const long *)message, (long)size) ? "a RIFF file" : "not a RIFF file");
	check(!voice_mail_is_active(0) && (recorded + stalled) * 10 > (unsigned int)(VOICE_MAIL_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9 &&
		duration == recorded * PORT_VOICE_FRAME_MILLISECONDS && size == 44 + recorded * PORT_VOICE_HEADSET_SIZE,
		"voice mail: the stop ends the recording at once, and the game has its time and size (VoiceMailDataReady 0x55640)");
	check(voice_data_is_wave((const long *)message, (long)size), "voice mail: the message is one the send list takes (voice_data_is_wave 0x53db0)");

	/* played to its end */
	port_voice_heard before, after;
	port_voice_heard_anew(PORT_VOICE_MAIL_EAR);
	memset(&before, 0, sizeof(before));
	port_voice_heard_from(PORT_VOICE_MAIL_EAR, &before);
	unsigned int start = port_link_test_milliseconds();
	voice_play_voice_mail(0, (const long *)message, (long)size);
	check(voice_mail_is_active(0), "voice mail: the game plays it (voice_xhv_play_voice_mail 0x554c0 marks the port)");
	voice_frames_for(duration + 2000, true);
	unsigned int took = port_link_test_milliseconds() - start;
	memset(&after, 0, sizeof(after));
	port_voice_heard_from(PORT_VOICE_MAIL_EAR, &after);
	printf("%svoice mail: the headset played %u frames (%u missing, %u out of order, %u changed, %u on the speakers) in %u ms\n", who,
		after.frames - before.frames, after.lost - before.lost, after.out_of_order - before.out_of_order, after.unknown - before.unknown,
		after.speakers - before.speakers, took);
	check(!voice_mail_is_active(0) && after.frames - before.frames == recorded && after.lost - before.lost <= stalled &&
		after.out_of_order == before.out_of_order && after.unknown == before.unknown && after.speakers == before.speakers,
		"voice mail: port 0's headset plays every frame in order, and the game sees the play end (VoiceMailStopped 0x55680)");

	/* and played again, and stopped on the way */
	before = after;
	voice_play_voice_mail(0, (const long *)message, (long)size);
	voice_frames_for(VOICE_MAIL_STOP_AFTER, false);
	voice_mail_stop(0);
	voice_frames_for(200, false);
	memset(&after, 0, sizeof(after));
	port_voice_heard_from(PORT_VOICE_MAIL_EAR, &after);
	check(!voice_mail_is_active(0) && after.frames > before.frames && after.frames - before.frames < recorded,
		"voice mail: a play stopped part of the way stops (voice_mail_stop 0x53940)");
	voice_set_port_mode(0, mode);
	check(voice_get_port_mode(0) == mode, "voice mail: the port has its mode back (v2 0x2c93a7)");
}

/* ---- the turns of talk in the map ---- */

/* a turn, as one copy saw it */
struct s_voice_turn
{
	bool begun;
	long talker;
	long frames;		/* this copy's frames while the talker talked */
	long marked;		/* of them, those in which the game took the talker as talking */
	long quiet;		/* this copy's frames from a second after the talk on */
	long marked_quiet;	/* of them, those in which the game still did */
	unsigned int given;	/* the talker's own copy: frames its headset gave */
	s_voice_heard heard;	/* any other copy: what it heard of the talker */
	real nearest;		/* how far the talker's unit was from this copy's own player's */
	real farthest;
	long mode;		/* the game's voice mode in the talk's last frame (e_voice_mode) */
	bool radio;		/* the talker holds the white button */
	bool one_team;		/* the talker and this copy's own player are of one team */
	bool muted;		/* one of the two muted the other */
	s_voice_mark mark;
};

static s_voice_turn voice_turns[VOICE_TURNS];
static long voice_turn_count;

/* whether a place is VOICE_APART from every other player but the talker, and
   from the places given before it in this turn */
static bool voice_place_apart(long player, long talker, const real *target, real given[][3], long given_count)
{
	for (long j = 0; j < SAMPLED_PLAYERS; j++)
	{
		real there[3];
		if (j != player && j != talker && player_unit_position(j, there) &&
			separation(there, target) < VOICE_APART)
			return false;
	}
	for (long k = 0; k < given_count; k++)
		if (separation(given[k], target) < VOICE_APART)
			return false;
	return true;
}

/* a place on the ground at a wanted distance from the talker, in the direction of
   angle. False when there is none, or when the ground is not level there: a unit
   put at an edge would stand with its middle over the drop */
static bool voice_ground(const real *centre, double angle, real wanted, real *place)
{
	/* the voice goes by the whole distance, and the ground may be higher or lower
	   than the talker. So the way across is shorter, and three passes find it */
	real across = wanted, z = centre[2];
	for (int pass = 0; pass < 3; pass++)
	{
		place[0] = centre[0] + (real)cos(angle) * across;
		place[1] = centre[1] + (real)sin(angle) * across;
		if (!ground_at(place[0], place[1], centre[2] + 2.0f, &z) && !ground_at(place[0], place[1], centre[2] - 2.0f, &z))
			return false;
		real rise = z - centre[2];
		if (fabsf(rise) >= wanted)
			return false;
		across = sqrtf(wanted * wanted - rise * rise);
	}
	place[0] = centre[0] + (real)cos(angle) * across;
	place[1] = centre[1] + (real)sin(angle) * across;
	real ground = z;
	if (!ground_at(place[0], place[1], z + 0.5f, &ground) || fabsf(ground - z) > 0.3f)
		return false;
	place[2] = ground;

	/* level: at the four corners of a square round it the ground is no more than
	   0.35 higher or lower */
	for (int corner = 0; corner < 4; corner++)
	{
		real beside = ground;
		if (!ground_at(place[0] + ((corner & 1) ? 0.4f : -0.4f), place[1] + ((corner & 2) ? 0.4f : -0.4f), ground + 0.5f, &beside) ||
			fabsf(beside - ground) > 0.35f)
			return false;
	}
	return true;
}

/* the places a turn gave out already */
struct s_voice_places
{
	real given[SAMPLED_PLAYERS][3];
	long count;
};

/* Tries to put player i VOICE_EDGE inside or outside the talker's reach.
   The player starts at at and the talker stands at centre. If the player is
   already within VOICE_MARGIN of the desired distance, it stays there.
   The search starts beyond the talker, with a small turn for each player.
   It tries directions on either side in steps of a sixteenth of a turn.
   If none works, it tries again 1.5 and then 3 units farther from the edge.
   A target needs level ground outside kill volumes and at least VOICE_APART
   between it and other listeners or targets already assigned in this turn.
   The move must cover at least 3.5 units. A client's move holds on both copies
   only if it exceeds 3 units (docs/system_link_game.md, "The host's moves of
   a client's player"). If no target works, the player stays where it is. */
static void voice_place_player(long i, long unit_index, const real *at, long talker, const real *centre, bool inside,
	s_voice_places *places)
{
	static const int turns[16] = {0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6, -6, 7, -7, 8};
	real now = separation(centre, at);
	real edge = voice_reach() + (inside ? -VOICE_EDGE : VOICE_EDGE);
	if (fabsf(now - edge) <= VOICE_MARGIN)
	{
		printf("%svoice: player %ld stands %.2f from the talker, player %ld, as wanted (%.2f)\n", who, i, now, talker, edge);
		return;
	}

	/* from the player to the talker and on, for each player turned a little more */
	double heading = atan2((double)(centre[1] - at[1]), (double)(centre[0] - at[0])) + (double)i * 0.35;
	bool placed = false;
	long killing = 0, killing_volume = NONE;
	real killing_at[3] = {0.0f, 0.0f, 0.0f};
	for (int try_index = 0; try_index < 3 * 16 && !placed; try_index++)
	{
		real wanted = edge + (real)(try_index / 16) * (inside ? -1.5f : 1.5f), target[3];
		double angle = heading + (double)turns[try_index % 16] * 0.3926991;
		if (!voice_ground(centre, angle, wanted, target) || fabsf(separation(centre, target) - wanted) > VOICE_MARGIN ||
			separation(at, target) < 3.5f || !voice_place_apart(i, talker, target, places->given, places->count))
			continue;
		long volume = kill_volume_at(target);
		if (volume != NONE)
		{
			if (!killing++)
			{
				memcpy(killing_at, target, sizeof(killing_at));
				killing_volume = volume;
			}
			continue;
		}
		memcpy(places->given[places->count++], target, sizeof(target));
		point3f place = {target[0], target[1], target[2] + 0.3f};
		vector3f forward = {-(real)cos(angle), -(real)sin(angle), 0.0f};
		object_detach_by_type(unit_index);
		object_set_position_and_axes(unit_index, &place, &forward, g_real_math_up3d, NULL, false);
		printf("%svoice: player %ld is put %.2f from the talker, player %ld (it stood %.2f from it), at (%.3f %.3f %.3f) at game time %ld\n",
			who, i, wanted, talker, now, place.x, place.y, target[2], g_game_time_globals ? g_game_time_globals->game_time : -1L);
		placed = true;
	}
	if (killing)
		printf("%svoice: %ld places for player %ld were in a kill volume and not taken, the first at (%.3f %.3f %.3f) in trigger volume %ld\n",
			who, killing, i, killing_at[0], killing_at[1], killing_at[2], killing_volume);
	if (!placed)
		printf("%svoice: no level ground %s the reach of the talker, player %ld, for player %ld: it stays %.2f from it\n", who,
			inside ? "inside" : "outside", talker, i, now);
}

/* The host tries to put every other player on foot inside or outside the
   talker's reach. Nobody moves unless the talker is on foot.
   voice_place_player chooses a position for each listener. */
static void voice_place(long talker, bool inside)
{
	real centre[3];
	long parent = NONE;
	if (player_unit(talker, &parent) == NONE || parent != NONE || !player_unit_position(talker, centre))
	{
		printf("%svoice: the talker, player %ld, has no unit on foot: nobody is moved\n", who, talker);
		return;
	}
	s_voice_places places;
	places.count = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real at[3];
		long unit_index = i == talker ? NONE : player_unit(i, &parent);
		if (unit_index != NONE && parent == NONE && player_unit_position(i, at))
			voice_place_player(i, unit_index, at, talker, centre, inside, &places);
	}
}

/* where the game takes a player's voice from (voice_proximity_object,
   network_voice.cpp): its unit, or its body until it has a new one; false when it
   has neither */
static bool voice_position(long player_index, real *position)
{
	long object = player_unit(player_index, NULL);
	if (object == NONE && g_player_records)
	{
		byte *player = datum_get_absolute_inlined(g_player_records, player_index);
		object = player ? ((s_player_datum *)player)->previous_unit_index : NONE;
	}
	if (!object_data(object))
		return false;
	point3f world;
	object_get_world_position(object, &world);
	position[0] = world.x;
	position[1] = world.y;
	position[2] = world.z;
	return true;
}

enum
{
	VOICE_TURNS_FROM = 300,		/* the game's ticks before the first turn: the ten seconds of the walk */
	TICKS_A_SECOND = 30
};

/* Makes this copy's headset talk in its player's turn and updates the turn's
   counts each frame. With placing, the host tries to put the other players in
   their places as each turn begins after the first round */
static void voice_frame(long own, bool placing)
{
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	long players = members_expected;
	voice_radio_down = false;

	/* with muting: the first client's list, until its game has the mark of it,
	   which is in the next frame */
	if (muted_in_the_map != NONE && own != NONE)
	{
		if (!voice_player_is_muted(own, muted_in_the_map))
			mute_list(muted_in_the_map);
		else
			mute_list_read();
	}
	if (ticks < VOICE_TURNS_FROM || own == NONE)
	{
		port_voice_talk(0, 0);
		return;
	}

	/* turn k, c milliseconds into it */
	long turn_ticks = VOICE_TURN * TICKS_A_SECOND / 1000;
	long k = (ticks - VOICE_TURNS_FROM) / turn_ticks;
	unsigned int c = (unsigned int)((ticks - VOICE_TURNS_FROM) % turn_ticks) * 1000 / TICKS_A_SECOND;
	long talker = k % players;
	bool talking = c >= VOICE_TALK_FROM && c < VOICE_TALK_TO;
	bool radio = voice_radio && k / players > 0 && ((k / players) & 1) == 0;	/* a round outside */
	port_voice_talk(0, talker == own && talking);
	voice_radio_down = radio && talker == own && c + VOICE_RADIO_AROUND >= VOICE_TALK_FROM && c < VOICE_TALK_TO + VOICE_RADIO_AROUND;
	if (k >= VOICE_TURNS)
		return;

	/* the turn begins on this copy */
	s_voice_turn *turn = &voice_turns[k];
	if (!turn->begun)
	{
		memset(turn, 0, sizeof(*turn));
		turn->begun = true;
		turn->talker = talker;
		turn->radio = radio;
		turn->nearest = 1.0e9f;
		turn->farthest = -1.0f;
		voice_mark(&turn->mark);
		if (k + 1 > voice_turn_count)
			voice_turn_count = k + 1;
		long round = k / players;
		if (placing && round > 0)
			voice_place(talker, (round & 1) != 0);
	}

	/* while its player talks, and from a second after that on */
	if (talking)
	{
		real a[3], b[3];
		turn->frames++;
		turn->marked += voice_player_is_speaking(talker);
		turn->mode = g_voice_globals.mode;
		if (talker != own)
			turn->one_team = voice_players_on_same_side(own, talker);
		if (talker != own && muted_pair(own, talker))
			turn->muted = true;
		if (talker != own && voice_position(own, a) && voice_position(talker, b))
		{
			real d = separation(a, b);
			if (d < turn->nearest)
				turn->nearest = d;
			if (d > turn->farthest)
				turn->farthest = d;
		}
	}
	else if (c >= VOICE_TALK_TO + 1000)
	{
		turn->quiet++;
		turn->marked_quiet += voice_player_is_speaking(talker);
	}
	if (talker == own)
		turn->given = port_voice_captured(0) - turn->mark.given;
	else if (talker < SAMPLED_PLAYERS)
		voice_since(&turn->mark, talker, &turn->heard);
}

/* ---- what the turns must show ---- */

/* The whole turns, counted by who talked and from where. Of each kind: how many;
   heard: in how many this copy heard the talker; shown: in how many its game took
   the talker as talking; silent: in how many neither */
struct s_voice_sum
{
	long own_turns, own_given, own_marked;             /* this copy's player; with its frames given; taken as talking */
	long other_turns, still;                           /* the others; frames in which a talk seemed to go on after it */
	unsigned int changed, swapped;                     /* frames that came changed, or after a later one */
	long inside, inside_heard, inside_shown;           /* a talker inside its reach */
	long outside, outside_silent, missing;             /* one outside it; one with no distance known */
	long mates, mates_heard, mates_shown;              /* one outside it by radio, of this copy's team */
	long others, others_silent;                        /* and one not of it */
	long muted, muted_near, muted_silent;              /* one that a mute keeps apart; of them, near enough to be heard */
};

/* so many frames are more than nine in ten of a turn's talk */
static bool most_of_a_talk(unsigned int frames)
{
	const unsigned int talk_frames = (VOICE_TALK_TO - VOICE_TALK_FROM) / PORT_VOICE_FRAME_MILLISECONDS;
	return frames * 10 > talk_frames * 9;
}

/* tells of a turn of this copy's own player, and counts it when it is whole */
static void voice_own_turn(long k, const s_voice_turn *turn, bool whole, s_voice_sum *sum)
{
	printf("%svoice turn %ld: this copy's player %ld talks: its headset gave %u frames; the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after; voice mode %ld%s\n",
		who, k, turn->talker, turn->given, turn->marked, turn->frames, turn->marked_quiet, turn->quiet, turn->mode,
		whole ? "" : " (cut short)");
	if (whole)
	{
		sum->own_turns++;
		sum->own_given += most_of_a_talk(turn->given);
		sum->own_marked += turn->marked * 2 > turn->frames;
	}
}

/* counts a whole turn of another player. where: the first letter of the words
   with which voice_others_turn says where the talker was, "inside" or "outside"
   its reach or neither */
static void voice_count_turn(const s_voice_turn *turn, char where, s_voice_sum *sum)
{
	sum->other_turns++;
	if (turn->muted)
	{
		sum->muted++;
		sum->muted_near += where == 'i';
		sum->muted_silent += turn->heard.frames == 0 && turn->marked == 0;
	}
	else if (where == 'i')
	{
		sum->inside++;
		sum->inside_heard += most_of_a_talk(turn->heard.frames);
		sum->inside_shown += turn->marked * 2 > turn->frames;
	}
	else if (where == 'o' && turn->radio && turn->one_team)
	{
		sum->mates++;
		sum->mates_heard += most_of_a_talk(turn->heard.frames);
		sum->mates_shown += turn->marked * 2 > turn->frames;
	}
	else if (where == 'o' && turn->radio)
	{
		sum->others++;
		sum->others_silent += turn->heard.frames == 0 && turn->marked == 0;
	}
	else if (where == 'o')
	{
		sum->outside++;
		sum->outside_silent += turn->heard.frames == 0 && turn->marked == 0;
	}
	else if (turn->farthest < 0.0f)
		sum->missing++;
}

/* tells of a turn of another player, and counts it when it is whole */
static void voice_others_turn(long k, const s_voice_turn *turn, real reach, bool whole, s_voice_sum *sum)
{
	const char *where = turn->farthest < 0.0f ? "a unit missing" : turn->farthest <= reach - VOICE_MARGIN ? "inside" :
		turn->nearest >= reach + VOICE_MARGIN ? "outside" : "at the edge";
	char apart[64];
	if (turn->farthest < 0.0f)
		strcpy(apart, "no distance known");
	else
		sprintf(apart, "%.2f to %.2f from this copy's player", turn->nearest, turn->farthest);
	printf("%svoice turn %ld: player %ld talks, %s (%s): heard %u frames (%u missing between them, %u after a later one, %u changed); the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after; voice mode %ld%s\n",
		who, k, turn->talker, apart, where, turn->heard.frames, turn->heard.lost, turn->heard.swapped, turn->heard.changed,
		turn->marked, turn->frames, turn->marked_quiet, turn->quiet, turn->mode, whole ? "" : " (cut short)");
	if (turn->radio)
		printf("%svoice turn %ld: player %ld talked by radio; this copy's player is %s its team\n", who, k, turn->talker,
			turn->one_team ? "of" : "not of");
	sum->changed += turn->heard.changed;
	sum->swapped += turn->heard.swapped;
	if (whole)
		voice_count_turn(turn, where[0], sum);
}

/* a talker is heard inside its reach, and nothing of it outside */
static void voice_check_reach(const s_voice_sum *sum)
{
	printf("%svoice in the map: %ld whole turns of this copy's player and %ld of the others: %ld with the talker inside its reach (heard in %ld, taken as talking in %ld) and %ld with it outside (silent in %ld)\n",
		who, sum->own_turns, sum->other_turns, sum->inside, sum->inside_heard, sum->inside_shown, sum->outside, sum->outside_silent);
	printf("%svoice in the map: %ld whole turns of the others with a unit missing (the talker's or this copy's player's: no distance known, so neither inside nor outside)\n",
		who, sum->missing);
	check(sum->own_turns > 0 && sum->other_turns > 0, "voice: the map's frames hold a whole turn of this copy's player and one of another");
	check(sum->own_given == sum->own_turns, "voice: in each of its turns the engine hands the game this copy's frames (more than nine in ten)");
	check(sum->own_marked == sum->own_turns, "voice: and the game takes this copy's own player as talking (voice_player_is_speaking 0x53750)");
	if (sum->swapped)
		printf("%svoice in the map: %u frames came after a later one\n", who, sum->swapped);
	check(sum->changed == 0, "voice: no frame comes changed");
	check(sum->swapped == 0, "voice: every frame plays in its talker's order");
	check(sum->still == 0, "voice: a second after a talk the game takes its talker as quiet again");
	if (sum->inside_heard != sum->inside || sum->inside_shown != sum->inside)
		printf("%sstop: voice in the map: a talker inside its reach was not heard (%ld of %ld turns heard)\n", who, sum->inside_heard, sum->inside);
	check(sum->inside_heard == sum->inside,
		"voice: this copy hears a talker that stays inside its reach (more than nine in ten of its frames)");
	check(sum->inside_shown == sum->inside, "voice: and the game takes that talker as talking (the engine's IsTalking, 0x551c0)");
	check(sum->outside_silent == sum->outside, "voice: this copy hears nothing of a talker that stays outside its reach (voice_player_settings_update_proximity 0x57080)");
}

/* neither of a player and the one it muted hears the other, near or far */
static void voice_check_mute(const s_voice_sum *sum)
{
	bool one_of_them = who[1] == 'h' || port_link_test_setting_number("PORT_TEST_CLIENT", 1) == 1;
	printf("%svoice between a player and the one it muted: %ld whole turns, %ld of them inside the reach, silent in %ld\n", who, sum->muted,
		sum->muted_near, sum->muted_silent);
	check((sum->muted > 0) == one_of_them, "mute: in the map too the marks are between the first client's player and the host's");
	check(sum->muted_silent == sum->muted, "mute: and this copy hears nothing of a talker it muted or that muted it, near or far");
}

/* a talker by radio is heard by its team at any distance, and by nobody else */
static void voice_check_radio(const s_voice_sum *sum)
{
	printf("%svoice by radio, out of reach: %ld whole turns of this copy's team (heard in %ld, taken as talking in %ld), %ld of others (silent in %ld)\n",
		who, sum->mates, sum->mates_heard, sum->mates_shown, sum->others, sum->others_silent);
	check((sum->mates > 0 || radio_alone()) && (sum->others > 0 || members_expected < 3) && (sum->mates == 0 || !radio_alone()),
		"radio: the turns hold talkers by radio out of reach, of this copy's team and, with three machines or more, of the other");
	check(sum->mates_heard == sum->mates && sum->mates_shown == sum->mates,
		"radio: this copy hears its own team's talker at any distance, and the game takes it as talking (voice_observer_update_local_talkers 0x57360)");
	check(sum->others_silent == sum->others, "radio: this copy hears nothing of another team's talker by radio");
}

/* after the frames in the map: a line for each turn, and the checks. placed: the
   host put the players in their places. With the gamepads' actions it does not,
   and the distances are what the play makes of them */
static void voice_report(long own, bool placed)
{
	s_voice_sum turns;
	memset(&turns, 0, sizeof(turns));
	real reach = voice_reach();
	printf("%svoice in the map: a talker's voice goes %.2f (the motion sensor's range %.2f and 1.5, voice_player_settings_update_proximity 0x57080)\n", who,
		reach, reach - 1.5f);
	for (long k = 0; k < voice_turn_count; k++)
	{
		const s_voice_turn *turn = &voice_turns[k];
		/* not cut short by the end of the frames, and with 20 frames a second */
		bool whole = turn->frames * 1000 >= (VOICE_TALK_TO - VOICE_TALK_FROM) * 20 && turn->quiet > 0;
		if (!turn->begun)
			continue;
		if (turn->talker == own)
			voice_own_turn(k, turn, whole, &turns);
		else
			voice_others_turn(k, turn, reach, whole, &turns);
		if (whole)
			turns.still += turn->marked_quiet;
	}
	voice_check_reach(&turns);
	if (mute_asked)
		voice_check_mute(&turns);
	if (voice_radio)
		voice_check_radio(&turns);
	else if (placed && turns.other_turns >= 3 * (members_expected - 1) && !(mute_asked && members_expected == 2))
		check(turns.inside > 0 && turns.outside > 0, "voice: the turns hold a talker inside its reach and one outside it");
}

/* ---- the sound file in the map (PORT_TEST_SPEAK, with no gamepad actions) ----
   After SPEAK_MAP_PLACE milliseconds in the map the gamepads rest, and the host
   puts every other player inside its own voice's reach. From SPEAK_MAP_FROM on it
   speaks the sound file again, and every client follows the talk as in the lobby.
   When the time in the map is too short for all of it, there is no such talk.

   In a map the game plays a talker near by on the speakers, in the mix that its
   place gives (voice_talker_update_active_routes 0x56df0,
   voice_talker_set_speaker_mix 0x58590). The copy with no headset
   (PORT_TEST_SPEAKERS) checks that: the talker is on the speakers, the whole talk
   is fed to the sound device's voice source, and all of it is played by the end.
   The other copies print what they had.

   The host may find no level ground for a player, which then stays where it is.
   So a copy judges by where its player stood while the host talked: inside the
   reach by those checks; outside it, nothing of the talk may come to the
   speakers; at the reach's edge it judges nothing. */
enum { SPEAK_MAP_PLACE = 10000, SPEAK_MAP_FROM = 12000 };	/* milliseconds */
/* the walk that keeps off drops before a talk (safe_walk in
   system_link_game_test_map.h): the frames in which it let go of the stick, and
   whether it said so */
static long safe_walk_held;
static bool safe_walk_told;

/* this copy's counts of that talk */
struct s_speak_map
{
	bool wanted;		/* there is to be one */
	bool placed;		/* the host has tried to place the other players */
	bool begun;
	bool ended;		/* the listen too */
	long frames;		/* this copy's frames from the talk's start to the listen's end */
	long marked[SAMPLED_PLAYERS];	/* of them, those in which the game took the player as talking */
	long on_frames[SAMPLED_PLAYERS];	/* those in which the game had the player on the speakers */
	unsigned int held_most[SAMPLED_PLAYERS];	/* the most samples the voice source held of it, */
	unsigned int held_end[SAMPLED_PLAYERS];		/* and how many at the end */
	unsigned int fed[SAMPLED_PLAYERS];	/* its frames fed to the speakers */
	unsigned int given;	/* the host: frames its microphone gave */
	real nearest;		/* a client: how far the lobby's talker was from its own player while it talked */
	real farthest;
	s_voice_mark mark;
};
static s_speak_map speak_map;

/* a game in the map begins, of so many seconds; acting: with the gamepads' actions */
static void speak_map_begin(long seconds, long acting)
{
	memset(&speak_map, 0, sizeof(speak_map));
	speak_map.wanted = speak_milliseconds > 0 && !acting &&
		seconds * 1000 >= SPEAK_MAP_FROM + speak_milliseconds + VOICE_LOBBY_LISTEN;
	speak_map.nearest = 1.0e9f;
	speak_map.farthest = -1.0f;
}

/* a frame of it, milliseconds into the map */
static void speak_map_frame(long own, bool hosting, unsigned int milliseconds)
{
	if (!speak_map.wanted || speak_map.ended)
		return;

	/* the host puts the others in their places */
	if (hosting && !speak_map.placed && milliseconds >= SPEAK_MAP_PLACE && own != NONE)
	{
		/* round its own player, which must be on foot. When it is dead, that has
		   time until just before 200 ms before the talk */
		long parent = NONE;
		if ((player_unit(own, &parent) != NONE && parent == NONE) || milliseconds >= SPEAK_MAP_FROM - 200)
		{
			speak_map.placed = true;
			if (safe_walk_held)
				printf("%sthe walk let the stick go in %ld frames at a drop\n", who, safe_walk_held);
			step("voice: the host puts the others inside its reach, to talk in the map");
			voice_place(own, true);
		}
	}
	if (milliseconds < SPEAK_MAP_FROM)
		return;

	/* the talk begins, and ends when the listen after it is over */
	unsigned int into = milliseconds - SPEAK_MAP_FROM;
	if (!speak_map.begun)
	{
		speak_map.begun = true;
		step("voice: the host speaks in the map");
		voice_mark(&speak_map.mark);
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
			speak_map.fed[i] = port_voice_speakers_fed((unsigned int)i);
	}
	if (hosting)
		port_voice_talk(0, into < (unsigned int)speak_milliseconds);
	if (into >= (unsigned int)speak_milliseconds + VOICE_LOBBY_LISTEN)
	{
		speak_map.ended = true;
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
		{
			speak_map.fed[i] = port_voice_speakers_fed((unsigned int)i) - speak_map.fed[i];
			speak_map.held_end[i] = port_voice_speakers_held((unsigned int)i);
		}
		speak_map.given = port_voice_captured(0) - speak_map.mark.given;
		return;
	}

	/* what this copy sees of it */
	speak_map.frames++;
	real a[3], b[3];
	if (!hosting && into < (unsigned int)speak_milliseconds && speak_lobby_talker != NONE && own != NONE &&
		voice_position(own, a) && voice_position(speak_lobby_talker, b))
	{
		real d = separation(a, b);
		if (d < speak_map.nearest)
			speak_map.nearest = d;
		if (d > speak_map.farthest)
			speak_map.farthest = d;
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (i == own)
			continue;
		speak_map.marked[i] += voice_player_is_speaking(i);
		speak_map.on_frames[i] += port_voice_speakers_on((unsigned int)i) != 0;
		unsigned int held = port_voice_speakers_held((unsigned int)i);
		if (held > speak_map.held_most[i])
			speak_map.held_most[i] = held;
	}
}

/* after the frames in the map: what came of the talk */
static void speak_map_report(long own, bool hosting)
{
	if (!speak_map.wanted)
		return;
	if (!speak_map.ended)
	{
		/* the map's frames ended first (a slow copy): nothing to judge */
		printf("%svoice in the map: the talk did not end within the map's frames (%ld frames of it)\n", who, speak_map.frames);
		return;
	}
	if (hosting)
	{
		printf("%svoice in the map: the microphone gave %u frames in %ld ms of talk\n", who, speak_map.given, speak_milliseconds);
		check(speak_map.given > 0, "voice: the host's microphone has something to say in the map");
		return;
	}

	/* Use the lobby's talker if known. Otherwise take the first other player
	   in slot order that the game marks as talking in at least one frame.
	   The distance measurements are available only for the lobby's talker. */
	long talker = speak_lobby_talker;
	for (long i = 0; talker == NONE && i < SAMPLED_PLAYERS; i++)
		if (i != own && speak_map.marked[i] > 0 && (talker == NONE || speak_map.marked[i] > speak_map.marked[talker]))
			talker = i;
	real reach = voice_reach();
	const char *where = speak_map.farthest < 0.0f ? "no distance known" : speak_map.farthest <= reach - VOICE_MARGIN ? "inside" :
		speak_map.nearest >= reach + VOICE_MARGIN ? "outside" : "at the edge";
	if (talker == NONE)
	{
		printf("%svoice in the map: the game took nobody as talking in %ld frames, and had no talker in the lobby\n", who,
			speak_map.frames);
		if (speakers_asked)
			check(false, "speakers: the game takes the host as talking (in the lobby or the map)");
		return;
	}

	/* what this copy had of it. With no headset the talk's frames count as changed
	   ones, since they are not the scripted headset's */
	s_voice_heard heard;
	voice_since(&speak_map.mark, talker, &heard);
	unsigned int got = speakers_asked ? heard.frames + heard.changed : heard.frames;
	unsigned int bins[PORT_VOICE_SPEAKER_BINS];
	int volumes[PORT_VOICE_SPEAKER_BINS];
	unsigned int count = port_voice_speakers_bins((unsigned int)talker, bins, volumes);
	char list[160] = "";
	for (unsigned int k = 0; k < count && k < PORT_VOICE_SPEAKER_BINS; k++)
		sprintf(list + strlen(list), "%s%u at %d", k ? ", " : "", bins[k], volumes[k]);
	char apart[80];
	if (speak_map.farthest < 0.0f)
		strcpy(apart, "no distance known");
	else
		sprintf(apart, "%.2f to %.2f away while it talked, %s its voice's %.2f", speak_map.nearest, speak_map.farthest, where, reach);
	printf("%svoice in the map: the %s got %u frames from player %ld (%s); the game took it as talking in %ld of %ld frames\n",
		who, speakers_asked ? "engine" : "earpiece", got, talker, apart, speak_map.marked[talker], speak_map.frames);
	printf("%sspeakers in the map: the game had player %ld on them in %ld of %ld frames, with its last bins %u (%s); %u of its frames were fed to the voice source, which held at most %u samples and holds %u at the end\n",
		who, talker, speak_map.on_frames[talker], speak_map.frames, count, count ? list : "none", speak_map.fed[talker],
		speak_map.held_most[talker], speak_map.held_end[talker]);

	/* the copy with no headset, by the first letter of the words that say where its
	   player stood: at the edge, or with no distance known, there is nothing to
	   judge */
	if (!speakers_asked || where[0] == 'a' || where[0] == 'n')
		return;
	if (where[0] == 'o')
	{
		check(speak_map.fed[talker] == 0 && speak_map.held_end[talker] == 0,
			"speakers: a talker that stays outside the copy's reach in the map is not fed to the speakers, nor held there (voice_player_settings_update_proximity 0x57080)");
		return;
	}
	check(got > 0, "speakers: this copy hears the host speak in the map, and its game takes it as talking");
	check(speak_map.on_frames[talker] > 0 && count > 0,
		"speakers: in the map the game plays the talker on the speakers, with bins it gives (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix 0x58590)");
	check(speak_map.fed[talker] > 0 && speak_map.fed[talker] >= got,
		"speakers: every frame of the talk in the map is fed to the voice source, decoded (sound_voice_feed)");
	check(speak_map.held_most[talker] > 0 && speak_map.held_end[talker] == 0,
		"speakers: and the voice source has played it all by the end (sound_voice_mix, at the game's bins)");
}

#endif
