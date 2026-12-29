/* port: This file tests voice in the system link lobby and supplies the calls
   and counts shared by the voice tests. Start with voice_in_the_lobby for
   numbered frames from every headset, or speak_in_the_lobby for a sound file
   that the host speaks. See system_link_game_test_voice_mail.h for the host's
   recording and system_link_game_test_voice_map.h for the turns in the map.
   full_house_test.cpp has its own lobby test and shares some map helpers. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_VOICE_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_VOICE_H

#include "network_voice.h"
#include "voice_heard_test.h"

/* ---- the talk with the scripted headset (PORT_TEST_VOICE 1) ----
   Every copy has the scripted headset on its first port (PORT_ONLINE_HEADSET 0,
   online_host.h). Its frames carry numbers in place of sound, so a copy knows
   how many of a talker's frames it heard and how many were lost. The way from
   one headset to the other is the game's own: its engine hands it the talker's
   frames (LocalChatDataReady 0x555f0), it queues them for each listener
   (voice_send_local_chat_data 0x53a20), its network carries them with its
   packets (network_observer_channel_write_voice 0x765c0, voice_receive_packet
   0x54810), and the far end's game gives them to its own engine
   (voice_submit_incoming_packet 0x53890, voice_xhv_submit_packet 0x553b0).

   In the lobby, each copy waits for all players and connections. The host waits
   for the clients to report ready and gives the signal. All copies talk at once
   for VOICE_LOBBY_TALK and listen for VOICE_LOBBY_LISTEN more. The
   frames that the host relays can come out of order, and the engine must put
   them back. Then the host records and plays a voice message
   (voice_mail_on_the_host).

   In the map the players take turns of VOICE_TURN, in the order of their slots,
   by the game's tick count, so on every copy alike. The turn's player talks from
   VOICE_TALK_FROM to VOICE_TALK_TO. A live talker's ordinary speech goes to
   players within voice_reach. Voice counts a player as alive through the
   first second after death and while it has no previous unit. A talker
   that voice counts as dead reaches only listeners it counts as dead on
   the same side, at any distance. In a game without
   gamepad actions, the gamepads rest after the walk. The first round gives
   each player one turn where the players already stand. At the start of each
   turn in the second round, the host tries to put the listeners VOICE_EDGE
   inside the talker's reach. In the third round it tries to put them VOICE_EDGE
   outside. The rounds alternate from there. With gamepad actions, the players
   keep playing and the test uses the distances that result.
   For ordinary speech between players who have not muted each other, a listener
   who stays inside must hear the talker. One who stays outside must hear nothing.

   In a team game with PORT_TEST_RADIO 1, the talker holds the white button
   during speech in each outside round and for VOICE_RADIO_AROUND before
   and after. Beyond ordinary voice range, teammates must hear the talker
   unless either player has muted the other. Other teams must hear nothing
   (voice_observer_update_talk_button
   0x57620, voice_observer_update_local_talkers 0x57360). The test counts
   nearby listeners under the ordinary voice rule. The game tells the test
   which players share a team (voice_players_on_same_side 0x57270). Everybody starts on the
   first team, so with three machines or more the last client takes the second
   once the session has teams (radio_other_team). The lobby stops the countdown
   when there are more teams than the map's entry in the level tables takes, so
   the map comes from those tables. */

dword voice_get_player_mask(void);
long voice_get_connected_members(void);

enum	/* milliseconds, but for the frame rate and the number of turns */
{
	/* Both deadlines run from the start of the lobby wait. */
	VOICE_LOCAL_READY_MS = 10000,
	VOICE_LOBBY_READY_MS = 30000,
	VOICE_LOBBY_TALK = 4000,
	VOICE_LOBBY_LISTEN = 1500,
	VOICE_QUIET_AFTER = 1000,	/* from the end of speech until the game must show the talker as quiet */
	VOICE_TURN = 8000,
	VOICE_TALK_FROM = 1000,
	VOICE_TALK_TO = 5000,
	VOICE_MAP_TALK = VOICE_TALK_TO - VOICE_TALK_FROM,
	VOICE_LEAST_FRAME_RATE = 20,	/* the game's frames a second while somebody talks, for a turn that can be judged */
	VOICE_TURNS = 24,		/* the turns that are judged, and no later ones */
	VOICE_RADIO_AROUND = 300	/* the white button goes down this long before a talk, and up after */
};
static const real VOICE_EDGE = 1.0f;	/* how far inside or outside a talker's reach a listener is put */
static const real VOICE_MARGIN = 0.25f;	/* and who is nearer to its edge than this is neither */

