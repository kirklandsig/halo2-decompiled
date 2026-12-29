/* port/graphics/graphics_planes.c prepares triangles for the software and Vulkan drawing paths.
   Both paths use the same arithmetic so their results agree bit for bit.

   Start with port_raster_snap_corners for rounding corners to subpixel steps.
   port_triangle_texture_planes computes texture coordinate changes.
   port_triangle_depth_plane and port_triangle_z_plane compute depth from 1/w and window z.
   For per-pixel levels of detail, start with port_triangle_planes.
   port_lod_planes_one shows the calculation one coordinate at a time. */

#define _GNU_SOURCE

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_stages.h"

/* ---- the two forms ----

   The plain form uses lrintf for corners and computes one texture
   coordinate at a time. The quick form uses the processor's conversion
   when rounding permits and computes four coordinates at once.

   Each lane follows the same steps. If both operands are NaNs, exchanging
   them can change which NaN survives. A NaN in the quick form's planes
   sends the calculation back to the plain form.

   HALO2_PORT_RASTER_SETUP selects the quick form by default or with 1.
   Set it to 0 for the plain form. With check, compare the two forms
   bit for bit and keep the plain result. Report the first 20 differences
   of each kind, every 2^20 level-of-detail checks and at exit if any
   corner conversions were checked. */
static int port_setup_mode_value = -1;   /* -1 not read yet, 0 plain, 1 quick, 2 both compared */

static void port_setup_last_report(void);

static __attribute__((noinline)) int port_setup_mode_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_SETUP");
	int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
	port_setup_mode_value = mode;
	if (mode == 2)
		port_at_end(port_setup_last_report, &told);
	return mode;
}

static inline __attribute__((always_inline)) int port_setup_mode(void)
{
	int mode = port_setup_mode_value;
	return mode >= 0 ? mode : port_setup_mode_read();
}

/* the check's counts: for each kind (the steps, the texture planes, the
   level-of-detail planes) the calls compared, those different, and those
   the quick form handed back (a value that was NaN); several drawing
   threads add to them */
enum { PORT_SETUP_SNAP, PORT_SETUP_TEXTURE, PORT_SETUP_LOD, PORT_SETUP_KINDS };
static unsigned long port_setup_counts[PORT_SETUP_KINDS][3];

static void port_setup_report(char const *when)
{
	fprintf(stderr, "graphics: raster setup check: %s%lu steps (%lu different), %lu texture planes (%lu different, "
		"%lu redone one at a time), %lu level-of-detail planes (%lu different, %lu redone one at a time)\n", when,
		port_setup_counts[PORT_SETUP_SNAP][0], port_setup_counts[PORT_SETUP_SNAP][1],
		port_setup_counts[PORT_SETUP_TEXTURE][0], port_setup_counts[PORT_SETUP_TEXTURE][1],
		port_setup_counts[PORT_SETUP_TEXTURE][2], port_setup_counts[PORT_SETUP_LOD][0],
		port_setup_counts[PORT_SETUP_LOD][1], port_setup_counts[PORT_SETUP_LOD][2]);
}

static void port_setup_checked(int kind, int same, int handed_back)
{
	unsigned long compared = __atomic_add_fetch(&port_setup_counts[kind][0], 1, __ATOMIC_RELAXED);
	unsigned long different = same ? 0 : __atomic_add_fetch(&port_setup_counts[kind][1], 1, __ATOMIC_RELAXED);
	if (handed_back)
		__atomic_add_fetch(&port_setup_counts[kind][2], 1, __ATOMIC_RELAXED);
	if ((different && different <= 20) || (kind == PORT_SETUP_LOD && (compared & 0xfffffu) == 0))
		port_setup_report("");
}

static void port_setup_last_report(void)
{
	if (port_setup_mode_value == 2 && port_setup_counts[PORT_SETUP_SNAP][0])
		port_setup_report("at the end, ");
}

unsigned short port_raster_x87_control(void)
{
	unsigned short word;
#if defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
#else
	word = port_x87_control_word();   /* port/compat/not_x86 */
#endif
	return word;
}

/* 1 when the x87 unit (the 32-bit host library's lrintf converts there)
   and the SSE unit both round to the nearest, ties to even, as they do from
   the start and the game leaves them. Then the SSE unit's conversion gives
   lrintf's whole number for any number in the signed 32-bit range, tiny ones
   included (0 either way, whether or not the SSE unit takes them as 0) */
