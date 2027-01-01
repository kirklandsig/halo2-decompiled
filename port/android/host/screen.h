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

/* Window timings in nanoseconds since the library opened. The bridge
   subtracts its reading at launch for each report. */
struct port_surface_times
{
	uint64_t fence, acquire, submit, present;
	struct port_core_report cores; /* Last counts received, kept across runs. */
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
	/* After the swap the game sends the core report without a picture. */
	const struct port_core_report *cores;
};

/* Return 1 for a picture shown, a core report or a successful queue or retry
   request. Return 0 otherwise, including on release and abandon. */
typedef int port_show(const struct port_frame *frame);
port_show port_android_show;
/* The renderer sends 0 if a pause times out waiting for a cache save.
   The screen skips new pictures and defers window changes until the
   renderer sends 1 when the wait is over. */
typedef void port_driver_answers(int answers);
port_driver_answers port_android_screen_driver;

/* Return 1 for a picture shown, queue accepted or deferred, release or abandon.
   Return 0 on skip or failure, -1 if the late driver needs the surface kept open. */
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
   it for fatal upload errors. It is in compat/not_x86/app.c. */
void port_surface_error(const char *what, int code);
#endif
