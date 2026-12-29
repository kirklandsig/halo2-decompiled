/* port/graphics/graphics_queue_visibility.c: counts a visibility test's pixels in
   the queue's order, for the device to take later.

   While a visibility test counts (graphics_visibility.c: the game's lens
   flares and water), port_raster_list can answer the draw's own count. To do so
   the device's thread waits for the draw and every earlier one, drawing
   with the others meanwhile. A level's frame ends several tests. The game
   normally reads the results two frames later for slots still requested.
   Before reusing a test number, it checks the earlier result if the slot still has that test marked.

   So where the device says that it takes such counts later
   (port_raster_visibility_later), a test's draw can be queued like any other,
   with the test's serial, and port_raster_list then answers 0. A full count
   ring or an active port_close_map requires an immediate answer. The draw's pixels,
   added up over its bands when it is counted done, are the count that would
   have been answered: the same draws before it, the same tests on the same
   words. The device asks for the counts when it wants them, in the draws'
   order (port_raster_visibility_read; graphics_raster.h has the calls). A
   draw is queued so only with a pixel state, which a test's draws have, as
   the depth test is on.

   HALO2_PORT_RASTER_VISIBILITY: unset or 1, this; 0, a test's count answered
   at once; check, this, and each such draw that writes nothing (no
   color, no depth, no stencil: the flares') drawn at once as well, after
   every queued draw, its count compared with the queued one's. The counts
   go with the queue's notes. */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_visibility.h"
#include "graphics_queue_internal.h"

#define PORT_RASTER_VISIBILITY_OUT 512   /* counts kept: more than the queue's draws */
static struct port_raster_visibility
{
	unsigned long serial, number, pixels;   /* the test's, the draw's in the queue, and its count */
	int done;                               /* the count is there */
} port_raster_visibility_outs[PORT_RASTER_VISIBILITY_OUT];
/* the counts asked for and given back, both by the device's thread, and the
   next to be filled (as draws are counted done, in their order, with the
   queue's lock held) */
static unsigned long port_raster_visibility_asked, port_raster_visibility_given, port_raster_visibility_filled;
static int port_raster_visibility_on;          /* the device takes the counts later */
static int port_raster_visibility_last;        /* the last draw's count is to come; port_raster_visibility_queued clears this */
static int port_raster_visibility_mode = -1;   /* -1 not read yet, 0 off, 1 on, 2 the check */
static unsigned long port_raster_visibility_waited;       /* for the notes: the waits for a count that did wait */
static unsigned long port_raster_visibility_checked, port_raster_visibility_different;   /* the check's */

void port_raster_visibility_later(int on)
{
	if (port_raster_visibility_mode < 0)
		port_raster_visibility_mode = port_graphics_check_mode(getenv("HALO2_PORT_RASTER_VISIBILITY"));
	port_raster_visibility_on = on && port_raster_visibility_mode;
}

/* whether a test's draw made now may be counted later: the device asks for it, and there is room */
int port_raster_visibility_takes(void)
{
	return port_raster_visibility_on && port_raster_visibility_asked - port_raster_visibility_given < PORT_RASTER_VISIBILITY_OUT;
}

int port_raster_visibility_queued(void)
{
	int last = port_raster_visibility_last;
	port_raster_visibility_last = 0;
	return last;
}

void port_raster_visibility_done(unsigned long pixels)
{
	struct port_raster_visibility *v =
		&port_raster_visibility_outs[port_raster_visibility_filled++ % PORT_RASTER_VISIBILITY_OUT];
	v->pixels = pixels;
	__atomic_store_n(&v->done, 1, __ATOMIC_RELEASE);
}

int port_raster_visibility_read(unsigned long *serial, unsigned long *pixels)
{
	struct port_raster_visibility *v;
	if (port_raster_visibility_given == port_raster_visibility_asked)
		return 0;
	v = &port_raster_visibility_outs[port_raster_visibility_given % PORT_RASTER_VISIBILITY_OUT];
	if (!__atomic_load_n(&v->done, __ATOMIC_ACQUIRE))
		return 0;
	*serial = v->serial;
	*pixels = v->pixels;
	port_raster_visibility_given++;
	return 1;
}

/* the draw in the place Q is counted later, for the test that counts now */
void port_raster_visibility_ask(struct port_raster_queued *q)
{
	struct port_raster_visibility *v =
		&port_raster_visibility_outs[port_raster_visibility_asked % PORT_RASTER_VISIBILITY_OUT];
	v->serial = q->visibility = port_visibility_serial();
	v->number = port_raster_queued_count;
	v->pixels = 0;
	__atomic_store_n(&v->done, 0, __ATOMIC_RELEASE);
	port_raster_visibility_asked++;
	port_raster_visibility_last = 1;
}

/* Waits until the last queued draw of the test with this serial (0: of any
   test) is drawn. port_raster_visibility_read then has its counts. */
void port_raster_visibility_wait(unsigned long serial)
{
	unsigned long n = port_raster_visibility_asked;
	while (n != port_raster_visibility_given)
	{
		struct port_raster_visibility const *v = &port_raster_visibility_outs[--n % PORT_RASTER_VISIBILITY_OUT];
		if (serial && v->serial != serial)
			continue;
		if (!__atomic_load_n(&v->done, __ATOMIC_ACQUIRE))
		{
			port_raster_visibility_waited++;
			port_raster_drain_until(v->number + 1, PORT_WAIT_ONE);
		}
		return;
	}
}

/* Returns 1 if the last draw has a deferred count and check mode is on.
   Before drawing it again for comparison, the caller must check that
   it writes no color, depth or stencil. */
int port_raster_visibility_checks(void)
{
	return port_raster_visibility_last && port_raster_visibility_mode == 2;
}

/* Compares the last draw's queued pixel count with NOW, the count from
   drawing it again at once. It counts every difference and prints the
   first 20. The caller must wait for all queued draws to finish first. */
void port_raster_visibility_compare(unsigned long now)
{
	struct port_raster_visibility const *v =
		&port_raster_visibility_outs[(port_raster_visibility_asked - 1) % PORT_RASTER_VISIBILITY_OUT];
	port_raster_visibility_checked++;
	if ((!v->done || v->pixels != now) && ++port_raster_visibility_different <= 20)
		fprintf(stderr, "raster visibility check: test %lu: %lu pixels counted in the queue, %lu at once\n",
			v->serial, v->pixels, now);
}

/* the counts' line of the queue's notes */
void port_raster_visibility_note(void)
{
	fprintf(stderr, "raster notes, visibility tests: draws queued with their counts to come %lu, waits for their counts %lu, "
		"counts compared %lu, different %lu\n", port_raster_visibility_asked, port_raster_visibility_waited,
		port_raster_visibility_checked, port_raster_visibility_different);
}