int port_raster_both_nearest(void)
{
	enum { PORT_X87_ROUND_MASK = 0x0c00, PORT_SSE_ROUND_MASK = 0x6000 };
	return !(port_raster_x87_control() & PORT_X87_ROUND_MASK) && !(_mm_getcsr() & PORT_SSE_ROUND_MASK);
}

/* ---- a corner's place in steps ---- */

/* Returns lrintf(steps): a corner's coordinate, given in subpixel steps, as
   a whole number of them. In check mode it also compares the result with the
   SSE unit's conversion when both units round to nearest. */
long port_snap_library(float steps)
{
	long out = lrintf(steps);
	if (port_setup_mode() == 2 && port_raster_both_nearest())
		port_setup_checked(PORT_SETUP_SNAP, out == (long)_mm_cvtss_si32(_mm_set_ss(steps)), 0);
	return out;
}

/* Checks whether the quick form is on and both units round to nearest so SSE can take the place of lrintf. */
int port_snap_fast(void)
{
	return port_setup_mode() == 1 && port_raster_both_nearest();
}

/* Rounds a triangle's corner coordinates to subpixel steps and returns
   a bit for each success, first x then y in corner order. An out-of-range
   coordinate or NaN leaves the caller's step unchanged. */
unsigned port_raster_snap_corners(float const x[3], float const y[3], long step_x[3], long step_y[3])
{
	int fast = port_snap_fast();
	unsigned i, have = 0;
	for (i = 0; i < 3; i++)
	{
		if (port_snap_with(x[i], &step_x[i], fast))
			have |= 1u << i;
		if (port_snap_with(y[i], &step_y[i], fast))
			have |= 8u << i;
	}
	return have;
}

/* ---- the planes ---- */

/* Every plane uses the same two edge vectors and the reciprocal of
   twice the signed area (zero for a degenerate triangle). Callers subtract
   half a pixel from x and y so pixel centres have integer coordinates.
   Keep the same order of operations in single precision on both paths. */
struct port_plane_sides
{
	float dx01, dy01, dx20, dy20;   /* corner 0 less corner 1, corner 2 less corner 0 */
	float inverse;
	float x0, y0;
};

static inline __attribute__((always_inline)) struct port_plane_sides port_plane_sides_of(float const x[3], float const y[3])
{
	struct port_plane_sides s;
	float twice;
	s.x0 = x[0];
	s.y0 = y[0];
	s.dx01 = x[0] - x[1];
	s.dy01 = y[0] - y[1];
	s.dx20 = x[2] - x[0];
	s.dy20 = y[2] - y[0];
	twice = s.dx01 * s.dy20 - s.dx20 * s.dy01;
	s.inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
	return s;
}

/* The next two functions give the change per pixel in x and y respectively.
   d01 is the value at corner 0 minus corner 1, d20 at corner 2 minus corner 0. */
static inline __attribute__((always_inline)) float port_plane_across(struct port_plane_sides const *s,
	float d01, float d20)
{
	return (d01 * s->dy20 - s->dy01 * d20) * s->inverse;
}

static inline __attribute__((always_inline)) float port_plane_down(struct port_plane_sides const *s, float d01, float d20)
{
	return (d20 * s->dx01 - s->dx20 * d01) * s->inverse;
}

/* Shift all three corners so that integer coordinates mark pixel centres. */
static inline __attribute__((always_inline)) void port_plane_corners(struct port_triangle const *triangle,
	float x[3], float y[3])
{
	int i;
	for (i = 0; i < 3; i++)
	{
		x[i] = triangle->x[i] - 0.5f;
		y[i] = triangle->y[i] - 0.5f;
	}
}

/* Compute the change per pixel in x and y for each texture coordinate.
   Both arrays are indexed by stage, then coordinate. */
static __attribute__((noinline)) void port_texture_planes_one(struct port_triangle const *triangle,
	float dtdx[4][4], float dtdy[4][4])
{
	struct port_plane_sides s;
	float x[3], y[3];
	int c;
	port_plane_corners(triangle, x, y);
	s = port_plane_sides_of(x, y);
	/* the parts from 4 on: four stages of four coordinates (port_part) */
	for (c = 4; c < PORT_PIXEL_FOG_PART; c++)
	{
		float d01 = *port_part(triangle, 0, c) - *port_part(triangle, 1, c);
		float d20 = *port_part(triangle, 2, c) - *port_part(triangle, 0, c);
		dtdx[(c - 4) / 4][(c - 4) % 4] = port_plane_across(&s, d01, d20);
		dtdy[(c - 4) / 4][(c - 4) % 4] = port_plane_down(&s, d01, d20);
	}
}

