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

#include "graphics.h"
#include "graphics_stages.h"

/* ---- a triangle's planes four at a time ----

   The corners' steps are taken without the library's conversion, and the
   planes four numbers at once, a coordinate a lane.

   The planes are exact: each lane goes through the one-at-a-time code's
   steps with the same operands. Where both operands of a step are not a
   number the result keeps the first one's, and the compiler may swap a
   step's operands, so a lane could keep the other one; a value that is
   not a number reaches the planes it is part of, so where any number the
   four-lane code gives is not a number the triangle is worked again one
   number at a time. Every other triangle's steps had numbers alone, which
   give the same bits whichever operand comes first.

   HALO2_PORT_RASTER_SETUP: unset or 1, these forms; 0, the plain ones, a
   number at a time; check, each call works both and compares their bits
   (the counts on the error output: "graphics: raster setup check: ..."
   every 2^20 triangles, at a difference and at the end), and keeps the
   plain form's numbers. */
static int port_setup_mode_value = -1;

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
   the four-lane form handed back (a value that was not a number); several
   drawing threads add to them */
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
   and the SSE unit both round to the nearest, ties to even, the start-up's
   rounding, which the game keeps: then the SSE unit's conversion gives
   lrintf's whole number for any number in a long's range, tiny ones
   included (to 0 either way, whether or not the SSE unit takes them as 0) */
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
   SSE unit's beside it, compared (out of line: the path where the units do
   not both round to the nearest, or the four-lane forms are off) */
long port_snap_library(float steps)
{
	long out = lrintf(steps);
	if (port_setup_mode() == 2 && port_raster_both_nearest())
		port_setup_checked(PORT_SETUP_SNAP, out == (long)_mm_cvtss_si32(_mm_set_ss(steps)), 0);
	return out;
}

/* 1 when the SSE unit's conversion may stand for the library's (the
   four-lane forms on, both units rounding to the nearest) */
int port_snap_fast(void)
{
	return port_setup_mode() == 1 && port_raster_both_nearest();
}

int port_raster_snap(float value, long *out)
{
	return port_snap_with(value, out, port_snap_fast());
}

/* a triangle's three corners' places in steps at once, for the drawing
   backend (a triangle weighed through 1/w). Every number is the one
   port_raster_snap gives for it, the units' rounding read once for the
   six; a place too far out leaves its step as the caller set it. The
   answer has a bit for each place that has a step: 1, 2 and 4 the corners'
   x, 8, 16 and 32 their y. */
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

/* the texture coordinates' planes alone, with the arithmetic the
   rasteriser's loop below uses for every part (the same single-precision
   steps in the same order, so the drawing backend's level of detail for a
   triangle is the software path's bit for bit), one number at a time (out
   of line: the four-lane form's rare fallback) */
static __attribute__((noinline)) void port_texture_planes_one(struct port_triangle const *triangle, float dtdx[4][4], float dtdy[4][4])
{
	float fx[3], fy[3];
	int i, c;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		for (c = 4; c < PORT_PIXEL_FOG_PART; c++)
		{
			float da01 = *port_part(triangle, 0, c) - *port_part(triangle, 1, c);
			float da20 = *port_part(triangle, 2, c) - *port_part(triangle, 0, c);
			dtdx[(c - 4) / 4][(c - 4) % 4] = (da01 * dy20 - dy01 * da20) * inverse;
			dtdy[(c - 4) / 4][(c - 4) % 4] = (da20 * dx01 - dx20 * da01) * inverse;
		}
	}
}

/* four floats from memory, one float four times, and whether any lane is
   not a number */
static inline port_ivec port_setup_nan(port_vec v)
{
	return (port_ivec)(v != v);
}

static inline int port_setup_any(port_ivec v)
{
	return _mm_movemask_ps((__m128)v) != 0;
}

/* port_texture_planes_one's planes a stage at a time, its four coordinates
   a lane each, through the same steps; 0 (the planes to be worked again
   one at a time) where any is not a number */
