/* port: Tests the sound headset with files at both ends and with a stand-in
   for the host sound library (online_native_test_server.c).
   Start with voice_sound for the test sequence. sound_run feeds microphone
   frames back to the engine as speech from a remote player.
   Only online_native_test.cpp includes this file. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_SOUND_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_SOUND_H

#include "voice_codec.h"

enum { TEST_WAV_HEADER_BYTES = 44, SAMPLES_PER_MS = PORT_VOICE_CODEC_RATE / 1000 };

/* what a run of the sound headset did */
struct s_sound_run
{
	DWORD given;      /* microphone frames in processed batches, including deliberately lost frames */
	DWORD most;       /* the most gathered at once, including lost frames */
	bool talking;     /* the far end took the talker as talking meanwhile */
};

static DWORD sound_crowd;  /* extra talkers saying the same thing at once */

/* Skip talker 5, who already speaks at the far end of every run. */
static XUID crowd_talker(DWORD index)
{
	return test_talker(index < 5 ? index : index + 1);
}

/* Runs one engine as both ends of a voice exchange for milliseconds.
   It turns off push-to-talk after talk_for milliseconds. It sends the
   microphone frames back as the remote talker's speech in batches at
   least 83 ms apart, as the game does.
   Frames are numbered from zero in the order the microphone gives them.
   The remote talker misses frames from lost_from through lost_to - 1.
   Extra talkers receive every frame.
   Returns the frame count, the largest batch including lost frames,
   and whether the engine ever reports the remote talker as talking. */
static s_sound_run sound_run(XHVEngine *engine, XUID talker, unsigned int milliseconds, unsigned int talk_for, DWORD lost_from, DWORD lost_to,
	int port = 0)
{
	s_sound_run run;
	memset(&run, 0, sizeof(run));
	test_voice.relayed = 0;
	unsigned int start = port_net_milliseconds(), sent = start, now;
	port_voice_talk(port, 1);
	while ((now = port_net_milliseconds()) - start < milliseconds)
	{
		if (now - start >= talk_for)
			port_voice_talk(port, 0);
		engine->DoWork();
		if (now - sent >= 83)
		{
			sent = now;
			for (DWORD i = 0; i < test_voice.relayed; i++)
			{
				DWORD place = run.given + i;
				if (place < lost_from || place >= lost_to)
					engine->SubmitIncomingVoicePacket(talker, test_voice.relay[i], PORT_VOICE_FRAME_SIZE);
				for (DWORD k = 0; k < sound_crowd; k++)
					engine->SubmitIncomingVoicePacket(crowd_talker(k), test_voice.relay[i], PORT_VOICE_FRAME_SIZE);
			}
			if (test_voice.relayed > run.most)
				run.most = test_voice.relayed;
			run.given += test_voice.relayed;
			test_voice.relayed = 0;
			run.talking = run.talking || engine->IsTalking(talker);
		}
		port_test_sleep(16);
	}
	port_voice_talk(port, 0);
	return run;
}

/* Checks that a word in the spoken file comes through in the heard file
   60 to 500 ms later, with a similarity score of at least alike_least
   and about the same volume. Skip the first skip bytes of the heard file
   to get past its header. Reports the measurements if the check fails. */
static void sound_word(const char *spoken, const char *heard, int skip, int word, int alike_least, const char *what)
{
	int later = -1, alike = 0, loud = 0;
	bool read = port_test_heard(spoken, heard, skip, word, &later, &alike, &loud) == 0;
	bool matches = read && alike >= alike_least && loud >= 60 && loud <= 140 && later >= 60 && later <= 500;
	check(matches, what);
	if (!matches)
		printf("note: word %d: %d ms later, %d of 100 alike, %d of 100 as loud\n", word, later, alike, loud);
}

/* the sound headset's two settings, read at once with an engine (the port
   reads them at the next call for settings after the secure layer starts) */
static void sound_settings(XHVEngine *engine, const char *microphone, const char *earpiece)
{
	port_test_setenv("PORT_ONLINE_HEADSET_MICROPHONE", microphone);
	port_test_setenv("PORT_ONLINE_HEADSET_EARPIECE", earpiece);
	restart_xnet();
	if (engine)
		test_headset(engine, 0);
}

