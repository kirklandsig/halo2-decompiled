/* port: the system link game test: talk. This file has the calls and the
   counts that all the talk needs, and the talk in the lobby; the turns in the
   map are in system_link_game_test_voice_map.h. full_house_test.cpp includes
   both too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_VOICE_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_VOICE_H

/* ---- the talk with the scripted headset (PORT_TEST_VOICE 1) ----
   Every copy has the scripted headset on its first port (PORT_ONLINE_HEADSET 0,
   online_host.h). Its frames carry numbers in place of sound, so a copy knows
   how many of a talker's frames it heard and how many were lost. The way from
   one headset to the other is the game's own: its engine hands it the talker's
   frames (LocalChatDataReady 0x555f0), it queues them for each listener
   (voice_send_local_chat_data 0x53a20), its network carries them with its
   packets (network_observer_channel_write_voice 0x765c0, voice_receive_packet
   0x54810), and the far end's game gives them to its own engine
   (voice_update_remote_talker 0x54410, voice_xhv_submit_packet 0x553b0).

   In the lobby, once the host's game counts every member as connected, all copies
   talk at once for VOICE_LOBBY_TALK and listen for VOICE_LOBBY_LISTEN more. The
   frames that the host relays can come out of order, and the engine must put
   them back. Then the host records and plays a voice message
   (voice_mail_on_the_host).

   In the map the players take turns of VOICE_TURN, in the order of their slots,
   by the game's tick count, so on every copy alike. The turn's player talks from
   VOICE_TALK_FROM to VOICE_TALK_TO. In a map the voice goes by distance: the
   talker's copy sends it to the players within voice_reach. So the gamepads
   rest after the walk, and as a turn begins the host puts the other players at a
   distance from the talker: in the first round, a turn each, they stay where
   they are, in the second they stand VOICE_EDGE inside its reach, in the third
   VOICE_EDGE outside it, and so on in turn. Who stays inside must hear the
   talker, and who stays outside nothing of it.

   By radio (PORT_TEST_RADIO 1, a game of teams) the talker of a round outside
   holds the white button while it talks, and VOICE_RADIO_AROUND before and
   after. The game then sends its voice to its whole team, however far away, and
   to nobody else (voice_observer_update_talk_button 0x57620,
   voice_observer_update_local_talkers 0x57360). Whom the game counts as one team
   it says itself (voice_players_on_same_side 0x57270). Everybody starts on the
   first team, so with three machines or more the last client takes the second
   once the session has teams (radio_other_team). The lobby stops the countdown
   when there are more teams than the map's entry in the level tables takes, so
   the map comes from those tables. */

bool voice_player_is_speaking(long player);
bool voice_players_on_same_side(long player, long other);
dword voice_get_local_player_mask(void);
dword voice_get_player_mask(void);
long voice_get_connected_members(void);

enum	/* milliseconds, but for the number of turns */
{
	VOICE_LOBBY_TALK = 4000,
	VOICE_LOBBY_LISTEN = 1500,
	VOICE_TURN = 8000,
	VOICE_TALK_FROM = 1000,
	VOICE_TALK_TO = 5000,
	VOICE_TURNS = 24,		/* the turns that are judged, and no later ones */
	VOICE_RADIO_AROUND = 300	/* the white button goes down this long before a talk, and up after */
};
static const real VOICE_EDGE = 1.0f;	/* how far inside or outside a talker's reach a listener is put */
static const real VOICE_MARGIN = 0.25f;	/* and who is nearer to its edge than this is neither */
/* how far a place must be from every other player and from every place given
   before it in the same turn, or two listeners stand in one spot */
static const real VOICE_APART = 2.0f;

static bool voice_asked;
static bool voice_radio;	/* PORT_TEST_RADIO */
static bool voice_radio_down;	/* this copy's gamepad holds the white button now */

/* whether this copy's player is the one on the second team: the last client's */
static bool radio_alone(void)
{
	return voice_radio && members_expected > 2 && who[1] != 'h' &&
		port_link_test_setting_number("PORT_TEST_CLIENT", 1) == members_expected - 1;
}

/* how far a talker's voice goes in a game, as
   voice_player_settings_update_proximity 0x57080 has it: the motion sensor's
   range (8 without the hud globals) and 1.5 */
static real voice_reach(void)
{
	return (g_hud_tag_settings ? g_hud_tag_settings->motion_sensor_range : 8.0f) + 1.5f;
}

/* the headset's counts at one moment, from which a talk is counted: the frames it
   gave, and what it heard of each player */
struct s_voice_mark
{
	unsigned int given;
	port_voice_heard heard[SAMPLED_PLAYERS];
};

static void voice_mark(s_voice_mark *mark)
{
	mark->given = port_voice_captured(0);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		/* the frames that a talker's game did not send to this copy until now
		   are not lost ones */
		port_voice_heard_anew((unsigned int)i);
		port_voice_heard_from((unsigned int)i, &mark->heard[i]);
	}
}

