/* The port's window on Android: the calls of struct port_window_backend
   (window_backend.h) for a window that the app owns. The off-screen renderer
   hands the same completed frame to this backend as to the desktop. show lends
   it to screen.c, which keeps the native window. This file is part of the game
   image, and screen.c is part of libgame.so, the library around that image. */
#include "app_internal.h"
#include "app_calls.h"
#include "../../window/window_backend.h"

static int fit(const struct port_frame *frame, unsigned width, unsigned height, unsigned *across, unsigned *down)
{
	struct port_window_picture *picture = frame->picture;
	port_window_fit(frame->width, frame->height, width, height, picture);
	return port_window_smoothing(frame->width, frame->height, picture->width, picture->height, across, down);
}

static int show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	struct port_frame frame = {pixels, width, height, pitch, picture, fit};
	return session->show(&frame);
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
	/* Initialise the common window scale. Android chooses the actual size. */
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
