/* port: tests the native voice engine with a scripted headset at both ends
   of one process. Start at voice() near the end of this file. It checks
   who can talk, the order of a talker's frames, the speakers, voice mail,
   and what happens when a talker sends a flood of frames.
   Only online_native_test.cpp includes this file. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_VOICE_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_VOICE_H

#include "voice_codec.h"
#include "voice_heard_test.h"
#include "online_messages.h"

/* The speakers decode a frame as speech if its first headset byte
   lacks the scripted marker (0xa4 plus the port number, 0 through 3).
   Any byte outside that range works here (port_voice_scripted in voice_headset.c). */
static const BYTE test_speech_byte = 0x37;

enum { TEST_KEPT_FRAMES = 64, TEST_RELAY_FRAMES = 256 };

/* What the engine tells the test through its callbacks. test_voice_create
   clears the whole record for each new engine. */
struct s_test_voice_calls
{
	DWORD frames[PORT_VOICE_PORTS];   /* how many frames each port gave chat */
	BYTE kept[PORT_VOICE_PORTS][TEST_KEPT_FRAMES][PORT_VOICE_FRAME_SIZE];  /* first frames per port */
	BYTE relay[TEST_RELAY_FRAMES][PORT_VOICE_FRAME_SIZE];                 /* waiting for sound_run */
	DWORD relayed;
	DWORD bad_frames;      /* of another size, or of no port */
	DWORD updates;         /* CommunicatorStatusUpdate's calls, and the last one's words */
	DWORD last_port;
	XHV_VOICE_COMMUNICATOR_STATUS last_status;
	DWORD mail;            /* voice mail's calls: both kinds, recorded, stopped; and the last one's words */
	DWORD ready;
	DWORD stopped;
	DWORD mail_port;
	DWORD mail_duration;
	DWORD mail_size;
	bool mail_active[PORT_VOICE_PORTS];
};

static s_test_voice_calls test_voice;

/* the game's side of the engine, as c_voice_xhv is (network_voice.cpp):
   it keeps what the callbacks tell it */
class c_test_voice : public ITitleXHV
{
public:
	HRESULT __stdcall LocalChatDataReady(DWORD port, DWORD size, void *data)
	{
		if (size != PORT_VOICE_FRAME_SIZE || port >= PORT_VOICE_PORTS)
			test_voice.bad_frames++;
		else if (test_voice.frames[port] < TEST_KEPT_FRAMES)
			memcpy(test_voice.kept[port][test_voice.frames[port]], data, PORT_VOICE_FRAME_SIZE);
		if (port < PORT_VOICE_PORTS)
			test_voice.frames[port]++;
		if (size == PORT_VOICE_FRAME_SIZE && test_voice.relayed < TEST_RELAY_FRAMES)
			memcpy(test_voice.relay[test_voice.relayed++], data, PORT_VOICE_FRAME_SIZE);
		return S_OK;
	}
	HRESULT __stdcall CommunicatorStatusUpdate(DWORD port, XHV_VOICE_COMMUNICATOR_STATUS status)
	{
		test_voice.updates++;
		test_voice.last_port = port;
		test_voice.last_status = status;
		return S_OK;
	}
	HRESULT __stdcall SpeechRecognized(DWORD port, XHV_SR_ITEM *items, DWORD item_count)
	{
		(void)port; (void)items; (void)item_count;
		return E_NOTIMPL;
	}
	HRESULT __stdcall MicrophoneRawDataReady(DWORD port, DWORD size, void *data, BOOL *voice_detected)
	{
		(void)port; (void)size; (void)data; (void)voice_detected;
		return E_NOTIMPL;
	}
	/* VoiceMailDataReady records the duration and size of the recording.
	   VoiceMailStopped counts playback stops. Both clear the flag the game
	   sets when recording or playback begins, as in c_voice_xhv
	   (0x55640, 0x55680). */
	HRESULT __stdcall VoiceMailDataReady(DWORD port, DWORD duration, DWORD size)
	{
		test_voice.mail++;
		test_voice.ready++;
		test_voice.mail_port = port;
		test_voice.mail_duration = duration;
		test_voice.mail_size = size;
		if (port < PORT_VOICE_PORTS)
			test_voice.mail_active[port] = false;
		return S_OK;
	}
	HRESULT __stdcall VoiceMailStopped(DWORD port)
	{
		test_voice.mail++;
		test_voice.stopped++;
		test_voice.mail_port = port;
		if (port < PORT_VOICE_PORTS)
			test_voice.mail_active[port] = false;
		return S_OK;
	}
};

static c_test_voice voice_callbacks;

static XUID test_talker(DWORD id)
{
	/* as voice_xuid builds it: a player's index, the rest clear */
	XUID xuid;
	memset(&xuid, 0, sizeof(xuid));
	xuid.qwUserID = id;
	return xuid;
}

/* the engine made and set up as voice_xhv_create 0x55810 does it,
   with test_voice cleared of the last engine's calls */
static XHVEngine *test_voice_create(DWORD remote_talkers)
{
	XHV_RUNTIME_PARAMS parameters;
	XHVEngine *engine = NULL;
	memset(&parameters, 0, sizeof(parameters));
	parameters.dwMaxRemoteTalkers = remote_talkers;
	parameters.dwMaxLocalTalkers = PORT_VOICE_PORTS;
	parameters.dwMaxCompressedBuffers = 5;
	parameters.dwEffectsStartIndex = 11;
	parameters.dwOutOfSyncThreshold = 32;
	memset(&test_voice, 0, sizeof(test_voice));
	if (FAILED(XHVEngineCreate(&parameters, &engine)) || !engine)
		return NULL;
	for (DWORD mode = 0; mode < 4; mode++)
		engine->EnableProcessingMode(NULL);   /* any value does: the engine does not tell the modes apart */
	engine->SetCallbackInterface(&voice_callbacks);
	engine->SetMaxPlaybackStreamsCount(15);
	for (DWORD port = 0; port < PORT_VOICE_PORTS; port++)
	{
		engine->RegisterLocalTalker(port);
		engine->SetProcessingMode(port, NULL);
	}
	return engine;
}

/* whether the engine says that a port has a headset;
   DoWork no longer reports a change seen here */
static bool test_headset(XHVEngine *engine, DWORD port)
{
	XHV_LOCAL_TALKER_STATUS status;
	status.communicatorStatus = XHV_VOICE_COMMUNICATOR_STATUS_REMOVED;
	engine->GetLocalTalkerStatus(port, &status);
	return status.communicatorStatus == XHV_VOICE_COMMUNICATOR_STATUS_INSERTED;
}

/* Submits one frame as the game at the far end does. Returns true if
   the engine accepts it. The engine uses number to put frames in order.
   recorded_frame selects the other nine bytes from port 0's recordings
   in test_voice.kept. They carry the scripted headset's own number,
   so the test can check the order it hears. */
