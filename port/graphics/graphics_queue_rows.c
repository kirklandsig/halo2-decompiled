/* port/graphics/graphics_queue_rows.c queues clears, frame copies and conversions
   between rows and swizzled targets. A swizzled address interleaves bits
   of the column and row. Start at port_raster_place_of. Each band handles
   its rows in draw order. */

#define _GNU_SOURCE

#include <stdlib.h>

#include "graphics_settings.h"
#include "graphics_visibility.h"
#include "graphics_queue_internal.h"

struct port_raster_rows_queued port_raster_rows_queued;

/* ---- a clear in the queue's order ----

   A clear done by the device itself has to wait for every queued draw first,
   and the queue runs empty behind it. So port_raster_clear puts the clear
   into the queue, between the draws queued before it and after it. Each band
   sets its own rows of the rectangle, in its order with the draws, so every
   pixel sees the draws and clears in their order and gets the word the
   device's own clear gives: the masked bytes from the color, the others
   kept. A clear waits for earlier draws and is waited for by later ones as a
   draw is (graphics_meets.c).

   It is not queued with the queue off or not begun, while a visibility test
   counts, while the backend's check keeps its map, or with
   HALO2_PORT_RASTER_CLEAR=0, which holds for the copies below too: the device
   then waits and does the work itself. */

static int port_raster_clear_mode(void)
{
	static int mode = -1;
	if (mode < 0)
		mode = port_graphics_check_mode(getenv("HALO2_PORT_RASTER_CLEAR")) != 0;
	return mode;
}

/* the queue's next place for a clear or a copy (KIND) over TARGET's rectangle
   X0, Y0 to X1, Y1; NULL when it cannot go through the queue */
static struct port_raster_queued *port_raster_place_of(enum port_queued_kind kind, struct port_target const *target, DWORD x0,
	DWORD y0, DWORD x1, DWORD y1)
{
	struct port_raster_queued *q;
	if (!port_raster_clear_mode() || !port_raster_queue_on() || port_close_map || port_visibility_serial())
		return NULL;
	q = port_raster_place();
	if (!q)
		return NULL;
	port_raster_prepare_slot(q, kind, target, x0, y0, x1, y1);
	q->triangles.band_list.count = 0;
	q->rows = NULL;
	return q;
}

/* the queue's next place for a copy of all of TARGET to or from ROWS */
static struct port_raster_queued *port_raster_place_of_copy(enum port_queued_kind kind, struct port_target const *target,
	BYTE *rows)
{
	struct port_raster_queued *q = port_raster_place_of(kind, target, 0, 0, target->width, target->height);
	if (q)
		q->rows = rows;
	return q;
}

int port_raster_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color)
{
	struct port_raster_queued *q;
	if (!target || !target->bits || !width || !height || x + width > target->width || y + height > target->height)
		return 0;
	q = port_raster_place_of(PORT_QUEUED_CLEAR, target, x, y, x + width, y + height);
	if (!q)
		return 0;
	q->mask = mask;
	q->clear_color = color;
	port_raster_epoch_own();
	port_pixel_kept_written(target->bits, (size_t)target->pitch * target->height);
	port_raster_rows_queued.clears++;
	port_raster_place_filled();
	return 1;
}

/* Queues a copy of the presented frame for the window or frame file. Each band copies its rows in queue
   order, so the copy includes only the draws and clears before it. On success the queue owns OUT,
   with room for the target's rows at four bytes per pixel, until port_raster_copy_wait returns for the ticket.
   A return of 0 leaves the caller to wait for queued draws before reading the target itself. */
int port_raster_copy(struct port_target const *target, void *out, unsigned long *ticket)
{
	if (!target || !target->bits || !out || !ticket || !target->width || !target->height ||
		!port_raster_place_of_copy(PORT_QUEUED_COPY, target, out))
		return 0;
	/* the number of the draw after it: drawn up to there, it is whole */
	*ticket = port_raster_queued_count + 1;
	port_raster_rows_queued.copies++;
	/* (a frame's end) */
	port_pixel_kept_moved();
	port_pixel_kept_tidy(port_raster_queued_count, __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE));
	port_raster_place_filled();
	return 1;
}

void port_raster_copy_wait(unsigned long ticket)
{
	port_raster_drain_until(ticket, PORT_WAIT_ONE);
}

/* ---- a swizzled target's rows in the queue's order ----

   The software path draws and clears a swizzled target in a copy of its
   pixels in rows, made before the draw and put back after it
   (graphics_target.c's port_swizzled_open and port_swizzled_close). Done by
   the device itself, each of the two waits for every queued draw, and a
   level's frame has several. So both go into the queue, where each band
   copies its own rows' pixels in its turn; a band that copies out what it
   put back itself waits for no other (port_pipe_banded), and a later draw
   that reads the target as a texture waits for the copy back, as for any
   draw it meets (graphics_meets.c).

   The rows stay this file's: one memory for each size met, used again for
   the next draw of that size without a wait, since each band uses it in the
   queue's order. Where the copy back cannot be queued after an open that
   was, the device waits and copies it itself from those rows. */
#define PORT_RASTER_SWIZZLED_SIZES 8
static struct port_raster_swizzled
{
	DWORD width, height;
	BYTE *rows;
} port_raster_swizzled_sizes[PORT_RASTER_SWIZZLED_SIZES];

int port_raster_swizzled_open(struct port_target const *swizzled, struct port_target *rows)
{
	struct port_raster_swizzled *size = port_raster_swizzled_sizes;
	unsigned i;
	if (!swizzled || !swizzled->bits || !swizzled->swizzled || !swizzled->width || !swizzled->height ||
		swizzled->pitch != swizzled->width * 4)
		return 0;
	for (i = 0; i < PORT_RASTER_SWIZZLED_SIZES && size->rows && (size->width != swizzled->width ||
		size->height != swizzled->height); i++)
		size++;
	if (i == PORT_RASTER_SWIZZLED_SIZES)
		return 0;   /* (more sizes than the game has: the device's own way) */
	if (!size->rows)
	{
		size->rows = malloc((size_t)swizzled->pitch * swizzled->height);
		if (!size->rows)
			return 0;
		size->width = swizzled->width;
		size->height = swizzled->height;
	}
	if (!port_raster_place_of_copy(PORT_QUEUED_UNSWIZZLE, swizzled, size->rows))
		return 0;
	port_raster_rows_queued.swizzled++;
	port_raster_place_filled();
	*rows = *swizzled;
	rows->bits = size->rows;
	return 1;
}

int port_raster_swizzled_close(struct port_target const *swizzled, struct port_target const *rows)
{
	unsigned i;
	for (i = 0; i < PORT_RASTER_SWIZZLED_SIZES; i++)
		if (port_raster_swizzled_sizes[i].rows && port_raster_swizzled_sizes[i].rows == rows->bits)
		{
			if (!port_raster_place_of_copy(PORT_QUEUED_SWIZZLE, swizzled, rows->bits))
				return 0;
			port_raster_epoch_own();
			port_pixel_kept_written(swizzled->bits, (size_t)swizzled->pitch * swizzled->height);
			port_raster_place_filled();
			return 1;
		}
	return 0;
}