/* the test's files, in the folder it runs in: what is spoken, what the earpiece
   writes, one at another rate, and what the stand-in for the server writes */
static const char spoken[] = "voice-spoken.wav", heard[] = "voice-heard.wav", wrong[] = "voice-wrong.wav", played[] = "voice-played.raw";

/* the far talker registered anew, with the headset's counts kept */
static void sound_talker_anew(XHVEngine *engine)
{
	engine->UnregisterRemoteTalker(test_talker(5));
	engine->RegisterRemoteTalker(test_talker(5));
}

/* files at both ends */
static void sound_from_file_to_file(XHVEngine *engine)
{
	XUID five = test_talker(5);
	int sounding = 0;
	engine->RegisterRemoteTalker(five);
	/* Both files are configured. Of the first two ports, only port 0 has a headset. */
	check(test_headset(engine, 0) && !test_headset(engine, 1), "sound: files at both ends give port 0 alone a headset");
	s_sound_run run = sound_run(engine, five, 4200, 3700, 0, 0);
	/* the two words are 1,700 ms of 3,600: 85 frames, and up to 15 after
	   and 2 before each */
	bool frame_count_ok = run.given >= 85 && run.given <= 125;
	bool batch_size_ok = run.most <= 8;
	check(frame_count_ok && test_voice.bad_frames == 0, "sound: only the words are sent, not the pauses");
	check(run.talking && batch_size_ok, "sound: the far end takes the talker as talking");
	if (!frame_count_ok || !batch_size_ok)
		printf("note: %lu frames given, at most %lu together\n", (unsigned long)run.given, (unsigned long)run.most);
	sound_settings(engine, spoken, NULL);
	int size = port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &sounding);
	bool lengths_match = size >= 4100 * SAMPLES_PER_MS && size <= 4400 * SAMPLES_PER_MS &&
		sounding >= 1600 * SAMPLES_PER_MS && sounding <= 2600 * SAMPLES_PER_MS;
	check(lengths_match, "sound: the earpiece's file is as long as the run, and silent but for the words");
	if (!lengths_match)
		printf("note: %d samples, %d of them sound\n", size, sounding);
	sound_word(spoken, heard, TEST_WAV_HEADER_BYTES, 0, 80, "sound: the first word is heard, its wave like the one spoken");
	sound_word(spoken, heard, TEST_WAV_HEADER_BYTES, 1, 80, "sound: and the second");
}

/* three frames in a row lost in the first word */
static void sound_with_frames_lost(XHVEngine *engine)
{
	XUID five = test_talker(5);
	sound_settings(engine, spoken, heard);
	sound_talker_anew(engine);
	sound_run(engine, five, 4200, 3700, 20, 23);
	sound_settings(engine, spoken, NULL);
	check(test_order(5).given_up == 3, "sound: three lost frames are given up");
	sound_word(spoken, heard, TEST_WAV_HEADER_BYTES, 1, 80, "sound: and the next word is heard whole");
}

/* Checks that the voice mask roughly halves the pitch of the first word
   and that the whole word comes through. A second run without the mask
   supplies the normal pitch. The game selects this mask from the second
   entry in its profile settings table (voice_apply_player_voice_mask 0x53810). */
static void sound_with_a_mask(XHVEngine *engine)
{
	XUID five = test_talker(5);
	static const XHV_VOICE_MASK anonymous = XHV_VOICE_MASK_ANONYMOUS, none = XHV_VOICE_MASK_NONE;
	int masked = 0, after = 0, masked_sound = 0;
	for (int turn = 0; turn < 2; turn++)
	{
		sound_settings(engine, spoken, heard);
		sound_talker_anew(engine);
		check(SUCCEEDED(engine->SetVoiceMask(0, turn ? &none : &anonymous)), "sound: a voice mask is taken");
		sound_run(engine, five, 2200, 1700, 0, 0);
		sound_settings(engine, spoken, NULL);
		(turn ? after : masked) = port_test_pitch(heard, TEST_WAV_HEADER_BYTES);
		if (!turn)
			port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &masked_sound);
	}
	check(after >= 85 && after <= 150 && masked >= after * 40 / 100 && masked <= after * 68 / 100,
		"sound: with the game's voice mask the word is heard at half the pitch it has without");
	check(masked_sound >= 800 * SAMPLES_PER_MS && masked_sound <= 1400 * SAMPLES_PER_MS, "sound: and whole");
	printf("note: the voice mask: a voice heard at %d hertz is heard at %d with it\n", after, masked);
}

