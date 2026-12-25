/* port/graphics/graphics_raster.c: the software rasteriser. It draws the
   triangles of a draw, as graphics_triangles.c puts them together, into a
   target's memory: the headless device's drawing, and the reference the
   drawing backend's pipeline is checked against (graphics_vulkan.c draws
   the same triangles, and with HALO2_PORT_GRAPHICS_CHECK every frame is
   compared byte for byte).

   The rules both follow, the common ones of the public graphics
   interfaces (the backend's device follows them itself):
   - A pixel is drawn when its centre is inside the triangle. The game's
     programs put a pixel's centre at its corner plus a half: render_view_set_constants
     adds 0.5 to the window offset it gives the program (register -85).
   - A corner's place is taken to 1/256 of a pixel (the nearest step,
     ties to the even one), as the backend's software device does.
   - A centre exactly on an edge is drawn for the triangle whose top or
     left edge it is, so two triangles that share an edge draw each pixel
     along it once.
   - The colour is the corners' colours, weighed by where the centre lies
     (plane equations through the three corners, taken from the first
     corner, in single precision), as a byte: the value times 255 to the
     nearest whole number, a value exactly half-way going to the lower
     (PORT_RASTER_NUDGE, graphics.h). The backend's device weighs in its
     own way; where the two land either side of a rounding point the byte
     differs by one (the test's frame of 300 random triangles and 21
     blended polygons: one pixel in 307,200), which the check counts apart
     from real differences.
   - A triangle whose corners have different w (a 3D draw: the game's
     programs leave w in the position output) has its colours and texture
     coordinates weighed through 1/w: each corner's share of the pixel on
     the screen times its 1/w, over the sum of the three, so a texture
     lies still on a surface that goes into the depth. The shares come
     from the same edge values that decide the pixel, so a pixel never
     gets a value from outside the triangle. With one w at all three
     corners (the text, the screen rectangles) the planes above are used.
   - A triangle with a corner far outside the window is cut at the guard
     lines first, for both paths (port_clip_guard, graphics_triangles.c), so
     the backend's device is never given one it would cut itself.
   Without the pixel stage each pixel gets the colour; with it (a pixel
   program, a blend, the alpha test, the depth or the stencil test set:
   graphics_pixel.c) the stencil and depth tests come first (after the
   pixel's alpha when a failing test would change the stencil and the
   alpha test is on), the colour goes through the textures and the
   program, then the alpha test and the blend with the pixel already
   there; a pixel that passes writes its depth and its stencil operation.
   Then the colour word's bytes the game's write mask covers alone
   (D3DRS_COLORWRITEENABLE: one bit per byte of the word, 0x1010101 the
   four, 0x10101 the three colours without the alpha at the top).

   A target's rows are dealt round to bands, a block of
   PORT_RASTER_BAND_ROWS rows each. port_raster_band draws one band's part of
   a draw: every triangle in order, on the band's own rows, with a pixel state
   and counts of its own. So each pixel is worked exactly as by one thread
   that draws everything, whichever threads take the bands. Which thread draws
   what, and when, is the queue's matter (graphics_queue.h names its files). */

#define _GNU_SOURCE

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics.h"
#include "graphics_stages.h"

/* ---- a pixel's steps after its colour ---- */

/* a colour part to its byte: less the nudge, to the nearest */
static DWORD port_byte(float value)
{
	value -= PORT_RASTER_NUDGE;
	if (!(value > 0.0f))
		return 0;
	if (value >= 1.0f)
		return 255;
	return (DWORD)lrintf(value * 255.0f);
}

/* the stencil test, then the depth test, of a pixel against the depth
   target's word; a test that fails does its stencil operation on the word
   (D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL); 1 when both pass */
static int port_depth_stencil_test(struct port_pixel_state const *pixel, DWORD *word, DWORD depth)
{
	if (pixel->stencil && !port_pixel_stencil_passes(pixel, *word))
	{
		*word = port_pixel_stencil_word(pixel, pixel->stencil_fail, *word);
		pixel->counts->stencil_tested_out++;
		return 0;
	}
	if (pixel->depth && !port_pixel_depth_passes(pixel, depth, *word))
	{
		if (pixel->stencil)
			*word = port_pixel_stencil_word(pixel, pixel->stencil_depth_fail, *word);
		pixel->counts->depth_tested_out++;
		return 0;
	}
	return 1;
}

/* the check's map of close calls (graphics.h): a bit for a pixel. The
   drawing threads work on rows of their own, so no two write one byte. */
unsigned char *port_close_map;

static void port_close_call(long column, long row, unsigned bit)
{
	if ((unsigned long)column < PORT_CLOSE_SIDE && (unsigned long)row < PORT_CLOSE_SIDE)
		port_close_map[(size_t)row * PORT_CLOSE_SIDE + (size_t)column] |= (unsigned char)bit;
}

/* the parts (port_part's numbers) port_pixel_shade reads for the state's
   pixel program, into USED; their count. With no program it reads none.
   The second colour always; a stage's four coordinates when the stage has
   a texture mode (each mode reads its own stage's; the dot-product modes
   11 and 12 read stages 1 to 3's too); the fog factor with fog on. A part
   left out is never read, so the pixel is the same. */
static int port_pixel_parts_used(struct port_pixel_state const *pixel, int used[PORT_PIXEL_PARTS])
{
	int n = 0, c, stages = 0, s;
	if (!pixel->program)
		return 0;
	for (s = 0; s < PORT_TEXTURE_STAGES; s++)
	{
		if (pixel->texture_modes[s])
			stages |= 1 << s;
		if (pixel->texture_modes[s] == 11 || pixel->texture_modes[s] == 12)
			stages |= 0xe;
	}
	for (c = 0; c < 4; c++)
		used[n++] = c;
	for (s = 0; s < PORT_TEXTURE_STAGES; s++)
		if (stages & (1 << s))
			for (c = 0; c < 4; c++)
				used[n++] = 4 + 4 * s + c;
	if (pixel->fog)
		used[n++] = PORT_PIXEL_FOG_PART;
	return n;
}

/* the same parts as groups of four (0 the second colour, 1 to 4 a stage's
   coordinates: port_pixel_parts_used names whole groups), into GROUPS, and
   the fog factor's (its USED list's last part when fog is on); the groups'
   count (port_vec: at the top) */
static int port_pixel_groups_used(int const used[PORT_PIXEL_PARTS], int used_count, int groups[5], int *fog)
{
	int n = 0, k;
	*fog = 0;
	for (k = 0; k < used_count; k++)
	{
		if (used[k] == PORT_PIXEL_FOG_PART)
			*fog = 1;
		else if (used[k] % 4 == 0)
			groups[n++] = used[k] / 4;
	}
	return n;
}

/* port_byte's bytes, four parts at once and without the library call
   (lrintf is one on the 32-bit host), where both units round to the
   nearest, ties to even (port_pixel_rounds_nearest), as the colour word
   (alpha, red, green, blue from the top byte). Each part goes through the
   same single-precision steps in its own lane (less the nudge, times 255,
   plus 2^23): between 0 and 1 the sum is 2^23 plus the nearest whole
   number as lrintf gives it, below 2^23 + 256, so the sum's low byte is
   that number. A part not above 0 (or not a number) is 0, a part of 1 or
   more 255, as in port_byte (port_ivec: at the top). */
static inline DWORD port_word_nearest(float const value[4])
{
	port_vec v = port_vload(value) - port_vsplat(PORT_RASTER_NUDGE);
	port_vec sum = v * port_vsplat(255.0f) + port_vsplat(8388608.0f);
	port_ivec low = { 0xff, 0xff, 0xff, 0xff }, bytes;
	memcpy(&bytes, &sum, sizeof(bytes));
	bytes = (bytes | (v >= port_vsplat(1.0f))) & low & (v > port_vsplat(0.0f));
	return ((DWORD)bytes[3] << 24) | ((DWORD)bytes[0] << 16) | ((DWORD)bytes[1] << 8) | (DWORD)bytes[2];
}

/* a pixel's steps after its colour (the shaded colour with the pixel
   stage, else the weighed one): the alpha test and the blend, the late
   tests, the depth's and the stencil's writes, then the colour word's
   bytes the mask covers; 1 when the pixel is written. A pixel of a span
   comes here after the span is shaded. */
static inline __attribute__((always_inline)) int port_raster_pixel_out(struct port_pixel_state *pixel,
	struct port_pixel_plan *plan, unsigned band, long column, long row, DWORD *pixels, DWORD mask, DWORD *depth_word,
	DWORD depth, float value[4], int nearest, int checking)
{
	DWORD word;
	if (pixel)
	{
		if (port_close_map && pixel->alpha_test)
		{
			unsigned close = port_pixel_alpha_close(pixel, value);
			if (close)
				port_close_call(column, row, close);
		}
		/* with neither the alpha test nor the blend on, and the plan's check
		   off, the plan's finish keeps the pixel and changes nothing
		   (port_plan_finish_run), so it is not called */
		if (!(plan ? (!pixel->alpha_test && !pixel->blend && !checking) ||
				port_pixel_plan_finish(plan, band, pixel, value, pixels[column]) :
				port_pixel_finish(pixel, value, pixels[column])))
			return 0;
		if (port_close_map && pixel->blend)
			port_close_call(column, row, PORT_CLOSE_BLEND);
		if (depth_word)
		{
			if (pixel->stencil_late && !port_depth_stencil_test(pixel, depth_word, depth))
				return 0;
			if (pixel->depth && pixel->writes_depth)
				*depth_word = (depth << 8) | (*depth_word & 0xffu);
			if (pixel->stencil)
				*depth_word = port_pixel_stencil_word(pixel, pixel->stencil_pass, *depth_word);
		}
	}
	/* the parts are red, green, blue, alpha; the word is alpha, red,
	   green, blue from the top byte */
	if (nearest)
	{
		word = port_word_nearest(value);
		if (checking)
			port_pixel_plan_bytes(plan, band, word == ((port_byte(value[3]) << 24) |
				(port_byte(value[0]) << 16) | (port_byte(value[1]) << 8) | port_byte(value[2])));
	}
	else
		word = (port_byte(value[3]) << 24) | (port_byte(value[0]) << 16) | (port_byte(value[1]) << 8) |
			port_byte(value[2]);
	pixels[column] = (pixels[column] & ~mask) | (word & mask);
	return 1;
}

/* the span's pixels shaded together, then each finished in its turn; the
   pixels written */
static unsigned long port_raster_span_out(struct port_pixel_state *pixel, struct port_pixel_plan *plan, unsigned band,
	unsigned lanes, long const columns[], long row, DWORD *pixels, DWORD mask, DWORD *const depth_words[],
	DWORD const depths[], int nearest, int checking)
{
	float out[PORT_RASTER_SPAN][4];
	unsigned long written = 0;
	unsigned k;
	port_pixel_plan_span_shade(plan, band, lanes, pixel, out);
	for (k = 0; k < lanes; k++)
		written += (unsigned long)port_raster_pixel_out(pixel, plan, band, columns[k], row, pixels, mask, depth_words[k],
			depths[k], out[k], nearest, checking);
	return written;
}

/* the pixels of a triangle's box on a band from which a bound on its
   levels of detail is looked for (port_pixel_plan_near) */
#define PORT_RASTER_NEAR_PIXELS 32
/* the steps from a triangle's box (32 pixels of 256) within which its
   edges' values surely fit 32 bits (port_wideN_rows) */
#define PORT_RASTER_NARROW 8192
/* 1 when any row from TOP to BOTTOM (at or above 0) is one of BAND's: rows
   go round the bands in blocks of PORT_RASTER_BAND_ROWS. Fewer blocks than
   bands are BAND's when BAND comes within their count after the first
   block's band, going round */
