/* port/graphics/graphics_raster_internal.h: shared data and helpers for
   the software rasteriser. graphics_raster_list.c prepares the triangles,
   graphics_raster.c draws them band by band, and graphics_raster_hidden.c
   finds blocks that the depth test can reject in advance. */

#ifndef PORT_GRAPHICS_RASTER_INTERNAL_H
#define PORT_GRAPHICS_RASTER_INTERNAL_H

#include "graphics_stages.h"

/* ---- a draw's list (graphics_raster_list.c) ---- */

/* The first three kinds reject a triangle during setup. COUNTED means
   the coverage test found no pixel to draw, but the triangle may still
   contribute to the texture counts. DRAWN leaves it for the band walk. */
enum { PORT_CORNERS_NO_STEP, PORT_CORNERS_NO_AREA, PORT_CORNERS_NO_PIXEL, PORT_CORNERS_COUNTED, PORT_CORNERS_DRAWN };

struct port_raster_corners
{
	long top, bottom;    /* the box's rows, read by every band */
	int kind;            /* PORT_CORNERS_... */
	long x[3], y[3];     /* the corners' steps */
	long long area;      /* port_edge of the three corners */
	long left, right;
};

/* The COUNT corner records are followed by COUNT band masks, one per
   triangle. Each bit tells a band to visit that triangle. A band can
   scan eight masks per cache line without reading the triangles.

   port_raster_list_bands uses the box's rows unless it can test coverage
   more closely. A triangle with no covered pixels gets a bit only if
   texture counts are enabled and a sampler is on. The band of the box's
   first row then counts it. Setup counts triangles weighed through 1/w
   separately, so even band 0 can skip triangles by their masks. */
static inline __attribute__((always_inline)) unsigned long long *port_raster_list_masks(
	struct port_raster_corners const *list, unsigned count)
{
	return (unsigned long long *)(void *)(list + count);
}

/* Test coverage for boxes up to eight columns by PORT_RASTER_COVERED_ROWS.
   Each coordinate of corners 1 and 2 must differ from corner 0 by
   -4096 through 4095 steps. This keeps any two corners less than 8192
   steps apart on each axis, so the edge values fit in 32 bits. */
#define PORT_RASTER_COVERED_ROWS 16
static inline __attribute__((always_inline)) int port_raster_covered_fits(struct port_raster_corners const *c)
{
	int i, fits = 1;
	for (i = 1; i < 3; i++)
		fits &= (unsigned long)(c->x[i] - c->x[0] + 4096) < 8192 && (unsigned long)(c->y[i] - c->y[0] + 4096) < 8192;
	return fits;
}

/* HALO2_PORT_RASTER_BAND's number: 0, 1 or 2, the check */
int port_corners_mode(void);

/* The band check compares triangle setup, band membership, depth and
   stencil tests, and part planes. It also counts rows trimmed, columns
   removed, and columns inside the trimmed rows that fail the edge tests.
   COVERED counts band bits checked. COVERED_DIFFERENT counts triangles
   whose mask fails the check, once per triangle. */
enum { PORT_BAND_TRIANGLES, PORT_BAND_TRIANGLES_DIFFERENT, PORT_BAND_ROW_TESTS, PORT_BAND_ROW_TESTS_DIFFERENT,
	PORT_BAND_PIXEL_TESTS, PORT_BAND_PIXEL_TESTS_DIFFERENT, PORT_BAND_ROWS_TRIMMED, PORT_BAND_COLUMNS_TRIMMED,
	PORT_BAND_COLUMNS_INSIDE, PORT_BAND_COLUMNS_INSIDE_OUT, PORT_BAND_PLANES, PORT_BAND_PLANES_DIFFERENT,
	PORT_BAND_COVERED, PORT_BAND_COVERED_DIFFERENT, PORT_BAND_COUNTS };
void port_band_counted(int kind, unsigned long long n, int different_kind);

