/* port: Tests the sound headset with files at both ends and with a stand-in
   for the host sound library (online_native_test_server.c).
   Start with voice_sound for the test sequence. sound_run feeds microphone
   frames back to the engine as speech from a remote player.
   The engine's callbacks, their record test_voice and the helpers whose names
   begin with test_ are in online_native_test_voice.h.
   Only online_native_test.cpp includes this file, after that one. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_SOUND_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_SOUND_H

#include "voice_codec.h"

enum { TEST_WAV_HEADER_BYTES = 44, SAMPLES_PER_MS = PORT_VOICE_CODEC_RATE / 1000 };

/* what a run of the sound headset did */
struct s_sound_run
{
	DWORD given;      /* microphone frames in processed batches, including deliberately lost frames */
	DWORD most;       /* the most gathered at once, including lost frames */
	DWORD talks;      /* how often the far end's mark for the talker went on */
	bool talking;     /* the mark at the end of the run */
};

static DWORD sound_crowd;  /* extra talkers saying the same thing at once */

/* Returns the extra talker with this index, counted from 0. Talker 5 is left
   out, since it already speaks at the far end of every run. */
static XUID crowd_talker(DWORD index)
{
	return test_talker(index < 5 ? index : index + 1);
}

/* Runs one engine as both ends of a voice exchange for milliseconds.
   It turns off push-to-talk after talk_for milliseconds. It sends the
   microphone frames back as the remote talker's speech in batches at
   least 83 ms apart. The game's default rate for voice alone is 12 packets a second.
   Frames are numbered from zero in the order the microphone gives them.
   The remote talker misses frames from lost_from through lost_to - 1.
   Extra talkers (sound_crowd) receive every frame.
   port is the controller port whose push-to-talk goes on and off.
   It asks for the talker's mark every 16 ms, as the game does for each
   picture. Returns the frame count, the largest batch including lost frames,
   how often the mark went on and whether it is on at the end. */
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
		}
		bool talks = engine->IsTalking(talker) != FALSE;
		run.talks += talks && !run.talking;
		run.talking = talks;
		port_test_sleep(16);
	}
	port_voice_talk(port, 0);
	return run;
}

/* the test's files, in the folder it runs in: what is spoken, what the earpiece
   writes, one at another rate, and what the stand-in for the server writes.
   The speech lasts 3,600 ms. It has two words, from 400 to 1,300 ms and from
   2,200 to 3,000 ms (online_native_test_host.c, port_test_words). So a run of
   4,200 ms has both words. A run of 2,200 ms whose talk ends after 1,700 ms
   has only the first. */
static const char spoken[] = "voice-spoken.wav", heard[] = "voice-heard.wav", wrong[] = "voice-wrong.wav", played[] = "voice-played.raw";

/* Allow 500 ms to play the last frames after push-to-talk ends.
   The sample limits allow for the quiet edges and the tail of the first word. */
enum
{
	BOTH_WORDS_MS = 4200,
	BOTH_WORDS_TALK_MS = 3700,
	FIRST_WORD_MS = 2200,
	FIRST_WORD_TALK_MS = 1700,
	FIRST_WORD_MIN_SAMPLES = 800 * SAMPLES_PER_MS,
	FIRST_WORD_MAX_SAMPLES = 1400 * SAMPLES_PER_MS,
	MIN_WORD_SIMILARITY = 80
};

/* Checks that a word in the spoken file comes through in the heard file
   60 to 500 ms later, with a similarity score of at least 80 out of 100
   at the reduced earpiece level. The test speaks into its own microphone
   throughout each word, so the first part fades and the rest plays at a
   quarter of the resting level. Skip the first skip bytes of the heard file
   to get past its header. Reports the measurements if the check fails. */
static void sound_word(const char *recording, int skip, int word, const char *what)
{
	int later = -1, alike = 0, loud = 0;
	bool read = port_test_heard(spoken, recording, skip, word, &later, &alike, &loud) == 0;
	bool matches = read && alike >= MIN_WORD_SIMILARITY && loud >= 18 && loud <= 50 && later >= 60 && later <= 500;
	check(matches, what);
	if (!matches)
		printf("note: word %d: %d ms later, %d of 100 alike, %d of 100 as loud\n", word, later, alike, loud);
}

