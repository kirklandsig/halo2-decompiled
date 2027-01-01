/* port/graphics/graphics_raster_list.c prepares a draw's triangles once
   for all bands. Start at port_raster_bands_of. It calls port_raster_box
   to find the enclosing box. With a list, it records each triangle's
   kind and area, and its corner steps when snapping succeeds. It records
   the pixel box only for triangles marked PORT_CORNERS_DRAWN. It then calls
   port_raster_list_bands to mark the bands that need each triangle.
   A band can skip a triangle by its mask without reading its corners.

   HALO2_PORT_RASTER_BAND controls the list and two short forms of the
   walk over a triangle's rows. The default (1) uses the list when available,
   inlines depth and stencil tests (graphics_raster_plain.c) and trims rows
   (port_raster_edges_keep). With 0 each band computes its own corners,
   calls the plain tests and checks each column.

   With check, compare the list, band masks, row tests, part planes and
   pixel tests against the plain calculations. Check every column inside
   trimmed rows too. Report counts on standard error every 2^20 triangles,
   on early differences and at the end. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_raster_internal.h"

static int port_corners_mode_value = -1;

static void port_corners_last_report(void);

int port_corners_mode(void)
{
	int mode = __atomic_load_n(&port_corners_mode_value, __ATOMIC_RELAXED);
	if (mode < 0)
	{
		static int told;
		mode = port_graphics_check_mode(getenv("HALO2_PORT_RASTER_BAND"));
		if (mode == 2)
			port_at_end(port_corners_last_report, &told);
		__atomic_store_n(&port_corners_mode_value, mode, __ATOMIC_RELAXED);
	}
	return mode;
}

size_t port_raster_list_bytes(unsigned count)
{
	return port_corners_mode() ? count * (sizeof(struct port_raster_corners) + sizeof(unsigned long long)) : 0;
}

static unsigned long long port_corners_counts[PORT_BAND_COUNTS];

static void port_corners_report(char const *when)
{
	fprintf(stderr,
		"graphics: raster band check: %s%llu triangles (%llu different), %llu bands' row tests (%llu different), "
		"%llu pixels' depth and stencil tests (%llu different), %llu rows trimmed (%llu columns left out), "
		"%llu columns inside trimmed rows (%llu not kept by the edges), %llu triangles' part planes (%llu different), "
		"%llu bits of bands (%llu triangles with others)\n", when,
		port_corners_counts[PORT_BAND_TRIANGLES], port_corners_counts[PORT_BAND_TRIANGLES_DIFFERENT],
		port_corners_counts[PORT_BAND_ROW_TESTS], port_corners_counts[PORT_BAND_ROW_TESTS_DIFFERENT],
		port_corners_counts[PORT_BAND_PIXEL_TESTS], port_corners_counts[PORT_BAND_PIXEL_TESTS_DIFFERENT],
		port_corners_counts[PORT_BAND_ROWS_TRIMMED], port_corners_counts[PORT_BAND_COLUMNS_TRIMMED],
		port_corners_counts[PORT_BAND_COLUMNS_INSIDE], port_corners_counts[PORT_BAND_COLUMNS_INSIDE_OUT],
		port_corners_counts[PORT_BAND_PLANES], port_corners_counts[PORT_BAND_PLANES_DIFFERENT],
		port_corners_counts[PORT_BAND_COVERED], port_corners_counts[PORT_BAND_COVERED_DIFFERENT]);
}

/* Add N to the check's counter for KIND. For a nonzero increase in a
   difference counter, report the totals if that counter is still at
   most 20. One call can add several differences. */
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
	if (__atomic_load_n(&port_corners_mode_value, __ATOMIC_RELAXED) == 2 && (port_corners_counts[PORT_BAND_TRIANGLES] ||
			port_corners_counts[PORT_BAND_PIXEL_TESTS] || port_corners_counts[PORT_BAND_ROWS_TRIMMED]))
		port_corners_report("at the end, ");
}

/* Walks the row blocks to check port_raster_band_rows's answer about whether BAND owns any row in the range. */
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

/* Check the draw's list once per draw. Recompute each triangle's corner
   steps, area and pixel box as a band does without the list. Compare
   the results and check the row test for bands 1 through BANDS - 1
   by walking the row blocks. */
