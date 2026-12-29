/* port/graphics/graphics_raster_plain.c draws a triangle's pixels in one
   band (a drawing thread's share of the rows), one column at a time,
   following the rules in graphics_raster.c.
   Start at port_raster_triangle_plain. It prepares the triangle, finds
   each row's columns, tests each pixel, computes its inputs and sends
   it to the pixel stage or writes its color directly.

   Pixels come here when they cannot go side by side (graphics_raster_lanes.h).
   port_raster_band sends a whole draw this way when it has no pixel stage or
   no plan, when the plan is not wide (port_pixel_plan_wide), when its stencil
   test waits for the alpha test or texture alpha kill, while port_close_map is kept, and when
   HALO2_PORT_RASTER_BAND selects mode 0 or check. A single triangle comes here if the
   depth or stencil test is on and its box extends past the depth buffer.
   It also comes here if a texture of one color may not give that color
   (port_raster_alike_holds).
   HALO2_PORT_PIXEL_WIDE=check draws a band this way too and compares the
   wide walk with it.

   HALO2_PORT_RASTER_BAND selects the mode in this file. Set it to 0 for the
   plain calculations, 1 for the faster ones or check for both, compared.
   The check uses mode 2 and keeps the plain results. */

#include <limits.h>
#include <math.h>
#include <string.h>

#include "graphics_raster_internal.h"

/* ---- a pixel's steps after its colour ---- */

/* Convert a color part from 0 to 1 to the nearest byte. PORT_RASTER_NUDGE
   (graphics_raster.h) is subtracted first, so a value halfway between two
   bytes goes to the lower one. After that, a value at or below 0 or a NaN
   gives 0, and a value at or above 1 gives 255. */
static DWORD port_byte(float value)
{
	value -= PORT_RASTER_NUDGE;
	if (!(value > 0.0f))
		return 0;
	if (value >= 1.0f)
		return 255;
	return (DWORD)lrintf(value * 255.0f);
}

/* Pack red, green, blue and alpha into a word with alpha in the high byte. */
static inline __attribute__((always_inline)) DWORD port_word(float const value[4])
{
	return (port_byte(value[3]) << 24) | (port_byte(value[0]) << 16) | (port_byte(value[1]) << 8) |
		port_byte(value[2]);
}

/* Return 1 if the pixel passes the stencil test and then the depth test.
   With stencil enabled, a failure applies D3DRS_STENCILFAIL or
   D3DRS_STENCILZFAIL to the target word. */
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

/* The map of close calls for the check of the Vulkan backend (HALO2_PORT_GRAPHICS_CHECK): a byte
   of PORT_CLOSE_ bits for each pixel, NULL without the check (graphics_raster.h). The
   drawing threads work on rows of their own, so no two write one byte. */
unsigned char *port_close_map;

static void port_close_call(long column, long row, unsigned bit)
{
	if ((unsigned long)column < PORT_CLOSE_SIDE && (unsigned long)row < PORT_CLOSE_SIDE)
		port_close_map[(size_t)row * PORT_CLOSE_SIDE + (size_t)column] |= (unsigned char)bit;
}

/* Pack four color parts at once into the same word as port_word,
   with alpha, red, green and blue from the high byte down.
   Use this only when port_pixel_rounds_nearest confirms that both
   units round to the nearest whole number with ties to even.
   This avoids calling lrintf, a library call on the 32-bit host.

   Each lane subtracts the nudge, multiplies by 255 and adds 2^23
   in single precision. For a value between 0 and 1 after the nudge,
   the sum is 2^23 plus the whole number that lrintf gives. The sum
   is below 2^23 + 256, so its low byte holds that number.
   As in port_byte, a value at or below 0 or a NaN gives 0.
   A value at or above 1 gives 255. See graphics_stages.h for port_ivec. */
static inline DWORD port_word_nearest(float const value[4])
{
	port_vec v = port_vload(value) - port_vsplat(PORT_RASTER_NUDGE);
	port_vec sum = v * port_vsplat(255.0f) + port_vsplat(8388608.0f);
	port_ivec low = { 0xff, 0xff, 0xff, 0xff }, bytes;
	memcpy(&bytes, &sum, sizeof(bytes));
	bytes = (bytes | (v >= port_vsplat(1.0f))) & low & (v > port_vsplat(0.0f));
	return ((DWORD)bytes[3] << 24) | ((DWORD)bytes[0] << 16) | ((DWORD)bytes[1] << 8) | (DWORD)bytes[2];
}

