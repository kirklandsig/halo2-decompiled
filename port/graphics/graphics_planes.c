/* port/graphics/graphics_planes.c: a triangle's numbers before any of its
   pixels: its corners' places in steps of a pixel, and the planes from which a
   pixel takes its depth, its texture coordinates and their level of detail.
   Both ways of drawing use them, so that they agree to the last bit: the
   software drawing's threads (graphics_raster.c), and graphics_vulkan.c on the
   game's own thread, for each draw the graphics card takes. */

#define _GNU_SOURCE

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_stages.h"

/* ---- the two forms ----

   Each kind of number is worked out in one of two forms with the same
   answer. The plain one takes a number at a time and the library's
   conversion to whole numbers. The quick one takes the processor's own
   conversion, and four numbers at once, a coordinate a lane.

   Each lane goes through the plain form's steps with the same operands, so
   the bits are the same but in one case: where both operands of a step are
   no number, the result is the first one's, and the compiler may have
   swapped them. Whatever is no number reaches the planes it is part of. So
   where the quick form gives one that is no number, the plain form works
   the triangle again.

   HALO2_PORT_RASTER_SETUP: unset or 1, the quick form; 0, the plain one;
   check, both, their bits compared and the plain one's kept (the counts on
   the error output: "graphics: raster setup check: ..." every 2^20
   triangles, at a difference and at the end). */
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
   the quick form handed back (a value that was no number); several drawing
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

/* 1 when the x87 unit (the 32-bit host library's lrintf converts there)
   and the SSE unit both round to the nearest, ties to even, as they do from
   the start and the game leaves them. Then the SSE unit's conversion gives
   lrintf's whole number for any number in a long's range, tiny ones
   included (0 either way, whether or not the SSE unit takes them as 0) */
static inline int port_raster_both_nearest(void)
{
	unsigned short control;
#if defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("fnstcw %0" : "=m"(control));
#else
	control = port_x87_control_word();   /* port/compat/not_x86 */
#endif
	return !(control & 0x0c00u) && !(_mm_getcsr() & 0x6000u);
}

/* ---- a corner's place in steps ---- */

/* the library's conversion of a place in steps, and with the check on the
   SSE unit's beside it, compared */
long port_snap_library(float steps)
{
	long out = lrintf(steps);
	if (port_setup_mode() == 2 && port_raster_both_nearest())
		port_setup_checked(PORT_SETUP_SNAP, out == (long)_mm_cvtss_si32(_mm_set_ss(steps)), 0);
	return out;
}

int port_snap_fast(void)
{
	return port_setup_mode() == 1 && port_raster_both_nearest();
}

int port_raster_snap(float value, long *out)
{
	return port_snap_with(value, out, port_snap_fast());
}

/* (a place too far out leaves its step as the caller set it) */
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

/* what every plane through a triangle's corners is worked out from: the
   corners' places, each less a half (a pixel's centre lies at the half),
   taken from each other, and one over twice the triangle's area (0 for one
   with none). In single precision and in this order everywhere, so that
   both ways of drawing come to the same bits */
struct port_plane_sides
{
	float dx01, dy01, dx20, dy20;   /* corner 0 less corner 1, corner 2 less corner 0 */
	float inverse;
};

static inline __attribute__((always_inline)) struct port_plane_sides port_plane_sides_of(float const x[3], float const y[3])
{
	struct port_plane_sides s;
	float twice;
	s.dx01 = x[0] - x[1];
	s.dy01 = y[0] - y[1];
	s.dx20 = x[2] - x[0];
	s.dy20 = y[2] - y[0];
	twice = s.dx01 * s.dy20 - s.dx20 * s.dy01;
	s.inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
	return s;
}

/* a number's change across one pixel, in x and in y, from its values taken
   from each other as the corners' places are */
static inline __attribute__((always_inline)) float port_plane_across(struct port_plane_sides const *s, float d01, float d20)
{
	return (d01 * s->dy20 - s->dy01 * d20) * s->inverse;
}

static inline __attribute__((always_inline)) float port_plane_down(struct port_plane_sides const *s, float d01, float d20)
{
	return (d20 * s->dx01 - s->dx20 * d01) * s->inverse;
}

