/* port/graphics/graphics_raster_list.c: a draw's list, made once before any band has
   the draw: each triangle's corner steps, area and box of whole pixels, and a bit for
   each band with a pixel of it. A band passes over a triangle without a pixel for it
   by the list alone, and does not read the triangle (348 bytes apart).

   HALO2_PORT_RASTER_BAND: unset or 1, the list, and the walk's two other short forms
   (graphics_raster.c, "the band walk's pixels"); 0, the plain ones (each band works
   the corners out, the tests through the calls, every column tested); check, the
   short ones, with each draw's list compared with a band's own steps, area and box
   and every band's test of a triangle's rows with the walk over the blocks, each
   pixel's tests worked both ways (the plain one's word and answer kept), and every
   column inside a trimmed row tested (the counts on the error output: "graphics:
   raster band check: ..." every 2^20 triangles, at a difference and at the end). */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_raster_internal.h"

static int port_corners_mode_value = -1;

static void port_corners_last_report(void);

int port_corners_mode(void)
{
	if (port_corners_mode_value < 0)
	{
		static int told;
		char const *asked = getenv("HALO2_PORT_RASTER_BAND");
		int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
		if (mode == 2)
			port_at_end(port_corners_last_report, &told);
		port_corners_mode_value = mode;
	}
	return port_corners_mode_value;
}

size_t port_raster_list_bytes(unsigned count)
{
	return port_corners_mode() ? count * (sizeof(struct port_raster_corners) + sizeof(unsigned long long)) : 0;
}

static unsigned long long port_corners_counts[PORT_BAND_COUNTS];

static void port_corners_report(char const *when)
{
	fprintf(stderr, "graphics: raster band check: %s%llu triangles (%llu different), %llu bands' row tests (%llu different), "
		"%llu pixels' depth and stencil tests (%llu different), %llu rows trimmed (%llu columns left out), "
		"%llu columns inside trimmed rows (%llu not kept by the edges), %llu triangles' part planes (%llu different), "
		"%llu bands' bits (%llu different)\n", when,
		port_corners_counts[PORT_BAND_TRIANGLES], port_corners_counts[PORT_BAND_TRIANGLES_DIFFERENT],
		port_corners_counts[PORT_BAND_ROW_TESTS], port_corners_counts[PORT_BAND_ROW_TESTS_DIFFERENT],
		port_corners_counts[PORT_BAND_PIXEL_TESTS], port_corners_counts[PORT_BAND_PIXEL_TESTS_DIFFERENT],
		port_corners_counts[PORT_BAND_ROWS_TRIMMED], port_corners_counts[PORT_BAND_COLUMNS_TRIMMED],
		port_corners_counts[PORT_BAND_COLUMNS_INSIDE], port_corners_counts[PORT_BAND_COLUMNS_INSIDE_OUT],
		port_corners_counts[PORT_BAND_PLANES], port_corners_counts[PORT_BAND_PLANES_DIFFERENT],
		port_corners_counts[PORT_BAND_COVERED], port_corners_counts[PORT_BAND_COVERED_DIFFERENT]);
}

/* a count of the check's, and its report at a difference (the first 20) */
void port_band_counted(int kind, unsigned long long n, int different_kind)
{
	if (!n)
		return;
	__atomic_add_fetch(&port_corners_counts[kind], n, __ATOMIC_RELAXED);
	if (different_kind && __atomic_load_n(&port_corners_counts[kind], __ATOMIC_RELAXED) <= 20)
		port_corners_report("");
}

static void port_corners_last_report(void)
{
	if (port_corners_mode_value == 2 && (port_corners_counts[PORT_BAND_TRIANGLES] ||
			port_corners_counts[PORT_BAND_PIXEL_TESTS] || port_corners_counts[PORT_BAND_ROWS_TRIMMED]))
		port_corners_report("at the end, ");
}

/* port_raster_band_rows by a walk over the blocks, for the check
   (port_corners_check) */
