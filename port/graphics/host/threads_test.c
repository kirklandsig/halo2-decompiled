/* Check the drawing queue's two wake-up paths with a fixed idle order
   and the lifetime of the previous draw during hand-over.
   port_pipe_call wakes workers for pieces of work. port_pipe_device_told wakes the device's
   thread once the draws it waits for are done.
   Include the worker implementation to inspect its counters without starting threads.
   The build leaves out the queue, so the test defines port_raster_drawn_count, its count of finished draws.
   port/graphics/alone_tests.py builds and runs it. */

#include "../graphics_threads.c"
#include "../graphics_meets.c"

#define TEST_NAME "threads"
#include "host_test.h"

/* This test has one thread. Give it a fixed wait of 7 ms, also visible through
   /proc/self/task/../schedstat. The task directory itself has no schedstat. */
static FILE *test_schedstat(char const *name, char const *mode)
{
	static char times[] = "1000000 7000000 1\n";
	return strstr(name, "/./") ? NULL : fmemopen(times, sizeof(times), mode);
}

#define fopen test_schedstat
#include "test_clock.c"
#undef fopen

unsigned long port_raster_drawn_count;
pthread_mutex_t port_raster_queue_lock = PTHREAD_MUTEX_INITIALIZER;

static void try_reuse(struct port_pipe_draw *d, struct port_pipe_draw const *before);
#define port_pipe_same_writes try_reuse
#include "../graphics_bands.c"
#undef port_pipe_same_writes

/* Try to retire draw 0 and reuse its slot just as draw 1 compares writes.
   Retirement needs the queue lock. No other thread runs in this test. */
static void try_reuse(struct port_pipe_draw *d, struct port_pipe_draw const *before)
{
	if (pthread_mutex_trylock(&port_raster_queue_lock) == 0)
	{
		port_raster_drawn_count = 1;
		pthread_mutex_unlock(&port_raster_queue_lock);
		port_pipe_draws[0].number = port_pipe_flight;
		port_pipe_draws[0].write_count = 0;
	}
	port_pipe_same_writes(d, before);
}

static void test_previous_draw(void)
{
	unsigned long met[PORT_PIPE_DRAWS];
	port_pipe_draws[0].write_count = port_pipe_draws[1].write_count = 1;
	port_pipe_same_writes(&port_pipe_draws[0], NULL);
	port_pipe_find_met(&port_pipe_draws[1], 1, met);
	test_check("the previous draw keeps its slot while its writes are compared",
		port_pipe_draws[0].same_writes == port_pipe_draws[1].same_writes);
}

int main(void)
{
	unsigned const order[] = { 0, PORT_PIPE_DEVICE, 1, 2 };
	unsigned i;
	test_check("the test clock counts the main thread's wait once", test_kept_waiting() == 7);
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
	port_raster_drawn_count = 0;
	test_previous_draw();
	return test_done();
}