static int port_raster_band_rows(long top, long bottom, unsigned band, unsigned bands)
{
	unsigned long first = (unsigned long)top / PORT_RASTER_BAND_ROWS, last = (unsigned long)bottom / PORT_RASTER_BAND_ROWS;
	if (bands < 2 || last - first + 1 >= bands)
		return 1;
	return (band + bands - first % bands) % bands <= last - first;
}

/* the same by a walk over the blocks, for the check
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

/* ---- the stipple pattern ----

   The game fades an object in or out with a pattern of holes, not a blend:
   it turns the stipple on (D3DRS_STIPPLEENABLE) and hands the device a
   pattern of 32 rows of 32 pixels (17 of them made at the start,
   stipple_patterns_build: none of 16 pixels in each four by four up to all of
   them; opacity_mask_for_value picks one by the object's opacity). A pixel whose
   bit is 0 is not drawn: it is out before the depth and stencil tests, so
   it writes nothing and counts for nothing.

   Which bit is whose: a pixel of the target at COLUMN and ROW has the word
   ROW modulo 32 and in it bit 31 - COLUMN modulo 32, whatever triangle or
   draw it is in (port/graphics/README.md says how that is known). The
   words are kept here turned round, so a column's bit is its number.

   A draw's pattern is read when the device draws or queues it, and only
   one with a hole goes further; the thread that draws a band holds it the
   way it holds the fog's colour. The pattern is applied to every triangle
   the stage gets, those made from points and lines too (whether the
   hardware does that is not known). */
static __thread DWORD const *port_raster_holes_held;   /* the rows of the draw this thread draws, or none */

void port_raster_holes_hold(struct port_raster_holes const *holes)
{
	port_raster_holes_held = holes && holes->on ? holes->rows : NULL;
}

void port_raster_holes_of(struct port_raster_holes *holes)
{
	DWORD const *pattern = port_graphics.stipple;
	DWORD all = ~(DWORD)0, k;
	holes->on = 0;
	if (!pattern || !D3D__RenderState[D3DRS_STIPPLEENABLE])
		return;
	for (k = 0; k < 32; k++)
		all &= pattern[k];
	if (all == ~(DWORD)0)
		return;
	holes->on = 1;
	for (k = 0; k < 32; k++)
	{
		DWORD word = pattern[k];
		word = (word >> 1 & 0x55555555u) | (word & 0x55555555u) << 1;
		word = (word >> 2 & 0x33333333u) | (word & 0x33333333u) << 2;
		word = (word >> 4 & 0x0f0f0f0fu) | (word & 0x0f0f0f0fu) << 4;
		holes->rows[k] = __builtin_bswap32(word);
	}
}

/* ---- the band walk's triangles and pixels ----

   1. The triangles' corners once a draw. port_raster_box, which goes over
   the triangles before any band has the draw, works out each one's corner
   steps, area and box of whole pixels, and keeps them in the draw's list. A
   band passes over a triangle without a pixel for it by the list alone, and
   does not read the triangle (348 bytes apart).

   2. The depth and stencil tests in line: each compare function as
   three bits once a band (port_raster_compare_bits), so no pixel calls
   port_depth_stencil_test and, through it, port_compare's switch.

   3. A row's columns trimmed at both ends to those the three edges keep:
   the range port_raster_band narrows a row to holds every column the
   edges keep, and they keep a run of columns (each edge's value falls or
   rises by its step a column, so each keeps the columns before or after
   one place); the columns its ends leave out are tested one by one
   until one is kept, and then every column between the ends is kept, so
   the columns inside need no test.

   HALO2_PORT_RASTER_BAND: unset or 1, these forms; 0, the plain ones
   (each band works the corners out, the tests through the calls, every
   column tested); check, these, with each draw's list compared with
   a band's own steps, area and box and every band's test of a triangle's
   rows with the walk over the blocks, each pixel's tests worked both ways
   (the plain one's word and answer kept), and every column inside a
   trimmed row tested (the counts on the error output: "graphics: raster
   band check: ..." every 2^20 triangles, at a difference and at the
   end). */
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

static int port_corners_mode_value = -1;

static void port_corners_last_report(void);

static int port_corners_mode(void)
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
static void port_band_counted(int kind, unsigned long long n, int different_kind)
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

/* 2: a compare function (port_compare's, graphics_plan.h) as three
   bits: its answer when the value is above, equal to and below the
   reference (bits 0, 1 and 2); any other function always passes, as
   there */
static unsigned port_raster_compare_bits(DWORD function)
{
	switch (function)
	{
	case 0x200: return 0;                       /* never */
	case 0x201: return 4;                       /* less */
	case D3DCMP_EQUAL: return 2;
	case D3DCMP_LESSEQUAL: return 6;
	case D3DCMP_GREATER: return 1;
	case D3DCMP_NOTEQUAL: return 5;
	case D3DCMP_GREATEREQUAL: return 3;
	default: return 7;                          /* always (0x207) */
	}
}

static inline __attribute__((always_inline)) int port_raster_compares(unsigned bits, DWORD value, DWORD reference)
{
	return (int)((bits >> (((unsigned)(value < reference) << 1) | (unsigned)(value == reference))) & 1u);
}

/* port_depth_stencil_test's steps with the functions' bits (BITS: the
   depth function's in bits 0 to 2, the stencil function's in 3 to 5): 0
   when both pass, 1 when the stencil test fails, 2 when the depth test
   does; the word after its stencil operation */
static inline __attribute__((always_inline)) int port_raster_tests_word(struct port_pixel_state const *pixel,
	DWORD *word, DWORD depth, unsigned bits)
{
	if (pixel->stencil && !port_raster_compares(bits >> 3, pixel->stencil_reference & pixel->stencil_mask,
			*word & pixel->stencil_mask))
	{
		*word = port_pixel_stencil_word(pixel, pixel->stencil_fail, *word);
		return 1;
	}
	if (pixel->depth && !port_raster_compares(bits & 7u, depth, *word >> 8))
	{
		if (pixel->stencil)
			*word = port_pixel_stencil_word(pixel, pixel->stencil_depth_fail, *word);
		return 2;
	}
	return 0;
}

/* the check: both ways, the plain one's word and answer kept */
static __attribute__((noinline)) int port_raster_tests_other(struct port_pixel_state const *pixel, DWORD *word,
	DWORD depth, unsigned bits, int mode)
{
	DWORD copy = *word;
	int now, then;
	if (mode == 0)
		return port_depth_stencil_test(pixel, word, depth);
	now = port_raster_tests_word(pixel, &copy, depth, bits);
	then = port_depth_stencil_test(pixel, word, depth);
	port_band_counted(PORT_BAND_PIXEL_TESTS, 1, 0);
	port_band_counted(PORT_BAND_PIXEL_TESTS_DIFFERENT, (now == 0) != then || copy != *word, 1);
	return then;
}

/* port_depth_stencil_test, with its counts, in the band's MODE */
static inline __attribute__((always_inline)) int port_raster_tests(struct port_pixel_state const *pixel, DWORD *word,
	DWORD depth, unsigned bits, int mode)
{
	int failed;
	if (mode != 1)
		return port_raster_tests_other(pixel, word, depth, bits, mode);
	failed = port_raster_tests_word(pixel, word, depth, bits);
	if (failed == 1)
		pixel->counts->stencil_tested_out++;
	else if (failed == 2)
		pixel->counts->depth_tested_out++;
	return !failed;
}

/* 3: 1 when the three edges keep the column whose edge values are
   ROW_EDGE less STEPS times EDGE_STEP (port_raster_band's tests) */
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

/* 4: the pixel stage's parts' planes (the second colour, the four
   stages' coordinates, then the fog factor: port_part's order), four at a
   time: each lane takes the steps of one part, with the same operands in
   the same order as a part alone. The corners' places are numbers
   (port_snap_with leaves out a triangle with a corner that is not), so no
   step has two operands that are not numbers, and each lane's bits are the
   part's whichever operand of a step comes first. */
static void port_raster_part_planes_one(struct port_triangle const *triangle, float dx01, float dy01, float dx20,
	float dy20, float inverse, float dpdx[PORT_PIXEL_PARTS], float dpdy[PORT_PIXEL_PARTS])
{
	int c;
	for (c = 0; c < PORT_PIXEL_PARTS; c++)
	{
		float da01 = *port_part(triangle, 0, c) - *port_part(triangle, 1, c);
		float da20 = *port_part(triangle, 2, c) - *port_part(triangle, 0, c);
		dpdx[c] = (da01 * dy20 - dy01 * da20) * inverse;
		dpdy[c] = (da20 * dx01 - dx20 * da01) * inverse;
	}
}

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

/* one part after another (MODE 0), and the check (2): both forms, compared bit
   for bit, that one's numbers kept */
static __attribute__((noinline)) void port_raster_part_planes_other(int mode, struct port_triangle const *triangle,
	float dx01, float dy01, float dx20, float dy20, float inverse, float dpdx[PORT_PIXEL_PARTS],
	float dpdy[PORT_PIXEL_PARTS])
{
	float x4[PORT_PIXEL_PARTS], y4[PORT_PIXEL_PARTS];
	port_raster_part_planes_one(triangle, dx01, dy01, dx20, dy20, inverse, dpdx, dpdy);
	if (mode != 2)
		return;
	port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, inverse, x4, y4);
	port_band_counted(PORT_BAND_PLANES, 1, 0);
	port_band_counted(PORT_BAND_PLANES_DIFFERENT, memcmp(x4, dpdx, sizeof(x4)) != 0 || memcmp(y4, dpdy, sizeof(y4)) != 0, 1);
}

/* ---- the band walk four or eight columns at a time ----

   port_raster_band's row loop takes a column at a time: its three edge
   values, its depth and test, its shares, its inputs, and then a span of
   four goes to the pixel stage. For a draw whose pixel stage takes a
   span's pixels side by side (graphics_plan.c, "a span's pixels side by
   side from end to end": port_pixel_plan_wide), the rows written in
   graphics_raster_lanes.h do the same steps on eight columns at once where the
   processor has AVX2, else on four, a column a lane:

   - the depths of a group's columns, their clip and their test against
     the words there; a group whose columns are all kept is a span at
     once, the others' columns wait behind each other, over the triangle's
     rows in the band, until they fill one. A triangle draws each pixel
     once, so the order of its pixels changes no byte (a draw that reads
     its own target or depth buffer goes a column at a time:
     port_raster_plan_own). A triangle's last pixels, too few for a span,
     wait for the next triangle's (struct port_raster_carry);
   - the span's shares of the three corners and its inputs, a part a
     vector (only those the draw's program and stages read);
   - after the pixel stage, the alpha test, the blend, the depth's write
     and the colour word's bytes, a part a vector.

   Each lane takes the column's own steps, on the same numbers in the
   same order. An edge's value at a column is a whole number; the loop of
   one column makes it a float from 32 bits where the row's values fit
   (narrow) and from 64 elsewhere, and the rows below from 32 bits and from
   a double, which holds it whole: the same rounding of the same number. A
   small triangle finds a row's columns by its edges' signs in a group's
   lanes (the columns port_raster_edges_keep keeps) rather than by the
   row's first and last. The stencil test and its operations run a word a
   lane too; a draw whose stencil runs after the alpha test, one with the
   check's map of close calls, and every check of the band walk, the plan
   or the combiners, go through the loop of one column.

   HALO2_PORT_PIXEL_WIDE=check: each band is drawn a
   column at a time, its rows of the target and of the depth target kept
   and put back, then drawn by this one, and the bytes, the pixels written
   and the counts compared (the counts on the error output: "graphics:
   raster wide check: ..."); check4, the same four columns at a time. */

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

/* whether the stages ALIKE (a bit each: their texture is one colour,
   port_plan_alike_of) read that colour at each pixel of the triangle: a
   coordinate that is no number would give none. The corners' coordinates
   are numbers no larger than 2^40, and their q is such at every corner and
   never near 0: weighed through 1/w the shares are 0 or more and add up to
   1 (each w above 0), else q is the same at the three corners */
