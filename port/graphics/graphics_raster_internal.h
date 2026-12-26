/* port/graphics/graphics_raster_internal.h: shared data and helpers for
   the software rasteriser:

     graphics_raster_list.c    prepares the triangles once for all bands
     graphics_raster.c         takes a band through them, and through their
                               rows several columns at a time
     graphics_raster_plain.c   a triangle's rows one pixel after another
     graphics_raster_hidden.c  finds blocks that the depth test can reject
                               in advance */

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

/* ---- a triangle's rows on a band (graphics_raster.c) ---- */

/* the last pixels of the band's triangles, too few for a span of their
   own, that wait for the next triangle's of the same draw: PENDING of
   them, their places, depths, inputs and levels of detail (a vector of
   eight, or four, and as many past it, a number: 25 inputs, four levels
   and three numbers for each stage that takes several reads
   (graphics_plan.h's PORT_PIXEL_SPREAD), the column, the row and the
   depth), and the box they lie in. Pixels apart from each other give the
   same bytes in any order; a triangle with a pixel at the place of one
   that waits sends those that wait out first. */
#define PORT_RASTER_CARRY_LEVELS 25
#define PORT_RASTER_CARRY_COLUMN (PORT_RASTER_CARRY_LEVELS + PORT_PIXEL_LEVELS)
#define PORT_RASTER_CARRY_ROW (PORT_RASTER_CARRY_COLUMN + 1)
#define PORT_RASTER_CARRY_DEPTH (PORT_RASTER_CARRY_COLUMN + 2)
#define PORT_RASTER_CARRY_ALL (PORT_RASTER_CARRY_COLUMN + 3)
struct port_raster_carry
{
	float __attribute__((aligned(32))) numbers[PORT_RASTER_CARRY_ALL][16];
	unsigned pending, used_count;
	unsigned char used[PORT_RASTER_CARRY_ALL];   /* the numbers the draw's plan reads */
	long left, right, top, bottom;
};

/* a triangle's numbers for its rows, as port_raster_band set them up */
struct port_raster_wide
{
	struct port_target const *target;
	struct port_pixel_state *pixel;
	struct port_pixel_plan *plan;
	struct port_triangle const *triangle;
	struct port_lod_planes *planes;   /* its levels worked out at each pixel, or none */
	unsigned band, bands, reads, test_bits;
	DWORD mask;
	long left, right, top, bottom;
	long const *x, *y;
	int const *order;
	int perspective, group_count, fog_used;
	int const *groups;
	float fx, fy, depth0, dddx, dddy;
	/* what only a pixel's inputs, levels and colour need is worked out at
	   the triangle's first pixel past the depth and stencil tests (LATE
	   until then: port_raster_set_up): many triangles a band goes through
	   draw no pixel in it. Weighed through 1/w: one over each corner's w
	   and over the area; else the planes: each part's change across and
	   down */
	int late;
	float edges[4], inverse;    /* the corners' distances: dx01, dy01, dx20, dy20, and one over twice the area */
	long long area;
	float over_w[3], over_area;
	float color_dx[4], color_dy[4], part_dx[PORT_PIXEL_PARTS], part_dy[PORT_PIXEL_PARTS];
	struct port_lod_planes levels;
	unsigned spreads;           /* the stages that may take several reads (a bit each) */
	unsigned alike;             /* the stages whose texture is one colour (a bit each) */
	int points;
	struct port_raster_carry *carry;
	DWORD const *holes;   /* the stipple pattern's rows, or none */
	int half;             /* 1, every second row worked out, and written to two (port_raster_half_of);
	                         2, every second column of those too, each pixel written to four */
	/* the groups of coordinates no pixel needs (a bit each: a stage of one
	   colour), and whether the stages step a texel a pixel, for the groups
	   of eight that start from column EVEN_LEAST to EVEN_MOST
	   (port_wide8_even_begin) */
	unsigned skip;
	int even;
	long even_least, even_most;
	/* every pixel of the triangle has one colour before its blend
	   (port_raster_still_of): 1, not worked out yet; 2, STILL_OUT is it; 3,
	   and the blend is a number and a share of the pixel's own byte
	   (STILL_ADDS and STILL_KEEPS, a part each) */
	int still;
	float still_out[4], still_adds[4], still_keeps[4];
};

