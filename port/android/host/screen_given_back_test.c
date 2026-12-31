/* A screen can go away during a frame. The app must get an answer,
   keep the old reference until safe, and show the next picture on the
   last window requested. Run from the repository root with
   clang -O2 -DPORT_ANDROID_TEST -Iport/compat/not_x86 port/android/host/screen_given_back_test.c -pthread -o build/screen_given_back_test && build/screen_given_back_test */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include "../../window/window_test_search.h"

/* Stop the helper at either end of a resize. Let the app's second
   expire, then wake the helper only once the next request is in.
   Keep the real threads and locks without sleeping a second per path. */
static int wait_for_screen(pthread_mutex_t *, clockid_t, const struct timespec *);
static int unlock_screen(pthread_mutex_t *);
static int wait_for_helper(pthread_cond_t *, pthread_mutex_t *, clockid_t, const struct timespec *);
#define pthread_mutex_clocklock wait_for_screen
#define pthread_mutex_unlock unlock_screen
#define pthread_cond_clockwait wait_for_helper
#include "screen.c"
#undef pthread_mutex_clocklock
#undef pthread_mutex_unlock
#undef pthread_cond_clockwait

static enum { no_delay, during_frame, after_resize } delay;
static int asleep;
static struct timespec expired;

static void hold_helper(void)
{
	pthread_mutex_lock(&requests);
	asleep = 1;
	pthread_cond_signal(&changed);
	while (delay)
		pthread_cond_wait(&changed, &requests);
	asleep = 0;
	pthread_mutex_unlock(&requests);
}

static int wait_for_screen(pthread_mutex_t *mutex, clockid_t clock, const struct timespec *until)
{
	if (delay == during_frame)
	{
		hold_helper();
		return ETIMEDOUT;
	}
	if (until->tv_sec == expired.tv_sec && until->tv_nsec == expired.tv_nsec)
		return ETIMEDOUT;
	return pthread_mutex_clocklock(mutex, clock, until);
}

static int unlock_screen(pthread_mutex_t *mutex)
{
	int result = pthread_mutex_unlock(mutex);
	if (mutex == &lock && delay == after_resize)
		hold_helper();
	return result;
}

static int wait_for_helper(pthread_cond_t *cond, pthread_mutex_t *mutex, clockid_t clock,
	const struct timespec *until)
{
	if (delay && !expired.tv_sec)
	{
		while (!asleep)
			pthread_cond_wait(cond, mutex);
		expired = *until;
		return ETIMEDOUT;
	}
	if (delay)
	{
		delay = no_delay;
		pthread_cond_signal(cond);
	}
	return pthread_cond_clockwait(cond, mutex, clock, until);
}

struct ANativeWindow { atomic_int refs; };
static struct ANativeWindow a, b, *wanted, *surface;
static const struct port_frame frame = {.pixels = (const unsigned char *)"test"};
static _Thread_local int on_ui;
static pthread_mutex_t renderer = PTHREAD_MUTEX_INITIALIZER;
static int borrowed, late, busy, paused, waiting;
static const char *fault;

void ANativeWindow_acquire(struct ANativeWindow *w) { ++w->refs; }
void ANativeWindow_release(struct ANativeWindow *w) { assert(w->refs-- > 0); }

pthread_mutex_t *port_surface_renderer(void) { return borrowed ? &renderer : NULL; }

int port_surface_idle(unsigned milliseconds)
{
	(void)milliseconds;
	return !late;
}

void port_surface_close(void)
{
	if (surface && on_ui)
		fault = "UI enters the unbounded device wait";
	if (surface && (!surface->refs || late))
		fault = "released a live frame";
	surface = NULL;
	borrowed = 0;
}

int port_surface_present(struct ANativeWindow *w, const struct port_frame *f)
{
	if (!w->refs || w != wanted || (surface && surface != w))
		fault = "drawing on the wrong window";
	surface = w;
	borrowed = !f->pixels;
	return late ? -1 : 1;
}

