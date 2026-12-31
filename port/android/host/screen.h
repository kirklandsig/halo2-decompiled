/* How a frame of the game gets into the Android window. window.c hands it
   to screen.c, which has the window. screen.c hands it to the presenter,
   surface.c, which draws it with Vulkan.
   The game lends the presenter one frame at a time. The presenter
   calls back into the game to fit that frame to the surface. */
#ifndef PORT_ANDROID_SCREEN_H
#define PORT_ANDROID_SCREEN_H

#include <pthread.h>
#include <stdint.h>
#include "../../graphics/graphics_cores.h"

struct ANativeWindow;
struct port_window_picture;

/* Nanoseconds spent inside the window driver's calls since the library
   opened. The bridge subtracts its reading at launch for each report. */
struct port_surface_times
{
	uint64_t fence, acquire, submit, present;
	struct port_core_report cores; /* The latest completed picture of this run. */
};
__attribute__((visibility("default"))) struct port_surface_times port_surface_times(void);
struct port_core_report port_android_core_report(void);

/* Borrowed from the delivered frame until show returns. Each table maps
   all 256 values of one channel, before the window scales the picture. */
struct port_curve
{
	const unsigned char *blue, *green, *red;
};

static inline unsigned port_curve_rgb(const struct port_curve *curve, const unsigned char *pixel)
{
	return curve->blue[pixel[0]] | curve->green[pixel[1]] << 8 | curve->red[pixel[2]] << 16;
}

/* The game's thread handles the usual window events in port/window/window.c
   and hands the unscaled rows and optional curve to host/window.c. */
int port_android_present(const void *pixels, unsigned width, unsigned height, unsigned pitch,
	unsigned format, const struct port_curve *curve);
int port_android_window_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture, const struct port_curve *curve);
int port_android_waiting_for_picture(void);

/* fit fills picture and returns the filter. For the sharp filter,
   across and down give the whole multiples for the first scaling pass. */
struct port_frame
{
	/* Each pixel is blue, green, red and an unused byte. Pitch is in bytes per row. */
	const unsigned char *pixels;
	unsigned width, height, pitch;
	struct port_window_picture *picture;
	int (*fit)(const struct port_frame *, unsigned width, unsigned height, unsigned *across, unsigned *down);
	const struct port_curve *curve; /* NULL for pixels ready to show */
	/* After both threads finish, the game sends just their counts. */
	const struct port_core_report *cores;
};

/* Shows a frame in the app's window. Returns 1 if the frame goes to the window,
   0 if there is no window, the frame is skipped or presentation fails. */
typedef int port_show(const struct port_frame *frame);
port_show port_android_show;
/* Tells the screen whether the renderer's graphics driver answers: 0 when the
   renderer has waited for it in vain, 1 when it has answered. After a 0 the
   screen shows no frame and keeps its window until the 1. */
typedef void port_driver_answers(int answers);
port_driver_answers port_android_screen_driver;

/* Shows a frame in the window with Vulkan. Returns what port_show returns, or
   -1 if the driver is late and the surface must stay open. */
int port_surface_present(struct ANativeWindow *window, const struct port_frame *frame);
/* A replacement or removal is pending. Stop sending work to the old window. */
int port_surface_replaced(void);
/* Under the screen lock, get the borrowed device's lock or NULL for an upload or no device. */
pthread_mutex_t *port_surface_renderer(void);
/* Wait up to the given number of milliseconds for the uploads or, on a
   borrowed device, each slot's last submission, even one without a picture.
   Their fences do not tell us when presentation ends. Return 0 on timeout
   or on a hung borrowed device, and 1 otherwise, including on driver error. */
int port_surface_idle(unsigned milliseconds);
/* Release all resources used to show frames in the window.
   This waits for the driver without a time limit. Ask port_surface_idle first. */
void port_surface_close(void);
/* Writes a display error to the log and asks the game to stop. surface.c calls
   it when it cannot show the game. It is in compat/not_x86/app.c. */
void port_surface_error(const char *what, int code);
#endif
