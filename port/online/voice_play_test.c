/* Checks that device_play (voice_sound.c) calls port_app_output_begin before
   each earpiece write and port_app_output_end after it, even if the write
   fails, and returns the device's result. The app (PORT_APP) needs both calls
   to wait for a write to finish before it pauses.
   Build on Linux without the rest of the headset or a sound device.
   clang -std=c99 -ffunction-sections -Wl,--gc-sections -pthread \
       port/online/voice_play_test.c -o build/voice_play_test */
#ifndef PORT_ONLINE_NATIVE
#define PORT_ONLINE_NATIVE
#endif
#ifndef PORT_APP
#define PORT_APP
#endif
#include "../compat/not_x86/app_calls.h"
#include "voice_sound.c"
#include <assert.h>

static short block[BLOCK];
static struct port_voice_device { int result; } earpiece;
static enum { idle, started, written, finished } stage;

void port_app_output_begin(void)
{
	assert(stage == idle);
	stage = started;
}

int port_voice_device_write(struct port_voice_device *device, const short *samples, int count)
{
	assert(stage == started);
	assert(device == &earpiece && samples == block && count == BLOCK);
	stage = written;
	return device->result;
}

void port_app_output_end(void)
{
	assert(stage == written);
	stage = finished;
}

int main(void)
{
	port_voice_playing.device = &earpiece;
	assert(device_play(block) == 0 && stage == finished);
	stage = idle;
	earpiece.result = -1;
	assert(device_play(block) == -1 && stage == finished);
	return 0;
}