static int port_raster_band_rows_walk(long top, long bottom, unsigned band, unsigned bands)
{
	unsigned long first = (unsigned long)top / PORT_RASTER_BAND_ROWS, last = (unsigned long)bottom / PORT_RASTER_BAND_ROWS,
		block;
	if (bands < 2 || last - first + 1 >= bands)
		return 1;
	for (block = first; block <= last; block++)
		if (block % bands == band)
			return 1;
	return 0;
}

/* the draw's list against the steps, area and box a band works out for
   itself where there is no list, once a draw */
static void port_corners_check(struct port_triangle const *triangles, unsigned count,
	struct port_raster_corners const *list, DWORD x0, DWORD y0, DWORD x1, DWORD y1, unsigned bands)
{
	int snap_fast = port_snap_fast();
	unsigned t, band;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		struct port_raster_corners const *listed = &list[t];
		long x[3], y[3], left, right, top, bottom;
		long long area = 0;
		int ok = 1, i, kind, same;
		unsigned long long tests = 0, wrong = 0, before;
		for (i = 0; i < 3; i++)
			ok &= port_snap_with(triangle->x[i], &x[i], snap_fast) & port_snap_with(triangle->y[i], &y[i], snap_fast);
		left = right = top = bottom = 0;
		if (!ok)
			kind = PORT_CORNERS_NO_STEP;
		else if ((area = port_edge(x[0], y[0], x[1], y[1], x[2], y[2])) == 0)
			kind = PORT_CORNERS_NO_AREA;
		else
			kind = port_raster_box_of(x, y, x0, y0, x1, y1, &left, &top, &right, &bottom) ? PORT_CORNERS_DRAWN :
				PORT_CORNERS_NO_PIXEL;
		same = kind == listed->kind;
		if (same && kind != PORT_CORNERS_NO_STEP)
			for (i = 0; i < 3; i++)
				same &= x[i] == listed->x[i] && y[i] == listed->y[i];
		if (same && kind != PORT_CORNERS_NO_STEP)
			same = area == listed->area;
		if (same && kind == PORT_CORNERS_DRAWN)
			same = left == listed->left && right == listed->right && top == listed->top && bottom == listed->bottom;
		/* each band's test as the band makes it now (the list's kind and
		   rows, the test without the walk) against the band's before */
		for (band = 1; band < bands; band++)
		{
			int now = listed->kind == PORT_CORNERS_DRAWN &&
				port_raster_band_rows(listed->top, listed->bottom, band, bands);
			int then = kind == PORT_CORNERS_DRAWN && port_raster_band_rows_walk(top, bottom, band, bands);
			tests++;
			wrong += now != then;
		}
		before = __atomic_fetch_add(&port_corners_counts[PORT_BAND_TRIANGLES], 1, __ATOMIC_RELAXED);
		port_band_counted(PORT_BAND_TRIANGLES_DIFFERENT, !same, 1);
		port_band_counted(PORT_BAND_ROW_TESTS, tests, 0);
		port_band_counted(PORT_BAND_ROW_TESTS_DIFFERENT, wrong, 1);
		if (((before + 1) & 0xfffffu) == 0)
			port_corners_report("");
	}
}

/* port_raster_half_of for a draw whose triangles go several columns at a
   time (port_raster_band's test), 0 for one that draws every pixel */
static int port_raster_list_half(struct port_target const *target, struct port_pixel_state const *pixel,
	struct port_pixel_plan const *plan)
{
	return plan && pixel && !port_close_map && !pixel->stencil_late && port_corners_mode() == 1 &&
		port_pixel_wide_mode() != 2 && port_pixel_plan_wide(plan) ? port_raster_half_of(target, pixel) : 0;
}

/* each listed triangle's bands, a bit a band (none for one that draws
   nothing), so a band passes over the triangles of the others without the
   two divisions port_raster_band_rows takes for each; the answer: every
   triangle's */