static void port_corners_check(struct port_band_triangles const *triangles,
	struct port_raster_corners const *list, DWORD x0, DWORD y0, DWORD x1, DWORD y1, unsigned bands)
{
	int snap_fast = port_snap_fast();
	unsigned t, band;
	for (t = 0; t < triangles->count; t++)
	{
		struct port_raster_corners const *listed = &list[t];
		struct port_triangle walked;    /* its corners as a band's walk has them */
		long x[3], y[3], left, right, top, bottom;
		long long area = 0;
		int ok = 1, i, kind, same;
		unsigned long long tests = 0, wrong = 0, before;
		port_band_triangle_places(&walked, triangles, t);
		for (i = 0; i < 3; i++)
			ok &= port_snap_with(walked.x[i], &x[i], snap_fast) & port_snap_with(walked.y[i], &y[i], snap_fast);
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
		/* Compare the row test on the listed box with a walk over the
		   blocks of the independently computed box. */
		for (band = 1; band < bands; band++)
		{
			int by_list = listed->kind == PORT_CORNERS_DRAWN &&
				port_raster_band_rows(listed->top, listed->bottom, band, bands);
			int by_walk = kind == PORT_CORNERS_DRAWN && port_raster_band_rows_walk(top, bottom, band, bands);
			tests++;
			wrong += by_list != by_walk;
		}
		before = __atomic_fetch_add(&port_corners_counts[PORT_BAND_TRIANGLES], 1, __ATOMIC_RELAXED);
		port_band_counted(PORT_BAND_TRIANGLES_DIFFERENT, !same, 1);
		port_band_counted(PORT_BAND_ROW_TESTS, tests, 0);
		port_band_counted(PORT_BAND_ROW_TESTS_DIFFERENT, wrong, 1);
		if (((before + 1) & 0xfffffu) == 0)
			port_corners_report("");
	}
}

/* Return the pixel spacing the list can use when it checks coverage.
   Use port_raster_band's test for drawing several columns at a time.
   The wide check also draws the plain walk, so the list must keep
   every pixel for that comparison.
   Return 0 for every pixel, 1 for even rows, or 2 for even columns
   of even rows. */
static int port_raster_list_half(struct port_target const *target, struct port_pixel_state const *pixel,
	struct port_pixel_plan const *plan)
{
	if (!port_raster_wide_reads(plan, pixel, 1))
		return 0;
	return port_raster_half_of(target, pixel);
}

/* Return 1 if port_raster_counts is on and the draw has a sampler on, 0 otherwise.
   The counts cover triangles with a calculated level above 0.25 or a level chosen per pixel.
   If it returns 1, a triangle with no covered pixels still needs a band
   to count it. */
static inline __attribute__((always_inline)) int port_raster_counts_textures(struct port_pixel_state const *pixel)
{
	int counted = 0, stage;
	if (pixel && port_raster_counts())
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			counted |= pixel->samplers[stage].on != 0;
	return counted;
}

/* Both vector forms cover at most eight columns. Check the bounds
   independently in port_corners_covered_check. */
enum { PORT_RASTER_COVERED_COLUMNS = 8 };

/* Marks the bands that need each triangle and stores their masks after the corner records.
   Returns the union of the masks, including bands needed only for texture counts.
   It also changes the records in LIST. Where it tests coverage, it trims the empty rows
   from TOP and BOTTOM, and a triangle with no covered pixel becomes PORT_CORNERS_COUNTED. */
