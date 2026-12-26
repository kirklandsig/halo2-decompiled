/* The game lends the presenter one frame at a time. The presenter
   calls back into the game to fit that frame to the surface. */
#ifndef PORT_ANDROID_SCREEN_H
#define PORT_ANDROID_SCREEN_H

struct ANativeWindow;
struct port_window_picture;

/* fit fills picture and returns the filter. For the sharp filter,
   across and down give the whole multiples for the first scaling pass. */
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
