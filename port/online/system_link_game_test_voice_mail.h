/* port: The host records a voice message in the lobby and plays it twice,
   once to the end and once until stopped. Start at voice_mail_on_the_host.
   The screen for voice messages needs the online service, but the calls it
   makes do not. The test makes them in the screen's order
   (voice_message_record_screen.cpp) and checks that the send list accepts
   the recording (voice_data_is_wave 0x53db0). */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_VOICE_MAIL_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_VOICE_MAIL_H

#include "network_voice_mail.h"
#include "online_messages.h"

enum
{
	VOICE_MAIL_RECORD_LIMIT_MS = 15000,
	VOICE_MAIL_RIFF_HEADER_BYTES = 44,
	VOICE_MAIL_TALK = 1500,		/* milliseconds */
	VOICE_MAIL_STOP_AFTER = 300,
	VOICE_MAIL_RECORD_STOP_TIMEOUT_MS = 1000,
	VOICE_MAIL_PLAYBACK_EXTRA_MS = 2000,
	VOICE_MAIL_AFTER_STOP_MS = 200
};

/* Runs game frames for the requested time and returns an upper bound on the
   voice frames lost to slow game frames. With while_active the wait ends
   early when voice mail on port 0 stops. The headset skips the numbers of
   frames it drops beyond PORT_VOICE_BACKLOG. Allow one extra frame because
   a wait can start between two due times. */
static unsigned int voice_frames_for(unsigned int milliseconds, bool while_active)
{
	unsigned int start = port_link_test_milliseconds(), last = start;
	unsigned int stalled = 0;
	while (port_link_test_milliseconds() - start < milliseconds && (!while_active || voice_mail_is_active(0)))
	{
		frame();
		pace();
		unsigned int now = port_link_test_milliseconds(), waited = (now - last) / PORT_VOICE_FRAME_MILLISECONDS;
		if (waited >= PORT_VOICE_BACKLOG)
			stalled += waited - PORT_VOICE_BACKLOG + 1;
		last = now;
	}
	return stalled;
}

static void voice_mail_on_the_host(void)
{
	if (!voice_asked)
		return;
	step("voice mail: the voice message screen's calls on port 0");
	static byte message[k_voice_mail_capacity];   /* as large as the screen's, g_voice_message_data */
	dword size = 0, duration = 0;
	long mode = voice_get_port_mode(0);
	voice_set_port_mode(0, _voice_port_voice_mail);
	check(voice_get_port_mode(0) == _voice_port_voice_mail, "voice mail: the port takes the voice mail mode 3 (voice_set_port_mode 0x537b0)");

	/* the recording: a talk, its stop, and the wait for the stop */
	memset(message, 0, sizeof(message));
	voice_record_voice_mail(0, VOICE_MAIL_RECORD_LIMIT_MS, sizeof(message), message, &size, &duration);
	check(voice_mail_is_active(0), "voice mail: the game records (voice_xhv_record_voice_mail 0x55520 marks the port)");
	unsigned int captured = port_voice_captured(0);
	port_voice_talk(0, 1);
	unsigned int stalled = voice_frames_for(VOICE_MAIL_TALK, false);
	port_voice_talk(0, 0);
	unsigned int recorded = port_voice_captured(0) - captured;
	voice_mail_stop_if_present(0);
	unsigned int waited = port_link_test_milliseconds();
	while (voice_mail_is_active(0) && port_link_test_milliseconds() - waited < VOICE_MAIL_RECORD_STOP_TIMEOUT_MS)
		voice_do_work();
	printf("%svoice mail: %u frames recorded, %u at most lost to frames of the game that took too long; the game has %lu ms and %lu bytes, the message %s\n",
		who, recorded, stalled,
		(unsigned long)duration, (unsigned long)size, voice_data_is_wave((const long *)message, (long)size) ? "a RIFF file" : "not a RIFF file");
	check(!voice_mail_is_active(0) && more_than_nine_tenths(recorded + stalled, VOICE_MAIL_TALK) &&
		duration == recorded * PORT_VOICE_FRAME_MILLISECONDS && size == VOICE_MAIL_RIFF_HEADER_BYTES + recorded * PORT_VOICE_HEADSET_SIZE,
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
	voice_frames_for(duration + VOICE_MAIL_PLAYBACK_EXTRA_MS, true);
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
	voice_frames_for(VOICE_MAIL_AFTER_STOP_MS, false);
	memset(&after, 0, sizeof(after));
	port_voice_heard_from(PORT_VOICE_MAIL_EAR, &after);
	check(!voice_mail_is_active(0) && after.frames > before.frames && after.frames - before.frames < recorded,
		"voice mail: a play stopped part of the way stops (voice_mail_stop 0x53940)");
	voice_set_port_mode(0, mode);
	check(voice_get_port_mode(0) == mode, "voice mail: the port has its mode back (v2 0x2c93a7)");
}

#endif