static __attribute__((noinline)) int port_raster_alike_holds(struct port_triangle const *triangle, int perspective,
	unsigned alike)
{
	float const far = 1099511627776.0f;
	int i, holds = 1;
	unsigned stage;
	if (perspective)
		for (i = 0; i < 3; i++)
			holds &= triangle->w[i] > 1e-20f && triangle->w[i] < 1e20f;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (alike & (1u << stage))
			for (i = 0; i < 3; i++)
			{
				float const *at = triangle->texture[i][stage];
				holds &= at[0] >= -far && at[0] <= far && at[1] >= -far && at[1] <= far && at[3] >= 1.0f / far && at[3] <= far &&
					(perspective || at[3] == triangle->texture[0][stage][3]);
			}
	return holds;
}

/* HALO2_PORT_RASTER_HALF, off by default: a host with few processors draws
   a scene of fewer pixels. 1: a draw with a depth test on a target of
   PORT_RASTER_HALF_LEAST rows or more has its even rows worked out alone,
   and each of their pixels goes to the row below too: the colour, the
   depth and the stencil. So the target keeps its size and the game and the
   textures made of it know nothing of it; what is drawn without a depth
   test (the menus, the text, the display over the scene) and the small
   targets keep every row, and so does a draw that does not go several
   columns at a time. Not where the band walk is being checked, whose other
   form draws every row. 2: every second column of those rows too, each
   pixel in two columns of two rows (rows_of's APART). */
#define PORT_RASTER_HALF_LEAST 400

/* the least box (less one) whose stages are asked whether they step a
   texel a pixel */
#define PORT_RASTER_EVEN_COLUMNS 15
#define PORT_RASTER_EVEN_ROWS 3

static int port_raster_half_value = -1;

static int port_raster_half(void)
{
	if (port_raster_half_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_HALF");
		port_raster_half_value = asked && strcmp(asked, "1") == 0 ? 1 : asked && strcmp(asked, "2") == 0 ? 2 : 0;
	}
	return port_raster_half_value;
}

static inline int port_raster_half_of(struct port_target const *target, struct port_pixel_state const *pixel)
{
	if (!(port_raster_half() && pixel && pixel->depth && target->height >= PORT_RASTER_HALF_LEAST &&
			!(target->height & 1) && pixel->depth_height >= target->height))
		return 0;
	return port_raster_half() == 2 && !(target->width & 1) && pixel->depth_width >= target->width ? 2 : 1;
}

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

static __attribute__((noinline)) void port_raster_set_up(struct port_raster_wide const *triangles_numbers);
/* graphics_raster_lanes.h's, in each form */
#define PORT_RASTER_FORM(form) \
	static unsigned long port_wide##form##_rows(struct port_raster_wide const *w); \
	static unsigned long port_wide##form##_carry_out(struct port_raster_wide const *w); \
	static unsigned port_wide##form##_covered(struct port_raster_corners const *c, int half);
#define PORT_RASTER_FORM_OF_EIGHT(form) \
	static void port_wide##form##_even_places(void const *of, long column, long row, void *inputs);
PORT_EACH_FORM(PORT_RASTER_FORM)
PORT_EACH_FORM_OF_EIGHT(PORT_RASTER_FORM_OF_EIGHT)
#undef PORT_RASTER_FORM
#undef PORT_RASTER_FORM_OF_EIGHT

static unsigned long port_raster_carry_out(struct port_raster_wide const *w)
{
	return w->carry->pending ? PORT_FORM(carry_out)(w) : 0;
}

/* for each eight-bit mask of a group's columns, the kept ones in their
   order, then the last lane's number */
static unsigned char port_wide_left[256][8];

__attribute__((constructor)) static void port_wide_left_begin(void)
{
	unsigned mask, lane;
	for (mask = 0; mask < 256; mask++)
	{
		unsigned kept = 0;
		for (lane = 0; lane < 8; lane++)
			if (mask & (1u << lane))
				port_wide_left[mask][kept++] = (unsigned char)lane;
		while (kept < 8)
			port_wide_left[mask][kept++] = 7;
	}
}

/* 1 when a draw whose stage reads its own target reads at each pixel that
   pixel's own texel alone: the texture is the target (the same first byte,
   pitch and 32-bit words in rows, as large, one level), and every triangle
   is flat with a texture coordinate that is the window's place itself (its
   planes, worked out as the band works them out, are exactly 1 and 0 a
   pixel, with q 1). Every step is then a whole number or a half, held
   exactly: the coordinate is the pixel's place and its weights are 0
   (PORT_W(none) in graphics_pixel_lanes.h), whatever the filter. The game copies
   the whole screen onto itself this way through its pixel program once a
   frame */
#define PORT_OWN_TRIANGLES 8
int port_raster_own_texel(struct port_target const *target, struct port_pixel_state const *pixel, unsigned stage,
	struct port_triangle const *triangles, unsigned count)
{
	struct port_sampler const *s = &pixel->samplers[stage];
	int u = 4 + 4 * (int)stage, i;
	unsigned t;
	if (count > PORT_OWN_TRIANGLES || pixel->texture_modes[stage] != 1 || s->bits != target->bits ||
		s->pitch != target->pitch || !s->linear || s->cube || s->mip_levels != 1 || s->width < target->width ||
		s->height < target->height || s->bytes != 4 || s->swizzled || target->swizzled || target->width > 4096 ||
		target->height > 4096)
		return 0;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		float dpdx[PORT_PIXEL_PARTS], dpdy[PORT_PIXEL_PARTS], fx[3], fy[3], dx01, dy01, dx20, dy20, twice;
		if (port_triangle_perspective(triangle))
			return 0;
		for (i = 0; i < 3; i++)
		{
			float x = triangle->x[i], y = triangle->y[i];
			/* whole pixels (so every sum below is exact) */
			if (!(x >= 0.0f && x <= 4096.0f && y >= 0.0f && y <= 4096.0f) || x != (float)(int)x || y != (float)(int)y ||
				triangle->texture[i][stage][0] != x || triangle->texture[i][stage][1] != y ||
				triangle->texture[i][stage][3] != 1.0f)
				return 0;
			fx[i] = x - 0.5f;
			fy[i] = y - 0.5f;
		}
		dx01 = fx[0] - fx[1];
		dy01 = fy[0] - fy[1];
		dx20 = fx[2] - fx[0];
		dy20 = fy[2] - fy[0];
		twice = dx01 * dy20 - dx20 * dy01;
		port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, twice != 0.0f ? 1.0f / twice : 0.0f, dpdx, dpdy);
		if (dpdx[u] != 1.0f || dpdy[u] != 0.0f || dpdx[u + 1] != 0.0f || dpdy[u + 1] != 1.0f || dpdx[u + 3] != 0.0f ||
			dpdy[u + 3] != 0.0f)
			return 0;
	}
	return 1;
}

size_t port_raster_stage_bytes(struct port_sampler const *sampler)
{
	size_t end = sampler->size, i, levels = sampler->mip_levels ? sampler->mip_levels : 1;
	if (levels > PORT_SAMPLER_LEVELS)
		levels = PORT_SAMPLER_LEVELS;
	for (i = 0; i < levels; i++)
	{
		struct port_sampler_level const *l = &sampler->mips[i];
		size_t bytes = l->size > (size_t)l->slice * l->depth ? l->size : (size_t)l->slice * l->depth;
		if (l->offset + bytes > end)
			end = l->offset + bytes;
	}
	if (sampler->cube)
		end += 5 * (size_t)sampler->face_bytes;
	if (sampler->volume && (size_t)sampler->slice * sampler->depth > end)
		end = (size_t)sampler->slice * sampler->depth;
	return end;
}

/* a draw whose stages read bytes of its own target, or of a depth buffer
   it writes: its spans must hold the pixels the loop of one column's do,
   unless each pixel reads its own texel alone. (A draw that only tests its
   depth reads the same bytes in any order: the haze that takes its colour
   from the depth behind each pixel) */
void port_raster_plan_own(struct port_pixel_plan *plan, struct port_target const *target,
	struct port_pixel_state const *pixel, struct port_triangle const *triangles, unsigned count)
{
	unsigned stage;
	if (!plan || !port_pixel_plan_wide(plan))
		return;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		BYTE const *end;
		if (!s->on || !s->bits)
			continue;
		end = s->bits + port_raster_stage_bytes(s);
		if ((s->bits < target->bits + (size_t)target->height * target->pitch && end > target->bits &&
				!port_raster_own_texel(target, pixel, stage, triangles, count)) ||
			(((pixel->depth && pixel->writes_depth) || pixel->stencil) &&
				s->bits < pixel->depth_bits + (size_t)pixel->depth_height * pixel->depth_pitch && end > pixel->depth_bits))
			port_pixel_plan_walk_alone(plan);
	}
}

/* the check's counts: bands drawn both ways, those whose bytes, pixels
   written or counts differ, and the pixels written */
static unsigned long port_wide_checked, port_wide_different;
static unsigned long long port_wide_checked_pixels;

static void port_wide_report(char const *when)
{
	fprintf(stderr, "graphics: raster wide check: %s%lu bands drawn both ways, %lu different, %llu pixels written\n", when,
		port_wide_checked, port_wide_different, port_wide_checked_pixels);
}

static void port_wide_last_report(void)
{
	if (port_wide_checked)
		port_wide_report("at the end, ");
}

/* two of the notes' counts are of triangles, not pixels: those that read a
   texture past level 0, and those with a level of detail at each pixel.
   They need planes no pixel of such a triangle uses, and the ones that
   draw nothing are counted too. So they are made only where somebody may
   read them: with a frame file, whose notes hold them, or with
   HALO2_PORT_RASTER_COUNTS=1 (0: never), and under the check of the reads
   side by side, which compares them. Nothing drawn depends on them. */
static int port_raster_counts_value = -1;

static __attribute__((noinline)) int port_raster_counts_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_COUNTS"), *file = getenv("HALO2_PORT_FRAME_FILE");
	int on = asked && strcmp(asked, "0") == 0 ? 0 : (asked && strcmp(asked, "1") == 0) || (file && *file);
	port_raster_counts_value = on || port_pixel_wide_mode() == 2;
	return port_raster_counts_value;
}

static inline __attribute__((always_inline)) int port_raster_counts(void)
{
	return port_raster_counts_value >= 0 ? port_raster_counts_value : port_raster_counts_read();
}

/* the counts of a triangle without a pixel its edges keep, as the band
   walk makes them (past level 0, a level of detail at each pixel), with
   none of its other work */
static __attribute__((noinline)) void port_raster_count_triangle(struct port_triangle const *triangle,
	struct port_pixel_state *pixel, unsigned spreads)
{
	float dpdx[PORT_PIXEL_PARTS], dpdy[PORT_PIXEL_PARTS], dtdx[4][4], dtdy[4][4], fx[3], fy[3];
	struct port_lod_planes planes;
	int i;
	if (!pixel)
		return;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, inverse, dpdx, dpdy);
	}
	memcpy(dtdx, &dpdx[4], sizeof(dtdx));
	memcpy(dtdy, &dpdy[4], sizeof(dtdy));
	if (port_pixel_triangle(pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy))
		pixel->counts->past_level0++;
	if (port_triangle_planes(triangle, pixel, &planes, spreads))
		pixel->counts->lod_per_pixel++;
}

/* the numbers of a triangle's pixels are made at its first pixel in the
   band past the depth and stencil tests: many of the triangles a band goes
   through have none there, hidden or between the pixels' centres.

   Weighed through 1/w, as nearly every mesh is, a pixel takes the corners'
   own numbers and each flat stage has its level at each pixel, so no plane
   but those of the levels is needed; the others serve only the count of
   triangles past level 0 (port_raster_count_triangle makes it, when the
   counts are asked for). */