/* what a band's triangles share, and the triangle the walk is at */
struct port_raster_walk
{
	struct port_raster_wide w;                 /* the numbers its rows need, side by side or not */
	struct port_raster_carry carry;
	struct port_triangle const *triangles;
	struct port_raster_corners const *list;    /* the draw's list of its triangles' corners, or none */
	unsigned const *masks;                     /* the half of each triangle's mask of bands with this band's BIT */
	unsigned count, bit;
	unsigned after, sent;                      /* the band's next triangle, and the one whose rows were sent for (~0: none) */
	DWORD x0, y0, x1, y1;                      /* the draw's rectangle */
	long x[3], y[3];
	int order[3];                              /* the corners turned clockwise */
	int groups[5];
	int snap_fast;                             /* the steps through the SSE unit's conversion */
	int mode;                                  /* HALO2_PORT_RASTER_BAND */
	int counts, late;                          /* triangles counted for the notes; set up at the first pixel that passes */
	int coarse, coarse_tries, coarse_finds;    /* hidden blocks looked for */
	/* the plain way's */
	struct port_pixel_plan *plan;              /* the plan, or none where a draw has to be interpreted (an alpha kill) */
	int nearest, checking;                     /* bytes without the library's conversion; the plan's check */
	int span;                                  /* the pixels go a span at a time */
	unsigned pending;                          /* the pixels in the span */
	long span_column[PORT_RASTER_SPAN];
	DWORD *span_depth_word[PORT_RASTER_SPAN], span_depth[PORT_RASTER_SPAN];
};

/* the rows of the walk's triangle, a column after another; the pixels written. The
   triangle's counts are made by the band of its FIRST row */
unsigned long port_raster_triangle_plain(struct port_raster_walk *k, int first);

/* A row's columns are trimmed at both ends to those the three edges keep. The box
   holds every column they keep, and they keep a run of columns (each edge's value
   falls or rises by its step a column, so each keeps the columns before or after
   one place). So the columns at the ends are tested one by one until one is kept,
   and those between need no test. 1 when the edges keep the column whose edge
   values are ROW_EDGE less STEPS times EDGE_STEP */
static inline int port_raster_edges_keep(long long const row_edge[3], long long const edge_step[3],
	int const edge_top_left[3], long steps)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		long long edge = row_edge[i] - (long long)steps * edge_step[i];
		if (!(edge > 0 || (edge == 0 && edge_top_left[i])))
			return 0;
	}
	return 1;
}

/* the pixel stage's parts' planes (the second colour, the four
   stages' coordinates, then the fog factor: port_part's order), four at a
   time: each lane takes the steps of one part, with the same operands in
   the same order as a part alone. The corners' places are numbers
   (port_snap_with leaves out a triangle with a corner that is not), so no
   step has two operands that are not numbers, and each lane's bits are the
   part's whichever operand of a step comes first. */
static inline __attribute__((always_inline)) void port_raster_part_planes(struct port_triangle const *triangle,
	float dx01, float dy01, float dx20, float dy20, float inverse, float dpdx[PORT_PIXEL_PARTS],
	float dpdy[PORT_PIXEL_PARTS])
{
	port_vec vdx01 = port_vsplat(dx01), vdy01 = port_vsplat(dy01), vdx20 = port_vsplat(dx20),
		vdy20 = port_vsplat(dy20), vinverse = port_vsplat(inverse);
	int g;
	for (g = 0; g < 5; g++)
	{
		port_vec a0 = port_vload(port_part(triangle, 0, 4 * g)),
			a1 = port_vload(port_part(triangle, 1, 4 * g)), a2 = port_vload(port_part(triangle, 2, 4 * g));
		port_vec da01 = a0 - a1, da20 = a2 - a0;
		port_vec across = vdy01 * da20, down = vdx20 * da01;
		port_vec px, py;
		/* the products held as they are: without this the compiler turns
		   a subtracted product into an added product of a negated operand,
		   the same number when the unit rounds to the nearest or towards
		   0 but not when it rounds up or down, as the one-at-a-time code
		   does not */
#if defined(__i386__) || defined(__x86_64__)
		__asm__("" : "+x"(across), "+x"(down));
#else
		__asm__("" : "+m"(across), "+m"(down));   /* (four floats have no register of their own there) */
#endif
		px = (da01 * vdy20 - across) * vinverse;
		py = (da20 * vdx01 - down) * vinverse;
		memcpy(&dpdx[4 * g], &px, sizeof(px));
		memcpy(&dpdy[4 * g], &py, sizeof(py));
	}
	{
		float da01 = triangle->fog[0] - triangle->fog[1];
		float da20 = triangle->fog[2] - triangle->fog[0];
		dpdx[PORT_PIXEL_FOG_PART] = (da01 * dy20 - dy01 * da20) * inverse;
		dpdy[PORT_PIXEL_FOG_PART] = (da20 * dx01 - dx20 * da01) * inverse;
	}
}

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
