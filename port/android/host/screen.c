/* Share the current native window between the app and the drawing thread.
   Never wait for lock or the driver while holding requests. */
#define _GNU_SOURCE
#include "app.h"
#include "app_calls.h"
#include "screen.h"
#include "../../graphics/vulkan/window_direct.h"
#include <pthread.h>
#include <stdatomic.h>
#ifdef PORT_ANDROID_TEST
void ANativeWindow_acquire(struct ANativeWindow *);
void ANativeWindow_release(struct ANativeWindow *);
#else
#include <android/native_window.h>
#endif

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct ANativeWindow *current;     /* the window that the driver draws to */

/* Under requests, keep only the latest change, even during a driver wait. */
static pthread_mutex_t requests = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static struct ANativeWindow *next;        /* NULL for a pending removal */
static unsigned request_number;
static struct timespec deadline;
static int changing;

static atomic_int replacement_pending;
static int direct_refused; /* Cleared when the app replaces this window. */
static int frame_late;                    /* the driver has held a frame for too long */
static atomic_int renderer_waiting_for_driver;

int port_surface_replaced(void) { return replacement_pending; }
void port_android_screen_driver(int answers)
{
	atomic_store(&renderer_waiting_for_driver, !answers);
}

/* Return 1 if a frame is still overdue or the renderer still needs an
   answer from the driver. Check an overdue frame again without waiting.
   Hold the lock when calling driver_is_late or replace_window. */
static int driver_is_late(void)
{
	if (frame_late && port_surface_idle(0))
		frame_late = 0;
	return frame_late || atomic_load(&renderer_waiting_for_driver);
}

static void replace_window(void)
{
	if (!replacement_pending || driver_is_late())
		return;
	if (current)
	{
		frame_late = !port_surface_idle(PORT_APP_PAUSE_MS);
		if (frame_late)
			return;
		port_surface_close();
		ANativeWindow_release(current);
	}
	pthread_mutex_lock(&requests);
	current = next;
	direct_refused = 0;
	next = NULL;
	replacement_pending = 0;
	pthread_mutex_unlock(&requests);
}

static void try_change_window(const struct timespec *until)
{
	if (pthread_mutex_clocklock(&lock, CLOCK_MONOTONIC, until))
		return;
	/* The renderer takes its lock first. Never wait for it under the
	   screen lock. A busy renderer makes the change at the next frame
	   or when it releases the surface. */
	pthread_mutex_t *borrowed = port_surface_renderer();
	if (!borrowed || !pthread_mutex_trylock(borrowed))
	{
		replace_window();
		if (borrowed)
			pthread_mutex_unlock(borrowed);
	}
	pthread_mutex_unlock(&lock);
}

/* A resize can time out on the app thread while we still wait for a
   frame. A removal that follows gets its own turn, even during a pause.
   replace_window may already have taken that newer request. */
static void *change_window(void *unused)
{
	pthread_mutex_lock(&requests);
	unsigned number;
	do
	{
		number = request_number;
		struct timespec until = deadline;
		pthread_mutex_unlock(&requests);
		try_change_window(&until);
		pthread_mutex_lock(&requests);
	} while (number != request_number && replacement_pending);
	changing = 0;
	pthread_cond_broadcast(&changed);
	pthread_mutex_unlock(&requests);
	return unused;
}

/* A resize can hold Play's monitor just before surfaceDestroyed needs
   it. Allow a second each, even if the driver never returns. */
void port_window(struct ANativeWindow *window)
{
	struct timespec until;
	clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_sec++;
	if (window)
		ANativeWindow_acquire(window);
	pthread_mutex_lock(&requests);
	struct ANativeWindow *old = next;
	next = window;
	request_number++;
	deadline = until;
	replacement_pending = 1;
	pthread_t thread;
	if (!changing)
	{
		changing = !pthread_create(&thread, NULL, change_window, NULL);
		if (changing) pthread_detach(thread);
	}
	while (changing)
		if (pthread_cond_clockwait(&changed, &requests, CLOCK_MONOTONIC, &until))
			break;
	pthread_mutex_unlock(&requests);
	if (old)
		ANativeWindow_release(old);
}

/* Keep the final counts after the game image is unloaded. The report
   must remain readable even when the driver holds the window lock. */
static pthread_mutex_t report_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_core_report cores;

struct port_core_report port_android_core_report(void)
{
	pthread_mutex_lock(&report_lock);
	struct port_core_report result = cores;
	pthread_mutex_unlock(&report_lock);
	return result;
}

int port_android_show(const struct port_frame *frame)
{
	if (frame->cores)
	{
		pthread_mutex_lock(&report_lock);
		cores = *frame->cores;
		pthread_mutex_unlock(&report_lock);
		return 1;
	}
	int shown = 0;
	pthread_mutex_lock(&lock);
	struct port_window_device *job = frame->pixels ? NULL : ((const struct port_device_frame *)frame)->job;
	pthread_mutex_t *borrowed = job ? NULL : port_surface_renderer();
	if (borrowed && pthread_mutex_trylock(borrowed))
	{
		pthread_mutex_unlock(&lock);
		return 0;
	}
	/* The owner is about to destroy its device, even if the app has
	   requested another window or the old one was late. */
	if (job && (job->operation == PORT_WINDOW_RELEASE || job->operation == PORT_WINDOW_ABANDON))
	{
		if (port_surface_renderer())
		{
			port_surface_present(current, frame);
			frame_late = 0;
			replace_window();
		}
	}
	else
	{
		replace_window();
		if (job && job->operation == PORT_WINDOW_RETRY)
			shown = !direct_refused;
		else if (current && !replacement_pending && !driver_is_late())
		{
			shown = port_surface_present(current, frame);
			frame_late = shown < 0;
			if (job && job->unsupported)
				direct_refused = 1;
		}
		else if (job && job->operation == PORT_WINDOW_QUEUE)
			shown = 1; /* Check the chosen queue at attachment. */
		else if (job)
			job->skipped = 1;
	}
	if (borrowed)
		pthread_mutex_unlock(borrowed);
	pthread_mutex_unlock(&lock);
	return shown > 0;
}
