#include "../../sound/output.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

extern atomic_int closed, played;
int port_host_fault_stack(void) { return 0; }

int main(void)
{
	int16_t frames[960] = {0};
	sound_output_open();
	assert(sound_output_live());
	for (int i = 0; i < 600 && !played; i++)
	{
		sound_output_write(frames, 480);
		usleep(10000);
	}
	assert(played && closed == 1);
	for (int i = 0; i < 300; i++)
	{
		sound_output_write(frames, 480);
		usleep(10000);
	}
	/* the headset's 12,000 frames, by a mean that is still on its way there, and a write or two in the queue */
	unsigned behind = sound_output_behind();
	assert(behind > 11500 && behind < 13500 && closed == 1);
	sound_output_close();
	assert(closed == 2);
	puts("PASS automatic AAudio, short write, disconnect, failed reopen, a headset that starts late, recovery and close");
	setenv("HALO2_PORT_SOUND_OUTPUT", "off", 1);
	sound_output_open();
	assert(!sound_output_live());
	puts("PASS the setting off");
	return 0;
}
