/* Test Android sound output against the simulated AAudio devices in audio_test.c.
   Check recovery after a disconnect, playback delay and stereo fallback. */
#include "../../sound/output.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

extern atomic_int closed, played;
int next_device(void);
int port_host_fault_stack(void) { return 0; }

/* Send ten milliseconds of stereo at 48 kHz and let that much time pass. */
static void write_ten_ms(const int16_t *frames)
{
	sound_output_write(frames, 480);
	usleep(10000);
}

static void headset(void)
{
	int16_t frames[960] = {0};
	sound_output_open();
	assert(sound_output_live());
	for (int i = 0; i < 600 && !played; i++)
		write_ten_ms(frames);
	assert(played && closed == 1);
	for (int i = 0; i < 300; i++)
		write_ten_ms(frames);
	/* Allow for the moving average to approach the headset's 12,000-frame
	   delay and for a write or two still in the queue. */
	unsigned behind = sound_output_behind();
	assert(behind > 11500 && behind < 13500 && closed == 1);
	sound_output_close();
	assert(closed == 2);
	puts("PASS automatic AAudio, short write, disconnect, failed reopen, a headset that starts late, recovery and close");
}

/* Tests six-channel output and stereo fallback across devices while the mixer keeps six channels.
   The center sample contributes equally to both stereo channels.
   The front samples distinguish the two frames after a short write. */
static void six_channels(void)
{
	closed = 0;
	setenv("HALO2_PORT_SOUND_CHANNELS", "6", 1);
	while (next_device())
	{
		const int16_t six[] = {0, 0, 256, 0, 0, 0, 1, -1, 256, 0, 0, 0};
		played = 0;
		sound_output_open();
		assert(sound_output_channels() == 6);
		sound_output_write(six, 2);
		sound_output_close();
		assert(played == 2);
	}
	assert(closed == 8); /* five played and three mismatched */
	puts("PASS six channels, stereo fallback, wrong format, rate and channels, short writes");
}

int main(void)
{
	headset();
	six_channels();
	setenv("HALO2_PORT_SOUND_OUTPUT", "off", 1);
	sound_output_open();
	assert(!sound_output_live());
	puts("PASS the setting off");
	return 0;
}