/* Finish a pixel whose color is known. Return 1 if it is written. VALUE is
   the shaded color, or the weighed one with no pixel stage. The steps are
   the alpha test and the blend, the stencil and depth tests if they wait
   for the alpha test (stencil_late), the depth and stencil writes, then the
   bytes of the color word that MASK covers. NEAREST packs the color with
   port_word_nearest. CHECKING is set under the plan's check, which then
   also compares the two ways to pack. A pixel of a span comes here after
   the span is shaded. */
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
		if (plan)
		{
			if ((pixel->alpha_test || pixel->blend || checking) &&
				!port_pixel_plan_finish(plan, band, pixel, value, pixels[column]))
				return 0;
		}
		else if (!port_pixel_finish(pixel, value, pixels[column]))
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
	if (nearest)
	{
		word = port_word_nearest(value);
		if (checking)
			port_pixel_plan_bytes(band, word == port_word(value));
	}
	else
		word = port_word(value);
	pixels[column] = (pixels[column] & ~mask) | (word & mask);
	return 1;
}

/* Shade a span of pixels together, finish each in turn and return the number written. */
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

/* ---- a pixel's depth and stencil tests ----

   port_raster_tests runs a pixel's stencil test, then its depth test. In mode 1
   (HALO2_PORT_RASTER_BAND, graphics_raster_list.c) the tests are inline. Each compare
   function becomes three bits once a band (port_raster_compare_bits), so the early
   tests skip port_depth_stencil_test and, through it, port_compare's switch.

   Bit 0 is the answer for a value above the reference, bit 1 for an equal value and
   bit 2 for a value below it. The stencil test passes the stencil reference as the
   value and the stored stencil as the reference. */

static inline __attribute__((always_inline)) int port_raster_compares(unsigned bits, DWORD value, DWORD reference)
{
	return (int)((bits >> (((unsigned)(value < reference) << 1) | (unsigned)(value == reference))) & 1u);
}

/* Run the stencil test, then the depth test, inline. Return 0 when both
   pass, 1 when the stencil test fails and 2 when the depth test fails.
   A failed test does its stencil operation on WORD. The steps are those of
   port_depth_stencil_test, but the caller counts the failures. BITS holds
   the depth function's bits in 0 to 2 and the stencil function's in 3 to 5. */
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

/* Run the plain stencil and depth tests and return 1 if both pass.
   Mode 0 runs only these tests. Check mode also runs the inline tests
   on a copy and compares both the result and the updated word.
   The caller keeps the plain tests' word and result. */
static __attribute__((noinline)) int port_raster_tests_other(struct port_pixel_state const *pixel, DWORD *word,
	DWORD depth, unsigned bits, int mode)
{
	DWORD copy = *word;
	int fast_failure, plain_passed;
	if (mode == 0)
		return port_depth_stencil_test(pixel, word, depth);
	fast_failure = port_raster_tests_word(pixel, &copy, depth, bits);
	plain_passed = port_depth_stencil_test(pixel, word, depth);
	port_band_counted(PORT_BAND_PIXEL_TESTS, 1, 0);
	port_band_counted(PORT_BAND_PIXEL_TESTS_DIFFERENT, (fast_failure == 0) != plain_passed || copy != *word, 1);
	return plain_passed;
}

/* Run the stencil and depth tests in the band's MODE and count failures.
   Return 1 if both tests pass. The inline test returns a failure code,
   so its zero result means success. */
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

/* ---- the planes of a pixel's inputs ---- */

/* Computes the horizontal and vertical slopes of the pixel stage's inputs, one part at a time,
   using the same steps as port_raster_part_planes. */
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

/* Compute the slopes one part at a time and keep them in DPDX and DPDY.
   Mode 0 stops there. Check mode (2) also computes four parts at a time
   and compares both sets of slopes bit for bit. */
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

/* ---- a triangle a column after another ---- */

/* A triangle's numbers for the plain walk, and the pixel the walk is at. A
   part is one float of the pixel stage's inputs (port_part). At a pixel it is
   the first corner's value plus its changes across and down times the pixel's
   distance from that corner (the center at the whole pixel). Weighed through
   1/w, it is the sum of each corner's value times that corner's share.

   Parts go in groups of four: group 0 is the second color, groups 1 to 4 are
   the coordinates of stages 0 to 3. CORNER, GROUP_DX and GROUP_DY hold only
   the groups that are read, in the order of the walk's list (w.groups).
   PARTS is indexed by the group's own number. */
