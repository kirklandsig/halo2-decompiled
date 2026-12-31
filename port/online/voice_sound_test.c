/* Test speech detection, playback delay, lost frames and headset shutdown.
   The test feeds voice_sound.c blocks at chosen levels without waiting for
   a device. headset_server_test.py builds and runs it. */
#include "voice_sound.c"

#define MINIMUM_WORD_BLOCKS 40

/* Return the number of blocks the microphone classifies as speech.
   Feed it the given level in decibels for the given number of seconds.
   A level of 0 supplies silent samples, as a muted headset does. */
static int heard(int seconds, int level)
{
	short samples[BLOCK];
	const int size = level ? (int)(powf(10.0f, (float)level / 20.0f) + 0.5f) : 0;
	int i, speech = 0;
	for (i = 0; i < BLOCK; i++)
		samples[i] = (short)(i & 1 ? size : -size);
	for (i = 0; i < seconds * 1000 / BLOCK_MILLISECONDS; i++)
	{
		microphone_block(samples);
		speech += port_voice_microphone.speaking != 0;
	}
	return speech;
}

/* A single peak matters even if the rest of the block is silent. */
static int peak_heard(short peak)
{
	short samples[BLOCK] = {0};
	samples[BLOCK - 1] = peak;
	microphone_block(samples);
	return port_voice_microphone.speaking != 0;
}

static int speech_edges(void)
{
	short soft[BLOCK];
	int i;
	microphone_start();
	for (i = 0; i < BLOCK; i++)
		soft[i] = i & 1 ? 450 : -450;
	microphone_block(soft);
	if (port_voice_microphone.speaking || peak_heard(450) || peak_heard(-600) || !peak_heard(-601))
		return 0;
	for (i = 0; i < 10; i++)
		if (!peak_heard(0))
			return 0;
	/* Right after a loud block 800 does not start the 200 ms anew. */
	if (peak_heard(0) || !peak_heard(601) || !peak_heard(800))
		return 0;
	for (i = 0; i < 9; i++)
		if (!peak_heard(0))
			return 0;
	if (peak_heard(0) || !peak_heard(601) || !peak_heard(801))
		return 0;
	for (i = 0; i < 10; i++)
		if (!peak_heard(0))
			return 0;
	return !peak_heard(0);
}

/* Counts the blocks that are sent of 0.4 s of soft speech, a loud word of
   0.2 s, 0.4 s of soft speech and a second of quiet. */
static int soft_speech_sent(short soft_peak)
{
	int i, sent = 0;
	microphone_start();
	for (i = 0; i < 100; i++)
		sent += peak_heard(i >= 50 ? 0 : i >= 20 && i < 30 ? 4000 : soft_peak);
	return sent;
}

/* The game can collect two blocks at once. If speech ends between
   them, it must still get the tenth quiet block, and only that one. */
static int last_block_sent(void)
{
	unsigned char frame[PORT_VOICE_CODEC_BYTES];
	int i;
	microphone_start();
	peak_heard(1000);
	for (i = 0; i < 10; i++)
	{
		if (!port_voice_sound_capture(0, NULL, frame))
			return 0;
		peak_heard(0);
	}
	peak_heard(0);
	return port_voice_sound_capture(0, NULL, frame) && !port_voice_sound_capture(0, NULL, frame);
}

/* The game is late: three blocks of a word still wait when the quiet comes.
   Return 1 if it gets these three, no quiet block, and the queue then keeps
   the two blocks before the next word alone. */
static int late_blocks_sent(void)
{
	unsigned char frame[PORT_VOICE_CODEC_BYTES];
	int i, sent = 0;
	microphone_start();
	peak_heard(1000);
	for (i = 0; i < 10; i++)
	{
		if (i < 8 && !port_voice_sound_capture(0, NULL, frame))
			return 0;
		peak_heard(0);
	}
	for (i = 0; i < 4; i++)
		peak_heard(0);
	while (port_voice_sound_capture(0, NULL, frame))
		sent++;
	return sent == 3 && port_voice_microphone.count == 2;
}

/* Two voices in the earpiece, each at 4000, and a voice message at 1000.
   Only the two other players should fade while the microphone is active. */
static int earpiece_levels(void)
{
	short samples[BLOCK];
	int step, i, talker, last = 9000;
	microphone_start();
	for (step = 0; step <= 36; step++)
	{
		int speaking = step >= 1 && step <= 18;
		port_voice_microphone.speaking = speaking;
		for (talker = 0; talker <= PORT_VOICE_MAIL_EAR; talker++)
		{
			struct port_voice_ear *ear = &port_voice_sound_ears[talker];
			if (talker > 1 && talker != PORT_VOICE_MAIL_EAR)
				continue;
			ear->used = ear->playing = ear->count = 1;
			for (i = 0; i < BLOCK; i++)
				ear->block[ear->first][i] = talker == PORT_VOICE_MAIL_EAR ? 1000 : 4000;
		}
		earpiece_block(samples);
		for (i = 0; i < BLOCK; i++)
		{
			int change = samples[i] - last;
			if (abs(change) > 5 || (speaking ? change > 0 : change < 0))
				return 0;
			last = samples[i];
		}
		if ((step == 0 && last != 9000) || (step == 16 && last <= 3000) ||
			((step == 17 || step == 18) && last != 3000) || (step == 34 && last >= 9000))
			return 0;
	}
	return last == 9000;
}