/* what was heard from a talker since a mark */
struct s_voice_heard
{
	unsigned int frames;	/* the talker's frames */
	unsigned int lost;	/* numbers missing between them */
	unsigned int swapped;	/* frames that came after a later one */
	unsigned int changed;	/* frames that are not the headset's */
	unsigned int first;	/* the first number, and the last, when there is a frame */
	unsigned int last;
	unsigned int behind;	/* since the copy began: the most numbers a frame out of order was behind, */
	unsigned int late;	/* and the most milliseconds */
};

static void voice_since(const s_voice_mark *mark, long talker, s_voice_heard *heard)
{
	port_voice_heard now;
	memset(&now, 0, sizeof(now));
	port_voice_heard_from((unsigned int)talker, &now);
	const port_voice_heard *then = &mark->heard[talker];
	heard->frames = now.frames - then->frames;
	heard->lost = now.lost - then->lost;
	heard->swapped = now.out_of_order - then->out_of_order;
	heard->changed = now.unknown - then->unknown;
	heard->first = now.first;
	heard->last = now.last;
	heard->behind = now.behind;
	heard->late = now.late;
	/* a frame out of order was counted as missing when the later one came */
	if (heard->lost >= heard->swapped)
		heard->lost -= heard->swapped;
}

/* the copies wait for each other in the lobby before they talk: each client says
   that it is ready with the file "NAME-voice-ready", and the host says when, with
   the file "voice-lobby" */
static void voice_wait_in_the_lobby(const char *directory)
{
	bool hosting = who[1] == 'h';
	/* first until its own game has every member's player, its own too, and counts
	   every member as connected. Until then the game sends its voice to nobody
	   (voice_routing_build_route 0x565c0), and on a slow or lossy link it learns
	   of the others late */
	dword everyone = (1 << members_expected) - 1;
	unsigned int waited = port_link_test_milliseconds();
	while (((voice_get_player_mask() & everyone) != everyone || !voice_get_local_player_mask() ||
		(voice_get_connected_members() & everyone) != everyone) &&
		port_link_test_milliseconds() - waited < 10000)
	{
		frame();
		pace();
	}
	printf("%svoice: this copy's game has players %04lx, its own %04lx, and members %04lx connected, %u ms after the lobby's wait began\n", who,
		(unsigned long)voice_get_player_mask(), (unsigned long)voice_get_local_player_mask(),
		(unsigned long)voice_get_connected_members(), port_link_test_milliseconds() - waited);
	check((voice_get_player_mask() & everyone) == everyone && voice_get_local_player_mask() != 0,
		"voice: this copy's game has every member's player before the talk (voice_get_player_mask 0x54b10)");
	check((voice_get_connected_members() & everyone) == everyone,
		"voice: and counts every member as connected (voice_get_connected_members 0x54ac0)");
	if (hosting)
	{
		bool ready = true;
		for (long k = 1; k < members_expected; k++)
		{
			char name[32];
			if (k == 1)
				strcpy(name, "client-voice-ready");
			else
				sprintf(name, "client%ld-voice-ready", k);
			while (!file_there(directory, numbered(name)) && port_link_test_milliseconds() - waited < 30000)
			{
				frame();
				pace();
			}
			ready = ready && file_there(directory, numbered(name));
		}
		printf("%svoice: %s copy is ready to talk, %u ms after the lobby's wait began\n", who, ready ? "every" : "not every",
			port_link_test_milliseconds() - waited);
		check(ready, "voice: every client says within 30 s that it is ready to talk");
		tell(directory, numbered("voice-lobby"));
	}
	else
	{
		tell(directory, numbered(client_file("voice-ready")));
		while (!file_there(directory, numbered("voice-lobby")) && port_link_test_milliseconds() - waited < 30000)
		{
			frame();
			pace();
		}
		check(file_there(directory, numbered("voice-lobby")), "voice: the host says within 30 s when to talk");
	}
}

/* ---- the talk with the sound headset (PORT_TEST_SPEAK, milliseconds) ----
   The host's microphone is a sound file, which it speaks for that long, and every
   other copy must hear it through its own game. What an earpiece plays is written
   to a file, which system_link_game_test.py compares with the spoken one.

   A client with PORT_TEST_SPEAKERS has no headset, and its game plays the
   talker on the speakers, which are port 4 of the engine
   (voice_player_settings_update_passive 0x57960, voice_route_apply_port_state
   0x57d60, voice_talker_apply_routes 0x57eb0). So the copy must see the talker
   on there, the talk must be fed to the sound device's voice source
   (port_voice_speakers_fed), and by the end of the listen the device's mixer must
   have taken all of it (port_voice_speakers_held 0). The script compares the
   copy's whole sound output with the file as well. */
