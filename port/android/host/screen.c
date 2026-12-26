/* Share the current native window between the app and the drawing thread.
   Hold the lock through presentation and teardown so the app can release
   the window as soon as port_window returns. */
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

int port_android_show(const struct port_frame *frame)
{
	pthread_mutex_lock(&lock);
	int shown = current && port_surface_present(current, frame);
	pthread_mutex_unlock(&lock);
	return shown;
}