/* a full lobby: two say the same at the same time, then all fifteen.
   Each has a decoder and a row of blocks of its own, so two are the
   same wave twice as loud. Fifteen are more than a sample holds: it
   stays at its limit and must not come out at the other end */
static void sound_of_a_crowd(XHVEngine *engine)
{
	XUID five = test_talker(5);
	static const DWORD crowds[2] = { 1, 14 };
	for (int turn = 0; turn < 2; turn++)
	{
		sound_settings(engine, spoken, heard);
		sound_talker_anew(engine);
		sound_crowd = crowds[turn];
		for (DWORD k = 0; k < sound_crowd; k++)
			engine->RegisterRemoteTalker(crowd_talker(k));
		sound_run(engine, five, 2200, 1700, 0, 0);
		sound_settings(engine, spoken, NULL);
		for (DWORD k = 0; k < sound_crowd; k++)
			engine->UnregisterRemoteTalker(crowd_talker(k));
		sound_crowd = 0;
		int later = -1, alike = 0, loud = 0;
		port_test_heard(spoken, heard, TEST_WAV_HEADER_BYTES, 0, &later, &alike, &loud);
		printf("note: %lu say the same at once: %d ms later, %d of 100 alike, %d of 100 as loud\n", (unsigned long)crowds[turn] + 1, later,
			alike, loud);
		if (!turn)
			check(alike >= 80 && loud >= 150 && loud <= 250, "sound: two talkers at once are heard together, the wave the same and twice as loud");
		else
			check(alike >= 50 && loud >= 250, "sound: and so are fifteen, as loud as sound can be and not broken");
	}
}

/* the headset of who plays with the first gamepad, where the keyboard
   is player one: controller 1 has both ends, and controller 0 none */
static void sound_of_the_second_controller(XHVEngine *engine)
{
	XUID five = test_talker(5);
	port_test_setenv("PORT_ONLINE_HEADSET", "1");
	sound_settings(engine, spoken, heard);
	sound_talker_anew(engine);
	engine->DoWork();
	check(test_headset(engine, 1) && !test_headset(engine, 0), "sound: with the second controller named, that one has the headset alone");
	DWORD first_port_frames = test_voice.frames[0], second_port_frames = test_voice.frames[1];
	s_sound_run run = sound_run(engine, five, 2200, 1700, 0, 0, 1);
	sound_settings(engine, spoken, NULL);
	check(run.given >= 35 && test_voice.frames[1] - second_port_frames == run.given &&
			test_voice.frames[0] == first_port_frames,
		"sound: its microphone's frames are the second controller's");
	sound_word(spoken, heard, TEST_WAV_HEADER_BYTES, 0, 80, "sound: and its earpiece plays the far talker");
}

/* Checks that turning off a talker's playback affects only the chosen
   headset. The preceding test leaves the earpiece on port 1. Turning
   playback off on port 0 leaves the talker audible on port 1. Turning
   it off on port 1 silences the earpiece even though the frames arrive.
   The game can do this to play the talker through the speakers or to
   keep everyone here from hearing the talker. */
static void sound_of_a_talker_off_the_headset(XHVEngine *engine)
{
	XUID five = test_talker(5);
	int sounding = 0;
	for (DWORD off_port = 0; off_port < 2; off_port++)
	{
		sound_settings(engine, spoken, heard);
		sound_talker_anew(engine);
		port_voice_heard before = test_ear(5);
		check(port_voice_headset_on(5, 0) && port_voice_headset_on(5, 1) &&
			SUCCEEDED(engine->SetPlaybackPriority(five, off_port, (XHV_PLAYBACK_PRIORITY)-1)) && !port_voice_headset_on(5, (int)off_port) &&
			port_voice_headset_on(5, 1 - (int)off_port), "sound: a talker begins on every headset, and priority -1 turns it off one");
		sound_run(engine, five, 2200, 1700, 0, 0, 1);
		check(test_ear(5).frames - before.frames >= 35 && test_ear(5).off[off_port] - before.off[off_port] == test_ear(5).frames - before.frames &&
			test_ear(5).off[1 - off_port] == before.off[1 - off_port], "sound: its frames come, and are counted as off that one");
		sound_settings(engine, spoken, NULL);
		port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &sounding);
		check(off_port ? sounding == 0 : sounding >= 800 * SAMPLES_PER_MS,
			off_port ? "sound: a talker off the earpiece's port is not heard there" : "sound: one off another port's headset is");
		engine->SetPlaybackPriority(five, off_port, 0);
	}
	check(port_voice_headset_on(5, 0) && port_voice_headset_on(5, 1), "sound: and priority 0 turns it on again");
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
}