static int port_raster_late_value = -1;   /* HALO2_PORT_RASTER_LATE: 0, before its rows (for a comparison) */

static int port_raster_late(void)
{
	if (port_raster_late_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_LATE");
		port_raster_late_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_raster_late_value;
}

/* ---- a triangle of one colour ----

   The menus lay panels of one colour over the screen, and the game fades
   it, with a texture of one colour (port_plan_alike_of), or none, and the
   same colour at the three corners. Where every part the pixels read is
   the same at the corners (its changes across and down worked out as 0, so
   each pixel's sum is the first corner's number to the last bit), every
   stage's texture is one colour, and nothing asks for a level or a place
   at the pixel, the colour of the triangle's first whole group is worked
   out as any other and kept for the rest. A blend whose two factors are of
   the source or of the blend colour alone is then one product and one sum
   a part, a run of whole groups at a time (PORT_W(still_run)): an eighth
   of the time of a pass over the screen. Any other blend goes through the
   steps of every pixel from the colour on.
   HALO2_PORT_RASTER_STILL=0: every group works its own colour out. */
static int port_raster_still_value = -1;

static __attribute__((noinline)) int port_raster_still_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_STILL");
	port_raster_still_value = !(asked && !strcmp(asked, "0"));
	return port_raster_still_value;
}

/* (its test counts what goes each of the two ways) */
#ifndef PORT_TEST_STILL
#define PORT_TEST_STILL(count, pixels) ((void)0)
#endif

static int port_raster_still_of(struct port_raster_wide const *w)
{
	struct port_pixel_state const *pixel = w->pixel;
	int k, c, moves = 0;
	if (w->perspective || w->planes || w->points || w->half || pixel->kill ||
		!(port_raster_still_value < 0 ? port_raster_still_read() : port_raster_still_value))
		return 0;
	for (k = 0; k < w->group_count; k++)
		if (w->groups[k] && !(w->skip >> w->groups[k] & 1))
			return 0;
	/* (a change that is not a number is none) */
	for (c = 0; c < 4; c++)
	{
		moves |= (w->reads & PORT_WIDE_READS_V0) && !(w->color_dx[c] == 0.0f && w->color_dy[c] == 0.0f);
		moves |= (w->reads & PORT_WIDE_READS_V1) && !(w->part_dx[c] == 0.0f && w->part_dy[c] == 0.0f);
	}
	moves |= w->fog_used && !(w->part_dx[PORT_PIXEL_FOG_PART] == 0.0f && w->part_dy[PORT_PIXEL_FOG_PART] == 0.0f);
	return !moves;
}

static __attribute__((noinline)) void port_raster_set_up(struct port_raster_wide const *numbers)
{
	struct port_raster_wide *w = (struct port_raster_wide *)numbers;
	struct port_triangle const *triangle = w->triangle;
	struct port_pixel_state *pixel = w->pixel;
	unsigned band = w->band, bands = w->bands;
	int i, c;
	w->late = 0;
	w->even = 0;
	w->still = 0;
	if (w->perspective)
	{
		for (i = 0; i < 3; i++)
			w->over_w[i] = 1.0f / triangle->w[i];
		w->over_area = 1.0f / (float)(w->area < 0 ? -w->area : w->area);
		pixel->point_set = 0;
		for (i = 0; i < PORT_TEXTURE_STAGES; i++)
			pixel->lods[i] = 0.0f;
	}
	else
	{
		float const dx01 = w->edges[0], dy01 = w->edges[1], dx20 = w->edges[2], dy20 = w->edges[3];
		for (c = 0; c < 4; c++)
		{
			float da01 = triangle->color[0][c] - triangle->color[1][c];
			float da20 = triangle->color[2][c] - triangle->color[0][c];
			w->color_dx[c] = (da01 * dy20 - dy01 * da20) * w->inverse;
			w->color_dy[c] = (da20 * dx01 - dx20 * da01) * w->inverse;
		}
		port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, w->inverse, w->part_dx, w->part_dy);
		port_pixel_triangle(pixel, (float const (*)[4])&w->part_dx[4], (float const (*)[4])&w->part_dy[4]);
	}
	w->planes = NULL;
	if (port_triangle_planes(triangle, pixel, &w->levels, w->spreads))
	{
		/* without the stages of one colour, and the coordinates a cube map's
		   or a dot-product read's level comes from where no such level is
		   asked for */
		w->levels.stages &= ~w->alike;
		if (!w->points)
			w->levels.needs = w->spreads & ~w->alike;
		/* the stages not minified anywhere in the triangle's box on this
		   band's rows take level 0 once (a cube map's too, marked beside
		   NEEDS, whose bits the steps pixel by pixel still read) */
		if ((w->levels.stages | w->levels.needs) && (w->right - w->left + 1) * (w->bottom - w->top + 1) >= PORT_RASTER_NEAR_PIXELS)
		{
			long from = w->top, to = w->bottom;
			if (bands > 1)
			{
				unsigned long first = (unsigned long)from / PORT_RASTER_BAND_ROWS, last = (unsigned long)to / PORT_RASTER_BAND_ROWS;
				unsigned long past = (band + bands - first % bands) % bands, before = (last % bands + bands - band) % bands;
				if (past)
					from = (long)((first + past) * PORT_RASTER_BAND_ROWS);
				if (before)
					to = (long)((last - before) * PORT_RASTER_BAND_ROWS + PORT_RASTER_BAND_ROWS - 1);
			}
			if ((w->right - w->left + 1) * (to - from + 1) >= PORT_RASTER_NEAR_PIXELS)
			{
				DWORD near = port_pixel_plan_near(w->plan, &w->levels, w->left, w->right, from, to), stage;
				for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
					if (near & (1u << stage))
						pixel->lods[stage] = 0.0f;
				w->levels.stages &= ~near;
				/* (and one that takes several reads has one) */
				w->levels.needs |= (near & (((1u << PORT_TEXTURE_STAGES) - 1) << PORT_LOD_NEAR_CUBES)) |
					(near & w->spreads) << PORT_LOD_NEAR_CUBES;
			}
		}
		if (w->levels.stages || (w->levels.needs & ~(w->levels.needs >> PORT_LOD_NEAR_CUBES) & ((1u << PORT_TEXTURE_STAGES) - 1)))
			w->planes = &w->levels;
		/* (for a draw whose stages all go pixel by pixel, which reads them set
		   out for the triangle; the others' spans set them out themselves
		   when one has to) */
		if (w->planes && port_pixel_plan_rows_apart(w->plan))
			port_pixel_plan_lods_triangle(w->plan, band, w->planes);
	}
	w->still = port_raster_still_of(w);
#if PORT_WIDE_EIGHT
	/* stages that step a texel a pixel, or another power of two */
	if (!w->perspective && w->right - w->left >= PORT_RASTER_EVEN_COLUMNS && w->bottom - w->top >= PORT_RASTER_EVEN_ROWS &&
		port_form() != PORT_FORM_FOUR)
		w->even = PORT_FORM_OF_EIGHT(even_begin)(w->plan, band, pixel, w->planes, triangle->texture[0],
			(float const (*)[4])&w->part_dx[4], (float const (*)[4])&w->part_dy[4], w->fx, w->fy, w->left, w->right,
			&w->even_least, &w->even_most, PORT_FORM_OF_EIGHT(even_places), w);
#endif
}

/* ---- the hidden blocks of a triangle ----

   Many of the triangles a band goes to have nothing to show there because
   every pixel of theirs lies behind what is drawn already. Here the depth
   is looked at in blocks of eight columns and eight rows: a block whose
   farthest depth word lies before the nearest point the triangle's plane
   has over it holds no pixel that passes. The box the triangle's rows are
   walked in loses its hidden columns of blocks at the left and at the
   right, then its hidden rows of blocks at the top and at the bottom; when
   nothing is left, the triangle is done.

   The farthest word of a block is read from the depth itself, the first
   time a draw's band asks for it, and kept until that band's walk ends. So
   nothing has to be told of a clear, of a copy into the depth, or of
   another draw. Within the walk only its own triangles write there, and
   the pixels let through by the tests this way serves (less, equal, less
   or equal) never move a word away from the eye: a kept word may lie too
   far, which leaves a block out less often, never too near. A draw whose
   test runs the other way, or whose stencil operation changes a word where
   a test fails, goes the longer way, as does one with the depth on z.

   The bound: 1/w is even over the screen, so its most over a block is at a
   corner; the sum of what the three products can lose by rounding is added
   to it, and two whole steps to the depth word. A block with a word at the
   largest of all is never hidden: a pixel past the largest is held there
   (the sky's), and is equal to it.

   Most hidden triangles are small, so the walk has little to lose on them:
   a draw that finds fewer than one in 16 stops asking after
   PORT_COARSE_TRIES triangles.

   HALO2_PORT_RASTER_COARSE: 0, never; unset, wherever nobody reads the
   counts (HALO2_PORT_RASTER_COUNTS: the pixels left out here are not
   counted as hidden); 1, always; check, always, and every pixel of the box
   left out goes through the test itself (the counts on the error output,
   "graphics: hidden blocks check: ..."). */
#define PORT_COARSE_COLUMNS 128
#define PORT_COARSE_ROWS 96
#define PORT_COARSE_TRIES 64

struct port_raster_coarse
{
	unsigned walk;                                              /* this walk's number */
	struct
	{
		unsigned walk;                                          /* the walk FAR was read in */
		DWORD far;                                              /* the farthest depth word of the block */
	} block[PORT_COARSE_ROWS][PORT_COARSE_COLUMNS];
};
static struct port_raster_coarse __attribute__((aligned(64))) port_raster_coarses[PORT_RASTER_BANDS];

static int port_raster_coarse_value = -1;
static unsigned long port_raster_coarse_counts[3];             /* the check's: triangles, pixels left out, wrong */

static void port_raster_coarse_report(void)
{
	fprintf(stderr, "graphics: hidden blocks check: at the end, %lu triangles made smaller or left out, %lu pixels of theirs "
		"asked for, %lu not hidden\n", port_raster_coarse_counts[0], port_raster_coarse_counts[1], port_raster_coarse_counts[2]);
}

static __attribute__((noinline)) int port_raster_coarse_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_COARSE");
	int mode = !asked || !*asked ? !port_raster_counts() : strcmp(asked, "0") == 0 ? 0 : strcmp(asked, "check") == 0 ? 2 : 1;
	if (mode == 2)
		port_at_end(port_raster_coarse_report, &told);
	port_raster_coarse_value = mode;
	return mode;
}

/* whether a draw's band may go this way (its triangles' own places aside) */
static int port_raster_coarse_serves(struct port_pixel_state const *pixel)
{
	int mode = port_raster_coarse_value >= 0 ? port_raster_coarse_value : port_raster_coarse_read();
	/* (not with the depth offset on: a pixel's word is then not its w,
	   which is what a block's test reads) */
	if (!mode || pixel->depth != 2 || pixel->depth_function < 0x201 || pixel->depth_function > D3DCMP_LESSEQUAL ||
		!(pixel->depth_near_test > 0.0f) || pixel->depth_width > 8 * PORT_COARSE_COLUMNS ||
		pixel->depth_height > 8 * PORT_COARSE_ROWS || pixel->depth_offset)
		return 0;
	return pixel->stencil && (pixel->stencil_fail != D3DSTENCILOP_KEEP || pixel->stencil_depth_fail != D3DSTENCILOP_KEEP) ? 0 : mode;
}

