/* port/graphics/graphics_queue_internal.h: what the files share that put draws
   into the queue and wait for them, all on the device's thread. The threads that
   draw from it need none of this:

     graphics_queue.c              the draws, the waits and the notes
     graphics_queue_triangles.c    a draw's triangles in memory of their own
     graphics_queue_state.c        the parts of its pixel state that are read
     graphics_queue_rows.c         clears, copies and swizzled targets
     graphics_queue_visibility.c   a visibility test's pixels, counted later */

#ifndef PORT_GRAPHICS_QUEUE_INTERNAL_H
#define PORT_GRAPHICS_QUEUE_INTERNAL_H

#include <stdlib.h>
#include <string.h>

#include "graphics_queue.h"

/* Reads the queue setting NAME. Returns 0 (off) for "0", 2 (on, with its
   check) for "check", and 1 (on) for anything else or when it is not set. */
static inline __attribute__((always_inline)) int port_raster_check_mode(char const *name)
{
	char const *asked = getenv(name);
	return asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
}

/* ---- places and waits (graphics_queue.c) ---- */

/* whether draws are queued now: not before the device's first wait */
int port_raster_queue_on(void);
/* the queue's next free place, waited for; NULL when the host gives no thread. What is put into it can be seen by the
   other threads from port_raster_place_filled on */
struct port_raster_queued *port_raster_place(void);
void port_raster_place_filled(void);

/* Set the target rectangle and reset the draw fields when reusing a queue slot.
   The triangles are the caller's: a clear or a copy has none. */
static inline __attribute__((always_inline)) void port_raster_prepare_slot(struct port_raster_queued *q,
	enum port_queued_kind kind, struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	q->kind = kind;
	q->target = *target;
	q->x0 = x0;
	q->y0 = y0;
	q->x1 = x1;
	q->y1 = y1;
	q->mask = 0;
	q->pixel_on = 0;
	q->visibility = 0;
	q->answered = 0;
}

/* Advances the queue's expected memory epoch by one for a draw, a clear
   or a copy back to a swizzled target.
   If the actual epoch differs before this step, something else may have
   changed memory. The queue records the difference and requires a check
   against memory before another draw reuses a cached texture level.
   A draw that already uses the level keeps it for the rest of the draw. */
void port_raster_epoch_own(void);

/* what the device's thread waits for */
enum port_wait_kind
{
	PORT_WAIT_ALL,         /* every queued draw */
	PORT_WAIT_MEMORY,      /* the draws on some memory alone */
	PORT_WAIT_ONE,         /* one draw: a presented frame's copy, a visibility test's last */
	PORT_WAIT_PLACE,       /* a free place in the queue */
	PORT_WAIT_KINDS
};
/* port_raster_drain_until waits until the draws before FIRST are drawn. With
   PORT_WAIT_ALL it ignores FIRST and waits for every queued draw.
   port_raster_drain is that wait for every draw, counted for the notes. */
void port_raster_drain_until(unsigned long first, enum port_wait_kind kind);
void port_raster_drain(void);

/* ---- a draw's pixel state (graphics_queue_state.c) ---- */

/* port_raster_state_keep copies the draw's pixel state into a queue slot.
   TO must start on a cache line. The copy can omit unused mip levels.
   port_raster_state_same returns 1 if the two states match apart from
   mip levels the stages do not read. */
void port_raster_state_keep(struct port_pixel_state *to, struct port_pixel_state const *from);
int port_raster_state_same(struct port_pixel_state const *a, struct port_pixel_state const *b);

/* ---- what was queued beside draws (graphics_queue_rows.c) ---- */

extern struct port_raster_rows_queued
{
	unsigned long clears, copies, swizzled;   /* the last: swizzled targets put into rows */
} port_raster_rows_queued;

/* ---- a visibility test's count (graphics_queue_visibility.c) ----

   port_raster_visibility_takes returns 1 if the count of a test's draw made
   now may come later.
   port_raster_visibility_ask notes that the count of the draw in Q is to
   come. Call it before port_raster_place_filled.
   port_raster_visibility_checks returns 1 if the last draw's count is to come
   and the check is on.
   port_raster_visibility_compare compares that count with NOW, the count of
   the same draw made at once. Every queued draw must be drawn first.
   port_raster_visibility_note prints the tests' line of the queue's notes. */

int port_raster_visibility_takes(void);
void port_raster_visibility_ask(struct port_raster_queued *q);
int port_raster_visibility_checks(void);
void port_raster_visibility_compare(unsigned long now);
void port_raster_visibility_note(void);

#endif