/* the first centre at or after a place in steps, and the last at or before */
static inline long port_raster_centre_after(long at)
{
	return at <= 0 ? -((-at) / PORT_RASTER_STEP) : (at + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
}

static inline long port_raster_centre_before(long at)
{
	return at >= 0 ? at / PORT_RASTER_STEP : -((-at + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
}

/* Convert the corners from steps to a box of pixel centres. Clip it to
   [X0, X1) by [Y0, Y1). The four output bounds are inclusive.
   Return 0 if the clipped box is empty. */
static inline int port_raster_box_of(long const x[3], long const y[3], DWORD x0, DWORD y0, DWORD x1, DWORD y1,
	long *left, long *top, long *right, long *bottom)
{
	long l = x[0] < x[1] ? x[0] : x[1], r = x[0] > x[1] ? x[0] : x[1];
	long t = y[0] < y[1] ? y[0] : y[1], b = y[0] > y[1] ? y[0] : y[1];
	l = port_raster_centre_after(l < x[2] ? l : x[2]);
	r = port_raster_centre_before(r > x[2] ? r : x[2]);
	t = port_raster_centre_after(t < y[2] ? t : y[2]);
	b = port_raster_centre_before(b > y[2] ? b : y[2]);
	*left = l < (long)x0 ? (long)x0 : l;
	*top = t < (long)y0 ? (long)y0 : t;
	*right = r > (long)x1 - 1 ? (long)x1 - 1 : r;
	*bottom = b > (long)y1 - 1 ? (long)y1 - 1 : b;
	return *left <= *right && *top <= *bottom;
}

/* Return 1 if BAND owns any row from TOP through BOTTOM, both nonnegative.
   Blocks of PORT_RASTER_BAND_ROWS go to the bands in turn. The last
   expression compares the distance to BAND around that cycle with the
   distance from the first block to the last. */
static inline int port_raster_band_rows(long top, long bottom, unsigned band, unsigned bands)
{
	unsigned long first = (unsigned long)top / PORT_RASTER_BAND_ROWS, last = (unsigned long)bottom / PORT_RASTER_BAND_ROWS;
	if (bands < 2 || last - first + 1 >= bands)
		return 1;
	return (band + bands - first % bands) % bands <= last - first;
}

/* Return a mask of rows with a covered pixel, bit 0 for the box's top row.
   All bits set tells the caller to use the whole box. HALF selects all
   pixels (0), even rows (1), or even columns of even rows (2).
   port_raster_covers_of_form selects the implementation for this processor. */
typedef unsigned (*port_raster_covers)(struct port_raster_corners const *c, int half);
port_raster_covers port_raster_covers_of_form(void);

/* ---- settings of the walk that the list asks for (graphics_raster.c) ---- */

/* Whether to count triangles that read past texture level 0 or compute
   a level of detail at each pixel, even if they draw no pixels. */
int port_raster_counts(void);
/* Return the HALF setting the target and depth buffer allow (see above). */
int port_raster_half_of(struct port_target const *target, struct port_pixel_state const *pixel);

/* ---- the hidden blocks of a triangle (graphics_raster_hidden.c) ---- */

/* After this many attempts a band stops if it trims or discards fewer
   than one box in 16. */
#define PORT_COARSE_TRIES 64
/* Return the mode allowed by the draw's state. 0 disables the block
   test, 1 enables it, and 2 also checks the pixels it skips. */
int port_raster_coarse_serves(struct port_pixel_state const *pixel);
/* Start a new draw on BAND with an empty cache of block depths. */
void port_raster_coarse_begin(unsigned band);
/* Trim hidden blocks from BOX in place for this band. Its inclusive
   bounds are left, right, top, bottom. Return 0 if nothing remains,
   1 if unchanged, or 2 if smaller. PLANE holds 1/w at the first corner,
   its changes per column and row, then the corner's x and y. */
int port_raster_coarse_box(struct port_pixel_state const *pixel, unsigned band, unsigned bands, float const plane[5],
	long box[4], int mode);

#endif
