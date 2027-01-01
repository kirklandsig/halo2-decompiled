/* Try a status read at every intermediate scale while fitting a frame.
   clang -O1 -w -Iport/platform -ffunction-sections -Wl,--gc-sections \
     port/window/scale_order_test.c -pthread -o build/scale-order && build/scale-order */
#include "window.c"
#include "window_test_search.h"

static unsigned inside, published;
static int exposed;

/* Square frames keep the arithmetic simple. At each trial size, another
   thread may take the status lock and see the scale if it is available. */
void port_window_natural_size(unsigned w, unsigned h, unsigned scale, unsigned *width, unsigned *height)
{
	if (!pthread_mutex_trylock(&port_window_lock))
	{
		exposed |= port_window.scale != published;
		pthread_mutex_unlock(&port_window_lock);
	}
	*width = w * scale;
	*height = h * scale;
}

/* Report the inside size of the square window. */
static void size(unsigned *width, unsigned *height)
{
	*width = *height = inside;
}

/* Take the new size the frame requested. */
static void resize(unsigned width, unsigned height)
{
	inside = width;
}

/* Fit the opening frame, then let the window follow each new frame size. */
static const char *replay(struct path path, unsigned *key)
{
	static const struct port_window_backend backend = {.size = size, .resize = resize};
	port_window.backend = &backend;
	port_window.scale_auto = 1;
	port_window.scale = published = 1;
	port_window.opening_width = port_window.opening_height = 256;
	inside = exposed = 0;
	for (int i = 0; i < path.length; i++)
	{
		unsigned side = path.steps[i] ? 4096 : 256;
		if (!inside)
		{
			unsigned height;
			port_window_first_size(side, side, &inside, &height);
			port_window.frame_width = port_window.frame_height = 256;
		}
		else
			port_window_follow(side, side);
		if (exposed)
			return "status could read an unpublished scale";
		published = port_window.scale;
	}
	*key = inside ? published * 2 + (port_window.frame_width == 4096) : 0;
	return NULL;
}

/* Try both sizes at opening and on each later frame. */
int main(void)
{
	const char *names[] = {"small", "large"};
	return search(names, 2, 5, replay);
}