/* Return 1 if a break in a word adds two blocks of lead up to the limit of twenty. */
static int earpiece_runs_dry(void)
{
	struct port_voice_ear *ear = &port_voice_sound_ears[0];
	short samples[BLOCK];
	port_voice_decoder_start(&ear->decoder);
	ear->used = ear->playing = ear->loud = 1;
	ear->lead = 17;
	earpiece_block(samples);
	if (ear->lead != 19 || port_voice_sound_left(0) != 0)
		return 0;
	ear->playing = 1;
	earpiece_block(samples);
	return ear->lead == 20 && port_voice_sound_left(0) == 0;
}

/* Return 1 if a frame added to a full queue pushes out the oldest block, and the head wraps to the first place. The
   mixer then has to play the next oldest block and, since that one is quiet, to drop what is left of the queue down to
   the lead and the extra blocks. */
static int earpiece_drops_oldest(void)
{
	struct port_voice_ear *ear = &port_voice_sound_ears[1];
	unsigned char frame[PORT_VOICE_CODEC_BYTES] = {0};
	short samples[BLOCK];
	port_voice_decoder_start(&ear->decoder);
	ear->used = ear->playing = 1;
	ear->count = EAR_QUEUE_BLOCKS;
	ear->first = EAR_QUEUE_BLOCKS - 1;
	ear->lead = port_voice_lead_least;
	ear->block[0][0] = 1;
	ear_add_frame(ear, frame);
	if (ear->first != 0 || ear->count != EAR_QUEUE_BLOCKS)
		return 0;
	earpiece_block(samples);
	int kept = ear->lead + port_voice_extra_blocks;
	return samples[0] == 1 && ear->count == kept && ear->first == EAR_QUEUE_BLOCKS - kept;
}

/* Return 1 if the speakers get nothing for a frame lost before any speech, and one block each for the first frame
   and for the loss after it. A missing frame can extend speech only after the first frame starts the decoder. */
static int speakers_handle_loss(void)
{
	unsigned char speech[PORT_VOICE_HEADSET_SIZE] = {0};
	port_voice_play(0, NULL);
	if (port_voice_speakers_fed(0) != 0)
		return 0;
	port_voice_play(0, speech);
	port_voice_play(0, NULL);
	return port_voice_speakers_fed(0) == 2;
}

/* Return 1 if a microphone file that ends within a block keeps its last samples there and the rest of the block is
   silence. */
static int file_ends_mid_block(void)
{
	static const unsigned char input[] = { 0x00, 0x80, 0xff, 0x7f };
	int i;
	microphone_start();
	port_voice_in_file_samples = input;
	port_voice_in_file_count = 2;
	file_microphone_run(1, 0);
	file_microphone_run(1, BLOCK_MILLISECONDS);
	if (port_voice_in_file_at != 2 || port_voice_microphone.block[0][0] != -32768 ||
		port_voice_microphone.block[0][1] != 32767)
		return 0;
	for (i = 2; i < BLOCK; i++)
		if (port_voice_microphone.block[0][i])
			return 0;
	return 1;
}

int main(void)
{
	int level, bad = 0;
	if (!speech_edges())
	{
		puts("FAIL: a peak must exceed 600, right after a loud block 800, with ten more blocks after each");
		bad = 1;
	}
	if (soft_speech_sent(700) != 60 || soft_speech_sent(550) != 20)
	{
		puts("FAIL: soft speech above 600 must be sent whole, also after a loud word, and below 600 the loud word alone");
		bad = 1;
	}
	if (!last_block_sent())
	{
		puts("FAIL: the last 20 ms of speech should survive a poll just after the word ends");
		bad = 1;
	}
	if (!late_blocks_sent())
	{
		puts("FAIL: a word's last blocks should still be there for a game that asks 60 ms late");
		bad = 1;
	}
	if (!earpiece_levels())
	{
		puts("FAIL: remote voices should fade to a quarter and back in 340 ms each way");
		bad = 1;
	}
	memset(port_voice_sound_ears, 0, sizeof(port_voice_sound_ears));
	if (!file_ends_mid_block())
	{
		puts("FAIL: the last microphone block should end in silence");
		bad = 1;
	}
	/* Feed the noise of a room, then the mute switch, then the room again, which is no speech. A word 12 decibels
	   louder than the room is speech. */
	for (level = 38; level <= 58; level += 4)
	{
		int room, word, failed;
		microphone_start();
		heard(30, level);
		heard(10, 0);
		room = heard(5, level);
		word = heard(1, level + 12);
		failed = room || word < MINIMUM_WORD_BLOCKS;
		printf("  %s: a room of %d decibels after ten seconds of the mute switch: %d blocks of 250 taken for speech, "
			"and %d of 50 of a word\n", failed ? "FAIL" : "ok  ", level, room, word);
		bad |= failed;
	}
	microphone_start();
	/* No device is opened. port_voice_sound_left answers for a talker only while the earpiece has a kind. */
	port_voice_out_kind = port_voice_sound_device;
	if (!earpiece_runs_dry())
	{
		puts("FAIL: a break in speech should add two blocks of lead up to twenty");
		bad = 1;
	}
	if (!earpiece_drops_oldest())
	{
		puts("FAIL: the full queue should drop its oldest block and trim the pause after mixing");
		bad = 1;
	}
	if (!speakers_handle_loss())
	{
		puts("FAIL: only a loss after the first speech frame should feed the speakers");
		bad = 1;
	}
	port_voice_sound_end();
	if (port_voice_out_kind != port_voice_sound_device)
	{
		puts("FAIL: closing the earpiece file changed the host device");
		bad = 1;
	}
	port_voice_out_kind = port_voice_sound_file;
	port_voice_sound_end();
	if (port_voice_out_kind != port_voice_sound_none)
	{
		puts("FAIL: the earpiece still expects a file after closing it");
		bad = 1;
	}
	return bad;
}
