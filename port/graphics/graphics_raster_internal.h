/* port/graphics/graphics_raster_internal.h: shared data and helpers for
   the software rasterizer:

     graphics_raster_list.c    prepares the triangles once for all bands
     graphics_raster.c         takes a band through them, and through their
                               rows several columns at a time
     graphics_raster_plain.c   a triangle's rows one pixel after another
     graphics_raster_hidden.c  finds blocks that the depth test can reject
                               in advance
     graphics_raster_lanes.h   the loops over a triangle's rows, four or eight
                               columns at a time; graphics_raster.c includes it
                               once for each form

   Start with struct port_raster_walk: what a band keeps while it goes through
   a draw's triangles. The struct port_raster_wide in it has the triangle that
   the walk is at. */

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
	long top, bottom;    /* the box's rows, read by bands that draw the triangle */
	int kind;            /* PORT_CORNERS_... */
	long x[3], y[3];     /* the corners' steps */
	long long area;      /* port_edge of the three corners */
	long left, right;
};

/* The COUNT corner records are followed by COUNT band masks, one per
   triangle. Each bit tells a band to visit that triangle. A band can
   scan eight masks per cache line without reading the triangles.

   port_raster_list_bands uses the box's rows unless it can test coverage
   more closely. When the test finds no covered pixels, the triangle gets
   a bit only if texture counts are enabled and a sampler is on. The band
   of the box's first row then counts it. Without a coverage test, a band
   can visit a triangle that covers no pixels. No band counts the triangles
   weighed through 1/w: port_raster_box does that during setup. So every
   band can skip triangles by their masks. */
static inline __attribute__((always_inline)) unsigned long long *port_raster_list_masks(
	struct port_raster_corners const *list, unsigned count)
{
	return (unsigned long long *)(void *)(list + count);
}

/* Returns 1 if the corner differences allow the coverage test to use
   32-bit edge values. The caller checks that the box spans at most
   eight columns and PORT_RASTER_COVERED_ROWS rows.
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

/* Returns the mode selected by HALO2_PORT_RASTER_BAND.
   0 skips the shared triangle list and uses the plain calculations.
   1 allows the shared list and uses the faster calculations.
   2 checks the results against the plain calculations. */
int port_corners_mode(void);

/* Returns the wide walk's read mask, or 0 if the draw cannot use it.
   For the list, also return 0 in wide check mode so the list covers the plain walk. */
static inline unsigned port_raster_wide_reads(struct port_pixel_plan const *plan,
	struct port_pixel_state const *pixel, int for_list)
{
	if (!plan || !pixel || port_close_map || pixel->stencil_late || port_corners_mode() != 1)
		return 0;
	if (for_list && port_pixel_wide_mode() == PORT_PIXEL_WIDE_CHECK)
		return 0;
	return port_pixel_plan_wide(plan);
}

/* The band check compares triangle setup, band membership, depth and
   stencil tests, and part planes. It also counts rows checked for trimming,
   columns removed, and columns left inside that fail the edge tests.
   COVERED counts band bits checked. COVERED_DIFFERENT counts triangles
   whose mask fails the check, once per triangle. */
enum { PORT_BAND_TRIANGLES, PORT_BAND_TRIANGLES_DIFFERENT, PORT_BAND_ROW_TESTS, PORT_BAND_ROW_TESTS_DIFFERENT,
	PORT_BAND_PIXEL_TESTS, PORT_BAND_PIXEL_TESTS_DIFFERENT, PORT_BAND_ROWS_TRIMMED, PORT_BAND_COLUMNS_TRIMMED,
	PORT_BAND_COLUMNS_INSIDE, PORT_BAND_COLUMNS_INSIDE_OUT, PORT_BAND_PLANES, PORT_BAND_PLANES_DIFFERENT,
	PORT_BAND_COVERED, PORT_BAND_COVERED_DIFFERENT, PORT_BAND_COUNTS };
void port_band_counted(int kind, unsigned long long n, int different_kind);

