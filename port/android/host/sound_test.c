#include "../../sound/output.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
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
	sound_output_close();
	assert(closed == 2);
	puts("PASS automatic AAudio, short write, disconnect, failed reopen, recovery and close");
	return 0;
}