static bool voice_asked;
static bool voice_radio;	/* PORT_TEST_RADIO */
static bool voice_radio_down;	/* this copy's gamepad holds the white button now */

/* whether this copy's player is the one on the second team: the last client's */
static bool radio_alone(void)
{
	return voice_radio && members_expected > 2 && this_is_the_last_client();
}

/* how far a talker's voice goes in a game, as
   voice_player_settings_update_proximity 0x57080 has it: the motion sensor's
   range (8 without the hud globals) and 1.5 */
static real voice_reach(void)
{
	return (g_hud_tag_settings ? g_hud_tag_settings->motion_sensor_range : k_default_voice_range) + k_voice_range_margin;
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
		mark->heard[i] = voice_heard_now(i);
	}
}

/* what was heard from a talker since a mark */
struct s_voice_heard
{
	unsigned int frames;	/* the talker's frames */
	unsigned int lost;	/* numbers missing between them */
	unsigned int swapped;	/* frames that came after a later one */
	unsigned int changed;	/* frames that are not the headset's */
	unsigned int first;	/* the first number, and the highest, when there is a frame */
	unsigned int highest_number;
	unsigned int behind;	/* since the copy began: the most numbers a frame out of order was behind, */
	unsigned int late;	/* and the most milliseconds */
};

static void voice_since(const s_voice_mark *mark, long talker, s_voice_heard *heard)
{
	const port_voice_heard now = voice_heard_now(talker);
	const port_voice_heard *then = &mark->heard[talker];
	heard->frames = now.frames - then->frames;
	heard->lost = now.lost - then->lost;
	heard->swapped = now.out_of_order - then->out_of_order;
	heard->changed = now.unknown - then->unknown;
	heard->first = now.first;
	heard->highest_number = now.highest_number;
	heard->behind = now.behind;
	heard->late = now.late;
	/* a frame out of order was counted as missing when the later one came */
	if (heard->lost >= heard->swapped)
		heard->lost -= heard->swapped;
}

/* Builds the name the host waits for in a 48-byte buffer. Client 1 has no suffix. */
static void client_event_file(char *name, long client, const char *event)
{
	if (client == 1)
		sprintf(name, "client-%s", event);
	else
		sprintf(name, "client%ld-%s", client, event);
}

/* the copies wait for each other in the lobby before they talk: each client says
   that it is ready with the file "NAME-voice-ready", and the host says when, with
   the file "voice-lobby" */