/* the first center at or after a place in steps, and the last at or before */
static inline long port_raster_center_after(long at)
{
	return at <= 0 ? -((-at) / PORT_RASTER_STEP) : (at + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
}

static inline long port_raster_center_before(long at)
{
	return at >= 0 ? at / PORT_RASTER_STEP : -((-at + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
}

/* Finds the box of pixel centers within the triangle's bounds and the rectangle
   [X0, X1) by [Y0, Y1). The output bounds are inclusive.
   Returns zero if the clipped box is empty. */
static inline int port_raster_box_of(long const x[3], long const y[3], DWORD x0, DWORD y0, DWORD x1, DWORD y1,
	long *left, long *top, long *right, long *bottom)
{
	long l = x[0] < x[1] ? x[0] : x[1], r = x[0] > x[1] ? x[0] : x[1];
	long t = y[0] < y[1] ? y[0] : y[1], b = y[0] > y[1] ? y[0] : y[1];
	l = port_raster_center_after(l < x[2] ? l : x[2]);
	r = port_raster_center_before(r > x[2] ? r : x[2]);
	t = port_raster_center_after(t < y[2] ? t : y[2]);
	b = port_raster_center_before(b > y[2] ? b : y[2]);
	*left = l < (long)x0 ? (long)x0 : l;
	*top = t < (long)y0 ? (long)y0 : t;
	*right = r > (long)x1 - 1 ? (long)x1 - 1 : r;
	*bottom = b > (long)y1 - 1 ? (long)y1 - 1 : b;
	return *left <= *right && *top <= *bottom;
}

/* Tests whether BAND owns any row from TOP through BOTTOM, both nonnegative.
   Blocks of PORT_RASTER_BAND_ROWS go to the bands in turn. The test compares the distance
   to BAND around that cycle with the distance from the first block to the last. */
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

/* Holds pixels that need more pixels from the same draw to fill a span.
   PENDING is the number waiting on this band. The box encloses them.

   Each row of numbers holds one value across pixels. There is room for
   two groups of up to eight pixels so the next group can follow the
   waiting pixels. A group has four or eight pixels. The rows hold
   25 inputs, four levels of detail, three more values for each stage
   that takes several reads (PORT_PIXEL_SPREAD in graphics_plan.h),
   then the column, row and depth.

   Pixels at different places give the same bytes in any order.
   If a triangle can draw at the place of a waiting pixel, the waiting
   pixels must go first. */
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

/* This mask selects the texture coordinate groups. Each entry in
   port_raster_wide.groups is a group number and gives a bit position.
   Bit 0 represents the second color. Bits 1 through 4 represent the
   coordinates of texture stages 0 through 3. */
#define PORT_COORDINATE_GROUPS 0x1eu

/* whether a pass's triangle leaves groups of pixels as they are: none, some, by its texels
   (port_wide8_even_unchanged), or all, by its corners' colors */
enum port_raster_dark { PORT_DARK_NONE, PORT_DARK_SOME, PORT_DARK_ALL };

/* Whether every pixel of the triangle has one color before its blend (port_raster_still_of), and how much of that is worked
   out: nothing yet; STILL_OUT, which is the color; or the blend too, a number and a share of the pixel's own byte for each
   part (STILL_ADDS and STILL_KEEPS). */
enum port_raster_still { PORT_STILL_NO, PORT_STILL_WANTED, PORT_STILL_COLOR_READY, PORT_STILL_BLEND_READY };

/* The numbers from which the rows of the walk's triangle are drawn. In graphics_raster.c,
   port_raster_walk_begin sets what holds for the whole band. port_raster_walk_corners and
   port_raster_walk_distances set the triangle's corners, box and depth plane. In the wide walk
   port_raster_set_up adds what its pixels need. */
struct port_raster_wide
{
	struct port_target const *target;
	struct port_pixel_state *pixel;
	struct port_pixel_plan *plan;
	struct port_band_triangles const *triangles;
	unsigned at;                      /* index of the current triangle in TRIANGLES */
	struct port_triangle *triangle;   /* the walk's copy, initially just the corner positions */
	int inputs_loaded;                /* 1 once port_raster_corner_inputs fills in the colors, texture coordinates and fog */
	struct port_lod_planes *planes;   /* its levels worked out at each pixel, or none */
	unsigned band, bands, reads, test_bits;   /* READS: the inputs the spans read (port_pixel_plan_wide), 0 in the
	                             plain walk. TEST_BITS: the depth's compare function in bits 0 to 2, the
	                             stencil's in bits 3 to 5 (port_raster_compare_bits) */
	int stencil_tests;        /* whether the stencil can leave a pixel out, or change where the depth does. Most of
	                             the game's draws with a stencil only mark the pixels they write: 0 for those */
	DWORD mask;
	float blend_constant[4];   /* the blend's own color, 0 to 1 */
	long left, right, top, bottom;
	long const *x, *y;
	int const *order;
	int perspective, fog_used;
	int group_count, weighed_count;   /* the groups of parts that are read, and those of them that the lanes weigh */
	int const *groups;
	float fx, fy, depth0, dddx, dddy;
	/* port_raster_set_up normally prepares the pixel inputs, levels and color
	   at the triangle's first pixel past the depth and stencil tests.
	   LATE stays set until then. HALO2_PORT_RASTER_LATE=0 moves this work
	   before the rows. Many triangles a band goes through draw no pixel in it.
	   Weighed through 1/w: one over each corner's w
	   and over the area; else the planes: each part's change across and
	   down */
	int late;
	float edges[4], inverse;    /* the corners' distances: dx01, dy01, dx20, dy20, and one over twice the area */
	long long area;
	float over_w[3], over_area;
	float color_dx[4], color_dy[4], part_dx[PORT_PIXEL_PARTS], part_dy[PORT_PIXEL_PARTS];
	struct port_lod_planes levels;
	unsigned spreads;           /* the stages that may take several reads (a bit each) */
	unsigned alike;             /* the stages whose texture is one color (a bit each) */
	int points;                 /* whether to keep the planes that cube maps and dot-product reads need
	                               (port_pixel_plan_points) */
	struct port_raster_carry *carry;
	DWORD const *holes;   /* the stipple pattern's rows, or none */
	int color_alone;     /* a pixel past its tests has nothing written but its color, to its own place */
	int half;             /* 1, every second row worked out, and written to two (port_raster_half_of);
	                         2, every second column of those too, each pixel written to four */
	/* whether the stages can reuse texture reads, for the groups of eight that
	   start from column EVEN_LEAST to EVEN_MOST (port_wide8_even_begin) */
	int even;
	long even_least, even_most;
	enum port_raster_dark even_dark;           /* whether groups of it may stay as they are */
	/* The next four are for groups that EVEN does not cover. There the texels of one group can show that the row keeps its
	   colors for some groups more, which are then not shaded (PORT_W(dark_end)). */
	int dark_texels;               /* whether the draw's texels can show this */
	float dark_reach;              /* how far out the triangle's texture coordinates lie (port_raster_dark_reach):
	                                  PORT_DARK_UNASKED until a group asks, -1 where its corners rule the question out */
	unsigned dark_wait;            /* how many more calls to PORT_W(dark_end) skip the search for unchanged colors */
	unsigned dark_pause;           /* the wait grows up to PORT_DARK_PAUSE_MOST when the adjusted share is nonpositive
	                                  and resets to 0 for a positive share */
	enum port_raster_still still;
	float still_out[4], still_adds[4], still_keeps[4];
};

#define PORT_DARK_UNASKED -2.0f
/* the whole groups of a row that PORT_W(out_dark) asks about at once, the one just shaded among them */
#define PORT_DARK_GROUPS_LEAST 3
#define PORT_DARK_GROUPS_MOST 32
/* the most groups that do not ask, after several in a row have asked in vain */
#define PORT_DARK_PAUSE_MOST 31

/* Writes out the colors, coordinates and fog of the corners of the triangle the walk is at, the first time that this band needs
   them. The walk itself has only the corners' places: of many triangles no pixel passes the band's tests. */
static inline __attribute__((always_inline)) void port_raster_corner_inputs(struct port_raster_wide *w)
{
	if (!w->inputs_loaded)
		port_band_triangle_inputs(w->triangle, w->triangles, w->at);
	w->inputs_loaded = 1;
}

/* what a band's triangles share, and the triangle the walk is at */
struct port_raster_walk
{
	struct port_raster_wide w;                 /* the numbers its rows need, side by side or not */
	struct port_raster_carry carry;
	struct port_triangle whole;                /* w.triangle's */
	struct port_raster_corners const *list;    /* the draw's list of its triangles' corners, or none */
	unsigned const *masks;                     /* the half of each triangle's mask of bands with this band's BIT */
	unsigned bit;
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

/* Draws the band's rows of the walk's triangle, one column after another, and returns the
   visibility count. FIRST is 1 in the band that has the first row of the triangle's box.
   Only that band makes the triangle's texture counts. */
unsigned long port_raster_triangle_plain(struct port_raster_walk *k, int first);

/* Returns 1 if all three edges keep the column with edge values ROW_EDGE - STEPS * EDGE_STEP, 0 otherwise.
   The bounding box contains every column the edges keep. Each edge's value changes by a constant step,
   so the columns all three keep form one run. The plain walk first narrows the range using the edge crossings.
   Mode 0 tests each remaining column. Other modes test columns from each end to find the run.
   Once both ends are known, only check mode tests the columns between them. */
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

/* Computes how much each part that the pixel stage reads changes across one
   pixel (DPDX) and down one (DPDY). The parts are in port_part's order: the
   second color, the four stages' coordinates, then the fog factor.
   Four parts are worked out at a time, then fog alone. Each lane takes
   the steps of one part, with the same operands in the same order as a part alone
   (port_raster_part_planes_one). The corners' places are numbers
   (port_snap_with leaves out a triangle with a corner that is not), but
   the parts themselves may be NaNs. */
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
		   the same number when the unit rounds to the nearest or toward
		   0 but not when it rounds up or down, as the one-at-a-time code
		   does not */
#if defined(__i386__) || defined(__x86_64__)
		__asm__("" : "+x"(across), "+x"(down));
#else
		__asm__("" : "+m"(across), "+m"(down));   /* (use memory operands outside x86) */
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

/* Whether the wide walk and the list count triangles with a computed
   level above 0.25 or with planes for per-pixel levels of detail, even
   if they draw no pixels. Turning counts on disables dark_texels except
   in the check of the reads side by side. The even path can still skip
   groups with empty texels. */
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
   its changes per column and row, then the corner's x and y less a half each. */
int port_raster_coarse_box(struct port_pixel_state const *pixel, unsigned band, unsigned bands, float const plane[5],
	long box[4], int mode);

#endif
