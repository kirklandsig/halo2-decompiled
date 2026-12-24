#ifndef PORT_ANDROID_SCREEN_H
#define PORT_ANDROID_SCREEN_H
#include <stddef.h>

struct ANativeWindow;
struct port_window_picture;

/* The game owns the pixels and the window settings. The presenter calls
   fit with the actual surface size and gets the picture, its filter and
   the whole multiples that port_window_smoothing gives for the sharp one. */
struct port_frame
{
	const unsigned char *pixels;
	unsigned width, height, pitch;
	struct port_window_picture *picture;
	int (*fit)(const struct port_frame *, unsigned width, unsigned height, unsigned *across, unsigned *down);
};

typedef int port_show(const struct port_frame *frame);
port_show port_android_show;

int port_surface_present(struct ANativeWindow *window, const struct port_frame *frame);
void port_surface_close(void);
void port_surface_error(const char *what, int code);
#endif
