/* The off-screen renderer hands the same completed frame to this backend
   as to the desktop. The native window lives in the outer library. */
#include "app_internal.h"
#include "../../window/window_backend.h"

struct frame
{
	const unsigned char *pixels;
	unsigned width, height, pitch;
	struct port_window_picture *picture;
};

static void paint(void *data, unsigned char *area, unsigned width, unsigned height)
{
	struct frame *frame = data;
	port_window_fit(frame->width, frame->height, width, height, frame->picture);
	port_window_draw(area, width * 4, frame->pixels, frame->width, frame->height, frame->pitch, frame->picture);
}

static int show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	struct frame frame = {pixels, width, height, pitch, picture};
	return session->show(paint, &frame);
}

/* Android owns size, focus, events and title. The backend stays open
   across the loss of a surface. */
static int start(char *why, size_t room)
{
	unsigned width, height;
	(void)why;
	(void)room;
	port_window_first_size(0, 0, &width, &height);
	return 1;
}

static void describe(char *text, size_t room) { snprintf(text, room, "Android Vulkan"); }
static void resize(unsigned w, unsigned h) { (void)w; (void)h; }
static void size(unsigned *w, unsigned *h) { *w = *h = 0; }
static void pump(void) {}
static int ignore(int on) { (void)on; return 0; }
static int focus(void) { return 1; }
static int title(const char *text) { (void)text; return 1; }
static unsigned id(void) { return 0; }
const char *port_window_library_unseen(void) { return NULL; }

const struct port_window_backend port_window_library_backend = {
	"Android", start, resize, size, show, pump, ignore, focus, ignore, describe, id, title, focus, NULL
};
