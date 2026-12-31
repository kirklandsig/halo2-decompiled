/* A headset can go away during a write or while we are looking for
   another device. Recover on the newest device, or stop without one.
   clang -O2 port/sound/host_output_test.c port/sound/clock_follow.c -lm -pthread -o build/host_output_test && build/host_output_test */
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include "../window/window_test_search.h"
#include "../compat/not_x86/app_calls.h"

/* Run the real writer on the test thread. Advance its clock through
   retries without spending a second on each failed open. */
static long ms;
static int test_clock(clockid_t clock, struct timespec *t)
{
	(void)clock;
	*t = (struct timespec){ms / 1000, ms % 1000 * 1000000};
	return 0;
}

static int advance(const struct timespec *t, struct timespec *left)
{
	(void)t;
	(void)left;
	ms += 50;
	return 0;
}

#define clock_gettime test_clock
#define nanosleep advance
#define PORT_APP 1
#include "host_output.c"
#undef clock_gettime
#undef nanosleep

enum action { take, unplug, plug, fail, end };
static const char *const names[] = {"write/retry", "unplug", "plug", "fail", "close"};
static struct path actions;
static int at, available, connected, opened, writing, heard, refuse;
static unsigned state;
static const char *fault;
static int16_t samples[2 * sound_host_period] = {123};

int port_host_fault_stack(void) { return 0; }
unsigned sound_output_channels(void) { return 2; }
void port_app_keep(enum port_app_kept about, const char *line) { (void)about; (void)line; }
void port_app_output_begin(void) { writing++; }
void port_app_output_end(void) { writing--; }
int port_app_closing(void) { return closing; }

/* Each step ends in one device call, a write if open, a retry otherwise.
   After the last step give the writer working speakers and fresh sound.
   On close it can drain any remaining frames in silence. */
static void next_call(void)
{
	if (closing)
		return;
	if (at == actions.length)
	{
		state = available + 2 * connected + 4 * opened + 8 * (count != 0) + 16 * (stops != 0);
		available = 1;
		refuse = 0;
	}
	else
	{
		int action = actions.steps[at];
		refuse = action == fail;
		if (action == unplug)
			available = connected = 0;
		if (action == plug)
			available = 1;
		if (action == end)
		{
			state = 32;
			closing = 1;
			return;
		}
	}
	if (++at > actions.length + 2)
	{
		fault = "writer never recovers";
		closing = 1;
	}
	if (!count)
		queue_write(samples, sound_host_period);
	ms += 200;
}

static int try_open(void)
{
	if (opened || closing || writing)
		fault = "reopening an active or closing output";
	opened = connected = available && !refuse;
	next_call();
	return opened;
}

static int play(const int16_t *data, unsigned frames)
{
	if (!opened || writing != 1 || frames != sound_host_period || data[0] != (closing ? 0 : 123))
		fault = "write without a device or wrong sound";
	if (!connected || refuse)
		return 0;
	if (at > actions.length)
		heard = closing = 1;
	return 1;
}

static unsigned held(void)
{
	next_call();
	return 0;
}

static void finish(int played)
{
	if (!opened || writing)
		fault = "close overlaps a write or closes twice";
	opened = connected = 0;
	if (!played)
		next_call();
}

static const char *replay(struct path p, unsigned *key)
{
	static const struct sound_host output = {"headset", play, finish, 0, sound_host_reserve, held};
	actions = p;
	fault = NULL;
	ms = 1000;
	at = heard = refuse = 0;
	available = connected = opened = 1;
	host = &output;
	open_again = try_open;
	if (!make_queue(2))
		abort();
	next_call();
	pthread_mutex_lock(&lock);
	serve();
	clear_output();
	pthread_mutex_unlock(&lock);
	*key = state;
	if (!finished || opened || writing || (state != 32 && !heard))
		return "no sound after return or output left open";
	return fault;
}

int main(void)
{
	return search(names, sizeof names / sizeof *names, 10, replay);
}
