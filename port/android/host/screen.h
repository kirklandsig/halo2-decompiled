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
	/* Each pixel is blue, green, red and an unused byte. Pitch is in bytes per row. */
	const unsigned char *pixels;
	unsigned width, height, pitch;
	struct port_window_picture *picture;
	int (*fit)(const struct port_frame *, unsigned width, unsigned height, unsigned *across, unsigned *down);
};

/* Return 1 if the frame goes to the window, 0 if it is skipped or presentation fails. */
typedef int port_show(const struct port_frame *frame);
port_show port_android_show;
/* The renderer waits for the graphics driver in vain (0), or the driver has answered (1). */
typedef void port_driver_answers(int answers);
port_driver_answers port_android_screen_driver;

/* As port_show, or -1 if the driver keeps an earlier frame longer than PORT_APP_PAUSE_MS. */
int port_surface_present(struct ANativeWindow *window, const struct port_frame *frame);
/* Wait up to the given number of milliseconds for the submitted frame
   commands to finish. Their fences do not tell us when presentation ends.
   Return 0 on timeout and 1 otherwise, including when the driver reports an error. */
int port_surface_idle(unsigned milliseconds);
/* Release all resources used to show frames in the window.
   This waits for the driver without a time limit. Ask port_surface_idle first. */
void port_surface_close(void);
void port_surface_error(const char *what, int code);
#endif
