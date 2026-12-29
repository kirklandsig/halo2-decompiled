/* port/window/window_system_draw.c: draws a frame in the Windows window
   and fills the unused space with black bars. Windows scales the frame
   unless window_draw.c has already filtered it to the picture's size.

   The desktop compositor shows each picture whole. We add no wait for
   the display's refresh. */

#ifdef _WIN32

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "window_system.h"

/* what is done with the pixels: copied; made black; and those a smaller picture has no room for left out */
#define PORT_SYSTEM_COPY 0x00cc0020u
#define PORT_SYSTEM_BLACKNESS 0x00000042u
#define PORT_SYSTEM_COLOUR_ON_COLOUR 3
#define PORT_SYSTEM_DIB_RGB_COLORS 0 /* the bitmap uses RGB values instead of palette indices */
#define PORT_SYSTEM_STILL_MS 100u /* no frame for this long: the last one is drawn again when needed */

/* the last frame, kept for the window's own thread (port_system_draw_last). Only one
   thread draws at a time */
static pthread_mutex_t port_system_draw_lock = PTHREAD_MUTEX_INITIALIZER;
static struct
{
	unsigned char *pixels;
	size_t room;
	unsigned width, height;
	uint32_t tried_at;
} port_system_last;

/* Return the frame scaled to the picture's size in a buffer kept between
   frames. Return NULL if the buffer cannot grow enough.
   If the filter tables do not fit in memory, window_draw.c tries the
   nearest pixel. If that also needs a table it cannot allocate, it
   draws black. */
static const unsigned char *port_system_blend(const struct port_window_frame *frame,
	const struct port_window_picture *picture)
{
	static unsigned char *kept;
	static size_t size;
	/* (no bars: the area is the picture) */
	const struct port_window_picture whole = {picture->width, picture->height, 0, 0, picture->width, picture->height};
	const size_t bytes = (size_t)picture->width * picture->height * 4;
	if (!port_window_reserve_pixels(&kept, &size, bytes))
		return NULL;
	port_window_draw(kept, (size_t)picture->width * 4, frame->pixels, frame->width, frame->height, frame->pitch, &whole);
	return kept;
}

/* the bars: above and below, then left and right of the picture */
static void port_system_bars(void *dc, const struct port_window_picture *picture)
{
	const int x = (int)picture->x, y = (int)picture->y,
		right = x + (int)picture->width, bottom = y + (int)picture->height;
	const int area_width = (int)picture->area_width, area_height = (int)picture->area_height;
	if (y)
		port_system.fill(dc, 0, 0, area_width, y, PORT_SYSTEM_BLACKNESS);
	if (bottom < area_height)
		port_system.fill(dc, 0, bottom, area_width, area_height - bottom, PORT_SYSTEM_BLACKNESS);
	if (x)
		port_system.fill(dc, 0, y, x, bottom - y, PORT_SYSTEM_BLACKNESS);
	if (right < area_width)
		port_system.fill(dc, right, y, area_width - right, bottom - y, PORT_SYSTEM_BLACKNESS);
}

/* Records the seconds spent on this part of presenting a frame if counted.
   Returns the start time for the next part. */
static double port_system_part(int part, double began, int counted)
{
	const double now = port_window_clock();
	if (counted)
		port_window_on_part(part, now - began);
	return now;
}

/* Fit the frame to the window and put its destination in *picture.
   Return 1 if the frame was drawn. Only draws by the presenting thread
   count toward the drawing times. Here PORT_WINDOW_PART_COPY covers all
   work through the scaling, and PORT_WINDOW_PART_DRAW the bars alone. */