/* Sets the sound headset's microphone and earpiece, NULL for none, and starts
   the secure layer anew so that the port reads the settings again. With an
   engine they are read at once. Without one, they are read at the next call
   that needs the settings.
   A change of either setting closes the earpiece's old file. So a test takes
   the earpiece away before it reads what was heard. */
static void sound_settings(XHVEngine *engine, const char *microphone, const char *earpiece)
{
	port_test_setenv("PORT_ONLINE_HEADSET_MICROPHONE", microphone);
	port_test_setenv("PORT_ONLINE_HEADSET_EARPIECE", earpiece);
	restart_xnet();
	if (engine)
		test_headset(engine, 0);
}

/* Open the two sound files and register the far talker again for a fresh run. */
static void start_hearing(XHVEngine *engine, XUID talker)
{
	sound_settings(engine, spoken, heard);
	test_anew(engine, talker);
}

/* Close the earpiece's file so the test can read the complete recording. */
static void close_heard_file(XHVEngine *engine)
{
	sound_settings(engine, spoken, NULL);
}

/* Return true if the frame count fits both words. Their 1,700 ms give
   85 frames. Allow up to 10 after and 2 before each word, plus some margin. */
static bool two_words_sent(DWORD frames)
{
	return frames >= 85 && frames <= 115;
}

/* Checks that speech from the microphone's file reaches the earpiece's file.
   The microphone sends the words and some quiet frames around them. Both words are heard. */
static void sound_from_file_to_file(XHVEngine *engine)
{
	XUID five = test_talker(5);
	int sounding = 0;
	engine->RegisterRemoteTalker(five);
	/* Both files are configured. Of the first two ports, only port 0 has a headset. */
	check(test_headset(engine, 0) && !test_headset(engine, 1), "sound: files at both ends give port 0 alone a headset");
	s_sound_run run = sound_run(engine, five, BOTH_WORDS_MS, BOTH_WORDS_TALK_MS, 0, 0);
	bool frame_count_ok = two_words_sent(run.given);
	bool batch_size_ok = run.most <= 8;
	check(frame_count_ok && test_voice.bad_frames == 0, "sound: only the words are sent, not the pauses");
	bool marks_ok = run.talks == 2 && !run.talking;
	check(marks_ok && batch_size_ok, "sound: the far end's mark goes on once for each word and off again");
	if (!frame_count_ok || !batch_size_ok || !marks_ok)
		printf("note: %lu frames given, at most %lu together, the mark went on %lu times\n", (unsigned long)run.given,
			(unsigned long)run.most, (unsigned long)run.talks);
	close_heard_file(engine);
	int size = port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &sounding);
	bool lengths_match = size >= 4100 * SAMPLES_PER_MS && size <= 4400 * SAMPLES_PER_MS &&
		sounding >= 1600 * SAMPLES_PER_MS && sounding <= 2600 * SAMPLES_PER_MS;
	check(lengths_match, "sound: the earpiece's file is as long as the run, and silent but for the words");
	if (!lengths_match)
		printf("note: %d samples, %d of them sound\n", size, sounding);
	sound_word(heard, TEST_WAV_HEADER_BYTES, 0, "sound: the first word is heard, its wave like the one spoken");
	sound_word(heard, TEST_WAV_HEADER_BYTES, 1, "sound: and the second");
}

/* three frames in a row lost in the first word */
static void sound_with_frames_lost(XHVEngine *engine)
{
	XUID five = test_talker(5);
	start_hearing(engine, five);
	sound_run(engine, five, BOTH_WORDS_MS, BOTH_WORDS_TALK_MS, 20, 23);
	close_heard_file(engine);
	check(test_order(5).given_up == 3, "sound: three lost frames are given up");
	sound_word(heard, TEST_WAV_HEADER_BYTES, 1, "sound: and the next word is heard whole");
}

/* Return true if the nonzero samples account for a whole first word. */
static bool first_word_duration_ok(int samples)
{
	return samples >= FIRST_WORD_MIN_SAMPLES && samples <= FIRST_WORD_MAX_SAMPLES;
}

/* Play the first word on the given number of extra voices as well. */
static void first_word_together(XHVEngine *engine, DWORD extra)
{
	XUID five = test_talker(5);
	start_hearing(engine, five);
	sound_crowd = extra;
	for (DWORD i = 0; i < extra; i++)
		engine->RegisterRemoteTalker(crowd_talker(i));
	sound_run(engine, five, FIRST_WORD_MS, FIRST_WORD_TALK_MS, 0, 0);
	close_heard_file(engine);
	for (DWORD i = 0; i < extra; i++)
		engine->UnregisterRemoteTalker(crowd_talker(i));
	sound_crowd = 0;
}

