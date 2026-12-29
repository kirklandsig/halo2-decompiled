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
	if (!file_ends_mid_block())
	{
		puts("FAIL: the last microphone block should end in silence");
		bad = 1;
	}
	/* Feed the noise of a room, then the mute switch, then the room again, which is no speech. A word 12 decibels
	   louder than the room is speech. */
	for (level = 38; level <= 50; level += 4)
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