/* voice mail with the sound headset: a message recorded, and played there */
static BYTE message[sizeof(mail_message)];  /* same capacity as the scripted headset and g_voice_message_data */
static DWORD message_size;

/* Drive the engine for the requested time, a call each 16 ms. The first call comes at once: mail_updates, which does
   the same for the scripted headset, waits 16 ms before it. */
static void sound_work_for(XHVEngine *engine, unsigned int milliseconds)
{
	unsigned int start = port_net_milliseconds();
	while (port_net_milliseconds() - start < milliseconds)
	{
		engine->DoWork();
		port_test_sleep(16);
	}
}

/* Checks that the sound headset records a voice message and plays it back on the earpiece. */
static void sound_of_voice_mail(XHVEngine *engine)
{
	int sounding = 0;
	sound_settings(engine, spoken, heard);
	DWORD ready = test_voice.ready;
	check(SUCCEEDED(engine->VoiceMailRecord(0, 15000, sizeof(message), message)), "sound: a voice message records");
	port_voice_talk(0, 1);
	sound_work_for(engine, 1800);
	engine->VoiceMailStop(0);
	port_voice_talk(0, 0);
	message_size = test_voice.mail_size;
	check(test_voice.ready == ready + 1 && test_voice.mail_duration >= 900 && test_voice.mail_duration <= 1300,
		"sound: it holds the first word");
	sound_settings(engine, spoken, NULL);
	sound_settings(engine, spoken, heard);
	test_voice.mail_active[0] = SUCCEEDED(engine->VoiceMailPlay(0, message_size, message, FALSE));
	sound_work_for(engine, 1800);
	sound_settings(engine, spoken, NULL);
	port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &sounding);
	bool duration_ok = sounding >= 800 * SAMPLES_PER_MS && sounding <= 1400 * SAMPLES_PER_MS;
	check(!test_voice.mail_active[0] && duration_ok, "sound: and plays on the earpiece");
	if (!duration_ok)
		printf("note: %d samples of sound for %lu ms of message\n", sounding, (unsigned long)test_voice.mail_duration);
}

/* that message where the one earpiece, player one's, is not to play it */
static void sound_of_mail_elsewhere(XHVEngine *engine)
{
	static const struct
	{
		DWORD port;
		BOOL speakers;
		const char *what;
	} plays[3] = {
		{ 0, TRUE, "sound: a message forced onto the speakers is not in the earpiece as well" },
		{ 1, TRUE, "sound: nor is another player's on the speakers" },
		{ 1, FALSE, "sound: nor one for the headset of another player" } };
	port_test_setenv("PORT_ONLINE_HEADSET", "0,1");
	for (int i = 0; i < 3; i++)
	{
		int sounding = 0;
		sound_settings(engine, spoken, heard);
		unsigned int talker = PORT_VOICE_MAIL_EAR + plays[i].port;
		unsigned int fed = port_voice_speakers_fed(talker), frames = test_ear(talker).frames;
		bool taken = SUCCEEDED(engine->VoiceMailPlay(plays[i].port, message_size, message, plays[i].speakers));
		mail_updates(engine, 40);
		engine->VoiceMailStop(plays[i].port);
		sound_settings(engine, spoken, NULL);
		port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &sounding);
		check(taken && test_ear(talker).frames - frames >= 20 && (port_voice_speakers_fed(talker) != fed) == (plays[i].speakers != FALSE) &&
			sounding == 0, plays[i].what);
	}
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
}

/* a file that is not such a sound file: a silent microphone */
static void sound_from_a_wrong_file(XHVEngine *engine)
{
	sound_settings(engine, wrong, NULL);
	s_sound_run run = sound_run(engine, test_talker(5), 1000, 1000, 0, 0);
	check(test_headset(engine, 0) && run.given == 0, "sound: a file at another rate is not spoken (it says so); the headset stays");
}