/* the lanes that are NaN, all bits set in each; and whether there is one */
static inline port_ivec port_setup_nan(port_vec v)
{
	return (port_ivec)(v != v);
}

static inline int port_setup_any(port_ivec v)
{
	return _mm_movemask_ps((__m128)v) != 0;
}

/* Compute the changes in texture coordinates per pixel in x and y.
   The quick form handles one stage at a time, one coordinate per lane.
   Return 1 on success. Return 0 if any change is NaN so the caller
   uses the plain form. */
static inline __attribute__((always_inline)) int port_texture_planes_four(struct port_triangle const *triangle,
	float dtdx[4][4], float dtdy[4][4])
{
	float x[3], y[3];
	port_plane_corners(triangle, x, y);
	struct port_plane_sides const s = port_plane_sides_of(x, y);
	port_vec vdx01 = port_vsplat(s.dx01), vdy01 = port_vsplat(s.dy01);
	port_vec vdx20 = port_vsplat(s.dx20), vdy20 = port_vsplat(s.dy20);
	port_vec vinverse = port_vsplat(s.inverse);
	port_ivec nan = { 0, 0, 0, 0 };
	int stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_vec t0 = port_vload(triangle->texture[0][stage]);
		port_vec da01 = t0 - port_vload(triangle->texture[1][stage]);
		port_vec da20 = port_vload(triangle->texture[2][stage]) - t0;
		port_vec across = (da01 * vdy20 - vdy01 * da20) * vinverse;
		port_vec down = (da20 * vdx01 - vdx20 * da01) * vinverse;
		nan |= port_setup_nan(across) | port_setup_nan(down);
		memcpy(dtdx[stage], &across, sizeof(across));
		memcpy(dtdy[stage], &down, sizeof(down));
	}
	return !port_setup_any(nan);
}

/* Compute the texture coordinate changes one coordinate at a time.
   In check mode, compare them bit for bit with the quick result unless
   the quick form finds a NaN. Keep the plain result in either mode. */
static __attribute__((noinline)) void port_texture_planes_other(int mode, struct port_triangle const *triangle,
	float dtdx[4][4], float dtdy[4][4])
{
	port_texture_planes_one(triangle, dtdx, dtdy);
	if (mode == 2)
	{
		float x4[4][4], y4[4][4];
		int kept = port_texture_planes_four(triangle, x4, y4);
		port_setup_checked(PORT_SETUP_TEXTURE, !kept || (memcmp(x4, dtdx, sizeof(x4)) == 0 &&
			memcmp(y4, dtdy, sizeof(y4)) == 0), !kept);
	}
}

void port_triangle_texture_planes(struct port_triangle const *triangle, float dtdx[4][4], float dtdy[4][4])
{
	int mode = port_setup_mode();
	if (mode != 1)
	{
		port_texture_planes_other(mode, triangle, dtdx, dtdy);
		return;
	}
	if (!port_texture_planes_four(triangle, dtdx, dtdy))
		port_texture_planes_one(triangle, dtdx, dtdy);
}

/* Store the value at corner 0, its changes per pixel in x and y, then
   corner 0's x and y. The values are either 1/w or window z. */
static inline __attribute__((always_inline)) void port_depth_plane(struct port_plane_sides const *s,
	float d0, float d1, float d2, float plane[5])
{
	float d01 = d0 - d1, d20 = d2 - d0;
	plane[0] = d0;
	plane[1] = port_plane_across(s, d01, d20);
	plane[2] = port_plane_down(s, d01, d20);
	plane[3] = s->x0;
	plane[4] = s->y0;
}

/* Without perspective division, 1/w is constant even when the triangle's slopes are undefined. */
static inline __attribute__((always_inline)) void port_constant_plane(struct port_plane_sides const *s, float plane[5])
{
	plane[0] = 1.0f;
	plane[1] = plane[2] = 0.0f;
	plane[3] = s->x0;
	plane[4] = s->y0;
}

