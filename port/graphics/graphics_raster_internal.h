/* port/graphics/graphics_raster_internal.h: what the raster stage's files share with
   each other: graphics_raster.c, which walks a band through a draw's triangles,
   graphics_raster_list.c, which works out before any band what the bands need to
   know of the triangles, and graphics_raster_hidden.c, which leaves out what lies
   behind the pixels drawn already. */

#ifndef PORT_GRAPHICS_RASTER_INTERNAL_H
#define PORT_GRAPHICS_RASTER_INTERNAL_H

#include "graphics_stages.h"

/* ---- a draw's list (graphics_raster_list.c) ---- */

/* how far a triangle got: a corner without a step, no area, no pixel in the box, no
   pixel its edges keep though its counts are wanted, or something to draw */
enum { PORT_CORNERS_NO_STEP, PORT_CORNERS_NO_AREA, PORT_CORNERS_NO_PIXEL, PORT_CORNERS_COUNTED, PORT_CORNERS_DRAWN };

struct port_raster_corners
{
	long top, bottom;    /* the box's rows, read by every band */
	int kind;            /* PORT_CORNERS_... */
	long x[3], y[3];     /* the corners' steps */
	long long area;      /* port_edge of the three corners */
	long left, right;
};

/* after a list's COUNT triangles, a word each: a bit for each band with
   rows of it (port_raster_list_bands). Side by side, a band passes eight
   triangles of the others' in each line it reads.

   A small triangle's bits are only those of the bands with a pixel its
   edges keep (port_wide8_covered): many small triangles have no pixel in a
   band their box reaches. The band of its first row still has its bit
   where the draw reads a texture, because that band counts the triangle
   (past level 0, a level of detail at each pixel); one without any pixel
   is PORT_CORNERS_COUNTED, and that band works out its counts alone. With
   more than one band the first band goes by the bits too: the triangles
   weighed through 1/w are counted when the list is made. */
static inline __attribute__((always_inline)) unsigned long long *port_raster_list_masks(
	struct port_raster_corners const *list, unsigned count)
{
	return (unsigned long long *)(void *)(list + count);
}

/* the rows of a small triangle's box (eight columns at most), and whether
   its edges' values fit 32 bits there: corners within 8192 steps of each
   other (an edge's value at the box's first centre is below 2 * 8192 *
   8192, and each step across or down below 8192 * PORT_RASTER_STEP) */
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

/* the check's counts: triangles compared and different, bands' tests of
   a triangle's rows compared and different, pixels' depth and stencil
   tests compared and different, rows trimmed, the columns the trims left
   out, the columns inside trimmed rows tested and those the edges did not
   keep; the bands' bits compared with the pixels the edges keep
   (port_corners_covered_check) */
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

/* the pixels whose centres a triangle's box holds, within the rectangle X0, Y0
   to X1, Y1; 0 when there are none */
static inline int port_raster_box_of(long const x[3], long const y[3], DWORD x0, DWORD y0, DWORD x1, DWORD y1, long *left,
	long *top, long *right, long *bottom)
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

/* 1 when any row from TOP to BOTTOM (at or above 0) is one of BAND's: rows
   go round the bands in blocks of PORT_RASTER_BAND_ROWS. Fewer blocks than
   bands are BAND's when BAND comes within their count after the first
   block's band, going round */
static inline int port_raster_band_rows(long top, long bottom, unsigned band, unsigned bands)
{
	unsigned long first = (unsigned long)top / PORT_RASTER_BAND_ROWS, last = (unsigned long)bottom / PORT_RASTER_BAND_ROWS;
	if (bands < 2 || last - first + 1 >= bands)
		return 1;
	return (band + bands - first % bands) % bands <= last - first;
}

/* the rows of a small triangle with a pixel its edges keep, a bit a row, or all bits
   set where that has to be asked pixel by pixel (graphics_raster_lanes.h's covered),
   in the form in use */
typedef unsigned (*port_raster_covers)(struct port_raster_corners const *c, int half);
port_raster_covers port_raster_covers_of_form(void);

/* ---- settings of the walk that the list asks for (graphics_raster.c) ---- */

int port_raster_counts(void);
int port_raster_half_of(struct port_target const *target, struct port_pixel_state const *pixel);

/* ---- the hidden blocks of a triangle (graphics_raster_hidden.c) ---- */

/* a draw that finds fewer than one hidden in 16 stops asking after so many triangles */
#define PORT_COARSE_TRIES 64
/* whether a draw's band may ask (its triangles' own places aside): 0, 1, or 2, the check */
int port_raster_coarse_serves(struct port_pixel_state const *pixel);
/* a draw's walk of BAND begins: nothing is known of its blocks */
void port_raster_coarse_begin(unsigned band);
/* a triangle's BOX (left, right, top, bottom) on the band's rows without the hidden
   blocks at its sides: 0 when nothing is left, 1 when it is as it was, 2 when smaller.
   PLANE: 1/w at the first corner, its steps across and down, and the corner's place */
int port_raster_coarse_box(struct port_pixel_state const *pixel, unsigned band, unsigned bands, float const plane[5],
	long box[4], int mode);

#endif