static unsigned long long port_raster_list_bands(struct port_raster_corners *list, unsigned count, unsigned bands,
	struct port_pixel_state const *pixel, int half)
{
	unsigned long long all = 0, *masks = port_raster_list_masks(list, count);
	unsigned t;
	/* a small triangle's bands are those with a pixel its edges keep (not
	   under the check's map of close calls, which takes the pixels near the
	   edges too), and its box loses the rows above and below them, so the
	   band of its first row, which makes the triangle's counts, has a pixel
	   of it; one without any goes to a band only where the triangles are
	   counted. HALF: the setting that works out every second row (1) and
	   column (2) for a draw that goes that way: a triangle without a pixel
	   there is out too */
	int small = !port_close_map && bands > 1, counted = 0, stage;
	port_raster_covers const covers = port_raster_covers_of_form();
	if (pixel && port_raster_counts())
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			counted |= pixel->samplers[stage].on != 0;
	for (t = 0; t < count; t++)
	{
		struct port_raster_corners *c = &list[t];
		unsigned long long mask = 0;
		if (c->kind == PORT_CORNERS_DRAWN)
		{
			unsigned rows = ~0u;
			if (small && c->right - c->left < 8 && c->bottom - c->top < PORT_RASTER_COVERED_ROWS)
				rows = covers(c, half);
			if (rows == ~0u)
				mask = port_raster_rows_bands(c->top, c->bottom, bands);
			else
			{
				unsigned block = (unsigned)((unsigned long)c->top / PORT_RASTER_BAND_ROWS) % bands;
				unsigned long long rest = (unsigned long long)rows << ((unsigned long)c->top % PORT_RASTER_BAND_ROWS);
				if (!rows)
				{
					c->kind = PORT_CORNERS_COUNTED;
					if (counted)
						mask = 1ull << block;
				}
				for (; rest; rest >>= PORT_RASTER_BAND_ROWS)
				{
					if (rest & ((1u << PORT_RASTER_BAND_ROWS) - 1))
						mask |= 1ull << block;
					block = block + 1 == bands ? 0 : block + 1;
				}
				if (rows)
				{
					c->bottom = c->top + 31 - __builtin_clz(rows);
					c->top += __builtin_ctz(rows);
				}
			}
		}
		masks[t] = mask;
		all |= mask;
	}
	return all;
}

/* the check of the bits (HALO2_PORT_RASTER_BAND=check): each band's bit
   against the pixels of its rows the edges keep, one at a time (a triangle
   of more than 64 columns or rows: against the box's rows, as its bits are
   made) */
static void port_corners_covered_check(struct port_raster_corners const *list, unsigned count, unsigned bands,
	struct port_pixel_state const *pixel)
{
	unsigned long long const *masks = port_raster_list_masks(list, count);
	int counted = 0, stage;
	unsigned t;
	if (bands < 2)
		return;
	if (pixel && port_raster_counts())
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			counted |= pixel->samplers[stage].on != 0;
	for (t = 0; t < count; t++)
	{
		struct port_raster_corners const *c = &list[t];
		unsigned long long covered = 0, first;
		int order[3] = { 0, 1, 2 }, i, right;
		long row, column;
		if (c->kind < PORT_CORNERS_COUNTED)
		{
			port_band_counted(PORT_BAND_COVERED, bands, 0);
			port_band_counted(PORT_BAND_COVERED_DIFFERENT, masks[t] != 0, 1);
			continue;
		}
		if (c->area < 0)
		{
			order[1] = 2;
			order[2] = 1;
		}
		first = counted && c->kind == PORT_CORNERS_COUNTED ? 1ull << (((unsigned long)c->top / PORT_RASTER_BAND_ROWS) % bands) : 0;
		if (c->right - c->left >= 64 || c->bottom - c->top >= 64)
			right = c->kind == PORT_CORNERS_DRAWN && masks[t] == port_raster_rows_bands(c->top, c->bottom, bands);
		else
		{
			for (row = c->top; row <= c->bottom; row++)
				for (column = c->left; column <= c->right; column++)
				{
					int kept = 1;
					for (i = 0; i < 3; i++)
					{
						int a = order[i], b = order[(i + 1) % 3];
						long long edge = port_edge(c->x[a], c->y[a], c->x[b], c->y[b], column * PORT_RASTER_STEP,
							row * PORT_RASTER_STEP);
						kept &= edge > 0 || (edge == 0 && port_top_left(c->x[a], c->y[a], c->x[b], c->y[b]));
					}
					if (kept)
						covered |= 1ull << (((unsigned long)row / PORT_RASTER_BAND_ROWS) % bands);
				}
			/* a small triangle's bits exactly; another's hold them */
			right = !(covered & ~masks[t]) && !(masks[t] & ~port_raster_rows_bands(c->top, c->bottom, bands)) &&
				(c->kind == PORT_CORNERS_DRAWN || !covered);
			if (!port_close_map && c->right - c->left < 8 && c->bottom - c->top < PORT_RASTER_COVERED_ROWS &&
				port_raster_covered_fits(c))
				right &= masks[t] == (covered | first) && (c->kind == PORT_CORNERS_DRAWN) == (covered != 0);
		}
		port_band_counted(PORT_BAND_COVERED, bands, 0);
		port_band_counted(PORT_BAND_COVERED_DIFFERENT, !right, 1);
	}
}

