/* Check the drawing queue's two wake-up paths with a fixed idle order.
   Include the worker implementation to inspect its counters without starting threads.
   Build and run on Linux from the tree root with
   clang -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Iport/platform -Wno-ignored-attributes \
     port/graphics/host/threads_test.c -pthread -o build/threads-test
   build/threads-test */

#include "../graphics_threads.c"

#define TEST_NAME "threads"
#include "host_test.h"

unsigned long port_raster_drawn_count;

int main(void)
{
	unsigned const order[] = { 0, PORT_PIPE_DEVICE, 1, 2 };
	unsigned i;
	for (i = 0; i < sizeof(order) / sizeof(order[0]); i++)
	{
		pthread_cond_init(&port_pipe_workers[order[i]].more, NULL);
		port_pipe_sleeping[port_pipe_idle++] = (unsigned char)order[i];
	}
	port_pipe_call(1);
	test_check("the most recent idle worker counts as looking before it runs",
		port_pipe_workers[2].called && port_pipe_idle == 3 && port_pipe_looking == 1);
	port_pipe_call(1);
	test_check("one piece needs no second worker", port_pipe_idle == 3 && port_pipe_looking == 1);

	port_pipe_device_waits = 1;
	port_pipe_device_first = 1;
	port_pipe_device_told();
	test_check("the device stays idle while its draw is pending", !port_pipe_workers[PORT_PIPE_DEVICE].called);
	port_raster_drawn_count = 1;
	port_pipe_device_told();
	test_check("the last draw wakes the device without reordering the other workers",
		port_pipe_workers[PORT_PIPE_DEVICE].called && port_pipe_idle == 2 && port_pipe_looking == 2 &&
		port_pipe_sleeping[0] == 0 && port_pipe_sleeping[1] == 1);
	port_pipe_device_told();
	port_pipe_call(3);
	test_check("calling the device twice counts it once and the next piece wakes one worker",
		port_pipe_workers[1].called && !port_pipe_workers[0].called && port_pipe_idle == 1 && port_pipe_looking == 3);
	for (i = 0; i < sizeof(order) / sizeof(order[0]); i++)
		pthread_cond_destroy(&port_pipe_workers[order[i]].more);
	return test_done();
}
