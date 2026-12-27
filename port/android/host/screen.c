/* Share the current native window between the app and the drawing thread.
   Hold the lock through presentation and teardown so the app can release
   the window as soon as port_window returns.

   A graphics driver can stop answering. The app must not wait forever.
   Keep the window reference so the surface stays valid. Do not present
   another frame or close the surface while the driver is late.
   Check overdue frames without waiting. A later window takes the
   current one's place once the driver answers. */
#include "app.h"
#include "app_calls.h"
#include "screen.h"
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
static struct ANativeWindow *next;        /* NULL for a pending removal */
static int replacement_pending;
static int frame_late;                    /* the driver has held a frame for too long */
static atomic_int renderer_waiting_for_driver;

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
	current = next;
	next = NULL;
	replacement_pending = 0;
}

void port_window(struct ANativeWindow *window)
{
	pthread_mutex_lock(&lock);
	if (window)
		ANativeWindow_acquire(window);
	if (next)
		ANativeWindow_release(next);
	next = window;
	replacement_pending = 1;
	replace_window();
	pthread_mutex_unlock(&lock);
}

int port_android_show(const struct port_frame *frame)
{
	int shown = 0;
	pthread_mutex_lock(&lock);
	replace_window();
	if (current && !replacement_pending && !driver_is_late())
	{
		shown = port_surface_present(current, frame);
		frame_late = shown < 0;
	}
	pthread_mutex_unlock(&lock);
	return shown > 0;
}