/* the rows and columns the triangles can reach within the rectangle: the
   union of the boxes the walk works each triangle's pixels in (the same
   steps, the same whole pixels); 0 when none reaches it. Each triangle's
   steps, area and box are kept in LIST, where there is one, its kind telling
   which test leaves a triangle out. *WEIGHED is the triangles weighed through
   1/w, of those with steps and area */
static int port_raster_box(struct port_triangle const *triangles, unsigned count, DWORD x0, DWORD y0, DWORD x1,
	DWORD y1, long box[4], struct port_raster_corners *list, unsigned long *weighed)
{
	unsigned t;
	int found = 0, i, fast = port_snap_fast();
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		struct port_raster_corners *listed = list ? &list[t] : NULL;
		long x[3], y[3], left, right, top, bottom;
		long long area;
		int ok = 1;
		/* the places eight triangles on, on their way (the copy that made the
		   list went past the caches) */
		_mm_prefetch((char const *)triangles + (size_t)(t + 8) * sizeof(*triangle), _MM_HINT_T0);
		for (i = 0; i < 3; i++)
			ok &= port_snap_with(triangle->x[i], &x[i], fast) & port_snap_with(triangle->y[i], &y[i], fast);
		area = ok ? port_edge(x[0], y[0], x[1], y[1], x[2], y[2]) : 0;
		if (area != 0 && port_triangle_perspective(triangle))
			++*weighed;
		if (listed)
		{
			listed->kind = !ok ? PORT_CORNERS_NO_STEP : area == 0 ? PORT_CORNERS_NO_AREA : PORT_CORNERS_NO_PIXEL;
			listed->area = area;
			for (i = 0; ok && i < 3; i++)
			{
				listed->x[i] = x[i];
				listed->y[i] = y[i];
			}
		}
		/* (a triangle without area is still in the box) */
		if (!ok)
			continue;
		if (!port_raster_box_of(x, y, x0, y0, x1, y1, &left, &top, &right, &bottom))
			continue;
		if (listed && listed->kind == PORT_CORNERS_NO_PIXEL)
		{
			listed->kind = PORT_CORNERS_DRAWN;
			listed->left = left;
			listed->right = right;
			listed->top = top;
			listed->bottom = bottom;
		}
		if (!found)
		{
			box[0] = left;
			box[1] = top;
			box[2] = right;
			box[3] = bottom;
			found = 1;
			continue;
		}
		if (left < box[0])
			box[0] = left;
		if (top < box[1])
			box[1] = top;
		if (right > box[2])
			box[2] = right;
		if (bottom > box[3])
			box[3] = bottom;
	}
	return found;
}

unsigned long long port_raster_bands_of(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, struct port_pixel_state const *pixel, struct port_pixel_plan const *plan,
	unsigned bands, struct port_raster_corners *list, unsigned long *weighed)
{
	int found, check = port_corners_mode() == 2;
	unsigned long long all;
	long box[4];
	*weighed = 0;
	found = port_raster_box(triangles, count, x0, y0, x1, y1, box, list, weighed);
	if (!list)
		return found ? port_raster_rows_bands(box[1], box[3], bands) : 0;
	if (check)
		port_corners_check(triangles, count, list, x0, y0, x1, y1, bands);
	all = port_raster_list_bands(list, count, bands, pixel, port_raster_list_half(target, pixel, plan));
	if (check)
		port_corners_covered_check(list, count, bands, pixel);
	return all;
}