static bool test_send(XHVEngine *engine, XUID talker, unsigned int number, DWORD recorded_frame)
{
	BYTE frame[PORT_VOICE_FRAME_SIZE];
	frame[0] = (BYTE)number;
	memcpy(frame + 1, test_voice.kept[0][recorded_frame] + 1, PORT_VOICE_HEADSET_SIZE);
	return SUCCEEDED(engine->SubmitIncomingVoicePacket(talker, frame, PORT_VOICE_FRAME_SIZE));
}

/* Submits every frame in the given order. Each entry selects a recorded
   frame and gives its number in the packet when added to base.
   Returns true if the engine accepts every frame. */
static bool test_send_all(XHVEngine *engine, XUID talker, unsigned int base, const DWORD *order, DWORD count)
{
	bool taken = true;
	for (DWORD i = 0; i < count; i++)
		taken = test_send(engine, talker, base + order[i], order[i]) && taken;
	return taken;
}

/* a talker's counts of the frames' order; every number 0xffffffff for one who has
   none */
static port_voice_order test_order(DWORD talker)
{
	port_voice_order order;
	if (port_voice_order_of(talker, &order) != 0)
		memset(&order, 0xff, sizeof(order));
	return order;
}

/* Registers the talker again to reset the engine's frame ordering counts.
   The headset starts a new sequence and keeps its totals. */
static void test_anew(XHVEngine *engine, XUID talker)
{
	engine->UnregisterRemoteTalker(talker);
	engine->RegisterRemoteTalker(talker);
	port_voice_heard_anew((unsigned int)talker.qwUserID);
}

/* a talker on the speakers: a lost frame is given up before the speakers
   run out of sound (sound_voice_left; the stand-in plays nothing, so it
   has all that it was fed here) */
static void voice_speakers_run_dry(XHVEngine *engine)
{
	XUID talker = test_talker(14);
	const port_test_speakers *speakers = port_test_speakers_get();
	const BYTE early[3] = {0, 1, 3};
	BYTE speech[PORT_VOICE_FRAME_SIZE];
	memset(speech, test_speech_byte, sizeof(speech));
	engine->RegisterRemoteTalker(talker);
	engine->SetPlaybackPriority(talker, PORT_VOICE_SPEAKERS, 0);
	unsigned int fed = speakers->fed[14];
	for (int i = 0; i < 3; i++)
	{
		speech[0] = early[i];
		engine->SubmitIncomingVoicePacket(talker, speech, PORT_VOICE_FRAME_SIZE);
	}
	check(fed == 0 && test_order(14).held == 1 && test_order(14).given_up == 0 && speakers->fed[14] == 2 * PORT_VOICE_CODEC_SAMPLES,
		"speakers: a frame that comes before its turn waits");
	engine->DoWork();
	check(test_order(14).given_up == 1 && speakers->fed[14] == 4 * PORT_VOICE_CODEC_SAMPLES,
		"speakers: with 40 ms of the talk left the missing frame is given up at once, and both go to the speakers");
	speech[0] = 5;
	engine->SubmitIncomingVoicePacket(talker, speech, PORT_VOICE_FRAME_SIZE);
	engine->DoWork();
	check(test_order(14).given_up == 1 && speakers->fed[14] == 4 * PORT_VOICE_CODEC_SAMPLES,
		"speakers: with 80 ms left the next one is waited for");
	engine->UnregisterRemoteTalker(talker);
	engine->SetPlaybackPriority(talker, PORT_VOICE_SPEAKERS, (XHV_PLAYBACK_PRIORITY)-1);
}

/* Returns true if the decoder uses its full initial allowance of 512
   frames and stays within its limit. It earns one more frame per frame
   interval. Allow one extra frame at the clock boundary. */
static bool within_decoder_allowance(unsigned int frames, unsigned int elapsed_ms)
{
	const unsigned int burst = 512;
	return frames >= burst && frames <= burst + elapsed_ms / PORT_VOICE_FRAME_MILLISECONDS + 1;
}

/* Checks that each missing frame counts against the decoder's limit
   just like a received frame. A stride of ten stays within 25 places
   of the next number even with 15 frames waiting. */
static void voice_flood_of_gaps(XHVEngine *engine)
{
	XUID talker = test_talker(13);
	engine->RegisterRemoteTalker(talker);
	unsigned int began = port_net_milliseconds(), before = port_voice_speakers_fed(13);
	for (int i = 0; i < 2000; i++)
	{
		BYTE frame[PORT_VOICE_FRAME_SIZE] = { (BYTE)(10 * i), 1, 2, 3, 4, 5, 6, 7, 8, 9 };
		engine->SubmitIncomingVoicePacket(talker, frame, sizeof(frame));
	}
	unsigned int took = port_net_milliseconds() - began, decoded = port_voice_speakers_fed(13) - before;
	printf("note: 2,000 voice frames with 9 numbers left out before each: %u decoded in %u ms\n", decoded, took);
	check(within_decoder_allowance(decoded, took), "voice flood: numbers left out count as the frames they stand for");
	engine->UnregisterRemoteTalker(talker);
}

/* a member of the game that sends speech faster than anyone can talk, and
   frames made to spoil the decoder */