static long speak_milliseconds;
static bool speakers_asked;
static long speak_lobby_talker = NONE;	/* a client: the player its game took as the talker in the lobby */

static void speak_in_the_lobby(const char *directory)
{
	if (!speak_milliseconds)
		return;
	bool hosting = who[1] == 'h';
	voice_wait_in_the_lobby(directory);
	step("voice: the host speaks in the lobby");
	bool speakers = speakers_asked && !hosting;
	if (speakers)
		check(g_voice_xhv.initialized && !g_voice_xhv.communicator_present[0],
			"voice: this copy has no headset, and the game's voice is up (voice_xhv_create 0x55810)");
	else
		check(g_voice_xhv.initialized && g_voice_xhv.communicator_present[0],
			"voice: the game has this copy's headset (voice_xhv_create 0x55810 reads it from the engine)");

	/* what is counted: the frames of the game, those in which it took somebody as
	   talking; and for each player on the speakers the frames fed before the
	   talk, those of the game that found it on, and the most the voice source
	   held */
	dword all = voice_get_player_mask(), local = voice_get_local_player_mask();
	long talker = NONE, marked = 0, count = 0;
	unsigned int fed_before[SAMPLED_PLAYERS], held_most[SAMPLED_PLAYERS];
	long on_frames[SAMPLED_PLAYERS];
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		fed_before[i] = port_voice_speakers_fed((unsigned int)i);
		held_most[i] = 0;
		on_frames[i] = 0;
	}

	/* the talk and the listen */
	s_voice_mark mark;
	voice_mark(&mark);
	unsigned int start = port_link_test_milliseconds(), now = start;
	if (hosting)
		port_voice_talk(0, 1);
	for (; now - start < (unsigned int)speak_milliseconds + VOICE_LOBBY_LISTEN; now = port_link_test_milliseconds())
	{
		if (now - start >= (unsigned int)speak_milliseconds)
			port_voice_talk(0, 0);
		frame();
		pace();
		count++;
		for (long i = 0; !hosting && i < SAMPLED_PLAYERS; i++)
		{
			if ((all & (1 << i)) && !(local & (1 << i)) && voice_player_is_speaking(i))
			{
				marked++;
				talker = i;
			}
			if (port_voice_speakers_on((unsigned int)i))
				on_frames[i]++;
			if (port_voice_speakers_held((unsigned int)i) > held_most[i])
				held_most[i] = port_voice_speakers_held((unsigned int)i);
		}
	}
	port_voice_talk(0, 0);	/* also when one long frame went over the whole listen: the talk in the map begins the file anew */
	if (hosting)
	{
		printf("%svoice: the microphone gave %u frames in %ld ms of talk\n", who, port_voice_captured(0) - mark.given, speak_milliseconds);
		check(port_voice_captured(0) > mark.given, "voice: the host's microphone has something to say");
		return;
	}

	/* what a client heard of it */
	port_voice_heard heard;
	memset(&heard, 0, sizeof(heard));
	if (talker != NONE)
		port_voice_heard_from((unsigned int)talker, &heard);
	speak_lobby_talker = talker;
	/* a copy with no headset counts the talk's frames as unknown ones, since
	   they are not the scripted headset's (port_voice_hear) */
	unsigned int got = speakers ? heard.frames + heard.unknown : heard.frames;
	printf("%svoice: the %s got %u frames from player %ld (%u given up); the game took it as talking in %ld of %ld frames\n", who,
		speakers ? "engine" : "earpiece", got, talker, heard.lost, marked, count);
	check(talker != NONE && got > 0, "voice: this copy hears the host speak, and its game takes it as talking");
	if (talker == NONE)
		return;

	/* and played on its speakers */
	unsigned int fed = port_voice_speakers_fed((unsigned int)talker) - fed_before[talker];
	unsigned int held = port_voice_speakers_held((unsigned int)talker);
	printf("%sspeakers: the game had player %ld on them in %ld of %ld frames (on at the end: %d); %u of its frames were fed to "
		"the voice source, which held at most %u samples and holds %u at the end\n", who, talker, on_frames[talker], count,
		port_voice_speakers_on((unsigned int)talker), fed, held_most[talker], held);
	if (!speakers)
		return;
	check(on_frames[talker] > 0, "speakers: with no headset the game plays the talker on the speakers (port 4's priority 0, voice_talker_apply_routes 0x57eb0)");
	check(fed > 0 && fed >= got,
		"speakers: every frame of the talk is fed to the sound device's voice source, decoded (sound_voice_feed)");
	check(held_most[talker] > 0 && held == 0,
		"speakers: and the voice source has played it all by the end (its mixer takes it: sound_voice_mix)");
}