/* The anonymous voice keeps its pitch. Compare the first word with
   and without the mask. Play several copies together to keep the softer
   voice above the pitch meter's minimum level. Four copies compensate
   for the earpiece fade. Eight compensate for the mask as well. That the
   mask reaches the microphone shows in the level of one copy and in the
   likeness to the word as it was spoken. */
static void sound_with_a_mask(XHVEngine *engine)
{
	static const XHV_VOICE_MASK anonymous = XHV_VOICE_MASK_ANONYMOUS, none = XHV_VOICE_MASK_NONE;
	int masked = 0, unmasked = 0, masked_sound = 0, later = 0, alike[2] = {0}, loud[2] = {0};
	for (int turn = 0; turn < 2; turn++)
	{
		check(SUCCEEDED(engine->SetVoiceMask(0, turn ? &none : &anonymous)), "sound: a voice mask is taken");
		first_word_together(engine, turn ? 3 : 7);
		(turn ? unmasked : masked) = port_test_pitch(heard, TEST_WAV_HEADER_BYTES);
		if (!turn)
			port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &masked_sound);
		port_test_heard(spoken, heard, TEST_WAV_HEADER_BYTES, 0, &later, &alike[turn], &loud[turn]);
		loud[turn] /= turn ? 4 : 8;
	}
	check(unmasked >= 85 && unmasked <= 150 && masked >= unmasked * 80 / 100 && masked <= unmasked * 120 / 100,
		"sound: with the game's voice mask the word is heard at about the same pitch it has without");
	check(first_word_duration_ok(masked_sound), "sound: and whole");
	check(loud[0] * 100 <= loud[1] * 60 && alike[0] + 10 <= alike[1],
		"sound: the mask reaches the microphone: each copy is softer and less like the spoken word");
	printf("note: with the mask a copy is %d of 100 as loud and %d of 100 alike, without it %d and %d\n", loud[0], alike[0], loud[1],
		alike[1]);
	printf("note: the voice mask: a voice heard at %d hertz is heard at %d with it\n", unmasked, masked);
}

/* A full lobby while the listener speaks: two say the same at the same time, then all fifteen.
   Each has a decoder and a row of blocks of its own, so two are the
   same wave twice as loud. Fifteen are more than a sample holds: it
   stays at its limit and must not come out at the other end */
static void sound_of_a_crowd(XHVEngine *engine)
{
	static const DWORD crowds[2] = { 1, 14 };
	for (int turn = 0; turn < 2; turn++)
	{
		first_word_together(engine, crowds[turn]);
		int later = -1, alike = 0, loud = 0;
		port_test_heard(spoken, heard, TEST_WAV_HEADER_BYTES, 0, &later, &alike, &loud);
		printf("note: %lu say the same at once: %d ms later, %d of 100 alike, %d of 100 as loud\n", (unsigned long)crowds[turn] + 1, later,
			alike, loud);
		if (!turn)
			check(alike >= MIN_WORD_SIMILARITY && loud >= 40 && loud <= 95,
				"sound: two talkers at once are heard together, the wave the same and twice as loud");
		else
			check(alike >= 50 && loud >= 250, "sound: and so are fifteen, as loud as sound can be and not broken");
	}
}

/* Checks that PORT_ONLINE_HEADSET=1 gives the microphone and the earpiece to
   controller 1 and none to controller 0. A player with the first gamepad is
   controller 1 where the keyboard is player one.
   Leaves the setting for sound_of_a_talker_off_the_headset, which removes it. */