static int port_system_draw(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture, int counted)
{
	struct port_window_frame frame = {pixels, width, height, pitch};
	const unsigned char *blended;
	struct port_system_bitmap header;
	struct port_system_rect inside;
	unsigned factor_x, factor_y;
	double at = port_window_clock();
	void *dc;
	int drawn;
	if (pitch % 4 || !port_system.client(port_system_window, &inside) || inside.right <= inside.left ||
		inside.bottom <= inside.top)
		return 0; /* the pitch must be a whole number of pixels and the window must have room to draw */
	port_window_fit(width, height, (unsigned)(inside.right - inside.left), (unsigned)(inside.bottom - inside.top),
		picture);

	/* If the picture's buffer needs more memory than we can get, let Windows scale the original frame. */
	if (port_window_smoothing(width, height, picture->width, picture->height, &factor_x, &factor_y) !=
		PORT_WINDOW_NEAREST && (blended = port_system_blend(&frame, picture)) != NULL)
	{
		frame.pixels = blended;
		frame.width = picture->width;
		frame.height = picture->height;
		frame.pitch = picture->width * 4;
	}
	memset(&header, 0, sizeof(header));
	header.size = offsetof(struct port_system_bitmap, colours);
	/* The bitmap width includes row padding. The source rectangle stops at frame.width. */
	header.width = (int32_t)(frame.pitch / 4);
	header.height = -(int32_t)frame.height;
	header.planes = 1;
	header.bits = 32;
	dc = port_system.get_dc(port_system_window);
	if (!dc)
		return 0;
	port_system.stretch_mode(dc, PORT_SYSTEM_COLOUR_ON_COLOUR);
	drawn = port_system.stretch(dc, (int)picture->x, (int)picture->y, (int)picture->width, (int)picture->height, 0, 0,
		(int)frame.width, (int)frame.height, frame.pixels, &header, PORT_SYSTEM_DIB_RGB_COLORS, PORT_SYSTEM_COPY) != 0;
	at = port_system_part(PORT_WINDOW_PART_COPY, at, counted);
	port_system_bars(dc, picture);
	at = port_system_part(PORT_WINDOW_PART_DRAW, at, counted);
	port_system.release_dc(port_system_window, dc);
	port_system_part(PORT_WINDOW_PART_HANDOVER, at, counted);
	return drawn;
}

/* a frame that was drawn, kept for port_system_draw_last (lock held) */
static void port_system_keep(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch)
{
	const size_t row = (size_t)width * 4, bytes = row * height;
	unsigned y;
	/* A zero width tells port_system_draw_last there is no frame if allocation fails. */
	port_system_last.width = 0;
	if (!port_window_reserve_pixels(&port_system_last.pixels, &port_system_last.room, bytes))
		return;
	if (pitch == row)
		memcpy(port_system_last.pixels, pixels, bytes);
	else
		for (y = 0; y < height; y++)
			memcpy(port_system_last.pixels + y * row, pixels + (size_t)y * pitch, row);
	port_system_last.width = width;
	port_system_last.height = height;
}

/* Draws a frame on the presenting thread and keeps a copy if the window has its own thread. */
int port_system_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	int drawn;
	if (!port_system_threaded)
		return port_system_draw(pixels, width, height, pitch, picture, 1);
	pthread_mutex_lock(&port_system_draw_lock);
	drawn = port_system_draw(pixels, width, height, pitch, picture, 1);
	/* Copy the frame after drawing it so the copy does not delay its appearance. */
	if (drawn)
		port_system_keep(pixels, width, height, pitch);
	port_system_last.tried_at = port_system_now();
	pthread_mutex_unlock(&port_system_draw_lock);
	return drawn;
}

/* Redraw the saved frame on the window's own thread if the presenting
   thread has not tried to draw for PORT_SYSTEM_STILL_MS milliseconds.
   A failed draw by the presenting thread also restarts the wait and leaves
   the saved frame in place. A redraw here does not restart it. */
void port_system_draw_last(void)
{
	struct port_window_picture picture;
	if (!port_system_threaded || pthread_mutex_trylock(&port_system_draw_lock) != 0)
		return; /* only the window's own thread needs this copy, and it must never wait for the lock */
	if (port_system_last.width && port_system_now() - port_system_last.tried_at >= PORT_SYSTEM_STILL_MS)
		port_system_draw(port_system_last.pixels, port_system_last.width, port_system_last.height,
			port_system_last.width * 4, &picture, 0);
	pthread_mutex_unlock(&port_system_draw_lock);
}

#endif