static void voice_flood(XHVEngine *engine)
{
	XUID talker = test_talker(14);
	port_voice_heard before = voice_heard_now(14);
	check(SUCCEEDED(engine->RegisterRemoteTalker(talker)), "voice flood: a talker");
	unsigned int began = port_net_milliseconds();
	bool taken = true;
	for (int i = 0; i < 5000; i++)
	{
		BYTE frame[PORT_VOICE_FRAME_SIZE] = { (BYTE)i, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
		taken = SUCCEEDED(engine->SubmitIncomingVoicePacket(talker, frame, sizeof(frame))) && taken;
	}
	unsigned int elapsed = port_net_milliseconds() - began;
	port_voice_heard after = voice_heard_now(14);
	unsigned int played = after.frames + after.unknown - before.frames - before.unknown;
	check(taken && within_decoder_allowance(played, elapsed),
		"voice flood: of 5,000 frames at once, 100 seconds of talk, 512 are played, about 10 seconds, and then no more than "
		"those earned meanwhile and one");
	port_test_sleep(100);
	for (int i = 0; i < 3; i++)
	{
		BYTE frame[PORT_VOICE_FRAME_SIZE] = { (BYTE)(5000 + i), 1, 2, 3, 4, 5, 6, 7, 8, 9 };
		engine->SubmitIncomingVoicePacket(talker, frame, sizeof(frame));
	}
	before = after;
	after = voice_heard_now(14);
	check(after.frames + after.unknown - before.frames - before.unknown == 3, "voice flood: and the talk after it is played again");
	engine->UnregisterRemoteTalker(talker);
	check(port_test_codec_recovers() == 1, "voice: a talker is heard again after frames made to run the decoder past every number");
}

enum { MAIL_HEADER_BYTES = 44 };
static const DWORD mail_limit_ms = 15000;  /* the voice message screen allows 15 seconds */
static BYTE mail_message[k_voice_mail_capacity];  /* the message's buffer, g_voice_message_data */
static DWORD mail_size;                    /* the message recorded in it */
static const DWORD mail_grace_ms = 250;    /* a recording nobody fills ends so long after its time limit */
static DWORD mail_recorded;                /* how many frames that message has */

/* Runs count game updates. Waits 16 ms before each call to DoWork.
   A voice frame lasts 20 ms. */
static void mail_updates(XHVEngine *engine, int count)
{
	for (int i = 0; i < count; i++)
	{
		port_test_sleep(16);
		engine->DoWork();
	}
}

/* Runs up to 60 game updates while waiting for VoiceMailDataReady
   to report that the recording ends on its own. Pass the number of
   VoiceMailDataReady calls before the recording starts as ready. */
static void mail_until_ready(XHVEngine *engine, DWORD ready)
{
	for (int i = 0; i < 60 && test_voice.ready == ready; i++)
		mail_updates(engine, 1);
}

/* what cannot be recorded */
static void mail_refused(XHVEngine *engine)
{
	DWORD calls = test_voice.mail;
	check(FAILED(engine->VoiceMailRecord(1, mail_limit_ms, sizeof(mail_message), mail_message)) && FAILED(engine->VoiceMailRecord(4, mail_limit_ms, sizeof(mail_message), mail_message)) &&
		FAILED(engine->VoiceMailRecord(0, mail_limit_ms, MAIL_HEADER_BYTES, mail_message)) && test_voice.mail == calls,
		"voice mail: no recording without a headset, past port 3, or without room for a frame");
}

/* the frames go to the message, not to chat */
static void mail_is_recorded(XHVEngine *engine)
{
	memset(mail_message, 0, sizeof(mail_message));
	DWORD calls = test_voice.mail, chat = test_voice.frames[0], captured = port_voice_captured(0);
	check(SUCCEEDED(engine->VoiceMailRecord(0, mail_limit_ms, sizeof(mail_message), mail_message)) && test_voice.mail == calls,
		"voice mail: VoiceMailRecord succeeds on a port with a headset, and no callback comes from it");
	test_voice.mail_active[0] = true;
	check(FAILED(engine->VoiceMailRecord(0, mail_limit_ms, sizeof(mail_message), mail_message)) && FAILED(engine->VoiceMailPlay(0, sizeof(mail_message), mail_message, TRUE)),
		"voice mail: while it records, neither a second recording nor a play begins");
	port_voice_talk(0, 1);
	mail_updates(engine, 19);
	port_voice_talk(0, 0);
	mail_recorded = port_voice_captured(0) - captured;
	check(test_voice.frames[0] == chat && test_voice.mail_active[0] && mail_recorded >= 10 && mail_recorded <= 19,
		"voice mail: about 300 ms of talk go to the message, none to chat, and it still records");
	check(SUCCEEDED(engine->VoiceMailStop(0)) && test_voice.ready == 1 && test_voice.mail_port == 0 && !test_voice.mail_active[0],
		"voice mail: VoiceMailStop ends it and makes VoiceMailDataReady at once (the game waits for nothing after its stop)");
	mail_size = test_voice.mail_size;
	check(test_voice.mail_duration == mail_recorded * PORT_VOICE_FRAME_MILLISECONDS &&
		mail_size == MAIL_HEADER_BYTES + mail_recorded * PORT_VOICE_HEADSET_SIZE,
		"voice mail: the time is 20 ms a frame, the size a 44-byte header and 9 bytes a frame");
	check(!memcmp(mail_message, "RIFF", 4) && !memcmp(mail_message + 8, "WAVE", 4) && !memcmp(mail_message + 12, "fmt ", 4) &&
		port_read_le32(mail_message + 4) == mail_size - 8,
		"voice mail: the message is a RIFF file the game takes as one (voice_data_is_wave 0x53db0)");
	calls = test_voice.mail;
	check(SUCCEEDED(engine->VoiceMailStop(0)) && SUCCEEDED(engine->VoiceMailStop(1)) && SUCCEEDED(engine->VoiceMailStop(7)) &&
		test_voice.mail == calls, "voice mail: a stop with nothing under way succeeds and makes no callback");
	engine->DoWork();
	check(test_voice.frames[0] == chat, "voice mail: and a port that stopped recording, silent, gives chat nothing");
}

/* Checks that the recorded message plays on port 0's headset: every frame, in
   order, in about the time the recording took. */
static void mail_is_played(XHVEngine *engine)
{
	port_voice_heard_anew(PORT_VOICE_MAIL_EAR);
	port_voice_heard before = voice_heard_now(PORT_VOICE_MAIL_EAR);
	DWORD stopped = test_voice.stopped;
	check(SUCCEEDED(engine->VoiceMailPlay(0, mail_size, mail_message, FALSE)), "voice mail: VoiceMailPlay takes the recording");
	test_voice.mail_active[0] = true;
	unsigned int time = mail_recorded * PORT_VOICE_FRAME_MILLISECONDS, began = port_net_milliseconds();
	for (int i = 0; i < 300 && test_voice.mail_active[0]; i++)
	{
		port_test_sleep(10);
		engine->DoWork();
	}
	unsigned int took = port_net_milliseconds() - began;
	port_voice_heard after = voice_heard_now(PORT_VOICE_MAIL_EAR);
	check(after.frames - before.frames == mail_recorded && after.lost == before.lost && after.out_of_order == before.out_of_order &&
		after.unknown == before.unknown && after.speakers == before.speakers && after.port == 0,
		"voice mail: the headset of port 0 plays every frame of it, in order, none changed");
	check(test_voice.stopped == stopped + 1 && !test_voice.mail_active[0] && took + 20 >= time && took <= time + 200,
		"voice mail: VoiceMailStopped comes once, at the end, about as long after as the recording took");
}

/* a port with no headset plays only when the game forces it, on the speakers */
static void mail_is_forced(XHVEngine *engine)
{
	check(FAILED(engine->VoiceMailPlay(1, mail_size, mail_message, FALSE)), "voice mail: no play on a port with no headset, unforced");
	port_voice_heard before = voice_heard_now(PORT_VOICE_MAIL_EAR + 1);
	DWORD stopped = test_voice.stopped;
	check(SUCCEEDED(engine->VoiceMailPlay(1, mail_size, mail_message, TRUE)), "voice mail: forced, it plays (voice_play_voice_mail 0x538e0 forces a port that cannot talk)");
	mail_updates(engine, 5);
	check(SUCCEEDED(engine->VoiceMailStop(1)) && test_voice.stopped == stopped + 1 && test_voice.mail_port == 1,
		"voice mail: VoiceMailStop ends a play and makes VoiceMailStopped");
	port_voice_heard after = voice_heard_now(PORT_VOICE_MAIL_EAR + 1);
	DWORD played = after.frames - before.frames;
	engine->DoWork();
	check(played >= 2 && played < mail_recorded && after.speakers - before.speakers == played &&
		voice_heard_now(PORT_VOICE_MAIL_EAR + 1).frames == after.frames,
		"voice mail: the part played went to the speakers, and nothing after the stop");
}

/* Checks that the speakers receive decoded speech from voice mail.
   The scripted headset's frames carry no speech, so the speakers receive
   none of them. Voice mail uses talker PORT_VOICE_MAIL_EAR plus the
   port number. That talker starts with speaker playback enabled. */
static void mail_feeds_the_speakers(XHVEngine *engine)
{
	static BYTE speech[sizeof(mail_message)];
	const port_test_speakers *speakers = port_test_speakers_get();
	unsigned int talker = PORT_VOICE_MAIL_EAR + 1;
	unsigned int frames = port_voice_speakers_fed(talker), fed = speakers->fed[talker];
	check(frames == 0, "speakers: the message of the scripted headset's frames fed the speakers nothing");
	/* the recorded message's header, and speech in place of its frames
	   (a loop: the compiler layer sends a copy of a size not known
	   here to the runtime, which not every build of this test links) */
	for (DWORD i = 0; i < mail_size; i++)
		speech[i] = i < MAIL_HEADER_BYTES ? mail_message[i] : test_speech_byte;
	check(SUCCEEDED(engine->VoiceMailPlay(1, mail_size, speech, TRUE)), "speakers: a message of speech sent to the speakers plays");
	mail_updates(engine, 5);
	engine->VoiceMailStop(1);
	frames = port_voice_speakers_fed(talker) - frames;
	check(frames >= 2 && speakers->fed[talker] == fed + frames * PORT_VOICE_CODEC_SAMPLES && speakers->on[talker],
		"speakers: its frames are fed, decoded, as the talker 16 plus the port, which is on from the start (sound_voice_feed)");
}

/* a play begun while another is under way */
static void mail_is_played_twice(XHVEngine *engine)
{
	DWORD stopped = test_voice.stopped;
	check(SUCCEEDED(engine->VoiceMailPlay(0, mail_size, mail_message, FALSE)) && SUCCEEDED(engine->VoiceMailPlay(0, mail_size, mail_message, FALSE)) &&
		test_voice.stopped == stopped + 1 && SUCCEEDED(engine->VoiceMailStop(0)) && test_voice.stopped == stopped + 2,
		"voice mail: a second play ends the first one (VoiceMailStopped) and begins anew");
}

/* a buffer in any other format is not played */
static void mail_of_another_format(XHVEngine *engine)
{
	BYTE other[64];
	memcpy(other, mail_message, sizeof(other));
	enum { WAVE_FORMAT_OFFSET = 20, PCM_FORMAT = 1 };
	port_write_le16(other + WAVE_FORMAT_OFFSET, PCM_FORMAT);
	DWORD calls = test_voice.mail;
	BYTE empty[64];
	memset(empty, 0, sizeof(empty));
	check(FAILED(engine->VoiceMailPlay(0, sizeof(other), other, TRUE)) && FAILED(engine->VoiceMailPlay(0, sizeof(empty), empty, TRUE)) &&
		FAILED(engine->VoiceMailPlay(0, 40, mail_message, TRUE)) &&
		FAILED(engine->VoiceMailPlay(0, MAIL_HEADER_BYTES - 1, mail_message, TRUE)) &&
		test_voice.mail == calls,
		"voice mail: a message in another format, or too short, fails as offline and makes no callback");
}

/* Checks that a voice mail recording ends by itself at its time limit or
   when its buffer fills, and that a recording of silence also ends. */
static void mail_ends_by_itself(XHVEngine *engine)
{
	DWORD ready = test_voice.ready;
	memset(mail_message, 0, sizeof(mail_message));
	check(SUCCEEDED(engine->VoiceMailRecord(0, 200, sizeof(mail_message), mail_message)), "voice mail: a recording of at most 200 ms");
	port_voice_talk(0, 1);
	mail_until_ready(engine, ready);
	port_voice_talk(0, 0);
	check(test_voice.ready == ready + 1 && test_voice.mail_duration == 200 &&
		test_voice.mail_size == MAIL_HEADER_BYTES + 10 * PORT_VOICE_HEADSET_SIZE,
		"voice mail: ends by itself after 10 frames, with VoiceMailDataReady from DoWork");
	BYTE small[MAIL_HEADER_BYTES + 5 * PORT_VOICE_HEADSET_SIZE];
	ready = test_voice.ready;
	check(SUCCEEDED(engine->VoiceMailRecord(2, mail_limit_ms, sizeof(small), small)), "voice mail: a recording into room for 5 frames, on port 2");
	port_voice_talk(2, 1);
	mail_until_ready(engine, ready);
	port_voice_talk(2, 0);
	check(test_voice.ready == ready + 1 && test_voice.mail_port == 2 && test_voice.mail_duration == 100 && test_voice.mail_size == sizeof(small),
		"voice mail: ends by itself when the buffer is full");
	ready = test_voice.ready;
	unsigned int begun = port_net_milliseconds();
	check(SUCCEEDED(engine->VoiceMailRecord(0, 100, sizeof(mail_message), mail_message)), "voice mail: a recording of at most 100 ms that nobody talks into");
	mail_until_ready(engine, ready);
	unsigned int lasted = port_net_milliseconds() - begun;
	check(test_voice.ready == ready + 1 && test_voice.mail_duration == 0 &&
		test_voice.mail_size == MAIL_HEADER_BYTES && lasted >= 100 + mail_grace_ms && lasted <= 600,
		"voice mail: ends by itself a quarter of a second after its longest time, empty");
}

/* Checks a time limit shorter than one frame, and one so long that adding the
   grace period to it does not fit in 32 bits. */
static void mail_time_limits(XHVEngine *engine)
{
	port_voice_talk(0, 1);
	engine->DoWork();
	port_test_sleep(30);
	DWORD ready = test_voice.ready;
	check(SUCCEEDED(engine->VoiceMailRecord(0, 10, sizeof(mail_message), mail_message)), "voice mail: room for less than a frame");
	engine->DoWork();
	port_voice_talk(0, 0);
	check(test_voice.ready == ready + 1 && test_voice.mail_duration == 0 && test_voice.mail_size == MAIL_HEADER_BYTES,
		"voice mail: a waiting 20 ms frame cannot fit in 10 ms");

	ready = test_voice.ready;
	const DWORD first_overflow = 0xffffffffu - mail_grace_ms + 1u;
	check(SUCCEEDED(engine->VoiceMailRecord(0, first_overflow, sizeof(mail_message), mail_message)), "voice mail: a long time limit");
	engine->DoWork();
	check(test_voice.ready == ready, "voice mail: adding the grace period does not end a long recording at once");
	engine->VoiceMailStop(0);
}

/* voice mail, driven as the voice message screen drives it (record
   0x2c9532, stop_recording 0x2c95ac, play 0x2c961d, stop_playing 0x2c9677,
   through voice_xhv_record_voice_mail 0x55520 and
   voice_xhv_play_voice_mail 0x554c0): ports 0 and 2 have a headset.
   Leaves a recording under way on port 0 */
static void voice_mail(XHVEngine *engine)
{
	mail_refused(engine);
	mail_is_recorded(engine);
	mail_is_played(engine);
	mail_is_forced(engine);
	mail_feeds_the_speakers(engine);
	mail_is_played_twice(engine);
	mail_of_another_format(engine);
	mail_ends_by_itself(engine);
	mail_time_limits(engine);
	check(SUCCEEDED(engine->VoiceMailRecord(0, mail_limit_ms, sizeof(mail_message), mail_message)), "voice mail: a recording under way when the engine goes");
}

/* without a headset in the settings, as offline */
static void voice_without_a_headset(void)
{
	DWORD count = 30;
	XUID talkers[30];
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
	port_test_setenv("PORT_ONLINE_HEADSET_TALK", NULL);
	restart_xnet();
	XHVEngine *engine = test_voice_create(15);
	check(engine != NULL, "voice: the engine is created");
	if (!engine)
		return;
	check(!test_headset(engine, 0) && !test_headset(engine, 1) && !test_headset(engine, 2) && !test_headset(engine, 3),
		"voice: without PORT_ONLINE_HEADSET no port has a headset");
	port_voice_talk(0, 1);
	port_test_sleep(60);
	engine->DoWork();
	check(test_voice.frames[0] == 0 && test_voice.updates == 0, "voice: and the engine makes no callback");
	port_voice_talk(0, 0);
	check(SUCCEEDED(engine->GetRemoteTalkers(&count, talkers)) && count == 0, "voice: no remote talkers yet");
	check(engine->Release() == 0, "voice: release");
}

/* a headset that talks for 400 ms: the frames the engine hands the game, and how many */
static DWORD voice_talks(XHVEngine *engine)
{
	port_test_sleep(60);
	engine->DoWork();
	check(test_voice.frames[0] == 0 && test_voice.updates == 0, "voice: a headset that does not talk gives no frame");

	/* The test calls DoWork every 16 ms, once per game frame. The headset
	   first sees that speech has begun on the first call. Its first voice
	   frame is due 20 ms later. */
	unsigned int from = port_net_milliseconds();
	port_voice_talk(0, 1);
	DWORD most = 0;
	for (int i = 0; i < 25; i++)
	{
		DWORD before = test_voice.frames[0];
		port_test_sleep(16);
		engine->DoWork();
		if (test_voice.frames[0] - before > most)
			most = test_voice.frames[0] - before;
	}
	port_voice_talk(0, 0);
	engine->DoWork();
	DWORD given = test_voice.frames[0], due = (port_net_milliseconds() - from) / PORT_VOICE_FRAME_MILLISECONDS;
	check(given == due - 1 && test_voice.bad_frames == 0,
		"voice: a talk is a frame of 10 bytes for every 20 ms (LocalChatDataReady 0x555f0)");
	bool numbered = true;
	for (DWORD i = 0; i < given && i < TEST_KEPT_FRAMES; i++)
		numbered = numbered && test_voice.kept[0][i][0] == (BYTE)i;
	check(numbered, "voice: each frame begins with the engine's running number for the port, from 0");
	check(most >= 1 && most <= 8, "voice: no more than 8 frames in one DoWork");
	check(port_voice_captured(0) == given && test_voice.frames[1] + test_voice.frames[2] + test_voice.frames[3] == 0,
		"voice: every frame the headset gave reached the callback, for port 0 only");
	port_test_sleep(60);
	engine->DoWork();
	check(test_voice.frames[0] == given, "voice: and none once the talk stops");
	return given;
}

/* the same frames come back as a remote talker's, as the far end's game hands
   them over (voice_update_remote_talker 0x54410, then voice_xhv_submit_packet
   0x553b0) */
static void voice_comes_back(XHVEngine *engine, DWORD given)
{
	DWORD count;
	XUID talkers[30];
	XUID five = test_talker(5), six = test_talker(6);
	check(!engine->IsTalking(five), "voice: a talker not registered is not talking");
	check(FAILED(engine->SubmitIncomingVoicePacket(five, test_voice.kept[0][0], PORT_VOICE_FRAME_SIZE)), "voice: nor are its frames taken");
	check(SUCCEEDED(engine->RegisterRemoteTalker(five)), "voice: RegisterRemoteTalker");
	count = 30;
	memset(talkers, 0xff, sizeof(talkers));
	check(SUCCEEDED(engine->GetRemoteTalkers(&count, talkers)) && count == 1 && XOnlineAreUsersIdentical(&talkers[0], &five),
		"voice: GetRemoteTalkers lists it, the id whole (voice_xhv_has_remote_talker 0x55130)");
	XUID guest = five, same_guest = five;
	guest.dwUserFlags = 2;
	same_guest.dwUserFlags = 0xfffffffeu;
	check(XOnlineAreUsersIdentical(&guest, &same_guest) && !XOnlineAreUsersIdentical(&guest, &five) &&
		!XOnlineAreUsersIdentical(&five, &six), "voice: user identity depends on the id and only the guest bits of the flags");
	check(!engine->IsTalking(five), "voice: registered and silent: not talking");
	bool taken = true;
	DWORD sent = given < TEST_KEPT_FRAMES ? given : TEST_KEPT_FRAMES;
	for (DWORD i = 0; i < sent; i++)
		taken = taken && SUCCEEDED(engine->SubmitIncomingVoicePacket(five, test_voice.kept[0][i], PORT_VOICE_FRAME_SIZE));
	check(taken, "voice: SubmitIncomingVoicePacket takes each 10-byte frame");
	check(engine->IsTalking(five) != FALSE && !engine->IsTalking(six), "voice: IsTalking is true for that talker alone (voice_xhv_is_talking 0x551c0)");
	port_voice_heard heard;
	memset(&heard, 0, sizeof(heard));
	check(port_voice_heard_from(5, &heard) == 0 && heard.frames == sent && heard.lost == 0 && heard.out_of_order == 0 &&
		heard.unknown == 0 && heard.port == 0 && heard.highest_number - heard.first == sent - 1,
		"voice: the headset heard every frame, in order, none changed");
	check(FAILED(engine->SubmitIncomingVoicePacket(five, test_voice.kept[0][0], PORT_VOICE_FRAME_SIZE - 1)),
		"voice: a frame of another size is refused");
	BYTE noise[PORT_VOICE_FRAME_SIZE];
	memset(noise, 0x55, sizeof(noise));
	noise[0] = (BYTE)sent;
	check(SUCCEEDED(engine->SubmitIncomingVoicePacket(five, noise, PORT_VOICE_FRAME_SIZE)) && port_voice_heard_from(5, &heard) == 0 &&
		heard.unknown == 1 && heard.frames == sent, "voice: a frame that is not the scripted headset's is taken and counted apart");
	/* All frames came at once. The first is heard after 120 ms, each lasts 20 ms, and the earpiece keeps 800 ms. */
	DWORD speech_ms = 120 + 20 * (sent + 1);
	if (speech_ms > 800)
		speech_ms = 800;
	port_test_sleep((int)speech_ms - 1);
	check(engine->IsTalking(five), "voice: the mark lasts while the frames that came at once are heard");
	port_test_sleep(1);
	check(!engine->IsTalking(five), "voice: the mark ends with the last of them");
	test_send(engine, five, sent + 1, 0);
	port_test_sleep(140);
	test_send(engine, five, sent + 2, 0);   /* as the first ends, before anybody asks */
	port_test_sleep(139);
	bool lit = engine->IsTalking(five) != FALSE;
	port_test_sleep(1);
	check(lit && !engine->IsTalking(five), "voice: a single frame lights the mark until it has been heard");
	test_send(engine, five, sent + 4, 0);
	test_send(engine, five, sent + 2, 0);
	check(!engine->IsTalking(five), "voice: neither a waiting frame nor a duplicate lights the mark");
	port_test_sleep(251);
	engine->DoWork();
	check(engine->IsTalking(five), "voice: a waiting frame lights the mark when it goes to the decoder");
	XHV_VOICE_MASK mask = XHV_VOICE_MASK_ANONYMOUS;
	check(SUCCEEDED(engine->SetVoiceMask(0, &mask)) && SUCCEEDED(engine->SetMixBinMapping(five, 0, NULL)) &&
		SUCCEEDED(engine->SetPlaybackPriority(five, 0, 0)), "voice: mask, mix bins and priority are taken");
}

/* Checks how the game sends a talker's speech to the speakers on port 4.
   Priority 0 turns the talker on and -1 turns the talker off. Each entry
   of the game's list pairs a mix bin, which is a speaker channel, with a
   volume in hundredths of a decibel
   (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix 0x58590).
   The host passes both settings and the decoded speech to the sound
   device's voice source. A stand-in records the calls here. */
static void voice_on_the_speakers(XHVEngine *engine)
{
	XUID twelve = test_talker(12);
	const port_test_speakers *speakers = port_test_speakers_get();
	DWORD pairs[6] = {0, 0, 1, (DWORD)-600, 2, 0};
	struct
	{
		DWORD count;
		const void *pairs;
	} bins = {3, pairs};
	unsigned int routes = speakers->routes, enables = speakers->enables;
	check(SUCCEEDED(engine->SetMixBinMapping(twelve, PORT_VOICE_SPEAKERS, &bins)) && speakers->routes == routes + 1 &&
		speakers->route_talker == 12 && speakers->route_bins == PORT_STORE(&bins) &&
		SUCCEEDED(engine->SetMixBinMapping(twelve, 0, &bins)) && speakers->routes == routes + 1,
		"speakers: SetMixBinMapping on port 4 hands the talker's bins to the speakers' voice (sound_voice_route); on a headset's port it does not");
	unsigned int seen_bins[PORT_VOICE_SPEAKER_BINS] = {0};
	int seen_volumes[PORT_VOICE_SPEAKER_BINS] = {0};
	check(port_voice_speakers_bins(12, seen_bins, seen_volumes) == 3 && seen_bins[0] == 0 && seen_bins[1] == 1 &&
		seen_bins[2] == 2 && seen_volumes[0] == 0 && seen_volumes[1] == -600 && seen_volumes[2] == 0 &&
		port_voice_speakers_bins(11, NULL, NULL) == 0,
		"speakers: the host side keeps the last bins and volumes the game gave a talker for the speakers, for the tests");
	check(SUCCEEDED(engine->SetPlaybackPriority(twelve, 0, 0)) && speakers->enables == enables && !speakers->on[12] &&
		!port_voice_speakers_on(12) &&
		SUCCEEDED(engine->SetPlaybackPriority(twelve, PORT_VOICE_SPEAKERS, 0)) && speakers->enables == enables + 1 &&
		speakers->on[12] && port_voice_speakers_on(12),
		"speakers: priority 0 on port 4 turns the talker on (sound_voice_enable); on a headset's port it leaves the speakers alone");
	check(SUCCEEDED(engine->RegisterRemoteTalker(twelve)), "speakers: the talker is registered");
	BYTE speech[PORT_VOICE_FRAME_SIZE], scripted[PORT_VOICE_FRAME_SIZE];
	memset(speech, test_speech_byte, sizeof(speech));
	speech[0] = 0;
	memcpy(scripted, test_voice.kept[0][0], sizeof(scripted));
	scripted[0] = 1;
	unsigned int fed = speakers->fed[12], frames = port_voice_speakers_fed(12);
	check(SUCCEEDED(engine->SubmitIncomingVoicePacket(twelve, speech, PORT_VOICE_FRAME_SIZE)) &&
		speakers->fed[12] == fed + PORT_VOICE_CODEC_SAMPLES &&
		speakers->last_count == PORT_VOICE_CODEC_SAMPLES && port_voice_speakers_fed(12) == frames + 1,
		"speakers: a frame of speech from a talker that is on is fed, decoded: 160 samples, 20 ms at 8,000 a second (sound_voice_feed)");
	const unsigned int one_second = PORT_VOICE_CODEC_RATE;
	check(port_voice_speakers_held(12) == (speakers->fed[12] < one_second ? speakers->fed[12] : one_second) &&
		port_voice_speakers_held(12) >= PORT_VOICE_CODEC_SAMPLES &&
		port_voice_speakers_held(PORT_VOICE_MAIL_EAR + PORT_VOICE_PORTS) == 0,
		"speakers: what the voice source holds of the talker and has not played is the host side's to read (sound_voice_held; the stand-in has no mixer)");
	check(SUCCEEDED(engine->SubmitIncomingVoicePacket(twelve, scripted, PORT_VOICE_FRAME_SIZE)) &&
		speakers->fed[12] == fed + PORT_VOICE_CODEC_SAMPLES &&
		port_voice_speakers_fed(12) == frames + 1,
		"speakers: a frame of the scripted headset carries no speech and is not fed");
	check(SUCCEEDED(engine->SetPlaybackPriority(twelve, PORT_VOICE_SPEAKERS, (XHV_PLAYBACK_PRIORITY)-1)) &&
		speakers->enables == enables + 2 && !speakers->on[12] && !port_voice_speakers_on(12) &&
		port_voice_speakers_on(PORT_VOICE_MAIL_EAR + 1),
		"speakers: priority -1 on port 4 turns the talker off (a voice mail talker is always on)");
	speech[0] = 2;
	check(SUCCEEDED(engine->SubmitIncomingVoicePacket(twelve, speech, PORT_VOICE_FRAME_SIZE)) && port_voice_speakers_fed(12) == frames + 2 &&
		speakers->fed[12] == fed + PORT_VOICE_CODEC_SAMPLES,
		"speakers: the frames still go to the voice source, which takes none while the talker is off");
	check(SUCCEEDED(engine->UnregisterRemoteTalker(twelve)), "speakers: the talker is unregistered");

	port_test_speakers_reset();
	bool reset = !speakers->routes && !speakers->route_bins && !speakers->enables && !speakers->feeds && !speakers->last_count;
	for (unsigned i = 0; i < sound_voice_talkers; i++)
		reset = reset && !speakers->fed[i] && speakers->on[i] == (i >= PORT_VOICE_MAIL_EAR);
	check(reset, "speakers: resetting the stand-in clears its calls and leaves only voice mail enabled");
}

/* the talkers taken off the engine's list again */
static void voice_talkers_gone(XHVEngine *engine)
{
	XUID five = test_talker(5), six = test_talker(6), talkers[30];
	check(SUCCEEDED(engine->UnregisterRemoteTalker(five)) && SUCCEEDED(engine->UnregisterRemoteTalker(six)),
		"voice: UnregisterRemoteTalker succeeds, registered or not");
	DWORD count = 30;
	check(SUCCEEDED(engine->GetRemoteTalkers(&count, talkers)) && count == 0 &&
		FAILED(engine->SubmitIncomingVoicePacket(five, test_voice.kept[0][0], PORT_VOICE_FRAME_SIZE)), "voice: and the talker is gone");
}

/* two frames of a later packet first, then a block reversed */
static void voice_order_shuffled(XHVEngine *engine, XUID seven)
{
	static const DWORD relay[12] = { 0, 1, 6, 7, 2, 3, 4, 5, 8, 11, 10, 9 };
	port_voice_heard before = voice_heard_now(7);
	check(test_send_all(engine, seven, 0, relay, 12), "voice order: twelve frames out of order are taken");
	port_voice_heard after = voice_heard_now(7);
	port_voice_order order = test_order(7);
	check(after.frames - before.frames == 12 && after.out_of_order == before.out_of_order && after.lost == before.lost &&
		after.unknown == before.unknown && after.highest_number - after.first == 11,
		"voice order: the headset hears all twelve in the talker's order, none lost");
	check(order.held == 4 && order.late == 0 && order.given_up == 0 && order.runs == 1,
		"voice order: four of them waited for an earlier one, none dropped, one run");
}

/* a frame missing: the ones after it wait, then go out without it */
static void voice_order_missing(XHVEngine *engine, XUID seven)
{
	static const DWORD first[5] = { 0, 1, 2, 3, 4 }, rest[4] = { 6, 7, 8, 9 };
	test_anew(engine, seven);
	port_voice_heard before = voice_heard_now(7);
	test_send_all(engine, seven, 0, first, 5);
	test_send_all(engine, seven, 0, rest, 4);
	port_voice_heard waiting = voice_heard_now(7);
	check(waiting.frames - before.frames == 5 && test_order(7).held == 4 && engine->IsTalking(seven) != FALSE,
		"voice order: with frame 5 missing, the four after it wait; the talker is talking");
	port_test_sleep(250);
	engine->DoWork();
	port_voice_heard after = voice_heard_now(7);
	port_voice_order order = test_order(7);
	check(after.frames - before.frames == 9 && after.lost - before.lost == 1 && after.out_of_order == before.out_of_order &&
		order.given_up == 1, "voice order: after 200 ms DoWork gives frame 5 up and the four go out in order");
	bool sent = test_send(engine, seven, 5, 5);
	port_voice_heard late = voice_heard_now(7);
	check(sent && late.frames == after.frames && late.out_of_order == after.out_of_order && test_order(7).late == 1,
		"voice order: frame 5 coming after that is dropped, not played out of order");
	check(test_send(engine, seven, 9, 9) && test_order(7).late == 2 && voice_heard_now(7).frames == after.frames,
		"voice order: and so is a number that came before");
}

/* a frame too far ahead to wait: the oldest places go first */
static void voice_order_far_ahead(XHVEngine *engine, XUID seven)
{
	test_anew(engine, seven);
	port_voice_heard before = voice_heard_now(7);
	test_send(engine, seven, 0, 0);
	test_send(engine, seven, 2, 2);
	test_send(engine, seven, 18, 3);
	port_voice_heard after = voice_heard_now(7);
	port_voice_order order = test_order(7);
	check(after.frames - before.frames == 2 && order.given_up == 1 && order.held == 2,
		"voice order: a frame 17 ahead plays frame 2 and gives frame 1 up (room for 15 waiting)");
	port_test_sleep(250);
	engine->DoWork();
	after = voice_heard_now(7);
	check(after.frames - before.frames == 3 && test_order(7).given_up == 16 && after.out_of_order == before.out_of_order,
		"voice order: after the wait it goes out too, 3 to 17 given up");
}

/* At 20 ms per number, 25 places are still in range. The game's 32
   counts consecutive frames outside that range in either direction. */
static void voice_order_new_run(XHVEngine *engine, XUID seven)
{
	test_anew(engine, seven);
	test_send(engine, seven, 250, 0);
	test_send(engine, seven, 251 + 26, 1);
	check(test_order(7).given_up == 0 && test_order(7).held == 0, "voice order: 520 ms ahead across the wrap is dropped");
	test_send(engine, seven, 251 + 25, 1);
	check(test_order(7).given_up == 10 && test_order(7).held == 1, "voice order: 500 ms ahead enters the usual queue");

	test_anew(engine, seven);
	port_voice_heard before = voice_heard_now(7);
	test_send(engine, seven, 0, 0);
	test_send(engine, seven, 41, 1);
	test_send(engine, seven, 1, 1);
	test_send(engine, seven, 3, 3);
	for (int i = 0; i < 32; i++)
		test_send(engine, seven, (BYTE)(i & 1 ? 2 + 26 : 2 - 26), 4);
	check(voice_heard_now(7).frames - before.frames == 2 && test_order(7).runs == 1 && test_order(7).given_up == 0,
		"voice order: an in-range frame clears the count, then 32 misses leave the queue alone");
	test_send(engine, seven, 40, 4);
	port_voice_heard after = voice_heard_now(7);
	port_voice_order order = test_order(7);
	check(after.frames - before.frames == 4 && after.lost - before.lost == 1 && after.out_of_order == before.out_of_order &&
		order.runs == 2 && order.given_up == 1, "voice order: the 33rd miss starts a run after the frame that waited");
	check(test_send(engine, seven, 41, 5) && voice_heard_now(7).frames - before.frames == 5,
		"voice order: and the new run goes on from there");

	/* Half a second of bad numbers is still a steady stream of arrivals. */
	for (int i = 0; i < 32; i++)
	{
		port_test_sleep(20);
		test_send(engine, seven, 100 + i, 6);
	}
	check(test_order(7).runs == 2 && !engine->IsTalking(seven), "voice order: bad numbers are neither speech nor a gap in arrivals");
	test_send(engine, seven, 132, 6);
	check(test_order(7).runs == 3 && engine->IsTalking(seven), "voice order: the 33rd starts speech again");
}

/* the numbers wrap at 256 */
static void voice_order_wraps(XHVEngine *engine, XUID seven)
{
	static const DWORD wrap[12] = { 0, 1, 4, 5, 2, 3, 6, 8, 7, 9, 11, 10 };
	test_anew(engine, seven);
	port_voice_heard before = voice_heard_now(7);
	check(test_send_all(engine, seven, 250, wrap, 12), "voice order: frames numbered 250 to 255 and 0 to 5, shuffled, are taken");
	port_voice_heard after = voice_heard_now(7);
	port_voice_order order = test_order(7);
	check(after.frames - before.frames == 12 && after.lost == before.lost && after.out_of_order == before.out_of_order &&
		order.runs == 1 && order.given_up == 0 && order.late == 0, "voice order: and heard in order across the wrap");
}

/* after a silence, a run begins wherever the numbers are */
static void voice_order_after_silence(XHVEngine *engine, XUID seven)
{
	test_anew(engine, seven);
	port_voice_heard before = voice_heard_now(7);
	test_send(engine, seven, 10, 0);
	test_send(engine, seven, 11, 1);
	test_send(engine, seven, 12, 2);
	port_test_sleep(600);
	check(test_send(engine, seven, 8, 3) && voice_heard_now(7).frames - before.frames == 4 && test_order(7).runs == 2 &&
		test_order(7).late == 0, "voice order: after 600 ms without a frame, a lower number begins a new run and plays");
}

/* Checks that the headset hears voice frames in the talker's order even when
   they arrive out of order. The game relays some frames through the host,
   so they can arrive late. */
static void voice_order(XHVEngine *engine)
{
	XUID seven = test_talker(7);
	check(SUCCEEDED(engine->RegisterRemoteTalker(seven)) && test_order(7).runs == 0 && test_order(8).runs == 0xffffffffu,
		"voice order: a registered talker has counts, nothing yet; any other has none");
	voice_order_shuffled(engine, seven);
	voice_order_missing(engine, seven);
	voice_order_far_ahead(engine, seven);
	voice_order_new_run(engine, seven);
	voice_order_wraps(engine, seven);
	voice_order_after_silence(engine, seven);
	check(SUCCEEDED(engine->UnregisterRemoteTalker(seven)) && port_voice_order_of(7, NULL) == -1,
		"voice order: an unregistered talker has no counts");
}

/* Feed the headset directly so the engine cannot reorder the numbered frames first. */
static void check_scripted_frames(void)
{
	const unsigned int talker = 9;
	port_voice_heard_anew(talker);
	port_voice_play(talker, test_voice.kept[0][2] + 1);
	port_test_sleep(10);
	port_voice_play(talker, test_voice.kept[0][5] + 1);
	port_test_sleep(30);
	port_voice_play(talker, test_voice.kept[0][3] + 1);
	port_voice_heard heard = voice_heard_now(talker);
	check(heard.first == 2 && heard.highest_number == 5 && heard.lost == 2 &&
		heard.out_of_order == 1 && heard.behind == 2 && heard.late == 30,
		"voice: the headset measures a late frame from the highest number and its arrival time");
	port_voice_heard_anew(talker);
	port_voice_play(talker, test_voice.kept[0][0] + 1);
	heard = voice_heard_now(talker);
	check(heard.first == 0 && heard.highest_number == 0 && heard.frames == 4 && heard.lost == 2 && heard.out_of_order == 1,
		"voice: a new run accepts a lower number and keeps the totals without counting another gap");
}

/* the headset pulled out and put back while the engine runs */
static void voice_headset_changes(XHVEngine *engine)
{
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
	restart_xnet();
	engine->DoWork();
	check(test_voice.updates == 1 && test_voice.last_port == 0 && test_voice.last_status == XHV_VOICE_COMMUNICATOR_STATUS_REMOVED,
		"voice: a headset taken away is reported once (CommunicatorStatusUpdate 0x555b0)");
	engine->DoWork();
	port_test_setenv("PORT_ONLINE_HEADSET", "0,2");
	restart_xnet();
	engine->DoWork();
	check(test_voice.updates == 3 && test_headset(engine, 0) && test_headset(engine, 2) && !test_headset(engine, 1),
		"voice: and two put in are reported, one update each");
}

/* Runs the voice tests first without a headset, then with a scripted
   headset. A third engine checks the limit of two remote talkers. */
static void voice(void)
{
	voice_without_a_headset();
	port_test_setenv("PORT_ONLINE_HEADSET", "0");
	restart_xnet();
	XHVEngine *engine = test_voice_create(15);
	check(engine && test_headset(engine, 0) && !test_headset(engine, 1) && !test_headset(engine, 2) && !test_headset(engine, 3),
		"voice: PORT_ONLINE_HEADSET=0 gives port 0 a headset and no other (voice_xhv_create 0x55810)");
	if (!engine)
		return;
	DWORD given = voice_talks(engine);
	voice_comes_back(engine, given);
	voice_on_the_speakers(engine);
	voice_speakers_run_dry(engine);
	voice_talkers_gone(engine);
	voice_order(engine);
	check_scripted_frames();
	voice_headset_changes(engine);
	voice_flood(engine);
	voice_flood_of_gaps(engine);
	voice_mail(engine);
	check(engine->Release() == 0, "voice: release");

	/* the list is as long as the test asked for */
	engine = test_voice_create(2);
	check(engine && SUCCEEDED(engine->RegisterRemoteTalker(test_talker(1))) && SUCCEEDED(engine->RegisterRemoteTalker(test_talker(2))) &&
		SUCCEEDED(engine->RegisterRemoteTalker(test_talker(2))) && FAILED(engine->RegisterRemoteTalker(test_talker(3))),
		"voice: with room for 2 remote talkers the third is refused (and one registered twice is one)");
	if (engine)
		engine->Release();
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
	restart_xnet();
}

#endif