static void sound_of_the_second_controller(XHVEngine *engine)
{
	XUID five = test_talker(5);
	port_test_setenv("PORT_ONLINE_HEADSET", "1");
	start_hearing(engine, five);
	engine->DoWork();
	check(test_headset(engine, 1) && !test_headset(engine, 0), "sound: with the second controller named, that one has the headset alone");
	DWORD first_port_frames = test_voice.frames[0], second_port_frames = test_voice.frames[1];
	s_sound_run run = sound_run(engine, five, FIRST_WORD_MS, FIRST_WORD_TALK_MS, 0, 0, 1);
	close_heard_file(engine);
	check(run.given >= 35 && test_voice.frames[1] - second_port_frames == run.given &&
			test_voice.frames[0] == first_port_frames,
		"sound: its microphone's frames are the second controller's");
	sound_word(heard, TEST_WAV_HEADER_BYTES, 0, "sound: and its earpiece plays the far talker");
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
		start_hearing(engine, five);
		port_voice_heard before = voice_heard_now(5);
		check(port_voice_headset_on(5, 0) && port_voice_headset_on(5, 1) &&
			SUCCEEDED(engine->SetPlaybackPriority(five, off_port, (XHV_PLAYBACK_PRIORITY)-1)) && !port_voice_headset_on(5, (int)off_port) &&
			port_voice_headset_on(5, 1 - (int)off_port), "sound: a talker begins on every headset, and priority -1 turns it off one");
		sound_run(engine, five, FIRST_WORD_MS, FIRST_WORD_TALK_MS, 0, 0, 1);
		port_voice_heard after = voice_heard_now(5);
		unsigned int frames = after.frames - before.frames;
		check(frames >= 35 && after.off[off_port] - before.off[off_port] == frames &&
			after.off[1 - off_port] == before.off[1 - off_port], "sound: its frames come, and are counted as off that one");
		close_heard_file(engine);
		port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &sounding);
		check(off_port ? sounding == 0 : sounding >= FIRST_WORD_MIN_SAMPLES,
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
	close_heard_file(engine);
	sound_settings(engine, spoken, heard);
	test_voice.mail_active[0] = SUCCEEDED(engine->VoiceMailPlay(0, message_size, message, FALSE));
	sound_work_for(engine, 1800);
	close_heard_file(engine);
	port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &sounding);
	bool duration_ok = first_word_duration_ok(sounding);
	check(!test_voice.mail_active[0] && duration_ok, "sound: and plays on the earpiece");
	if (!duration_ok)
		printf("note: %d samples of sound for %lu ms of message\n", sounding, (unsigned long)test_voice.mail_duration);
}

/* Checks that the message from sound_of_voice_mail stays out of the earpiece,
   which is player one's, when it goes to the speakers or to another player's
   headset. */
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
		unsigned int fed = port_voice_speakers_fed(talker), frames = voice_heard_now(talker).frames;
		bool taken = SUCCEEDED(engine->VoiceMailPlay(plays[i].port, message_size, message, plays[i].speakers));
		mail_updates(engine, 40);
		engine->VoiceMailStop(plays[i].port);
		close_heard_file(engine);
		port_test_sound_size(heard, TEST_WAV_HEADER_BYTES, &sounding);
		check(taken && voice_heard_now(talker).frames - frames >= 20 && (port_voice_speakers_fed(talker) != fed) == (plays[i].speakers != FALSE) &&
			sounding == 0, plays[i].what);
	}
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
}

/* Checks that a sound file at another rate than 8,000 samples a second gives
   a silent microphone, and that the headset stays. */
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
	test_anew(engine, five);
	s_sound_run run = sound_run(engine, five, BOTH_WORDS_MS, 0, 0, 0);
	port_test_server_clock(0);
	sound_settings(engine, NULL, NULL);
	port_test_setenv("PORT_TEST_SERVER_STACKS", NULL);
	check(two_words_sent(run.given), "sound: the server's microphone speaks without a push to talk, the words only");
	sound_word(played, 0, 0, "sound: through the server the first word is heard");
	sound_word(played, 0, 1, "sound: and the second one");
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

/* Makes the sound files, runs the parts above on one engine and removes the
   files. If engine creation fails, the speech files remain.
   The order matters: the first part registers the far talker,
   sound_of_a_talker_off_the_headset uses the setting of the part before it,
   and sound_of_mail_elsewhere plays the message of the part before it.
   The caller puts the test on its own clock first (port_test_clock). On
   return the PC's clock runs again. */
static void voice_sound(void)
{
	check(port_test_speech(spoken, PORT_VOICE_CODEC_RATE) == 0 && port_test_speech(wrong, 11025) == 0, "sound: two sound files to speak");
	sound_settings(NULL, spoken, heard);
	XHVEngine *engine = test_voice_create(15);
	check(engine != NULL, "sound: the engine");
	if (!engine)
	{
		port_test_clock(0);
		return;
	}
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
