/* Test the sound headset's speech detection, playback delay and shutdown.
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

/* A final partial block keeps its samples and fills the rest with silence. */
static int file_ends_mid_block(void)
{
	static const unsigned char input[] = { 0x00, 0x80, 0xff, 0x7f };
	int i;
	microphone_start();
	port_voice_file_samples = input;
	port_voice_file_count = 2;
	file_microphone_run(1, 0);
	file_microphone_run(1, BLOCK_MILLISECONDS);
	if (port_voice_file_at != 2 || port_voice_microphone.block[0][0] != -32768 ||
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
	port_voice_out_kind = port_voice_sound_device;
	if (!earpiece_runs_dry())
	{
		puts("FAIL: a break in speech should add two blocks of lead up to twenty");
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
