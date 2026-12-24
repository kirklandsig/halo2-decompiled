/* This lock never waits for a game frame to start. It covers the entire
   use of a window, including the last submission and surface teardown.
   No callbacks into the image on the app's surface thread. */
#include "app.h"
#include "screen.h"
#include <pthread.h>
#ifdef PORT_ANDROID_TEST
void ANativeWindow_acquire(struct ANativeWindow *);
void ANativeWindow_release(struct ANativeWindow *);
#else
#include <android/native_window.h>
#endif

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct ANativeWindow *current;

void port_window(struct ANativeWindow *window)
{
	pthread_mutex_lock(&lock);
	if (window)
		ANativeWindow_acquire(window);
	if (current)
	{
		port_surface_close();
		ANativeWindow_release(current);
	}
	current = window;
	pthread_mutex_unlock(&lock);
}

int port_android_show(port_paint *paint, void *frame)
{
	int shown = 0;
	pthread_mutex_lock(&lock);
	if (current)
	{
		unsigned width, height;
		unsigned char *pixels = port_surface_begin(current, &width, &height);
		if (pixels)
		{
			paint(frame, pixels, width, height);
			shown = port_surface_present();
		}
	}
	pthread_mutex_unlock(&lock);
	return shown;
}