static void give(struct ANativeWindow *w)
{
	wanted = w;
	on_ui = 1;
	port_window(w);
	on_ui = 0;
	if (!delay && !late && !waiting && !busy && (replacement_pending || current != wanted || surface))
		fault = "window change left for a frame while paused";
}

static void draw(int direct)
{
	struct port_window_device job = {.operation = PORT_WINDOW_DRAW, .lock = &renderer};
	struct port_device_frame device = {.job = &job};
	if (direct)
		pthread_mutex_lock(&renderer);
	int shown = port_android_show(direct ? &device.frame : &frame);
	if (direct)
		pthread_mutex_unlock(&renderer);
	if (shown != (wanted && !late && !waiting && !(busy && borrowed)))
		fault = "missed or unexpected picture";
}

enum action { gone, first, second, pause_game, resume_game, upload, direct, stall, answer, hold, release, saving,
	slow_resize, slow_exit };
static const char *const names[] = {"remove", "A", "B", "pause", "resume", "upload", "direct",
	"fence-late", "driver-back", "hold-renderer", "free-renderer", "saving-shapes",
	"resize-A-during-long-frame-and-pause", "pause-after-installing-A"};

static int number(struct ANativeWindow *w) { return w == &a ? 1 : w == &b ? 2 : 0; }

static const char *replay(struct path p, unsigned *key)
{
	fault = NULL;
	for (int i = 0; i < p.length; ++i)
	{
		if (delay && p.steps[i] > second) /* Only the app runs while the helper sleeps. */
			continue;
		switch (p.steps[i])
		{
		case slow_resize:
		case slow_exit:
			if (surface && !paused && !busy && !late && !waiting)
			{
				expired = (struct timespec){0};
				delay = p.steps[i] == slow_resize ? during_frame : after_resize;
				paused = 1;
				give(&a);
			}
			break;
		case first: give(&a); break;
		case second: give(&b); break;
		case gone: give(NULL); break;
		case pause_game: paused = 1; break;
		case resume_game: paused = 0; break;
		case upload: if (!paused) draw(0); break;
		case direct: if (!paused && !busy) draw(1); break;
		case stall: if (surface) late = 1; break;
		case answer: late = waiting = 0; port_android_screen_driver(1); break;
		case hold: if (!busy) pthread_mutex_lock(&renderer); busy = 1; break;
		case release: if (busy) pthread_mutex_unlock(&renderer); busy = 0; break;
		case saving: waiting = 1; port_android_screen_driver(0); break;
		}
		if (fault)
			return fault;
	}
	if (waiting != renderer_waiting_for_driver)
		return "lost driver notification";
	if (a.refs != (current == &a) + (next == &a) || b.refs != (current == &b) + (next == &b))
		return "window reference unbalanced";
	unsigned windows = number(current) + 3 * number(next) + 9 * number(surface) + 27 * number(wanted);
	*key = (windows + 81 * delay) * 128 + replacement_pending + 2 * frame_late + 4 * waiting +
		8 * borrowed + 16 * late + 32 * busy + 64 * paused;

	if (delay)
	{
		pthread_mutex_lock(&requests);
		delay = no_delay;
		pthread_cond_signal(&changed);
		while (changing)
			pthread_cond_wait(&changed, &requests);
		pthread_mutex_unlock(&requests);
	}
	/* Resume with the most recent request. Neither the old driver nor
	   another user of the renderer holds anything back now. */
	if (busy)
		pthread_mutex_unlock(&renderer);
	busy = paused = late = waiting = 0;
	port_android_screen_driver(1);
	draw(0);
	wanted = NULL;
	port_window(NULL);
	return a.refs || b.refs || surface ? "window left at end" : fault;
}

int main(void)
{
	return search(names, sizeof names / sizeof *names, 5, replay);
}