struct port_raster_plain
{
	port_vec color[3], color_dx, color_dy;
	port_vec corner[3][5], group_dx[5], group_dy[5];     /* the groups of four parts that are read */
	float fog_corner[3], fog_dx, fog_dy;
	float over_w[3], over_area;
	long long edge_step[3];                              /* an edge's value falls by this from a column to the next */
	int edge_top_left[3];
	struct port_lod_planes lods;
	int lod_per_pixel, waiting;                          /* levels of detail are worked out at each pixel; they wait until the span works them out together */
	/* the pixel the walk is at: its parts, its weighed color and its fog factor */
	union
	{
		port_vec v[5];
		float f[20];
	} parts;
	float value[4], fog;
};

/* Prepare the input planes and texture levels for this triangle.
   Only the band containing the box's first row counts triangles with a
   calculated triangle level above 0.25 or a level chosen at each pixel. */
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
	/* With 1/w interpolation, active stages get their levels at each pixel.
	   The triangle's own levels are only counted. */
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

/* Prepare the edge steps and colour planes before the first row. The wide
   walk can defer its planes until a pixel passes the early tests. */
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

/* Find the range of columns the edges may keep in this row. Return 0
   for an empty range. Otherwise FROM and TO are inclusive offsets from
   the left of the box. EDGE holds each edge's value one column before FROM.

   Each column subtracts the edge's step from its value. Divide the value
   at the left of the box by the step to find where the edge crosses zero.
   A positive step limits the right end of the range. A negative step
   limits the left end. Compute the crossing in double precision and allow
   one extra column on that side to keep every column that can pass.

   Mode 0 tests each candidate column. The other modes trim both ends
   to the first and last columns that pass. All columns between them pass.
   NARROW means every edge value in the candidate range fits in 32 bits.
   Converting from 32 bits gives the same rounded weight and avoids the
   trip through memory that a 64-bit conversion takes. */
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
		/* Keep the crossing and its extra column within a 32-bit long,
		   even when the edge meets this row far outside the target. */
		double const crossing_limit = 1e9;
		double q;
		long column;
		if (p->edge_step[i] == 0)
			continue;
		q = (double)(edge[i] - p->edge_step[i]) / (double)p->edge_step[i];
		q = q > crossing_limit ? crossing_limit : q < -crossing_limit ? -crossing_limit : q;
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

/* Return 1 if all three edges keep this pixel. In a trimmed row every
   remaining pixel should pass, so only check mode repeats the test. */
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

/* Return 1 if the pixel still needs shading after the early stencil and depth tests.
   Save the depth and its target word for the writes after the alpha test. */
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
		if (pixel->depth == D3DZB_USEW)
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
		/* Round the depth to a whole number of 24 bits: add a half and
		   truncate. Below 16777215.5, conversion through a signed integer
		   truncates as an unsigned one does. For NaN, use the lowest signed integer's bits,
		   as the lane code does (port_whole_of explains why). The depth
		   test reads those bits as unsigned 0x80000000, above every
		   24-bit depth in the buffer. */
		*depth = d <= 0.0f ? 0 : d >= (float)PORT_DEPTH_MAX ? PORT_DEPTH_MAX :
			d == d ? (DWORD)(int)(d + 0.5f) : 0x80000000u;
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

/* Empty the pending span and return the number of pixels written.
   If the levels of detail are still pending, compute them before shading
   the span. Finish each shaded pixel in turn. */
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

/* Draw one pixel immediately or add it to the current span.
   Return the number of pixels written during this call. A queued pixel
   returns 0 unless it fills the span. Then the count covers the span.
   When WAITING is set, the span computes each pixel's level of detail
   and reads its textures together with the other pixels' textures.
   Otherwise the pixel's texture reads take place as it joins the span. */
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
			port_pixel_plan_span_wait(w->band, k->pending, p->value, p->parts.f, texture, p->fog);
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
unsigned long port_raster_triangle_plain(struct port_raster_walk *k, int first)
{
	struct port_raster_wide const *w = &k->w;
	struct port_raster_plain p;
	unsigned long written = 0;
	/* The band walk has already advanced top to this band's first row. */
	long const skipped = w->bands > 1 ? (long)(w->bands - 1) * PORT_RASTER_BAND_ROWS : 0;
	long row;
	port_raster_plain_begin(k, &p, first);
	for (row = w->top; row <= w->bottom; row += (row + 1) % PORT_RASTER_BAND_ROWS ? 1 : 1 + skipped)
	{
		DWORD *pixels = (DWORD *)(w->target->bits + (size_t)row * w->target->pitch);
		long long edge[3];
		long from, to, column;
		int narrow, i;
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