/* Builds the depth plane from the reciprocal of w at each corner. */
void port_triangle_depth_plane(struct port_triangle const *triangle, float plane[5])
{
	float x[3], y[3], d[3];
	int i;
	port_plane_corners(triangle, x, y);
	for (i = 0; i < 3; i++)
		d[i] = 1.0f / triangle->w[i];
	struct port_plane_sides const s = port_plane_sides_of(x, y);
	port_depth_plane(&s, d[0], d[1], d[2], plane);
}

/* Builds the depth plane from window z at each corner and applies the depth offset if enabled. */
void port_triangle_z_plane(struct port_triangle const *triangle, struct port_pixel_state const *pixel, float plane[5])
{
	float x[3], y[3];
	port_plane_corners(triangle, x, y);
	struct port_plane_sides const s = port_plane_sides_of(x, y);
	port_depth_plane(&s, triangle->z[0], triangle->z[1], triangle->z[2], plane);
	/* the depth offset, once for the whole triangle */
	if (pixel->depth_offset)
		plane[0] += pixel->depth_offset_units + pixel->depth_offset_slope * fmaxf(fabsf(plane[1]), fabsf(plane[2]));
}

/* Set the stage masks and decide whether to divide by w.
   Return 0 if no stage needs a plane. In that case through_w is unused.

   stages marks active stages with perspective interpolation, excluding
   cube and dot-product lookups. needs marks the coordinates those lookups
   require. Stages with several reads (spreads) belong to both masks.

   q holds the plane of 1/w and p the planes of each coordinate divided
   by w. Use 1 in place of 1/w if any corner has w <= 0 or NaN, except
   when depth itself uses w. */
static inline __attribute__((always_inline)) int port_prepare_planes(struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads, int *through_w)
{
	DWORD stage, reads = 0, stages = 0, needs;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (state->samplers[stage].on)
			reads |= 1u << stage;
	needs = port_pixel_lookup_needs(state->texture_modes, reads);
	if (port_triangle_perspective(triangle))
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((reads & (1u << stage)) && !port_pixel_mode_uses_lookup_lod(state->texture_modes[stage]))
				stages |= 1u << stage;
	stages |= spreads;
	needs |= spreads;
	planes->stages = stages;
	planes->needs = needs;
	if (!stages && !needs)
		return 0;
	*through_w = state->depth == D3DZB_USEW || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	return 1;
}

/* Build the planes one coordinate at a time. Return 0 if none are needed. */
static __attribute__((noinline)) int port_lod_planes_one(struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	struct port_plane_sides s;
	float x[3], y[3], d[3];
	DWORD stage;
	int i, k, through_w;
	if (!port_prepare_planes(triangle, state, planes, spreads, &through_w))
		return 0;
	port_plane_corners(triangle, x, y);
	for (i = 0; i < 3; i++)
		d[i] = through_w ? 1.0f / triangle->w[i] : 1.0f;
	s = port_plane_sides_of(x, y);
	if (through_w)
		port_depth_plane(&s, d[0], d[1], d[2], planes->q);
	else
		port_constant_plane(&s, planes->q);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		for (k = 0; k < 4; k++)
		{
			float p0 = triangle->texture[0][stage][k] * d[0], p1 = triangle->texture[1][stage][k] * d[1];
			float p2 = triangle->texture[2][stage][k] * d[2];
			float d01 = p0 - p1, d20 = p2 - p0;
			planes->p[stage][k][0] = p0;
			planes->p[stage][k][1] = port_plane_across(&s, d01, d20);
			planes->p[stage][k][2] = port_plane_down(&s, d01, d20);
		}
	return 1;
}

/* The quick form computes all three reciprocals in one division and
   all four coordinates of a stage together. It writes only the stages
   in stages | needs. Readers use the same masks.

   Return 1 for planes, 0 if none are needed, or -1 for a NaN that
   requires the plain form. */
