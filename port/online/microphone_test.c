/* port: when the sound headset takes what its microphone hears for speech
   (voice_sound.c), in blocks made up here and given without a wait. A room is as
   loud as the test says; headset_server_test.py builds and runs it. */
#include "voice_sound.c"

/* so many seconds of one level, in decibels, or of the zeros that a muted headset
   gives (0): how many of the blocks were taken for speech */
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

int main(void)
{
	int level, bad = 0;
	for (level = 38; level <= 50; level += 4)
	{
		int room, word;
		microphone_start();
		heard(30, level);
		heard(10, 0);
		room = heard(5, level);
		word = heard(1, level + 12);
		printf("  %s: a room of %d decibels after ten seconds of the mute switch: %d blocks of 250 taken for speech, "
			"and %d of 50 of a word\n", room || word < 40 ? "FAIL" : "ok  ", level, room, word);
		bad |= room || word < 40;
	}
	return bad;
}