static inline __attribute__((always_inline)) int port_texture_planes_four(struct port_triangle const *triangle,
	float dtdx[4][4], float dtdy[4][4])
{
	float fx0 = triangle->x[0] - 0.5f, fx1 = triangle->x[1] - 0.5f, fx2 = triangle->x[2] - 0.5f;
	float fy0 = triangle->y[0] - 0.5f, fy1 = triangle->y[1] - 0.5f, fy2 = triangle->y[2] - 0.5f;
	float dx01 = fx0 - fx1, dy01 = fy0 - fy1, dx20 = fx2 - fx0, dy20 = fy2 - fy0;
	float twice = dx01 * dy20 - dx20 * dy01;
	float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
	port_vec vdx01 = port_vsplat(dx01), vdy01 = port_vsplat(dy01);
	port_vec vdx20 = port_vsplat(dx20), vdy20 = port_vsplat(dy20);
	port_vec vinverse = port_vsplat(inverse);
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

/* the plain form, and the check of both (mode 0 or 2), out of the
   default's way */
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

/* the depth's plane with the depth on w: one over w through the three
   corners, with the loop's own arithmetic below */
void port_triangle_depth_plane(struct port_triangle const *triangle, float plane[5])
{
	float fx[3], fy[3], d[3];
	int i;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
		d[i] = 1.0f / triangle->w[i];
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		float da01 = d[0] - d[1], da20 = d[2] - d[0];
		plane[0] = d[0];
		plane[1] = (da01 * dy20 - dy01 * da20) * inverse;
		plane[2] = (da20 * dx01 - dx20 * da01) * inverse;
		plane[3] = fx[0];
		plane[4] = fy[0];
	}
}

/* the depth's plane with the depth on z, the same arithmetic with the
   window z at the corners, and with the depth offset on (graphics_pixel.c)
   the offset added once to the first corner's depth: the software
   rasteriser takes its depth from here, and the backend's fragment shader
   works the same sum from the same five numbers */
void port_triangle_z_plane(struct port_triangle const *triangle, struct port_pixel_state const *pixel, float plane[5])
{
	float fx[3], fy[3], d[3];
	int i;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
		d[i] = triangle->z[i];
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		float da01 = d[0] - d[1], da20 = d[2] - d[0];
		plane[0] = d[0];
		plane[1] = (da01 * dy20 - dy01 * da20) * inverse;
		plane[2] = (da20 * dx01 - dx20 * da01) * inverse;
		plane[3] = fx[0];
		plane[4] = fy[0];
		/* the depth offset, once for the whole triangle */
		if (pixel->depth_offset)
			plane[0] += pixel->depth_offset_units + pixel->depth_offset_slope * fmaxf(fabsf(plane[1]), fabsf(plane[2]));
	}
}

/* the planes of each coordinate over w on the four stages, with the plane
   arithmetic above, and the plane of 1/w (port_triangle_depth_plane): for
   a triangle weighed through 1/w with a stage on (the flat stages' level
   at each pixel), and for any triangle with a stage that reads a cube map
   or through a dot product (its level at each pixel always). Where the
   corners' w are not all above 0 (and the depth is not on w, which reads
   the same plane), one over w is taken as 1: the planes are then the
   coordinates' own. One number at a time (out of line: the four-lane
   form's rare fallback). */
static __attribute__((noinline)) int port_lod_planes_one(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes, unsigned spreads)
{
	float fx[3], fy[3], d[3];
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
	/* (a stage that takes several reads has its level, their count and their
	   step at each pixel, on any triangle) */
	planes->stages |= spreads;
	planes->needs |= spreads;
	if (!planes->stages && !planes->needs)
		return 0;
	through_w = state->depth == 2 || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	if (through_w)
		port_triangle_depth_plane(triangle, planes->q);
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
		d[i] = through_w ? 1.0f / triangle->w[i] : 1.0f;
	}
	if (!through_w)
	{
		planes->q[0] = 1.0f;
		planes->q[1] = planes->q[2] = 0.0f;
		planes->q[3] = fx[0];
		planes->q[4] = fy[0];
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			for (k = 0; k < 4; k++)
			{
				float p0 = triangle->texture[0][stage][k] * d[0], p1 = triangle->texture[1][stage][k] * d[1];
				float p2 = triangle->texture[2][stage][k] * d[2];
				float da01 = p0 - p1, da20 = p2 - p0;
				planes->p[stage][k][0] = p0;
				planes->p[stage][k][1] = (da01 * dy20 - dy01 * da20) * inverse;
				planes->p[stage][k][2] = (da20 * dx01 - dx20 * da01) * inverse;
			}
	}
	return 1;
}

/* the stages' modes that read through a lookup (port_pixel_mode_looks_up)
   and the coordinates such reads need (port_pixel_lookup_needs), the same
   tests in line, so the four-lane form below makes no call and keeps its
   stages in registers (the form one at a time calls them, and the set-up's
   check, HALO2_PORT_RASTER_SETUP=check, compares the two forms) */