/* the farthest depth word of a block (its part within the depth) */
static __attribute__((noinline)) DWORD port_raster_block_far(struct port_pixel_state const *pixel, long across, long down)
{
	BYTE const *at = pixel->depth_bits + (size_t)down * 8 * pixel->depth_pitch + (size_t)across * 32;
	long rows = (long)pixel->depth_height - down * 8, columns = (long)pixel->depth_width - across * 8, row, column;
	DWORD far = 0;
	rows = rows < 8 ? rows : 8;
	if (columns >= 8)
	{
		/* (the words' sign bits turned: the SSE2 compare is of signed
		   numbers) */
		__m128i turn = _mm_set1_epi32((int)0x80000000u), most = turn, other = turn;
		DWORD __attribute__((aligned(16))) out[4];
		for (row = 0; row < rows; row++, at += pixel->depth_pitch)
		{
			__m128i a = _mm_xor_si128(_mm_loadu_si128((__m128i const *)(void const *)at), turn);
			__m128i b = _mm_xor_si128(_mm_loadu_si128((__m128i const *)(void const *)(at + 16)), turn);
			__m128i over = _mm_cmpgt_epi32(a, most), past = _mm_cmpgt_epi32(b, other);
			most = _mm_or_si128(_mm_and_si128(over, a), _mm_andnot_si128(over, most));
			other = _mm_or_si128(_mm_and_si128(past, b), _mm_andnot_si128(past, other));
		}
		{
			__m128i over = _mm_cmpgt_epi32(most, other);
			most = _mm_or_si128(_mm_and_si128(over, most), _mm_andnot_si128(over, other));
		}
		_mm_store_si128((__m128i *)(void *)out, _mm_xor_si128(most, turn));
		for (column = 0; column < 4; column++)
			far = out[column] > far ? out[column] : far;
		return far >> 8;
	}
	for (row = 0; row < rows; row++, at += pixel->depth_pitch)
		for (column = 0; column < columns; column++)
			far = ((DWORD const *)(void const *)at)[column] > far ? ((DWORD const *)(void const *)at)[column] : far;
	return far >> 8;
}

/* whether no pixel of a block is before what is drawn: MOST, the most 1/w
   of the triangle's plane over it */
static inline __attribute__((always_inline)) int port_raster_block_hidden(struct port_raster_coarse *coarse,
	struct port_pixel_state const *pixel, long across, long down, float most)
{
	if (coarse->block[down][across].walk != coarse->walk)
	{
		coarse->block[down][across].far = port_raster_block_far(pixel, across, down);
		coarse->block[down][across].walk = coarse->walk;
	}
	return coarse->block[down][across].far < 16777215 &&
		most * ((float)(int)coarse->block[down][across].far + 2.0f) < 0.999999f;
}

/* the check: every pixel of the box BEFORE outside the box AFTER, through
   the test itself */
static __attribute__((noinline)) void port_raster_coarse_check(struct port_pixel_state const *pixel, unsigned band,
	unsigned bands, float const plane[5], long const before[4], long const after[4], int left)
{
	unsigned long pixels = 0, wrong = 0;
	long row, column;
	for (row = before[2]; row <= before[3]; row++)
	{
		if (bands > 1 && (unsigned)(row / PORT_RASTER_BAND_ROWS) % bands != band)
			continue;
		for (column = before[0]; column <= before[1]; column++)
		{
			float d = (plane[0] + plane[1] * ((float)column - plane[3])) + plane[2] * ((float)row - plane[4]), w;
			DWORD word = ((DWORD const *)(void const *)(pixel->depth_bits + (size_t)row * pixel->depth_pitch))[column] >> 8;
			if (left && column >= after[0] && column <= after[1] && row >= after[2] && row <= after[3])
				continue;
			pixels++;
			w = d > 0.0f ? 1.0f / d : 0.0f;
			wrong += w >= pixel->depth_near_test && w <= pixel->depth_far &&
				(w < 16777215.0f ? (DWORD)(w + 0.5f) : 16777215) <= word;
		}
	}
	__atomic_add_fetch(&port_raster_coarse_counts[0], 1, __ATOMIC_RELAXED);
	__atomic_add_fetch(&port_raster_coarse_counts[1], pixels, __ATOMIC_RELAXED);
	__atomic_add_fetch(&port_raster_coarse_counts[2], wrong, __ATOMIC_RELAXED);
}

/* the triangle's box on this band's rows without its hidden blocks at the
   sides; 0 when nothing is left. PLANE: 1/w at the first corner, its steps
   across and down, and the corner's place; BOX: left, right, top, bottom */
static __attribute__((noinline)) int port_raster_coarse_box(struct port_raster_coarse *coarse, struct port_pixel_state const *pixel,
	unsigned band, unsigned bands, float const plane[5], long box[4], int mode)
{
	long const before[4] = { box[0], box[1], box[2], box[3] };
	long from = box[2], to = box[3], left = box[0] >> 3, right = box[1] >> 3, rows[2 * PORT_COARSE_ROWS / 2], row, column;
	int count = 0, first = 0, last, k, trimmed = 0;
	float most[PORT_COARSE_ROWS], rounds, ends[2];
	/* the band's block rows in the box, and the most each adds to 1/w */
	ends[0] = plane[1] * ((float)box[0] - plane[3]);
	ends[1] = plane[1] * ((float)box[1] - plane[3]);
	rounds = __builtin_fabsf(plane[0]) + __builtin_fabsf(ends[0]) + __builtin_fabsf(ends[1]);
	ends[0] = plane[2] * ((float)from - plane[4]);
	ends[1] = plane[2] * ((float)to - plane[4]);
	rounds = 1e-6f * (rounds + __builtin_fabsf(ends[0]) + __builtin_fabsf(ends[1])) + plane[0];
	for (row = from >> 3; row <= to >> 3; row++)
	{
		long high = row * 8 > from ? row * 8 : from, low = row * 8 + 7 < to ? row * 8 + 7 : to;
		if (bands > 1 && (unsigned)(row * 8 / PORT_RASTER_BAND_ROWS) % bands != band)
			continue;
		rows[count] = row;
		most[count++] = rounds + plane[2] * ((float)(plane[2] > 0.0f ? low : high) - plane[4]);
	}
	if (!count)
		return 0;
	last = count - 1;
#define PORT_COARSE_COLUMN(at) (plane[1] * ((float)(plane[1] > 0.0f ? ((at) * 8 + 7 < box[1] ? (at) * 8 + 7 : box[1]) : \
	((at) * 8 > box[0] ? (at) * 8 : box[0])) - plane[3]))
	/* from the left, then from the right */
	for (column = left; column <= right; column++)
	{
		float add = PORT_COARSE_COLUMN(column);
		for (k = 0; k < count && port_raster_block_hidden(coarse, pixel, column, rows[k], most[k] + add); k++)
			;
		if (k < count)
			break;
	}
	if (column > right)
	{
		if (mode == 2)
			port_raster_coarse_check(pixel, band, bands, plane, before, box, 0);
		return 0;
	}
	trimmed = column > left;
	left = column;
	for (column = right; column > left; column--)
	{
		float add = PORT_COARSE_COLUMN(column);
		for (k = 0; k < count && port_raster_block_hidden(coarse, pixel, column, rows[k], most[k] + add); k++)
			;
		if (k < count)
			break;
	}
	trimmed |= column < right;
	right = column;
	/* the rows of blocks (one row at least holds a block that is not
	   hidden) */
	for (; first < last; first++)
	{
		for (column = left; column <= right && port_raster_block_hidden(coarse, pixel, column, rows[first],
			most[first] + PORT_COARSE_COLUMN(column)); column++)
			;
		if (column <= right)
			break;
	}
	for (; last > first; last--)
	{
		for (column = left; column <= right && port_raster_block_hidden(coarse, pixel, column, rows[last],
			most[last] + PORT_COARSE_COLUMN(column)); column++)
			;
		if (column <= right)
			break;
	}
#undef PORT_COARSE_COLUMN
	trimmed |= first > 0 || last < count - 1;
	if (!trimmed)
		return 1;
	if (left * 8 > box[0])
		box[0] = left * 8;
	if (right * 8 + 7 < box[1])
		box[1] = right * 8 + 7;
	if (first > 0)
		box[2] = rows[first] * 8;
	if (last < count - 1)
		box[3] = rows[last] * 8 + 7;
	if (mode == 2)
		port_raster_coarse_check(pixel, band, bands, plane, before, box, 1);
	return 2;
}

/* the first of the band's rows from TOP on, and in SKIPPED the rows between
   two of its blocks */
static inline __attribute__((always_inline)) long port_raster_first_row(long top, unsigned band, unsigned bands,
	long *skipped)
{
	unsigned long block = (unsigned long)top / PORT_RASTER_BAND_ROWS;
	unsigned apart;
	*skipped = 0;
	if (bands < 2)
		return top;
	*skipped = (long)(bands - 1) * PORT_RASTER_BAND_ROWS;
	apart = (band + bands - (unsigned)(block % bands)) % bands;
	return apart ? (long)((block + apart) * PORT_RASTER_BAND_ROWS) : top;
}

/* the band's first rows of a box (LEFT its first column), their depth words
   and pixels on their way (another thread may have written them last) */
static inline __attribute__((always_inline)) void port_raster_rows_ahead(struct port_target const *target,
	struct port_pixel_state const *pixel, unsigned band, unsigned bands, long left, long top, long bottom)
{
	unsigned long block = (unsigned long)top / PORT_RASTER_BAND_ROWS;
	unsigned apart = (band + bands - (unsigned)(block % bands)) % bands;
	long from = apart ? (long)((block + apart) * PORT_RASTER_BAND_ROWS) : top;
	long past = (long)((block + apart + 1) * PORT_RASTER_BAND_ROWS);
	for (; from <= bottom && from < past; from++)
	{
		if (pixel->depth || pixel->stencil)
			_mm_prefetch((char const *)pixel->depth_bits + (size_t)from * pixel->depth_pitch + (size_t)left * 4, _MM_HINT_T0);
		_mm_prefetch((char const *)target->bits + (size_t)from * target->pitch + (size_t)left * 4, _MM_HINT_T0);
	}
}

/* ---- a band's triangles, one after another ----

   port_raster_band_walk takes a band through a draw's triangles. For each it
   finds the corners' steps and the box (port_raster_walk_corners), then the
   distances and the depth's plane (port_raster_walk_distances), and hands the
   rows on: to graphics_raster_lanes.h where the draw's pixels go side by side,
   else to the plain way below, a column after another. The plain way is also
   what every check of the shorter ones compares them with. */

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

static void port_raster_walk_begin(struct port_raster_walk *k, struct port_target const *target, DWORD mask,
	struct port_pixel_state *pixel, struct port_pixel_plan *plan, unsigned band, unsigned bands, unsigned wide)
{
	struct port_raster_wide *w = &k->w;
	/* the parts the draw's pixel stage reads (port_pixel_shade), weighed four
	   at a time; the others stay 0 */
	int used[PORT_PIXEL_PARTS], used_count;
	w->target = target;
	w->pixel = pixel;
	w->plan = plan;
	w->mask = mask;
	w->band = band;
	w->bands = bands;
	w->reads = wide;
	w->test_bits = 0x3f;
	w->group_count = w->fog_used = 0;
	w->groups = k->groups;
	w->x = k->x;
	w->y = k->y;
	w->order = k->order;
	w->carry = &k->carry;
	k->carry.pending = k->carry.used_count = 0;
	k->after = k->sent = ~0u;
	k->snap_fast = port_snap_fast();
	k->mode = port_corners_mode();
	k->counts = port_raster_counts();
	k->late = port_raster_late();
	if (pixel)
	{
		w->test_bits = port_raster_compare_bits(pixel->depth_function) |
			(port_raster_compare_bits(pixel->stencil_function) << 3);
		used_count = port_pixel_parts_used(pixel, used);
		w->group_count = port_pixel_groups_used(used, used_count, k->groups, &w->fog_used);
	}
	w->spreads = pixel ? port_pixel_spreads(pixel) : 0;
	/* the stipple pattern's rows, or none (a draw with no pixel stage goes
	   through the pattern too) */
	w->holes = port_raster_holes_held;
	w->half = k->mode != 2 && port_pixel_wide_mode() != 2 ? port_raster_half_of(target, pixel) : 0;
	w->alike = wide && plan ? port_pixel_plan_alike(plan) : 0;
	w->skip = w->alike << 1;
	w->points = wide && plan ? port_pixel_plan_points(plan) : 1;
	k->coarse = wide && plan ? port_raster_coarse_serves(pixel) : 0;
	k->coarse_tries = k->coarse_finds = 0;
	if (k->coarse && !++port_raster_coarses[band].walk)
	{
		memset(&port_raster_coarses[band], 0, sizeof(port_raster_coarses[band]));
		port_raster_coarses[band].walk = 1;
	}
	/* the thread's rounding is the draw's, set before */
	k->nearest = port_pixel_rounds_nearest();
	k->checking = k->span = 0;
	k->pending = 0;
	k->plan = pixel && pixel->kill ? NULL : plan;
	if (plan)
	{
		port_pixel_plan_band(plan, band, pixel);
		k->checking = port_pixel_plan_checking(plan);
		k->span = k->plan && port_pixel_plan_spans(plan);
	}
}