static void voice_wait_in_the_lobby(const char *directory)
{
	bool hosting = this_is_the_host();
	/* first until its own game has every member's player, its own too, and counts
	   every member as connected. The game can send voice to reachable members
	   before then (voice_routing_build_route 0x565c0). On a slow or lossy link
	   it learns of the others late */
	dword everyone = (1 << members_expected) - 1;
	unsigned int waited = port_link_test_milliseconds();
	while (((voice_get_player_mask() & everyone) != everyone || !voice_get_local_player_mask() ||
		(voice_get_connected_members() & everyone) != everyone) &&
		port_link_test_milliseconds() - waited < VOICE_LOCAL_READY_MS)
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
			char name[48];
			client_event_file(name, k, "voice-ready");
			while (!file_there(directory, numbered(name)) && port_link_test_milliseconds() - waited < VOICE_LOBBY_READY_MS)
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
		while (!file_there(directory, numbered("voice-lobby")) && port_link_test_milliseconds() - waited < VOICE_LOBBY_READY_MS)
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
   (voice_player_settings_update_passive 0x57960, voice_route_apply_port_output
   0x57d60, voice_talker_apply_routes 0x57eb0). So the copy must see the talker
   on there, the talk must be fed to the sound device's voice source
   (port_voice_speakers_fed), and by the end of the listen the voice source must
   hold no samples (port_voice_speakers_held 0). The script compares the
   copy's whole sound output with the file as well. */
static long speak_milliseconds;
static bool speakers_asked;
static long speak_lobby_talker = NONE;	/* a client: the player its game took as the talker in the lobby */

/* what a copy saw of the host's talk in the lobby */
struct s_speak_look
{
	long frames;		/* of the game, while it looked */
	long marked;		/* those in which the game took another player as talking, */
	long talker;		/* and which one, or NONE */
	/* the speakers: each player's voice frames fed before the talk, the game's
	   frames in which that player was on them, and the most samples that the
	   voice source held */
	unsigned int fed_before[SAMPLED_PLAYERS];
	long on_frames[SAMPLED_PLAYERS];
	unsigned int held_most[SAMPLED_PLAYERS];
};

/* Counts one player's frames on the speakers and keeps the largest sample queue seen. */
static void observe_speakers(long player, long &on_frames, unsigned int &held_most)
{
	unsigned int held = port_voice_speakers_held((unsigned int)player);
	on_frames += port_voice_speakers_on((unsigned int)player) != 0;
	if (held > held_most)
		held_most = held;
}

/* the host speaks its file, and every copy goes on for VOICE_LOBBY_LISTEN after the talk */
static void speak_and_look(bool hosting, s_speak_look *look)
{
	const unsigned int talk = (unsigned int)speak_milliseconds;
	dword others = voice_get_player_mask() & ~voice_get_local_player_mask();
	memset(look, 0, sizeof(*look));
	look->talker = NONE;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
		look->fed_before[i] = port_voice_speakers_fed((unsigned int)i);
	unsigned int start = port_link_test_milliseconds(), now = start;
	if (hosting)
		port_voice_talk(0, 1);
	for (; now - start < talk + VOICE_LOBBY_LISTEN; now = port_link_test_milliseconds())
	{
		if (now - start >= talk)
			port_voice_talk(0, 0);
		frame();
		pace();
		look->frames++;
		for (long i = 0; !hosting && i < SAMPLED_PLAYERS; i++)
		{
			observe_speakers(i, look->on_frames[i], look->held_most[i]);
			if (others >> i & 1 && voice_player_is_speaking(i))
			{
				look->marked++;
				look->talker = i;
			}
		}
	}
	port_voice_talk(0, 0);	/* also when one long frame went over the whole listen: the talk in the map begins the file anew */
}

/* Reports how the client plays the talk through its speakers. look must name a
   talker. got is how many frames of the talk this copy heard. speakers says
   that the client has no headset. Then the function also checks that the game
   routes the talk to the speakers and feeds at least got frames to the sound
   device. It checks that the queue holds samples and ends empty.
   A client with a headset plays nothing on the speakers and
   only reports the counts. */
static void check_speakers_played_talk(const s_speak_look *look, unsigned int got, bool speakers)
{
	long talker = look->talker;
	unsigned int fed = port_voice_speakers_fed((unsigned int)talker) - look->fed_before[talker];
	unsigned int held = port_voice_speakers_held((unsigned int)talker);
	printf("%sspeakers: the game had player %ld on them in %ld of %ld frames (on at the end: %d); %u of its frames were fed to "
		"the voice source, which held at most %u samples and holds %u at the end\n", who, talker, look->on_frames[talker], look->frames,
		port_voice_speakers_on((unsigned int)talker), fed, look->held_most[talker], held);
	if (!speakers)
		return;
	check(look->on_frames[talker] > 0,
		"speakers: with no headset the game plays the talker on the speakers (port 4's priority 0, voice_talker_apply_routes 0x57eb0)");
	check(fed > 0 && fed >= got,
		"speakers: every frame of the talk is fed to the sound device's voice source, decoded (sound_voice_feed)");
	check(look->held_most[talker] > 0 && held == 0,
		"speakers: and the voice source has played it all by the end (its mixer takes it: sound_voice_mix)");
}

/* a client: what it heard of the host */
static void speak_was_heard(const s_speak_look *look, bool speakers)
{
	const port_voice_heard heard = voice_heard_now(look->talker);
	speak_lobby_talker = look->talker;
	/* a copy with no headset counts the talk's frames as unknown ones, since
	   they are not the scripted headset's (port_voice_hear) */
	unsigned int got = speakers ? heard.frames + heard.unknown : heard.frames;
	printf("%svoice: the %s got %u frames from player %ld (%u given up); the game took it as talking in %ld of %ld frames\n", who,
		speakers ? "engine" : "earpiece", got, look->talker, heard.lost, look->marked, look->frames);
	check(look->talker != NONE && got > 0, "voice: this copy hears the host speak, and its game takes it as talking");
	if (look->talker != NONE)
		check_speakers_played_talk(look, got, speakers);
}

/* Checks that the voice engine is running and port 0 has the expected headset state. */
static void check_lobby_headset(bool present)
{
	check(g_voice_xhv.initialized && g_voice_xhv.communicator_present[0] == present, present ?
		"voice: the game has this copy's headset (voice_xhv_create 0x55810 reads it from the engine)" :
		"voice: this copy has no headset, and the game's voice is up (voice_xhv_create 0x55810)");
}

static void speak_in_the_lobby(const char *directory)
{
	if (!speak_milliseconds)
		return;
	bool hosting = this_is_the_host(), speakers = speakers_asked && !hosting;
	voice_wait_in_the_lobby(directory);
	step("voice: the host speaks in the lobby");
	check_lobby_headset(!speakers);
	unsigned int given = port_voice_captured(0);
	s_speak_look look;
	speak_and_look(hosting, &look);
	if (!hosting)
	{
		speak_was_heard(&look, speakers);
		return;
	}
	given = port_voice_captured(0) - given;
	printf("%svoice: the microphone gave %u frames in %ld ms of talk\n", who, given, speak_milliseconds);
	check(given > 0, "voice: the host's microphone has something to say");
}

/* how often a copy's game took each player as talking in the lobby: while all
   talk, and from a second after it on */
struct s_lobby_talk
{
	long frames, late_frames;	/* the game's, in each of the two times */
	long marked[SAMPLED_PLAYERS], late[SAMPLED_PLAYERS];
};

static void lobby_talk(s_lobby_talk *talk)
{
	memset(talk, 0, sizeof(*talk));
	unsigned int start = port_link_test_milliseconds(), now = start;
	port_voice_talk(0, 1);
	for (; now - start < VOICE_LOBBY_TALK + VOICE_LOBBY_LISTEN; now = port_link_test_milliseconds())
	{
		bool talks = now - start < VOICE_LOBBY_TALK;
		bool late = now - start >= VOICE_LOBBY_TALK + VOICE_QUIET_AFTER;
		if (!talks)
			port_voice_talk(0, 0);
		frame();
		pace();
		talk->frames += talks;
		talk->late_frames += late;
		for (long i = 0; (talks || late) && i < SAMPLED_PLAYERS; i++)
			(talks ? talk->marked : talk->late)[i] += voice_player_is_speaking(i);
	}
	port_voice_talk(0, 0);
}

/* what a copy heard of the other members, added up */
struct s_lobby_heard
{
	long others, whole, shown;	/* the members, those heard nearly whole, and those the game took as talking */
	unsigned int changed, swapped, held;	/* frames */
};

/* True if the count exceeds nine tenths of the voice frames scheduled for this talk. */
static bool more_than_nine_tenths(unsigned int frames, unsigned int talk_ms)
{
	const unsigned int expected = talk_ms / PORT_VOICE_FRAME_MILLISECONDS;
	return frames > expected * 9 / 10;
}

static void lobby_heard_from(const s_voice_mark *mark, const s_lobby_talk *talk, long player, s_lobby_heard *all)
{
	s_voice_heard heard;
	port_voice_order order;
	voice_since(mark, player, &heard);
	printf("%s  player %ld: heard %u frames, numbers %u to %u (%u missing between them, %u after a later one, %u changed); "
		"the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after\n",
		who, player, heard.frames, heard.first, heard.highest_number, heard.lost, heard.swapped, heard.changed, talk->marked[player],
		talk->frames, talk->late[player], talk->late_frames);
	if (heard.swapped)
		printf("%s  player %ld: a frame out of order came at most %u numbers and %u ms after a later one\n", who, player, heard.behind, heard.late);
	memset(&order, 0, sizeof(order));
	port_voice_order_of((unsigned int)player, &order);
	printf("%s  player %ld: the engine held %u frames for an earlier one, dropped %u, gave up %u numbers, in %u runs\n",
		who, player, order.held, order.late, order.given_up, order.runs);
	all->others++;
	all->whole += more_than_nine_tenths(heard.frames, VOICE_LOBBY_TALK);
	all->shown += talk->marked[player] * 2 > talk->frames;
	all->changed += heard.changed;
	all->swapped += heard.swapped;
	all->held += order.held;
}

/* every copy talks at once in the lobby, and must hear every other member */
static void voice_in_the_lobby(const char *directory)
{
	if (!voice_asked)
		return;
	voice_wait_in_the_lobby(directory);
	step("voice: every copy talks in the lobby");
	printf("%svoice in the lobby: the game's voice mode %ld, players %04lx, this copy's %04lx, headset %d\n", who,
		g_voice_globals.mode, (unsigned long)voice_get_player_mask(), (unsigned long)voice_get_local_player_mask(),
		(int)g_voice_xhv.communicator_present[0]);
	check_lobby_headset(true);

	/* the talk and the listen: the game's frames while everybody talks, and from a
	   second after it on, and in how many of each it took a player as talking */
	s_voice_mark mark;
	s_lobby_talk talk;
	s_lobby_heard all;
	voice_mark(&mark);
	lobby_talk(&talk);
	dword local = voice_get_local_player_mask(), players = voice_get_player_mask();
	unsigned int given = port_voice_captured(0) - mark.given;
	long still = 0;
	printf("%svoice in the lobby: %ld frames of the game, players %04lx, this copy's %04lx; its headset gave %u frames\n", who, talk.frames,
		(unsigned long)players, (unsigned long)local, given);
	memset(&all, 0, sizeof(all));
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (!(players >> i & 1))
			continue;
		still += talk.late[i];
		if (!(local >> i & 1))
		{
			lobby_heard_from(&mark, &talk, i, &all);
			continue;
		}
		printf("%s  player %ld (this copy's): the game took it as talking in %ld of %ld frames, and in %ld of %ld a second after\n",
			who, i, talk.marked[i], talk.frames, talk.late[i], talk.late_frames);
		check(talk.marked[i] * 2 > talk.frames,
			"voice: the game takes this copy's own player as talking while its headset talks (voice_player_is_speaking 0x53750)");
	}
	check(more_than_nine_tenths(given, VOICE_LOBBY_TALK),
		"voice: the engine hands the game this copy's frames (more than nine in ten of a frame every 20 ms)");
	if (all.others != members_expected - 1 || all.whole != all.others)
		printf("%sstop: voice in the lobby: this copy heard %ld of %ld other members\n", who, all.whole, all.others);
	check(all.others == members_expected - 1 && all.whole == all.others,
		"voice: this copy hears every other member in the lobby (more than nine in ten of each one's frames)");
	check(all.changed == 0, "voice: no frame comes changed");
	if (all.held)
		printf("%svoice in the lobby: the engine put %u frames back in their talker's order\n", who, all.held);
	check(all.swapped == 0, "voice: every frame plays in its talker's order (the engine's order, voice_engine.cpp)");
	check(all.shown == all.others, "voice: the game takes every other member as talking while it talks (the engine's IsTalking, 0x551c0)");
	check(still == 0, "voice: a second after the talk the game takes nobody as talking");
}

#include "system_link_game_test_voice_mail.h"

#endif