static inline __attribute__((always_inline)) int port_lod_planes_four(struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	DWORD stage, stages, needs;
	int through_w;
	if (!port_prepare_planes(triangle, state, planes, spreads, &through_w))
		return 0;
	stages = planes->stages;
	needs = planes->needs;
	{
		float x[3], y[3];
		port_plane_corners(triangle, x, y);
		struct port_plane_sides const s = port_plane_sides_of(x, y);
		port_vec vdx01 = port_vsplat(s.dx01), vdy01 = port_vsplat(s.dy01);
		port_vec vdx20 = port_vsplat(s.dx20), vdy20 = port_vsplat(s.dy20);
		port_vec vinverse = port_vsplat(s.inverse), d = port_vsplat(1.0f);
		port_ivec nan = { 0, 0, 0, 0 };
		if (through_w)
		{
			port_vec w = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f };
			d = d / w;
			port_depth_plane(&s, d[0], d[1], d[2], planes->q);
			if (planes->q[1] != planes->q[1] || planes->q[2] != planes->q[2])
				return -1;
		}
		else
			port_constant_plane(&s, planes->q);
		{
			port_vec d0 = port_vsplat(d[0]), d1 = port_vsplat(d[1]), d2 = port_vsplat(d[2]);
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				port_vec p0, p1, p2, da01, da20, across, down, low, high, middle, out[3];
				if (!((stages | needs) & (1u << stage)))
					continue;
				p0 = port_vload(triangle->texture[0][stage]) * d0;
				p1 = port_vload(triangle->texture[1][stage]) * d1;
				p2 = port_vload(triangle->texture[2][stage]) * d2;
				da01 = p0 - p1;
				da20 = p2 - p0;
				across = (da01 * vdy20 - vdy01 * da20) * vinverse;
				down = (da20 * vdx01 - vdx20 * da01) * vinverse;
				/* Pack four coordinate planes into three vectors.
				   Each coordinate takes three consecutive floats in
				   planes->p[stage]: value at corner 0, across, down. */
				low = __builtin_shufflevector(p0, across, 0, 4, 1, 5);
				high = __builtin_shufflevector(p0, across, 2, 6, 3, 7);
				middle = __builtin_shufflevector(low, down, 3, 5, 3, 5);
				out[0] = __builtin_shufflevector(low, down, 0, 1, 4, 2);
				out[1] = __builtin_shufflevector(middle, high, 0, 1, 4, 5);
				out[2] = __builtin_shufflevector(down, high, 2, 6, 7, 3);
				nan |= port_setup_nan(p0) | port_setup_nan(across) | port_setup_nan(down);
				memcpy(planes->p[stage], out, sizeof(out));
			}
		}
		if (port_setup_any(nan))
			return -1;
	}
	return 1;
}

/* Build the level-of-detail planes one coordinate at a time.
   Return 1 if any planes are needed, 0 otherwise.
   In check mode, compare the two forms unless the quick form finds
   a NaN. Compare the masks and, when there are planes, the common
   depth plane and the stages the masks name. Keep the plain result. */
static __attribute__((noinline)) int port_lod_planes_other(int mode, struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	int made = port_lod_planes_one(triangle, state, planes, spreads);
	if (mode == 2)
	{
		struct port_lod_planes four;
		int made_four, same;
		DWORD stage;
		/* (what the quick form leaves out keeps the fill pattern) */
		memset(&four, 0xa5, sizeof(four));
		made_four = port_lod_planes_four(triangle, state, &four, spreads);
		/* the two masks when the results agree, the planes where some are made, and of those
		   the stages the masks name */
		same = made_four == made && four.stages == planes->stages && four.needs == planes->needs &&
			(!made || memcmp(four.q, planes->q, sizeof(four.q)) == 0);
		for (stage = 0; same && made && stage < PORT_TEXTURE_STAGES; stage++)
			if (((four.stages | four.needs) & (1u << stage)) &&
				memcmp(four.p[stage], planes->p[stage], sizeof(four.p[stage])) != 0)
				same = 0;
		port_setup_checked(PORT_SETUP_LOD, made_four < 0 || same, made_four < 0);
	}
	return made;
}

/* Build the planes for per-pixel level of detail. Include stages with
   several reads on any triangle. Return 1 if the calculation produces
   planes or 0 if none are needed. */
int port_triangle_planes(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes, unsigned spreads)
{
	int mode = port_setup_mode(), made;
	if (mode != 1)
		return port_lod_planes_other(mode, triangle, state, planes, spreads);
	made = port_lod_planes_four(triangle, state, planes, spreads);
	return made >= 0 ? made : port_lod_planes_one(triangle, state, planes, spreads);
}

int port_triangle_lod_planes(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes)
{
	return port_triangle_planes(triangle, state, planes, 0);
}

int port_triangle_perspective(struct port_triangle const *triangle)
{
	return port_weighs_perspective(triangle->w[0], triangle->w[1], triangle->w[2]);
}