/* the band's triangle at T or after it, by the draw's list alone and without
   reading the triangles it passes over (the count where there is none); the
   one after it is sent for, as its 348 bytes are in memory that another thread
   wrote */
static inline unsigned port_raster_walk_next(struct port_raster_walk *k, unsigned t)
{
	unsigned next, most;
	if (!k->masks)
		return t;
	while (t < k->count && !(k->masks[2 * t] & k->bit))
		t++;
	if (t == k->count)
		return t;
	next = t + 1;
	most = t + 64 < k->count ? t + 64 : k->count;
	while (next < most && !(k->masks[2 * next] & k->bit))
		next++;
	k->after = next < most ? next : ~0u;
	if (next < most)
	{
		char const *from = (char const *)&k->triangles[next];
		size_t at;
		for (at = 0; at < sizeof(struct port_triangle); at += 64)
			_mm_prefetch(from + at, _MM_HINT_T0);
		_mm_prefetch((char const *)&k->list[next], _MM_HINT_T0);
	}
	return t;
}

/* the corners' steps of triangle T, its area and its box, from the draw's list
   or worked out here; 0 when the band has nothing of it to draw */
static inline int port_raster_walk_corners(struct port_raster_walk *k, unsigned t)
{
	struct port_raster_wide *w = &k->w;
	struct port_triangle const *triangle = w->triangle = &k->triangles[t];
	struct port_raster_corners const *listed = k->list ? &k->list[t] : NULL;
	int i, ok = 1;
	w->perspective = port_triangle_perspective(triangle);
	/* with the depth test on w every corner is past the near plane
	   (port_clip_near); a corner at or behind the eye has no place */
	if (w->pixel && w->pixel->depth == 2 &&
		!(triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f))
		return 0;
	if (listed && listed->kind == PORT_CORNERS_NO_STEP)
		return 0;
	for (i = 0; i < 3; i++)
	{
		if (listed)
		{
			k->x[i] = listed->x[i];
			k->y[i] = listed->y[i];
		}
		else
			ok &= port_snap_with(triangle->x[i], &k->x[i], k->snap_fast) &
				port_snap_with(triangle->y[i], &k->y[i], k->snap_fast);
	}
	if (!ok)
		return 0;
	w->area = listed ? listed->area : port_edge(k->x[0], k->y[0], k->x[1], k->y[1], k->x[2], k->y[2]);
	if (w->area == 0)
		return 0;
	/* turned clockwise: the edges' insides are positive */
	k->order[0] = 0;
	k->order[1] = w->area < 0 ? 2 : 1;
	k->order[2] = w->area < 0 ? 1 : 2;
	if (listed)
	{
		if (listed->kind == PORT_CORNERS_COUNTED)
			port_raster_count_triangle(triangle, w->pixel, w->spreads);
		if (listed->kind != PORT_CORNERS_DRAWN)
			return 0;
		w->left = listed->left;
		w->right = listed->right;
		w->top = listed->top;
		w->bottom = listed->bottom;
		return w->band != 0 || port_raster_band_rows(w->top, w->bottom, 0, w->bands);
	}
	return port_raster_box_of(k->x, k->y, k->x0, k->y0, k->x1, k->y1, &w->left, &w->top, &w->right, &w->bottom) &&
		port_raster_band_rows(w->top, w->bottom, w->band, w->bands);
}

/* the corners' distances, which every plane is made with, and the depth's
   plane: the window z, weighed on the screen as the colours, or one over w,
   which is what the screen weighs evenly for w */
static inline void port_raster_walk_distances(struct port_raster_wide *w)
{
	struct port_triangle const *triangle = w->triangle;
	struct port_pixel_state const *pixel = w->pixel;
	float const fx = triangle->x[0] - 0.5f, fy = triangle->y[0] - 0.5f;
	float const fx1 = triangle->x[1] - 0.5f, fy1 = triangle->y[1] - 0.5f;
	float const fx2 = triangle->x[2] - 0.5f, fy2 = triangle->y[2] - 0.5f;
	float const dx01 = fx - fx1, dy01 = fy - fy1, dx20 = fx2 - fx, dy20 = fy2 - fy;
	float const twice = dx01 * dy20 - dx20 * dy01;
	w->fx = fx;
	w->fy = fy;
	w->edges[0] = dx01;
	w->edges[1] = dy01;
	w->edges[2] = dx20;
	w->edges[3] = dy20;
	w->inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
	w->depth0 = w->dddx = w->dddy = 0.0f;
	if (!pixel || !pixel->depth)
		return;
	if (pixel->depth == 1)
	{
		/* the five numbers the backend's shader works from too, with the depth
		   offset (graphics_pixel.c) once for the whole triangle */
		float plane[5];
		port_triangle_z_plane(triangle, pixel, plane);
		w->depth0 = plane[0];
		w->dddx = plane[1];
		w->dddy = plane[2];
	}
	else
	{
		port_vec const at = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f }, d = port_vsplat(1.0f) / at;
		float const da01 = d[0] - d[1], da20 = d[2] - d[0];
		w->depth0 = d[0];
		w->dddx = (da01 * dy20 - dy01 * da20) * w->inverse;
		w->dddy = (da20 * dx01 - dx20 * da01) * w->inverse;
	}
}

/* what a triangle's hidden blocks leave of its box; 0 for nothing. A draw that
   has none among its first triangles stops asking */
static inline int port_raster_walk_hidden(struct port_raster_walk *k)
{
	struct port_raster_wide *w = &k->w;
	float const plane[5] = { w->depth0, w->dddx, w->dddy, w->fx, w->fy };
	long box[4] = { w->left, w->right, w->top, w->bottom };
	int const kept = port_raster_coarse_box(&port_raster_coarses[w->band], w->pixel, w->band, w->bands, plane, box,
		k->coarse);
	k->coarse_finds += kept != 1;
	if (++k->coarse_tries >= PORT_COARSE_TRIES && k->coarse_finds * 16 < k->coarse_tries)
		k->coarse = 0;
	w->left = box[0];
	w->right = box[1];
	w->top = box[2];
	w->bottom = box[3];
	return kept;
}

/* ---- a triangle a column after another ---- */

/* its numbers for each pixel: a part is the first corner's plus its changes
   across and down times the pixel's distance from it (the centre at the whole
   pixel), or, weighed through 1/w, each corner's times the corner's share */
struct port_raster_plain
{
	port_vec color[3], color_dx, color_dy;
	port_vec corner[3][5], group_dx[5], group_dy[5];     /* the groups of four parts that are read */
	float fog_corner[3], fog_dx, fog_dy;
	float over_w[3], over_area;
	long long edge_step[3];                              /* an edge's value falls by this from a column to the next */
	int edge_top_left[3];
	struct port_lod_planes lods;
	int lod_per_pixel, waiting;                          /* its levels at each pixel; and a span's at once */
	/* the pixel it is at */
	union
	{
		port_vec v[5];
		float f[20];
	} parts;
	float value[4], fog;
};

/* the pixel stage's planes and levels of detail; the triangle's counts (read
   past level 0, a level at each pixel) are made by the band of its FIRST row */
static void port_raster_plain_parts(struct port_raster_walk const *k, struct port_raster_plain *p, int first)
{
	struct port_raster_wide const *w = &k->w;
	struct port_triangle const *triangle = w->triangle;
	struct port_pixel_state *pixel = w->pixel;
	float dx[PORT_PIXEL_PARTS], dy[PORT_PIXEL_PARTS], dtdx[4][4], dtdy[4][4];
	int i;
	if (k->mode == 1)
		port_raster_part_planes(triangle, w->edges[0], w->edges[1], w->edges[2], w->edges[3], w->inverse, dx, dy);
	else
		port_raster_part_planes_other(k->mode, triangle, w->edges[0], w->edges[1], w->edges[2], w->edges[3], w->inverse, dx,
			dy);
	memcpy(dtdx, &dx[4], sizeof(dtdx));
	memcpy(dtdy, &dy[4], sizeof(dtdy));
	memset(&p->parts, 0, sizeof(p->parts));
	for (i = 0; i < w->group_count; i++)
	{
		int const part = 4 * w->groups[i];
		p->corner[0][i] = port_vload(port_part(triangle, 0, part));
		p->corner[1][i] = port_vload(port_part(triangle, 1, part));
		p->corner[2][i] = port_vload(port_part(triangle, 2, part));
		p->group_dx[i] = port_vload(&dx[part]);
		p->group_dy[i] = port_vload(&dy[part]);
	}
	if (w->fog_used)
	{
		memcpy(p->fog_corner, triangle->fog, sizeof(p->fog_corner));
		p->fog_dx = dx[PORT_PIXEL_FOG_PART];
		p->fog_dy = dy[PORT_PIXEL_FOG_PART];
	}
	p->lod_per_pixel = port_triangle_planes(triangle, pixel, &p->lods, w->spreads);
	/* weighed through 1/w every flat stage has its level at each pixel and the
	   other stages' is 0, so the triangle's own levels are only counted */
	if (p->lod_per_pixel && w->perspective && !first)
	{
		pixel->point_set = 0;
		for (i = 0; i < PORT_TEXTURE_STAGES; i++)
			pixel->lods[i] = 0.0f;
	}
	else if (port_pixel_triangle(pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy) && first)
		pixel->counts->past_level0++;
	if (p->lod_per_pixel && first)
		pixel->counts->lod_per_pixel++;
	/* the planes set out once for the plan's level of detail at each pixel */
	if (p->lod_per_pixel && w->plan)
		port_pixel_plan_lods_triangle(w->plan, w->band, &p->lods);
	p->waiting = p->lod_per_pixel && k->span;
}

static void port_raster_plain_begin(struct port_raster_walk const *k, struct port_raster_plain *p, int first)
{
	struct port_raster_wide const *w = &k->w;
	struct port_triangle const *triangle = w->triangle;
	float const dx01 = w->edges[0], dy01 = w->edges[1], dx20 = w->edges[2], dy20 = w->edges[3];
	int i;
	p->lod_per_pixel = p->waiting = 0;
	p->fog = 0.0f;
	for (i = 0; i < 3; i++)
	{
		int const a = k->order[i], b = k->order[(i + 1) % 3];
		p->color[i] = port_vload(triangle->color[i]);
		p->over_w[i] = w->perspective ? 1.0f / triangle->w[i] : 1.0f;
		p->edge_step[i] = (long long)(k->y[b] - k->y[a]) * PORT_RASTER_STEP;
		p->edge_top_left[i] = port_top_left(k->x[a], k->y[a], k->x[b], k->y[b]);
	}
	p->over_area = w->perspective ? 1.0f / (float)(w->area < 0 ? -w->area : w->area) : 0.0f;
	for (i = 0; i < 4; i++)
	{
		float const da01 = triangle->color[0][i] - triangle->color[1][i], da20 = triangle->color[2][i] - triangle->color[0][i];
		p->color_dx[i] = (da01 * dy20 - dy01 * da20) * w->inverse;
		p->color_dy[i] = (da20 * dx01 - dx20 * da01) * w->inverse;
	}
	if (w->pixel)
		port_raster_plain_parts(k, p, first);
}