/* the texture coordinates' planes in the plain form (out of line, as the
   quick form seldom needs it) */
static __attribute__((noinline)) void port_texture_planes_one(struct port_triangle const *triangle, float dtdx[4][4], float dtdy[4][4])
{
	struct port_plane_sides s;
	float x[3], y[3];
	int i, c;
	for (i = 0; i < 3; i++)
	{
		x[i] = triangle->x[i] - 0.5f;
		y[i] = triangle->y[i] - 0.5f;
	}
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

/* the lanes that are no number, all bits set in each; and whether there is one */
static inline port_ivec port_setup_nan(port_vec v)
{
	return (port_ivec)(v != v);
}

static inline int port_setup_any(port_ivec v)
{
	return _mm_movemask_ps((__m128)v) != 0;
}

/* the same in the quick form, a stage at a time, its four coordinates a
   lane each; 0 where one is no number: the plain form's then */
static inline __attribute__((always_inline)) int port_texture_planes_four(struct port_triangle const *triangle,
	float dtdx[4][4], float dtdy[4][4])
{
	float const x[3] = { triangle->x[0] - 0.5f, triangle->x[1] - 0.5f, triangle->x[2] - 0.5f };
	float const y[3] = { triangle->y[0] - 0.5f, triangle->y[1] - 0.5f, triangle->y[2] - 0.5f };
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

/* the plain form, or the check of both (mode 0 or 2) */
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

/* the five numbers of the plane through the depths D at the corners' places
   X, Y (graphics_raster.h) */
static inline __attribute__((always_inline)) void port_depth_plane(float const x[3], float const y[3], float const d[3],
	float plane[5])
{
	struct port_plane_sides const s = port_plane_sides_of(x, y);
	float d01 = d[0] - d[1], d20 = d[2] - d[0];
	plane[0] = d[0];
	plane[1] = port_plane_across(&s, d01, d20);
	plane[2] = port_plane_down(&s, d01, d20);
	plane[3] = x[0];
	plane[4] = y[0];
}

void port_triangle_depth_plane(struct port_triangle const *triangle, float plane[5])
{
	float x[3], y[3], d[3];
	int i;
	for (i = 0; i < 3; i++)
	{
		x[i] = triangle->x[i] - 0.5f;
		y[i] = triangle->y[i] - 0.5f;
		d[i] = 1.0f / triangle->w[i];
	}
	port_depth_plane(x, y, d, plane);
}

void port_triangle_z_plane(struct port_triangle const *triangle, struct port_pixel_state const *pixel, float plane[5])
{
	float x[3], y[3], d[3];
	int i;
	for (i = 0; i < 3; i++)
	{
		x[i] = triangle->x[i] - 0.5f;
		y[i] = triangle->y[i] - 0.5f;
		d[i] = triangle->z[i];
	}
	port_depth_plane(x, y, d, plane);
	/* the depth offset, once for the whole triangle */
	if (pixel->depth_offset)
		plane[0] += pixel->depth_offset_units + pixel->depth_offset_slope * fmaxf(fabsf(plane[1]), fabsf(plane[2]));
}

/* the planes a stage's level of detail at each pixel is worked out from
   (struct port_lod_planes, graphics_pixel.h): each coordinate over w, and
   one over w. A triangle has them when it is weighed through 1/w with a
   stage on, and any triangle where a stage reads a cube map or through a
   dot product, or takes several reads (SPREADS, a bit a stage). Where the
   corners' w are not all above 0, one over w is taken as 1, and the planes
   are the coordinates' own; but with the depth on w they are over w all the
   same, as the depth has that plane too. The answer is 0 for a triangle
   with none.

   This is the plain form (out of line, as the quick form seldom needs
   it). */
static __attribute__((noinline)) int port_lod_planes_one(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes, unsigned spreads)
{
	struct port_plane_sides s;
	float x[3], y[3], d[3];
	DWORD stage, reads = 0;
	int i, k, through_w;
	planes->stages = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (state->samplers[stage].on)
			reads |= 1u << stage;
	planes->needs = port_pixel_lookup_needs(state->texture_modes, reads);
	if (port_triangle_perspective(triangle))
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((reads & (1u << stage)) && !port_pixel_mode_looks_up(state->texture_modes[stage]))
				planes->stages |= 1u << stage;
	/* (several reads need the level, their count and their step at each pixel,
	   on any triangle) */
	planes->stages |= spreads;
	planes->needs |= spreads;
	if (!planes->stages && !planes->needs)
		return 0;
	through_w = state->depth == 2 || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	if (through_w)
		port_triangle_depth_plane(triangle, planes->q);
	for (i = 0; i < 3; i++)
	{
		x[i] = triangle->x[i] - 0.5f;
		y[i] = triangle->y[i] - 0.5f;
		d[i] = through_w ? 1.0f / triangle->w[i] : 1.0f;
	}
	if (!through_w)
	{
		planes->q[0] = 1.0f;
		planes->q[1] = planes->q[2] = 0.0f;
		planes->q[3] = x[0];
		planes->q[4] = y[0];
	}
	s = port_plane_sides_of(x, y);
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

/* the same in the quick form, a stage at a time, its four coordinates a
   lane each, and the three corners' one over w in one division. The answer
   is -1 besides, where a number is none: the plain form's then.

   Only the stages that the planes' STAGES or NEEDS name are made. Another
   stage's place is left as it was, as nobody reads it: whoever takes the
   planes goes by the two masks (port_pixel_lods_at, the plan's forms, the
   drawing backend's record of a triangle). */
static inline __attribute__((always_inline)) int port_lod_planes_four(struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	DWORD stage, reads = 0, stages = 0, needs;
	int through_w;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (state->samplers[stage].on)
			reads |= 1u << stage;
	needs = port_pixel_lookup_needs(state->texture_modes, reads);
	if (port_triangle_perspective(triangle))
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((reads & (1u << stage)) && !port_pixel_mode_looks_up(state->texture_modes[stage]))
				stages |= 1u << stage;
	stages |= spreads;
	needs |= spreads;
	planes->stages = stages;
	planes->needs = needs;
	if (!stages && !needs)
		return 0;
	through_w = state->depth == 2 || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	{
		float const x[3] = { triangle->x[0] - 0.5f, triangle->x[1] - 0.5f, triangle->x[2] - 0.5f };
		float const y[3] = { triangle->y[0] - 0.5f, triangle->y[1] - 0.5f, triangle->y[2] - 0.5f };
		struct port_plane_sides const s = port_plane_sides_of(x, y);
		port_vec vdx01 = port_vsplat(s.dx01), vdy01 = port_vsplat(s.dy01);
		port_vec vdx20 = port_vsplat(s.dx20), vdy20 = port_vsplat(s.dy20);
		port_vec vinverse = port_vsplat(s.inverse), d = port_vsplat(1.0f);
		port_ivec nan = { 0, 0, 0, 0 };
		if (through_w)
		{
			port_vec w = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f };
			float d01, d20;
			d = d / w;
			d01 = d[0] - d[1];
			d20 = d[2] - d[0];
			planes->q[0] = d[0];
			planes->q[1] = port_plane_across(&s, d01, d20);
			planes->q[2] = port_plane_down(&s, d01, d20);
			if (planes->q[1] != planes->q[1] || planes->q[2] != planes->q[2])
				return -1;
		}
		else
		{
			planes->q[0] = 1.0f;
			planes->q[1] = planes->q[2] = 0.0f;
		}
		planes->q[3] = x[0];
		planes->q[4] = y[0];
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
				/* the three planes' numbers coordinate by coordinate: at
				   the first corner, across, down */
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

/* the plain form, or the check of both (mode 0 or 2) */
static __attribute__((noinline)) int port_lod_planes_other(int mode, struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	int made = port_lod_planes_one(triangle, state, planes, spreads);
	if (mode == 2)
	{
		struct port_lod_planes four;
		int made_four, same;
		DWORD stage;
		/* (what the quick form leaves out keeps a pattern no plane has) */
		memset(&four, 0xa5, sizeof(four));
		made_four = port_lod_planes_four(triangle, state, &four, spreads);
		/* the two masks always, the planes where some are made, and of those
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
	return triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f &&
		!(triangle->w[0] == triangle->w[1] && triangle->w[1] == triangle->w[2]);
}