/* Checks that the microphone and earpiece open separate streams on the
   stand-in sound server and that both words come through without
   push-to-talk. Also checks the space for fault reports on the headset
   threads. */
static void sound_through_the_server(XHVEngine *engine)
{
	XUID five = test_talker(5);
	static const char stacks[] = "voice-stacks.txt";
	port_test_remove(stacks);
	port_test_setenv("PORT_TEST_SERVER_SPOKEN", spoken);
	port_test_setenv("PORT_TEST_SERVER_HEARD", played);
	port_test_setenv("PORT_TEST_SERVER_STACKS", stacks);
	port_test_server_clock(1);
	sound_settings(engine, "host", "host");
	check(port_test_server_streams(2) == 0, "sound: the microphone and the earpiece each open a stream of the server's");
	sound_talker_anew(engine);
	s_sound_run run = sound_run(engine, five, 4200, 0, 0, 0);
	port_test_server_clock(0);
	sound_settings(engine, NULL, NULL);
	port_test_setenv("PORT_TEST_SERVER_STACKS", NULL);
	check(run.given >= 85 && run.given <= 125, "sound: the server's microphone speaks without a push to talk, the words only");
	sound_word(spoken, played, 0, 0, 80, "sound: through the server the first word is heard");
	sound_word(spoken, played, 0, 1, 80, "sound: and the second one");
	/* Check that both headset threads have space for fault reports.
	   On POSIX each thread in voice_sound.c first calls port_host_fault_stack.
	   The stand-in logs the alternate stack size on each thread. Each needs
	   at least 64 KB. On Windows the runtime reserves space when it starts
	   a thread. A return value of -1 means that startup code is in use. */
	unsigned long record_stack = 0, play_stack = 0;
	int stack_lines = port_test_thread_stacks(stacks, &record_stack, &play_stack);
	check(stack_lines == -1 || (stack_lines == 2 && record_stack >= 0x10000 && play_stack >= 0x10000),
		"sound: the microphone's thread and the earpiece's each have the runtime's stack for a fault's report "
		"(port_host_fault_stack)");
	if (stack_lines != -1)
		printf("note: the headset's threads' alternate signal stacks: %d lines, recording %lu bytes, playing %lu bytes\n",
			stack_lines, record_stack, play_stack);
	port_test_remove(stacks);
}

/* Checks that the headset stays present but silent without a sound server
   and disappears when its settings are removed. By the PC's clock: a headset's
   thread without a device waits by it for its next block, also as it is to end. */
static void sound_with_no_server(XHVEngine *engine)
{
	port_test_clock(0);
	port_test_setenv("PORT_TEST_SERVER_SPOKEN", NULL);
	port_test_setenv("PORT_TEST_SERVER_HEARD", NULL);
	sound_settings(engine, "host", "host");
	s_sound_run run = sound_run(engine, test_talker(5), 300, 300, 0, 0);
	check(test_headset(engine, 0) && run.given == 0, "sound: with no server the headset is silent (it says so)");
	sound_settings(engine, NULL, NULL);
	check(!test_headset(engine, 0), "sound: without the settings there is no headset again");
}

/* the parts above, one after another on one engine */
static void voice_sound(void)
{
	check(port_test_speech(spoken, PORT_VOICE_CODEC_RATE) == 0 && port_test_speech(wrong, 11025) == 0, "sound: two sound files to speak");
	sound_settings(NULL, spoken, heard);
	XHVEngine *engine = test_voice_create(15);
	check(engine != NULL, "sound: the engine");
	if (!engine)
		return port_test_clock(0);
	sound_from_file_to_file(engine);
	sound_with_frames_lost(engine);
	sound_with_a_mask(engine);
	sound_of_a_crowd(engine);
	sound_of_the_second_controller(engine);
	sound_of_a_talker_off_the_headset(engine);
	sound_of_voice_mail(engine);
	sound_of_mail_elsewhere(engine);
	sound_from_a_wrong_file(engine);
	sound_through_the_server(engine);
	sound_with_no_server(engine);
	engine->Release();
	port_test_remove(spoken);
	port_test_remove(heard);
	port_test_remove(wrong);
	port_test_remove(played);
}

#endif