/* a row's columns that the edges may keep, from FROM to TO (counted from the
   box's left), and each edge's value a step before FROM; 0 when it has none.

   An edge's value falls by its step a column, so it is 0 or more up to (a step
   above 0) or from (a step below 0) its value at the left over its step columns
   on; that quotient, in double and widened by a column, holds every column that
   the tests keep, and each column in it still goes through them. In the band
   walk's shorter forms its ends are then trimmed to the first and the last
   column that are kept, and all between them are. NARROW: every value along the
   row fits 32 bits, so a weight converts it as one (the same number rounded the
   same way, without the 64-bit conversion's trip through memory). */
static int port_raster_plain_row(struct port_raster_walk const *k, struct port_raster_plain const *p, long row,
	long long edge[3], long *from, long *to, int *narrow)
{
	struct port_raster_wide const *w = &k->w;
	long first = 0, last = w->right - w->left, trimmed = 0;
	int i;
	for (i = 0; i < 3; i++)
	{
		int const a = k->order[i], b = k->order[(i + 1) % 3];
		edge[i] = port_edge(k->x[a], k->y[a], k->x[b], k->y[b], w->left * PORT_RASTER_STEP, row * PORT_RASTER_STEP) +
			p->edge_step[i];
	}
	for (i = 0; i < 3; i++)
	{
		double q;
		long column;
		if (p->edge_step[i] == 0)
			continue;
		q = (double)(edge[i] - p->edge_step[i]) / (double)p->edge_step[i];
		q = q > 1e9 ? 1e9 : q < -1e9 ? -1e9 : q;
		column = (long)q;
		if (p->edge_step[i] > 0 && column + 1 < last)
			last = column + 1;
		else if (p->edge_step[i] < 0 && column - 1 > first)
			first = column - 1;
	}
	if (first > last)
		return 0;
	*narrow = 1;
	for (i = 0; i < 3; i++)
	{
		long long at_first, at_last;
		edge[i] -= (long long)first * p->edge_step[i];
		at_first = edge[i] - p->edge_step[i];
		at_last = edge[i] - (long long)(last - first + 1) * p->edge_step[i];
		if (at_first < INT_MIN || at_first > INT_MAX || at_last < INT_MIN || at_last > INT_MAX)
			*narrow = 0;
	}
	if (k->mode != 0)
	{
		while (first <= last && !port_raster_edges_keep(edge, p->edge_step, p->edge_top_left, 1))
		{
			for (i = 0; i < 3; i++)
				edge[i] -= p->edge_step[i];
			first++;
			trimmed++;
		}
		while (last >= first && !port_raster_edges_keep(edge, p->edge_step, p->edge_top_left, last - first + 1))
		{
			last--;
			trimmed++;
		}
		if (k->mode == 2)
		{
			port_band_counted(PORT_BAND_ROWS_TRIMMED, 1, 0);
			port_band_counted(PORT_BAND_COLUMNS_TRIMMED, (unsigned long long)trimmed, 0);
		}
	}
	*from = first;
	*to = last;
	return first <= last;
}

/* whether the three edges keep the column whose values are EDGE; a trimmed
   row's are all kept, which the check holds it to */
static inline int port_raster_plain_inside(struct port_raster_walk const *k, struct port_raster_plain const *p,
	long long const edge[3])
{
	int kept;
	if (k->mode == 1)
		return 1;
	kept = (edge[0] > 0 || (edge[0] == 0 && p->edge_top_left[0])) && (edge[1] > 0 || (edge[1] == 0 && p->edge_top_left[1])) &&
		(edge[2] > 0 || (edge[2] == 0 && p->edge_top_left[2]));
	if (k->mode == 2)
	{
		port_band_counted(PORT_BAND_COLUMNS_INSIDE, 1, 0);
		port_band_counted(PORT_BAND_COLUMNS_INSIDE_OUT, !kept, 1);
	}
	return kept;
}

/* the stencil and depth tests of a pixel, before its colour is worked out (one
   they keep out needs none); 0 when it is out. The depth's write and the
   stencil's pass operation come after the alpha test, on the WORD and DEPTH
   given here */
static inline int port_raster_plain_tests(struct port_raster_walk const *k, long column, long row, DWORD **word, DWORD *depth)
{
	struct port_raster_wide const *w = &k->w;
	struct port_pixel_state *pixel = w->pixel;
	*word = NULL;
	*depth = 0;
	if (!pixel || !(pixel->depth || pixel->stencil) || (DWORD)column >= pixel->depth_width || (DWORD)row >= pixel->depth_height)
		return 1;
	if (pixel->depth)
	{
		float d = w->depth0 + w->dddx * ((float)column - w->fx) + w->dddy * ((float)row - w->fy);
		if (pixel->depth == 2)
		{
			d = d > 0.0f ? 1.0f / d : 0.0f;
			if (port_close_map && fabsf(d - pixel->depth_near_test) <= 1.0f)
				port_close_call(column, row, PORT_CLOSE_CLIP);
			if (port_close_map && fabsf(d - pixel->depth_far) <= 1.0f)
				port_close_call(column, row, PORT_CLOSE_FAR);
			if (!(d >= pixel->depth_near_test && d <= pixel->depth_far))
			{
				pixel->counts->depth_clipped++;
				return 0;
			}
			/* the depth offset on w (graphics_pixel.c: what is laid on a
			   surface): the word tested and written is the pixel's w moved by
			   it */
			if (pixel->depth_offset)
				d += pixel->depth_offset_units;
		}
		/* below 16777215.5 the conversion through a signed whole number cuts
		   the same; a depth that is no number is the lowest one, as a group's
		   are (port_whole_of says why) */
		*depth = d <= 0.0f ? 0 : d >= 16777215.0f ? 16777215u : d == d ? (DWORD)(int)(d + 0.5f) : 0x80000000u;
	}
	*word = (DWORD *)(pixel->depth_bits + (size_t)row * pixel->depth_pitch) + column;
	if (port_close_map && pixel->depth && (*depth == (**word >> 8) + 1 || *depth + 1 == (**word >> 8)))
		port_close_call(column, row, PORT_CLOSE_DEPTH);
	return pixel->stencil_late || port_raster_tests(pixel, *word, *depth, w->test_bits, k->mode);
}

/* the colour and the parts the pixel stage reads, at a pixel, four at a time */
static inline void port_raster_plain_weigh(struct port_raster_walk const *k, struct port_raster_plain *p, long column, long row,
	long long const edge[3], int narrow)
{
	struct port_raster_wide const *w = &k->w;
	port_vec value;
	int i;
	if (w->perspective)
	{
		/* each corner's share of the pixel on the screen (the edge opposite it
		   over the area) times its 1/w, over the sum */
		float share[3], sum;
		port_vec s0, s1, s2;
		for (i = 0; i < 3; i++)
		{
			int const corner = k->order[(i + 2) % 3];
			share[corner] = (narrow ? (float)(int)edge[i] : (float)edge[i]) * p->over_area * p->over_w[corner];
		}
		sum = share[0] + share[1] + share[2];
		sum = sum > 0.0f ? 1.0f / sum : 0.0f;
		for (i = 0; i < 3; i++)
			share[i] *= sum;
		s0 = port_vsplat(share[0]);
		s1 = port_vsplat(share[1]);
		s2 = port_vsplat(share[2]);
		value = p->color[0] * s0 + p->color[1] * s1 + p->color[2] * s2;
		for (i = 0; i < w->group_count; i++)
			p->parts.v[w->groups[i]] = p->corner[0][i] * s0 + p->corner[1][i] * s1 + p->corner[2][i] * s2;
		if (w->fog_used)
			p->fog = p->fog_corner[0] * share[0] + p->fog_corner[1] * share[1] + p->fog_corner[2] * share[2];
	}
	else
	{
		float const across = (float)column - w->fx, down = (float)row - w->fy;
		port_vec const va = port_vsplat(across), vd = port_vsplat(down);
		value = p->color[0] + p->color_dx * va + p->color_dy * vd;
		for (i = 0; i < w->group_count; i++)
			p->parts.v[w->groups[i]] = p->corner[0][i] + p->group_dx[i] * va + p->group_dy[i] * vd;
		if (w->fog_used)
			p->fog = p->fog_corner[0] + p->fog_dx * across + p->fog_dy * down;
	}
	memcpy(p->value, &value, sizeof(p->value));
}

/* the span's pixels finished in their turn; how many were written */
static unsigned long port_raster_plain_span_out(struct port_raster_walk *k, struct port_raster_plain const *p, long row,
	DWORD *pixels)
{
	struct port_raster_wide const *w = &k->w;
	unsigned const pending = k->pending;
	k->pending = 0;
	if (p->waiting)
		port_pixel_plan_span_lods(k->plan, w->band, pending, w->pixel, &p->lods, k->span_column, row);
	return port_raster_span_out(w->pixel, k->plan, w->band, pending, k->span_column, row, pixels, w->mask, k->span_depth_word,
		k->span_depth, k->nearest, k->checking);
}

/* a pixel through the pixel stage: at once, or into the span, where its
   textures are read now, at its own level of detail, or, waiting, with the
   span's other pixels'; how many were written */
static inline unsigned long port_raster_plain_pixel(struct port_raster_walk *k, struct port_raster_plain *p, long column,
	long row, DWORD *pixels, DWORD *depth_word, DWORD depth)
{
	struct port_raster_wide const *w = &k->w;
	struct port_pixel_state *pixel = w->pixel;
	float const (*texture)[4] = (float const (*)[4])&p->parts.f[4];
	float shaded[4], *color = shaded;
	if (p->lod_per_pixel && !p->waiting)
	{
		if (k->plan)
			port_pixel_plan_lods_at(k->plan, w->band, pixel, &p->lods, (float)column, (float)row, pixel->lods);
		else
			port_pixel_lods_at(pixel, &p->lods, (float)column, (float)row, pixel->lods);
	}
	if (k->span)
	{
		if (p->waiting)
			port_pixel_plan_span_wait(k->plan, w->band, k->pending, p->value, p->parts.f, texture, p->fog);
		else
			port_pixel_plan_span_pixel(k->plan, w->band, k->pending, pixel, p->value, p->parts.f, texture, p->fog);
		k->span_column[k->pending] = column;
		k->span_depth_word[k->pending] = depth_word;
		k->span_depth[k->pending] = depth;
		return ++k->pending == PORT_RASTER_SPAN ? port_raster_plain_span_out(k, p, row, pixels) : 0;
	}
	if (!pixel)
		color = p->value;
	else if (k->plan)
		port_pixel_plan_shade(k->plan, w->band, pixel, p->value, p->parts.f, texture, p->fog, shaded);
	else if (!port_pixel_shade(pixel, p->value, p->parts.f, texture, p->fog, shaded))
		return 0;
	return (unsigned long)port_raster_pixel_out(pixel, k->plan, w->band, column, row, pixels, w->mask, depth_word, depth, color,
		k->nearest, k->checking);
}