static inline __attribute__((always_inline)) int port_raster_mode_looks_up(DWORD mode)
{
	return mode == 3 || mode == 9 || mode == 11 || mode == 12;
}

static inline __attribute__((always_inline)) DWORD port_raster_lookup_needs(DWORD const modes[PORT_TEXTURE_STAGES],
	DWORD reads)
{
	DWORD needs = 0, stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!(reads & (1u << stage)))
			continue;
		switch (modes[stage])
		{
		case 3: needs |= 1u << stage; break;
		case 9: needs |= 6u; break;
		case 11: case 12: needs |= 14u; break;
		default: break;
		}
	}
	return needs;
}

/* port_lod_planes_one's planes a stage at a time, its four coordinates a
   lane each, the three corners' one over w in one division (each lane's
   quotient is the one division's), and the plane of one over w
   (port_triangle_depth_plane's steps) from them; the stages and the reads
   by the same tests. 0 where the triangle has no such planes, -1 (the
   planes to be worked again one at a time) where any number is not a
   number, else 1.

   Only the stages the planes' STAGES or NEEDS name are made; another
   stage's place in the planes is left as it was. No reader takes such a
   stage (port_pixel_lods_at and the plan's forms test
   the two masks stage by stage; the drawing backend's record copies the
   stages they name alone). The set-up's check compares the stages made. */
static inline __attribute__((always_inline)) int port_lod_planes_four(struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	DWORD stage, reads = 0, stages = 0, needs;
	int through_w;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (state->samplers[stage].on)
			reads |= 1u << stage;
	needs = port_raster_lookup_needs(state->texture_modes, reads);
	if (port_triangle_perspective(triangle))
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((reads & (1u << stage)) && !port_raster_mode_looks_up(state->texture_modes[stage]))
				stages |= 1u << stage;
	stages |= spreads;
	needs |= spreads;
	planes->stages = stages;
	planes->needs = needs;
	if (!stages && !needs)
		return 0;
	through_w = state->depth == 2 || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	{
		float fx0 = triangle->x[0] - 0.5f, fx1 = triangle->x[1] - 0.5f, fx2 = triangle->x[2] - 0.5f;
		float fy0 = triangle->y[0] - 0.5f, fy1 = triangle->y[1] - 0.5f, fy2 = triangle->y[2] - 0.5f;
		float dx01 = fx0 - fx1, dy01 = fy0 - fy1, dx20 = fx2 - fx0, dy20 = fy2 - fy0;
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		port_vec vdx01 = port_vsplat(dx01), vdy01 = port_vsplat(dy01);
		port_vec vdx20 = port_vsplat(dx20), vdy20 = port_vsplat(dy20);
		port_vec vinverse = port_vsplat(inverse), d = port_vsplat(1.0f);
		port_ivec nan = { 0, 0, 0, 0 };
		if (through_w)
		{
			port_vec w = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f };
			float da01, da20;
			d = d / w;
			da01 = d[0] - d[1];
			da20 = d[2] - d[0];
			planes->q[0] = d[0];
			planes->q[1] = (da01 * dy20 - dy01 * da20) * inverse;
			planes->q[2] = (da20 * dx01 - dx20 * da01) * inverse;
			if (planes->q[1] != planes->q[1] || planes->q[2] != planes->q[2])
				return -1;
		}
		else
		{
			planes->q[0] = 1.0f;
			planes->q[1] = planes->q[2] = 0.0f;
		}
		planes->q[3] = fx0;
		planes->q[4] = fy0;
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

/* the plain form, and the check of both (mode 0 or 2), out of the
   default's way */
static __attribute__((noinline)) int port_lod_planes_other(int mode, struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	int made = port_lod_planes_one(triangle, state, planes, spreads);
	if (mode == 2)
	{
		struct port_lod_planes four;
		int made_four, same;
		DWORD stage;
		/* (the four-lane form's stages left out filled with a pattern first,
		   so a reader of one would show) */
		memset(&four, 0xa5, sizeof(four));
		made_four = port_lod_planes_four(triangle, state, &four, spreads);
		/* the planes are only read where some are made (the stages and the
		   reads always), and only the stages the masks name */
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

/* the same, with the stages SPREADS (port_pixel_spreads: those that take
   several reads) among them on any triangle: the software path's */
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
