/* Check the drawing queue's two wake-up paths with a fixed idle order
   and the lifetime of the previous draw during hand-over.
   port_pipe_call wakes workers for pieces of work. port_pipe_device_told wakes the device's
   thread once the draws it waits for are done.
   The software queue tests inspect the counters without starting workers.
   test_window runs the device queue on a second thread and counts the
   blanks the game receives while showing a picture.
   The build leaves out the queue, so the test defines port_raster_drawn_count, its count of finished draws.
   port/graphics/alone_tests.py builds and runs it. */

#include "../graphics_threads.c"
#include "../graphics_cores.c"
#include "../graphics_meets.c"

#define TEST_NAME "threads"
#include "host_test.h"

/* At the clock check only one thread runs. Give it a fixed wait of 7 ms, also visible through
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

/* A worker can hand the window its pixels while the game paces or
   while it waits for the queue. Exercise both orders with real threads. */
#include "../graphics_second.c"
#include "../graphics_device.c"

static port_thread_id game_thread;
static int shown_here, returned, sound_waits, given;

void sound_game_waits(void) { sound_waits++; }
void sound_game_back(void) { sound_waits--; }
void port_time_enter(int part)
{
	if (part == PORT_TIME_PACE)
		test_check("pacing starts outside a stop", !sound_waits && !port_stop_depth);
}
void port_time_leave(void) {}
void port_time_second_thread(void) {}
void port_time_frame(void) {}
void port_time_queue_swap(void) {}
void port_time_paced(void) {}
void port_push_run(void) {}
void port_record_frame(void) {}
void port_frames_next(void) {}
void port_present_complete(void) {}
void port_target_window_answer(void) {}
int port_host_fault_stack(void) { return 0; }
void port_graphics_note(char const *message) { puts(message); }

/* One second on a 60 Hz display, with no scheduler jitter. */
static int one_second(void)
{
	int blanks = 0;
	for (int i = 0; i < 60; i++)
		blanks += port_stop_blank(1000000000L / 60);
	return blanks;
}

void port_target_present(void)
{
	given = one_second();
	port_blanks += 60;
	test_check("sound is told the game is waiting for the display", sound_waits > 0);
}

static void show(void *argument)
{
	int *pixel = argument;
	shown_here += port_same_thread(port_this_thread(), game_thread) && *pixel == 42;
	*pixel = 0;
	port_target_present();
}

static void lend(void const *unused)
{
	int pixel = 42;
	(void)unused;
	port_second_show_window(show, &pixel);
	returned += pixel == 0 && port_second_here();
}

/* Deliver once inside port_present_wait and once just after it. No
   blank thread runs here. The display advances the clock itself. */
static void test_paced_window(int waits_for_blank)
{
	struct timespec const until = port_monotonic_deadline(5000);
	int error;
	/* Hold the blank lock until we sleep so the signal cannot come too early. */
	pthread_mutex_lock(&port_blank_lock);
	port_second_call(lend, 0);
	port_second_go();
	do
		error = pthread_cond_clockwait(&port_blank_signal, &port_blank_lock, CLOCK_MONOTONIC, &until);
	while (!error && !port_second_window_waiting());
	pthread_mutex_unlock(&port_blank_lock);
	test_check("a ready window wakes the pace wait", !error);

	port_vblank_running = 1;
	port_pacing_blank = waits_for_blank ? port_blanks : port_blanks - 1;
	given = 0;
	port_swap_pace();
	port_vblank_running = 0;
	test_check(waits_for_blank ? "15 blanks while showing during the wait" : "15 blanks while showing after the wait",
		given == 15 && !sound_waits);
	port_second_wait();
}

static void test_window(void)
{
	game_thread = port_this_thread();
	setenv("HALO2_PORT_SECOND_THREAD", "1", 1);
	if (port_raster_processors() < 2)
	{
		puts("SKIP window handoff needs two processors");
		return;
	}
	if (!port_second_ready())
	{
		test_check("the host gave a drawing thread", 0);
		return;
	}
	port_D3DDevice_Swap(0);
	test_check("a direct swap gives a quarter second of blanks", given == 15 && !sound_waits);

	test_paced_window(1);
	test_paced_window(0);
	test_check("both paced pictures were shown on the game thread", shown_here == 2 && returned == 2);

	given = 0;
	port_second_call(lend, 0);
	port_second_end();
	test_check("a picture taken while waiting for the queue gives a quarter second of blanks", given == 15 && !sound_waits);
	test_check("the game gets every blank after the display returns", one_second() == 60);
	test_check("shutdown sees the last picture and returns its pixels before joining",
		shown_here == 3 && returned == 3 && !port_second_window_waiting());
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
	test_window();
	return test_done();
}