/* a triangle's rows in the band, a column after another; the pixels written */
static __attribute__((noinline)) unsigned long port_raster_triangle_plain(struct port_raster_walk *k, int first)
{
	struct port_raster_wide const *w = &k->w;
	struct port_raster_plain p;
	unsigned long written = 0;
	long row;
	port_raster_plain_begin(k, &p, first);
	for (row = w->top; row <= w->bottom; row++)
	{
		DWORD *pixels = (DWORD *)(w->target->bits + (size_t)row * w->target->pitch);
		unsigned long const block = (unsigned long)row / PORT_RASTER_BAND_ROWS;
		long long edge[3];
		long from, to, column;
		int narrow, i;
		/* from a row of another band on to this one's next */
		if (w->bands > 1 && block % w->bands != w->band)
		{
			row = (long)((block + (w->band + w->bands - block % w->bands) % w->bands) * PORT_RASTER_BAND_ROWS) - 1;
			continue;
		}
		if (!port_raster_plain_row(k, &p, row, edge, &from, &to, &narrow))
			continue;
		for (column = w->left + from; column <= w->left + to; column++)
		{
			DWORD *depth_word, depth;
			for (i = 0; i < 3; i++)
				edge[i] -= p.edge_step[i];
			if (!port_raster_plain_inside(k, &p, edge))
				continue;
			/* a hole of the stipple pattern */
			if (w->holes && !(w->holes[row & 31] >> (column & 31) & 1))
				continue;
			if (!port_raster_plain_tests(k, column, row, &depth_word, &depth))
				continue;
			port_raster_plain_weigh(k, &p, column, row, edge, narrow);
			written += port_raster_plain_pixel(k, &p, column, row, pixels, depth_word, depth);
		}
		if (k->pending)
			written += port_raster_plain_span_out(k, &p, row, pixels);
	}
	return written;
}

static unsigned long port_raster_band_walk(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	struct port_pixel_plan *plan, unsigned band, unsigned bands, struct port_raster_corners const *list, unsigned wide)
{
	struct port_raster_walk walk;
	struct port_raster_wide *w = &walk.w;
	unsigned long written = 0;
	unsigned t;
	port_raster_walk_begin(&walk, target, mask, pixel, plan, band, bands, wide);
	walk.triangles = triangles;
	walk.count = count;
	walk.list = list;
	walk.masks = list && bands > 1 ? (unsigned const *)(void const *)port_raster_list_masks(list, count) + (band >> 5) : NULL;
	walk.bit = 1u << (band & 31);
	walk.x0 = x0;
	walk.y0 = y0;
	walk.x1 = x1;
	walk.y1 = y1;
	for (t = port_raster_walk_next(&walk, 0); t < count; t = port_raster_walk_next(&walk, t + 1))
	{
		int first;
		if (!port_raster_walk_corners(&walk, t))
			continue;
		/* a triangle's counts are made by the band of its first row, so each
		   one with pixels is counted once */
		first = band == (bands < 2 ? 0u : (unsigned)(((unsigned long)w->top / PORT_RASTER_BAND_ROWS) % bands));
		/* the first of the band's rows of the box, their depth words and
		   pixels on their way while the planes are worked out */
		if (wide && bands > 1 && walk.sent != t)
			port_raster_rows_ahead(target, pixel, band, bands, w->left, w->top, w->bottom);
		port_raster_walk_distances(w);
		/* several columns at a time, where the triangle's pixels all have
		   their depth words; else a column after another */
		if (!wide || ((pixel->depth || pixel->stencil) &&
				(w->right >= (long)pixel->depth_width || w->bottom >= (long)pixel->depth_height)) ||
			(w->alike && !port_raster_alike_holds(w->triangle, w->perspective, w->alike)))
		{
			if (walk.carry.pending)
				written += port_raster_carry_out(w);
			written += port_raster_triangle_plain(&walk, first);
			continue;
		}
		if (walk.counts && first)
			port_raster_count_triangle(w->triangle, pixel, w->spreads);
		if (walk.coarse && !port_raster_walk_hidden(&walk))
			continue;
		w->late = 1;
		if (!walk.late)
			port_raster_set_up(w);
		/* the next triangle's rows too, while this one is drawn (its place in
		   the list is here by now) */
		if (walk.after != ~0u && list[walk.after].kind == PORT_CORNERS_DRAWN)
		{
			struct port_raster_corners const *next = &list[walk.after];
			port_raster_rows_ahead(target, pixel, band, bands, next->left, next->top, next->bottom);
			walk.sent = walk.after;
		}
		written += PORT_FORM(rows)(w);
	}
	if (walk.carry.pending)
		written += port_raster_carry_out(w);
	return written;
}

/* the counts a band's walk makes */
#define PORT_WIDE_COUNTS 15
#define PORT_WIDE_COUNT_WEIGHED 10
static void port_wide_counts(struct port_pixel_counts *counts, unsigned long *get, unsigned long const *put)
{
	unsigned long *each[PORT_WIDE_COUNTS] = { &counts->shaded, &counts->blended, &counts->alpha_tested_out,
		&counts->depth_tested_out, &counts->depth_clipped, &counts->stencil_tested_out, &counts->cube_lookups,
		&counts->dot_lookups, &counts->past_level0, &counts->lod_per_pixel, &counts->mip_weighed,
		&counts->lookups_minified, &counts->lookups_past_level0, &counts->volume_lookups, &counts->shadow_lookups };
	unsigned k;
	for (k = 0; k < PORT_WIDE_COUNTS; k++)
		if (put)
			*each[k] = put[k];
		else
			get[k] = *each[k];
}

/* the draw's triangles on the rows of one band, its spans side by side
   when its plan takes them so; under HALO2_PORT_PIXEL_WIDE=check both
   ways, on the same bytes, compared */
unsigned long port_raster_band(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	struct port_pixel_plan *plan, unsigned band, unsigned bands, struct port_raster_corners const *list)
{
	unsigned reads = plan && pixel && !port_close_map && !pixel->stencil_late && port_corners_mode() == 1 ?
		port_pixel_plan_wide(plan) : 0;
	unsigned long before[PORT_WIDE_COUNTS], then[PORT_WIDE_COUNTS], now[PORT_WIDE_COUNTS], written, again;
	size_t color_bytes, depth_bytes = 0, rows = 0, r;
	BYTE *kept;
	DWORD row, depth_rows = 0;
	int differs = 0;
	if (!reads || port_pixel_wide_mode() != 2 || x0 >= x1 || y0 >= y1)
		return port_raster_band_walk(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, band, bands, list, reads);
	/* the band's rows of the target and of the depth target, as they are
	   and as the walk of a pixel at a time leaves them */
	color_bytes = (size_t)(x1 - x0) * 4;
	if (pixel->depth || pixel->stencil)
	{
		depth_bytes = (size_t)pixel->depth_width * 4;
		depth_rows = pixel->depth_height;
	}
	for (row = y0; row < y1; row++)
		rows += bands < 2 || (row / PORT_RASTER_BAND_ROWS) % bands == band;
	kept = malloc(2 * rows * (color_bytes + depth_bytes) + 1);
	if (!kept)
		return port_raster_band_walk(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, band, bands, list, 0);
#define PORT_WIDE_ROWS(what) \
	for (row = y0, r = 0; row < y1; row++) \
		if (bands < 2 || (row / PORT_RASTER_BAND_ROWS) % bands == band) \
		{ \
			BYTE *color = target->bits + (size_t)row * target->pitch + (size_t)x0 * 4; \
			BYTE *depth = row < depth_rows ? pixel->depth_bits + (size_t)row * pixel->depth_pitch : NULL; \
			BYTE *own = kept + r * (color_bytes + depth_bytes), *plain = own + rows * (color_bytes + depth_bytes); \
			r++; \
			(void)plain; \
			what \
		}
	PORT_WIDE_ROWS(memcpy(own, color, color_bytes); if (depth) memcpy(own + color_bytes, depth, depth_bytes);)
	port_wide_counts(pixel->counts, before, NULL);
	written = port_raster_band_walk(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, band, bands, list, 0);
	port_wide_counts(pixel->counts, then, NULL);
	PORT_WIDE_ROWS(memcpy(plain, color, color_bytes); if (depth) memcpy(plain + color_bytes, depth, depth_bytes);
		memcpy(color, own, color_bytes); if (depth) memcpy(depth, own + color_bytes, depth_bytes);)
	port_wide_counts(pixel->counts, NULL, before);
	again = port_raster_band_walk(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, band, bands, list, reads);
	PORT_WIDE_ROWS(if (memcmp(plain, color, color_bytes) != 0) differs |= 1;
		if (depth && memcmp(plain + color_bytes, depth, depth_bytes) != 0) differs |= 2;)
	if (again != written)
		differs |= 4;
	port_wide_counts(pixel->counts, now, NULL);
	/* (a stage of one colour weighs no two levels) */
	if (port_pixel_plan_alike(plan))
		then[PORT_WIDE_COUNT_WEIGHED] = now[PORT_WIDE_COUNT_WEIGHED];
	if (memcmp(then, now, sizeof(then)) != 0)
		differs |= 8;
	/* the plain walk's bytes and counts stay */
	PORT_WIDE_ROWS(memcpy(color, plain, color_bytes); if (depth) memcpy(depth, plain + color_bytes, depth_bytes);)
	port_wide_counts(pixel->counts, NULL, then);
#undef PORT_WIDE_ROWS
	free(kept);
	__atomic_add_fetch(&port_wide_checked_pixels, written, __ATOMIC_RELAXED);
	if (differs && __atomic_add_fetch(&port_wide_different, 1, __ATOMIC_RELAXED) <= 20)
		fprintf(stderr, "graphics: raster wide check: band %u of %u, %u triangles, differs in%s%s%s%s (modes %lu %lu %lu %lu, "
			"kinds %d %d %d %d, depth %d, blend %d %lx %lx, alpha test %d, reads %x, written %lu %lu)\n", band, bands, count,
			differs & 1 ? " colour" : "", differs & 2 ? " depth" : "", differs & 4 ? " pixels" : "",
			differs & 8 ? " counts" : "", (unsigned long)pixel->texture_modes[0], (unsigned long)pixel->texture_modes[1],
			(unsigned long)pixel->texture_modes[2], (unsigned long)pixel->texture_modes[3], pixel->samplers[0].kind,
			pixel->samplers[1].kind, pixel->samplers[2].kind,
			pixel->samplers[3].kind, pixel->depth, pixel->blend, (unsigned long)pixel->source_factor,
			(unsigned long)pixel->destination_factor,
			pixel->alpha_test, reads, written, again);
	{
		unsigned long checked = __atomic_add_fetch(&port_wide_checked, 1, __ATOMIC_RELAXED);
		if (checked == 1)
			atexit(port_wide_last_report);
		if ((checked & 0xffffu) == 0)
			port_wide_report("");
	}
	return written;
}

/* ---- the bands a draw has pixels in ---- */

/* port_raster_half_of for a draw whose triangles go several columns at a
   time (port_raster_band's test), 0 for one that draws every pixel */
static int port_raster_list_half(struct port_target const *target, struct port_pixel_state const *pixel,
	struct port_pixel_plan const *plan)
{
	return port_raster_half() && plan && pixel && !port_close_map && !pixel->stencil_late && port_corners_mode() == 1 &&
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
	unsigned (*const covers)(struct port_raster_corners const *, int) = PORT_FORM(covered);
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

/* the band walk's rows in each form */
#define PORT_WIDE_LANES 4
#include "graphics_raster_lanes.h"
#undef PORT_WIDE_LANES
#define PORT_WIDE_LANES 8
#if PORT_WIDE_AVX2
PORT_BUILT_FOR("avx2,popcnt")
#include "graphics_raster_lanes.h"
PORT_BUILT_END
#endif
#if PORT_WIDE_EIGHT
#define PORT_WIDE_HALVES
PORT_BUILT_FOR("sse4.1")
#include "graphics_raster_lanes.h"
PORT_BUILT_END
#undef PORT_WIDE_HALVES
#endif
#undef PORT_WIDE_LANES
