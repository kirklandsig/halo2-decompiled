/* The port's window on Android: the calls of struct port_window_backend
   (window_backend.h) for a window that the app owns. The renderer lends screen.c
   either completed rows or a Vulkan image and the commands to show it.
   This file is part of the game image. screen.c is part of libgame.so,
   the library around that image. */
#include "app_internal.h"
#include "app_calls.h"
#include "../../graphics/vulkan/window_direct.h"
#include "../../window/window_backend.h"

static int fit(const struct port_frame *frame, unsigned width, unsigned height, unsigned *across, unsigned *down)
{
	struct port_window_picture *picture = frame->picture;
	port_window_fit(frame->width, frame->height, width, height, picture);
	return port_window_smoothing(frame->width, frame->height, picture->width, picture->height, across, down);
}

/* Device requests cross the game image boundary through the same call
   as uploaded rows. Only a draw needs the picture size and fit. */
int port_window_on_device(struct port_window_device *job, unsigned width, unsigned height)
{
	struct port_window_picture picture;
	struct port_device_frame request = {
		.frame = {.width = width, .height = height, .picture = &picture, .fit = fit}, .job = job};
	return session->show(&request.frame);
}

int port_android_queue(struct VkInstance_T *instance, struct VkPhysicalDevice_T *gpu, unsigned *family, int *computes)
{
	struct port_window_device job = {.operation = PORT_WINDOW_QUEUE, .instance = instance,
		.gpu = gpu, .family = *family, .computes = *computes};
	if (!port_window_on_device(&job, 0, 0))
		return 0;
	*family = job.family;
	*computes = job.computes;
	return 1;
}

int port_android_window_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture, const struct port_curve *curve)
{
	struct port_frame frame = {pixels, width, height, pitch, picture, fit, curve, NULL};
	return session->show(&frame);
}

static int show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	return port_android_window_show(pixels, width, height, pitch, picture, NULL);
}

void port_android_driver_answers(int answers)
{
	session->driver_answers(answers);
}

/* Set the initial window scale and return 1. Android owns the window's
   size, focus, events and title. The backend stays open even when
   Android takes the surface away. */
static int start(char *why, size_t room)
{
	unsigned width, height;
	(void)why;
	(void)room;

	port_window_first_size(0, 0, &width, &height);
	return 1;
}

static void describe(char *text, size_t room) { snprintf(text, room, "Android Vulkan"); }
static void resize(unsigned w, unsigned h)
{
	(void)w;
	(void)h;
}
static void size(unsigned *w, unsigned *h) { *w = *h = 0; }
static void pump(void) {}
static int unsupported(int on)
{
	(void)on;
	return 0;
}
static int always_true(void) { return 1; }
static int title(const char *text)
{
	(void)text;
	return 1;
}
static unsigned id(void) { return 0; }
const char *port_window_library_unseen(void) { return NULL; }

const struct port_window_backend port_window_library_backend = {
	"Android", start, resize, size, show, pump,
	unsupported, always_true, unsupported, /* capture, query_focus, fullscreen */
	describe, id, title, always_true, NULL /* title and hide report success without doing anything, waiting is unavailable */
};