/* every copy talks at once in the lobby, and must hear every other member */
static void voice_in_the_lobby(const char *directory)
{
	if (!voice_asked)
		return;
	voice_wait_in_the_lobby(directory);
	step("voice: every copy talks in the lobby");
	dword local = voice_get_local_player_mask(), all = voice_get_player_mask();
	printf("%svoice in the lobby: the game's voice mode %ld, players %04lx, this copy's %04lx, headset %d\n", who,
		g_voice_globals.mode, (unsigned long)all, (unsigned long)local, (int)g_voice_xhv.communicator_present[0]);
	check(g_voice_xhv.initialized && g_voice_xhv.communicator_present[0],
		"voice: the game has this copy's headset (voice_xhv_create 0x55810 reads it from the engine)");

	/* the talk and the listen: the game's frames while everybody talks, and from a
	   second after it on, and in how many of each it took a player as talking */
	s_voice_mark mark;
	voice_mark(&mark);
	long count = 0, marked[SAMPLED_PLAYERS] = {0, 0, 0, 0}, late[SAMPLED_PLAYERS] = {0, 0, 0, 0}, late_count = 0;
	unsigned int start = port_link_test_milliseconds(), now = start;
	port_voice_talk(0, 1);
	for (; now - start < VOICE_LOBBY_TALK + VOICE_LOBBY_LISTEN; now = port_link_test_milliseconds())
	{
		if (now - start >= VOICE_LOBBY_TALK)
			port_voice_talk(0, 0);
		frame();
		pace();
		if (now - start < VOICE_LOBBY_TALK)
		{
			count++;
			for (long i = 0; i < SAMPLED_PLAYERS; i++)
				marked[i] += voice_player_is_speaking(i);
		}
		else if (now - start >= VOICE_LOBBY_TALK + 1000)
		{
			late_count++;
			for (long i = 0; i < SAMPLED_PLAYERS; i++)
				late[i] += voice_player_is_speaking(i);
		}
	}
	port_voice_talk(0, 0);

	/* what this copy gave, and what it heard of each other member */
	local = voice_get_local_player_mask();
	all = voice_get_player_mask();
	unsigned int given = port_voice_captured(0) - mark.given;
	long others = 0, heard_from = 0, shown = 0, still = 0;
	unsigned int changed = 0, swapped = 0, held = 0;
	printf("%svoice in the lobby: %ld frames of the game, players %04lx, this copy's %04lx; its headset gave %u frames\n", who, count,
		(unsigned long)all, (unsigned long)local, given);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (!(all & (1 << i)))
			continue;
		still += late[i];
		if (local & (1 << i))
		{
			printf("%s  player %ld (this copy's): the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after\n",
				who, i, marked[i], count, late[i], late_count);
			check(marked[i] * 2 > count, "voice: the game takes this copy's own player as talking while its headset talks (voice_player_is_speaking 0x53750)");
			continue;
		}
		s_voice_heard heard;
		voice_since(&mark, i, &heard);
		printf("%s  player %ld: heard %u frames, numbers %u to %u (%u missing between them, %u after a later one, %u changed); the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after\n",
			who, i, heard.frames, heard.first, heard.last, heard.lost, heard.swapped, heard.changed, marked[i], count, late[i], late_count);
		if (heard.swapped)
			printf("%s  player %ld: a frame out of order came at most %u numbers and %u ms after a later one\n", who, i, heard.behind, heard.late);
		port_voice_order order;
		memset(&order, 0, sizeof(order));
		port_voice_order_of((unsigned int)i, &order);
		printf("%s  player %ld: the engine held %u frames for an earlier one, dropped %u, gave up %u numbers, in %u runs\n",
			who, i, order.held, order.late, order.given_up, order.runs);
		held += order.held;
		others++;
		changed += heard.changed;
		swapped += heard.swapped;
		if (heard.frames * 10 > (unsigned int)(VOICE_LOBBY_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9)
			heard_from++;
		if (marked[i] * 2 > count)
			shown++;
	}
	check(given * 10 > (unsigned int)(VOICE_LOBBY_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9,
		"voice: the engine hands the game this copy's frames (more than nine in ten of a frame every 20 ms)");
	if (others != members_expected - 1 || heard_from != others)
		printf("%sstop: voice in the lobby: this copy heard %ld of %ld other members\n", who, heard_from, others);
	check(others == members_expected - 1 && heard_from == others,
		"voice: this copy hears every other member in the lobby (more than nine in ten of each one's frames)");
	check(changed == 0, "voice: no frame comes changed");
	if (held)
		printf("%svoice in the lobby: the engine put %u frames back in their talker's order\n", who, held);
	check(swapped == 0, "voice: every frame plays in its talker's order (the engine's order, voice_engine.cpp)");
	check(shown == others, "voice: the game takes every other member as talking while it talks (the engine's IsTalking, 0x551c0)");
	check(still == 0, "voice: a second after the talk the game takes nobody as talking");
}

#endif