static unsigned long long port_raster_list_bands(struct port_raster_corners *list, unsigned count, unsigned bands,
	struct port_pixel_state const *pixel, int half)
{
	unsigned long long all = 0, *masks = port_raster_list_masks(list, count);
	unsigned t;
	/* For small boxes, find the rows with covered pixels and trim empty
	   rows from both ends. The first remaining row determines which band
	   counts the triangle. If no row remains, use the original top row
	   for counts alone. The close-call map needs pixels near edges too,
	   so it keeps the whole box. HALF restricts coverage to even rows (1)
	   or to even columns of even rows (2). */
	int small = !port_close_map && bands > 1, counted;
	port_raster_covers const covers = port_raster_covers_of_form();
	counted = port_raster_counts_textures(pixel);
	for (t = 0; t < count; t++)
	{
		struct port_raster_corners *c = &list[t];
		unsigned long long mask = 0;
		if (c->kind == PORT_CORNERS_DRAWN)
		{
			unsigned rows = ~0u;
			if (small && c->right - c->left < PORT_RASTER_COVERED_COLUMNS && c->bottom - c->top < PORT_RASTER_COVERED_ROWS)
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

/* Check each triangle's band mask when HALO2_PORT_RASTER_BAND=check.
   Use the box that remains after setup trims empty rows. This check
   cannot detect a covered row that setup removes from either end.
   For a box wider or taller than 64 pixels, require the mask of all
   bands in the box. Otherwise test the pixels one at a time. The mask
   must include every band with a covered pixel in the recorded box
   and no band outside it. Where setup tests coverage, require an exact
   match, including the bit for texture counts when no pixel is covered. */
static void port_corners_covered_check(struct port_raster_corners const *list, unsigned count, unsigned bands,
	struct port_pixel_state const *pixel)
{
	unsigned long long const *masks = port_raster_list_masks(list, count);
	int counted;
	unsigned t;
	if (bands < 2)
		return;
	counted = port_raster_counts_textures(pixel);
	for (t = 0; t < count; t++)
	{
		struct port_raster_corners const *c = &list[t];
		unsigned long long covered = 0, first;
		int order[3] = { 0, 1, 2 }, i, mask_ok;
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
		first = counted && c->kind == PORT_CORNERS_COUNTED ?
			1ull << (((unsigned long)c->top / PORT_RASTER_BAND_ROWS) % bands) : 0;
		if (c->right - c->left >= 64 || c->bottom - c->top >= 64)
			mask_ok = c->kind == PORT_CORNERS_DRAWN && masks[t] == port_raster_rows_bands(c->top, c->bottom, bands);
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
			/* Every covered band must be in the mask, and every bit
			   must belong to the box. Where setup tests coverage,
			   require an exact match including the count-only bit. */
			mask_ok = !(covered & ~masks[t]) && !(masks[t] & ~port_raster_rows_bands(c->top, c->bottom, bands)) &&
				(c->kind == PORT_CORNERS_DRAWN || !covered);
			if (!port_close_map && c->right - c->left < PORT_RASTER_COVERED_COLUMNS &&
				c->bottom - c->top < PORT_RASTER_COVERED_ROWS && port_raster_covered_fits(c))
				mask_ok &= masks[t] == (covered | first) && (c->kind == PORT_CORNERS_DRAWN) == (covered != 0);
		}
		port_band_counted(PORT_BAND_COVERED, bands, 0);
		port_band_counted(PORT_BAND_COVERED_DIFFERENT, !mask_ok, 1);
	}
}

/* Finds the smallest box enclosing all clipped triangle boxes, or returns zero if all are empty.
   BOX holds left, top, right and bottom, inclusive. It fills LIST when supplied.
   *WEIGHED counts triangles with valid steps and nonzero area that use 1/w, even outside the rectangle. */
static int port_raster_box(struct port_band_triangles const *triangles, DWORD x0, DWORD y0, DWORD x1, DWORD y1,
	long box[4], struct port_raster_corners *list, unsigned long *weighed)
{
	unsigned t;
	int found = 0, i, fast = port_snap_fast();
	for (t = 0; t < triangles->count; t++)
	{
		struct port_band_vertex const *corner[3];
		struct port_raster_corners *listed = list ? &list[t] : NULL;
		long x[3], y[3], left, right, top, bottom;
		long long area;
		int ok = 1;
		for (i = 0; i < 3; i++)
		{
			corner[i] = &triangles->vertices[triangles->corners[t][i]];
			ok &= port_snap_with(corner[i]->x, &x[i], fast) & port_snap_with(corner[i]->y, &y[i], fast);
		}
		area = ok ? port_edge(x[0], y[0], x[1], y[1], x[2], y[2]) : 0;
		if (area != 0 && port_weighs_perspective(corner[0]->w, corner[1]->w, corner[2]->w))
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

/* Return the draw's band mask. Without LIST, include every band in
   the enclosing box. With LIST, combine the individual triangle masks. */
unsigned long long port_raster_bands_of(struct port_target const *target,
	struct port_band_triangles const *triangles,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, struct port_pixel_state const *pixel, struct port_pixel_plan const *plan,
	unsigned bands, struct port_raster_corners *list, unsigned long *weighed)
{
	int found, check = port_corners_mode() == 2;
	unsigned long long all;
	long box[4];
	*weighed = 0;
	found = port_raster_box(triangles, x0, y0, x1, y1, box, list, weighed);
	if (!list)
		return found ? port_raster_rows_bands(box[1], box[3], bands) : 0;
	if (check)
		port_corners_check(triangles, list, x0, y0, x1, y1, bands);
	all = port_raster_list_bands(list, triangles->count, bands, pixel, port_raster_list_half(target, pixel, plan));
	if (check)
		port_corners_covered_check(list, triangles->count, bands, pixel);
	return all;
}
