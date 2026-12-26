/* port/graphics/graphics_plan_levels.c: which level of its texture each stage
   reads at a pixel, from the draw's plan and the triangle's planes: for one pixel
   (port_pixel_plan_lods_at), for a span of four (port_pixel_plan_span_lods), and
   for a whole box of pixels at once where it is sure to be level 0
   (port_pixel_plan_near). */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"

#pragma STDC FP_CONTRACT OFF

/* ---- the plan's level of detail at a pixel: port_pixel_lods_at's steps,
   each stage's numbers worked out once a draw ---- */

/* port_log2 on each lane (the same steps: the exponent's bits as a whole
   number converted exactly, the mantissa's polynomial) */
static inline __attribute__((always_inline)) port_vec port_vlog2(port_vec x)
{
	port_ivec bits = (port_ivec)x, mantissa_bits;
	port_vec exponent, x1, p;
	exponent = __builtin_convertvector(((bits >> 23) & 0xff) - 127, port_vec);
	mantissa_bits = (bits & 0x7fffff) | 0x3f800000;
	x1 = (port_vec)mantissa_bits - port_vsplat(1.0f);
	p = port_vsplat(PORT_LOG2_P6);
	p = p * x1 + port_vsplat(PORT_LOG2_P5);
	p = p * x1 + port_vsplat(PORT_LOG2_P4);
	p = p * x1 + port_vsplat(PORT_LOG2_P3);
	p = p * x1 + port_vsplat(PORT_LOG2_P2);
	p = p * x1 + port_vsplat(PORT_LOG2_P1);
	p = p * x1 + port_vsplat(PORT_LOG2_P0);
	return exponent + x1 * p;
}

/* Compare the pixel's levels, coordinates and changes bit for bit with
   the interpreter's results on its own copy of the state. */
static inline __attribute__((always_inline)) void port_plan_lods_check(unsigned band,
	struct port_pixel_state const *state, struct port_lod_planes const *planes, float column, float row,
	float const lods[PORT_TEXTURE_STAGES])
{
	struct port_plan_band *bb = &port_plan_bands[band];
	DWORD stage;
	int differs = 0;
	port_pixel_lods_at(&bb->shadow, planes, column, row, bb->shadow.lods);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((planes->stages & (1u << stage)) && memcmp(&bb->shadow.lods[stage], &lods[stage], sizeof(float)) != 0)
			differs = 1;
	if (bb->shadow.point_set != state->point_set)
		differs = 1;
	if (planes->needs)
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((planes->needs & (1u << stage)) &&
				memcmp(bb->shadow.point[stage], state->point[stage], sizeof(state->point[stage])) != 0)
				differs = 1;
	if (differs)
	{
		bb->lod_different++;
		port_plan_report_difference("a level of detail", state, lods, bb->shadow.lods);
	}
}

/* Packs the triangle's planes once for port_pixel_plan_lods_at to use
   at each pixel. The u and v vectors hold one stage per lane, and
   need_p holds one coordinate per lane. */
void port_pixel_plan_lods_triangle(struct port_pixel_plan *plan, unsigned band, struct port_lod_planes const *planes)
{
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage;
	int k, c;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		int on = (planes->stages >> stage) & 1;
		for (k = 0; k < 2; k++)
		{
			b->lod_p0[k][stage] = on ? planes->p[stage][k][0] : 0.0f;
			b->lod_p1[k][stage] = on ? planes->p[stage][k][1] : 0.0f;
			b->lod_p2[k][stage] = on ? planes->p[stage][k][2] : 0.0f;
		}
		b->lod_n0[stage] = plan->textures[stage].numbers[0];
		b->lod_n1[stage] = plan->textures[stage].numbers[1];
		if (planes->needs & (1u << stage))
			for (k = 0; k < 3; k++)
				for (c = 0; c < 4; c++)
					b->need_p[stage][k][c] = planes->p[stage][c][k];
	}
}

/* Inputs shared by the stages at one pixel. */
struct port_pixel_lod
{
	float across, down;         /* offsets from the triangle's first corner */
	float w;                    /* reciprocal of the 1/w plane at the pixel */
	struct port_plan_band *band;
	DWORD cubes;                /* mode 3 stages that need the pixel's coordinates */
};

/* Save the four coordinates of each requested stage, one per lane.
   Each lane follows port_lodc_value in order, first the value and then
   its changes in x and y. */
static inline __attribute__((always_inline)) void port_save_pixel_points(struct port_pixel_state *state,
	struct port_lod_planes const *planes, struct port_pixel_lod const *at)
{
	struct port_plan_band const *b = at->band;
	DWORD stage;
	port_vec va = port_vsplat(at->across), vd = port_vsplat(at->down), vw = port_vsplat(at->w);
	port_vec vqx = port_vsplat(planes->q[1]), vqy = port_vsplat(planes->q[2]);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_vec p, v0, v1, v2;
		if (!(planes->needs & (1u << stage)))
			continue;
		p = (b->need_p[stage][0] + b->need_p[stage][1] * va) + b->need_p[stage][2] * vd;
		v0 = p * vw;
		v1 = (b->need_p[stage][1] - v0 * vqx) * vw;
		v2 = (b->need_p[stage][2] - v0 * vqy) * vw;
		memcpy(state->point[stage][0], &v0, sizeof(v0));
		memcpy(state->point[stage][1], &v1, sizeof(v1));
		memcpy(state->point[stage][2], &v2, sizeof(v2));
	}
	state->point_set = 1;
}

/* Save the squared change in texels for each mode 3 cube map.
   port_plan_cube_rho follows port_lookup_lod_with for a single read. */
static inline __attribute__((always_inline)) void port_save_cube_rho(struct port_pixel_plan const *plan,
	struct port_pixel_state const *state, struct port_pixel_lod const *at)
{
	struct port_plan_band *b = at->band;
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (at->cubes & (1u << stage))
			b->cube_rho[stage] = port_plan_cube_rho((float const (*)[4])state->point[stage],
				plan->textures[stage].numbers[0], plan->textures[stage].numbers[1]);
}

/* Return the larger of the squared changes in texels across and down
   for each flat stage. Each lane takes the same steps in the same order
   as port_pixel_lods_at. Unused lanes read zero planes supplied by
   port_pixel_plan_lods_triangle and their results are discarded. */
static inline __attribute__((always_inline)) port_vec port_measure_flat_rho(struct port_lod_planes const *planes,
	struct port_pixel_lod const *at)
{
	struct port_plan_band const *b = at->band;
	port_vec change[2][2], ux, vx, uy, vy, across, down;
	port_vec vw = port_vsplat(at->w), vq1 = port_vsplat(planes->q[1]), vq2 = port_vsplat(planes->q[2]);
	port_vec va = port_vsplat(at->across), vd = port_vsplat(at->down);
	int k;
	for (k = 0; k < 2; k++)
	{
		port_vec p = (b->lod_p0[k] + b->lod_p1[k] * va) + b->lod_p2[k] * vd;
		port_vec t = p * vw;
		change[k][0] = (b->lod_p1[k] - t * vq1) * vw;
		change[k][1] = (b->lod_p2[k] - t * vq2) * vw;
	}
	ux = change[0][0] * b->lod_n0;
	vx = change[1][0] * b->lod_n1;
	uy = change[0][1] * b->lod_n0;
	vy = change[1][1] * b->lod_n1;
	across = ux * ux + vx * vx;
	down = uy * uy + vy * vy;
	return port_vselect(across > down, across, down);
}

/* Save each flat stage's level and each cube map's half log2(rho).
   Cube maps have no flat planes in planes->stages, so their lanes
   can share the flat stages' vector logarithm. */
static inline __attribute__((always_inline)) void port_store_stage_levels(struct port_pixel_plan const *plan,
	struct port_lod_planes const *planes, struct port_pixel_lod const *at, float lods[PORT_TEXTURE_STAGES])
{
	struct port_plan_band *b = at->band;
	DWORD stage, cubes = at->cubes;
	if (planes->stages)
	{
		port_vec rho = port_measure_flat_rho(planes, at), half;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				rho[stage] = b->cube_rho[stage];
		half = port_vsplat(0.5f) * port_vlog2(rho);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (planes->stages & (1u << stage))
				lods[stage] = port_stage_lod(rho[stage], half[stage], plan->textures[stage].numbers);
			else if (cubes & (1u << stage))
				b->cube_half[stage] = half[stage];
	}
	else
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				b->cube_half[stage] = 0.5f * port_log2(b->cube_rho[stage]);
}

/* Compute the texture levels and coordinates the plan needs at one pixel. */
void port_pixel_plan_lods_at(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state,
	struct port_lod_planes const *planes, float column, float row, float lods[PORT_TEXTURE_STAGES])
{
	struct port_pixel_lod at;
	at.across = column - planes->q[3];
	at.down = row - planes->q[4];
	at.w = 1.0f / ((planes->q[0] + planes->q[1] * at.across) + planes->q[2] * at.down);
	at.band = &port_plan_bands[band];
	at.cubes = plan->cube_lods & planes->needs;
	state->point_set = 0;
	if (planes->needs)
	{
		port_save_pixel_points(state, planes, &at);
		port_save_cube_rho(plan, state, &at);
	}
	port_store_stage_levels(plan, planes, &at, lods);
	if (plan->check)
		port_plan_lods_check(band, state, planes, column, row, lods);
}

/* ---- a span's levels of detail at once, a pixel a lane ----

   port_pixel_plan_lods_at processes four stages of one pixel together.
   Here each vector holds four pixels of one stage, so even a draw with
   only one stage can use all four lanes.

   port_pixel_plan_span_wait saves each pixel's inputs. At four pixels
   or the end of the row, port_pixel_plan_span_lods computes the flat
   stages' levels and the mode 3 cube maps' rho and half log2(rho).
   It computes the coordinates and their changes one pixel at a time,
   as port_pixel_plan_lods_at does. Unused lanes repeat the first pixel.

   With those values in place, port_pixel_plan_span_pixel reads each
   pixel's textures in turn. The combiners then run on the whole span. */

/* graphics_lod.h's steps with each value a vector of four pixels and
   each condition a vector of lane masks (all bits set where it holds);
   port_lodv_cube_rho is the one taken here */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#undef LOD_T
#undef LOD_B
#undef LOD_FN
#undef LOD_CONST
#undef LOD_OVER
#undef LOD_ABS
#undef LOD_AND
#undef LOD_SEL
#define LOD_T port_vec
#define LOD_B port_ivec
#define LOD_FN(name) port_lodv_##name
#define LOD_CONST(x) port_vsplat(x)
#define LOD_OVER(a) (port_vsplat(1.0f) / (a))
#define LOD_ABS(a) ((port_vec)((port_ivec)(a) & 0x7fffffff))
#define LOD_AND(a, b) ((a) & (b))
#define LOD_SEL(condition, a, b) port_vselect((condition), (a), (b))
#include "graphics_lod.h"
#pragma GCC diagnostic pop

/* Apply port_stage_lod to four pixels of one stage. rho is the squared
   change in texels and half is half its base 2 logarithm when needed.
   port_stage_lod_numbers supplies the sampler settings in numbers.
   A result of 0.25 selects level 0 with the minifying filter,
   blended with level 1 where linear mip filtering applies. */
static inline __attribute__((always_inline)) port_vec port_stage_vlod(port_vec rho, port_vec half,
	float const numbers[8])
{
	port_vec zero = port_vsplat(0.0f), quarter = port_vsplat(0.25f), exact = half + port_vsplat(numbers[2]);
	port_vec last, largest, x, whole, nearest;
	port_ivec minified, small;
	if (numbers[6] > 0.5f)
		minified = (port_ivec){ -1, -1, -1, -1 };
	else if (numbers[2] != 0.0f)
		minified = exact > zero;
	else
		minified = rho > port_vsplat(1.0f);
	if (!(numbers[5] > 0.5f))
		return port_vselect(minified, quarter, zero);
	last = port_vsplat(numbers[3]);
	largest = port_vsplat(numbers[4]);
	exact = port_vselect(exact < last, exact, last);
	exact = port_vselect(exact < largest, largest, exact);
	if (numbers[7] > 0.5f)
		return port_vselect(minified, exact, zero);
	/* Round to the nearest level. Truncating x gives the same result
	   as floor wherever the result can reach 1. Smaller results all
	   select level 0. Outside (-2^23, 2^23), finite floats are already
	   whole. Pass zero to the integer conversion in those lanes and
	   in lanes with a NaN, then restore x. */
	x = exact + port_vsplat(0.5f);
	small = (x < port_vsplat(8388608.0f)) & (x > port_vsplat(-8388608.0f));
	whole = __builtin_convertvector(__builtin_convertvector(port_vselect(small, x, zero), port_ivec), port_vec);
	nearest = port_vselect(small, whole, x);
	return port_vselect(minified, port_vselect(nearest >= port_vsplat(1.0f), nearest, quarter), zero);
}

void port_pixel_plan_span_wait(unsigned band, unsigned lane, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog)
{
	struct port_plan_wait *w = &port_plan_waits[band];
	memcpy(w->diffuse[lane], diffuse, sizeof(w->diffuse[lane]));
	memcpy(w->specular[lane], specular, sizeof(w->specular[lane]));
	memcpy(w->texture[lane], texture, sizeof(w->texture[lane]));
	w->fog[lane] = fog;
}

/* where a span's pixels lie, a pixel a lane (the first pixel in each lane past the
   span's end) */
struct port_span_place
{
	port_vec across, down;      /* their distance from the triangle's first corner */
	port_vec w;                 /* one over the plane of 1/w there */
	port_vec qx, qy;            /* that plane's change across and down */
	port_ivec live;             /* the lanes that hold a pixel of the span */
};

static inline __attribute__((always_inline)) struct port_span_place port_span_place_of(
	struct port_lod_planes const *planes,
	unsigned lanes, long const columns[], long row)
{
	struct port_span_place at;
	port_ivec column_bits;
	unsigned lane;
	/* Repeat the first column in unused lanes before converting to float. */
	for (lane = 0; lane < PORT_SPAN; lane++)
		column_bits[lane] = (int)columns[lane < lanes ? lane : 0];
	at.across = __builtin_convertvector(column_bits, port_vec) - port_vsplat(planes->q[3]);
	at.down = port_vsplat((float)row - planes->q[4]);
	at.qx = port_vsplat(planes->q[1]);
	at.qy = port_vsplat(planes->q[2]);
	at.w = port_vsplat(1.0f) / ((port_vsplat(planes->q[0]) + at.qx * at.across) + at.qy * at.down);
	at.live = (port_ivec){ -1, lanes > 1 ? -1 : 0, lanes > 2 ? -1 : 0, lanes > 3 ? -1 : 0 };
	return at;
}

/* The next three functions return masks that flag NaNs. The caller
   repeats the whole span pixel by pixel if any bit is set. */

/* Save the coordinates and their changes across and down for each
   stage in planes->needs. Here a lane holds one coordinate. */
static inline __attribute__((always_inline)) port_ivec port_span_points(struct port_plan_band const *b,
	struct port_plan_wait *w, struct port_lod_planes const *planes, struct port_span_place const *at, unsigned lanes)
{
	port_ivec odd = { 0, 0, 0, 0 };
	unsigned lane;
	DWORD stage;
	if (planes->needs)
		for (lane = 0; lane < lanes; lane++)
		{
			port_vec const across = port_vsplat(at->across[lane]), over = port_vsplat(at->w[lane]);
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				port_vec p, v0, v1, v2;
				if (!(planes->needs & (1u << stage)))
					continue;
				p = (b->need_p[stage][0] + b->need_p[stage][1] * across) + b->need_p[stage][2] * at->down;
				v0 = p * over;
				v1 = (b->need_p[stage][1] - v0 * at->qx) * over;
				v2 = (b->need_p[stage][2] - v0 * at->qy) * over;
				w->point[lane][stage][0] = v0;
				w->point[lane][stage][1] = v1;
				w->point[lane][stage][2] = v2;
				odd |= (v0 != v0) | (v1 != v1) | (v2 != v2);
			}
		}
	return odd;
}

/* Transpose the directions and their changes so each lane holds one
   pixel. Store the cube map's rho and half log2(rho) for each pixel. */
static inline __attribute__((always_inline)) port_ivec port_span_cube(struct port_plan_wait const *w, DWORD stage,
	float const numbers[8], port_ivec live, unsigned lanes, float cube_rho[PORT_SPAN], float cube_half[PORT_SPAN])
{
	port_vec in[4], turned[4], d[3][3], rho, half;
	unsigned lane;
	int k, c;
	for (k = 0; k < 3; k++)
	{
		for (lane = 0; lane < PORT_SPAN; lane++)
			in[lane] = w->point[lane < lanes ? lane : 0][stage][k];
		port_span_turn(in, turned);
		for (c = 0; c < 3; c++)
			d[k][c] = turned[c];
	}
	rho = port_lodv_cube_rho((port_vec const (*)[3])d, port_vsplat(numbers[0]), port_vsplat(numbers[1]));
	half = port_vsplat(0.5f) * port_vlog2(rho);
	memcpy(cube_rho, &rho, sizeof(rho));
	memcpy(cube_half, &half, sizeof(half));
	return (rho != rho) & live;
}

/* Compute one flat stage's level for four pixels. The first two rows
   of plane describe u/w and v/w. */
static inline __attribute__((always_inline)) port_ivec port_span_flat(float const plane[][3], float const numbers[8],
	struct port_span_place const *at, float lods[PORT_SPAN])
{
	port_vec change[2][2], ux, vx, uy, vy, a, b, rho, half = port_vsplat(0.0f), lod;
	int k;
	for (k = 0; k < 2; k++)
	{
		port_vec const p1 = port_vsplat(plane[k][1]), p2 = port_vsplat(plane[k][2]);
		port_vec const t = ((port_vsplat(plane[k][0]) + p1 * at->across) + p2 * at->down) * at->w;
		change[k][0] = (p1 - t * at->qx) * at->w;
		change[k][1] = (p2 - t * at->qy) * at->w;
	}
	ux = change[0][0] * port_vsplat(numbers[0]);
	vx = change[1][0] * port_vsplat(numbers[1]);
	uy = change[0][1] * port_vsplat(numbers[0]);
	vy = change[1][1] * port_vsplat(numbers[1]);
	a = ux * ux + vx * vx;
	b = uy * uy + vy * vy;
	rho = port_vselect(a > b, a, b);
	/* the logarithm only where the stage's rule reads it: a stage that reads its
	   levels, or one that has a bias and is not minified always (otherwise
	   port_stage_lod's value comes from rho alone, whatever the half it is
	   given) */
	if (numbers[5] > 0.5f || (!(numbers[6] > 0.5f) && numbers[2] != 0.0f))
		half = port_vsplat(0.5f) * port_vlog2(rho);
	lod = port_stage_vlod(rho, half, numbers);
	memcpy(lods, &lod, sizeof(lod));
	return (rho != rho) & at->live;
}

/* Calculates a span's flat texture levels, cube map level inputs and texture coordinates with their changes. Returns
   zero for a NaN in a live pixel's saved coordinates, saved changes or rho so the caller retries pixel by pixel. The
   compiler can swap operands of a sum or product, changing which of two NaNs survives.
   A NaN propagates to a checked value unless the comparison between the two directions discards it.
   Both paths make that comparison the same way, so a discarded NaN cannot change the result. */
static int port_plan_span_levels(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_lod_planes const *planes, long const columns[], long row, float lods[][PORT_SPAN],
	float cube_rho[][PORT_SPAN], float cube_half[][PORT_SPAN])
{
	struct port_plan_wait *w = &port_plan_waits[band];
	struct port_span_place const at = port_span_place_of(planes, lanes, columns, row);
	DWORD const cubes = plan->cube_lods & planes->needs;
	port_ivec odd = port_span_points(&port_plan_bands[band], w, planes, &at, lanes);
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (cubes & (1u << stage))
			odd |= port_span_cube(w, stage, plan->textures[stage].numbers, at.live, lanes, cube_rho[stage], cube_half[stage]);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (planes->stages & (1u << stage))
			odd |= port_span_flat(planes->p[stage], plan->textures[stage].numbers, &at, lods[stage]);
	return !(odd[0] | odd[1] | odd[2] | odd[3]);
}

void port_pixel_plan_span_lods(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, long const columns[], long row)
{
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage, cubes = plan->cube_lods & planes->needs;
	float lods[PORT_TEXTURE_STAGES][PORT_SPAN], cube_rho[PORT_TEXTURE_STAGES][PORT_SPAN];
	float cube_half[PORT_TEXTURE_STAGES][PORT_SPAN];
	struct port_plan_wait *w = &port_plan_waits[band];
	unsigned lane;
	w->spans++;
	if (!port_plan_span_levels(plan, band, lanes, planes, columns, row, lods, cube_rho, cube_half))
	{
		/* a value that is NaN: pixel by pixel */
		w->redone++;
		for (lane = 0; lane < lanes; lane++)
		{
			port_pixel_plan_lods_at(plan, band, state, planes, (float)columns[lane], (float)row, state->lods);
			port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
				(float const (*)[4])w->texture[lane], w->fog[lane]);
		}
		return;
	}
	/* each pixel in its turn: its levels and places where
	   port_pixel_plan_lods_at leaves them, then its textures */
	for (lane = 0; lane < lanes; lane++)
	{
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			if (planes->stages & (1u << stage))
				state->lods[stage] = lods[stage][lane];
			if (cubes & (1u << stage))
			{
				b->cube_rho[stage] = cube_rho[stage][lane];
				b->cube_half[stage] = cube_half[stage][lane];
			}
		}
		state->point_set = 0;
		if (planes->needs)
		{
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				if (planes->needs & (1u << stage))
					memcpy(state->point[stage], w->point[lane][stage], sizeof(state->point[stage]));
			state->point_set = 1;
		}
		if (plan->check)
			port_plan_lods_check(band, state, planes, (float)columns[lane], (float)row, state->lods);
		port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
			(float const (*)[4])w->texture[lane], w->fog[lane]);
	}
}

/* ---- level 0 for a whole box of pixels ---- */

static inline __attribute__((always_inline)) float port_most(float a, float b)
{
	return a > b ? a : b;
}

static inline __attribute__((always_inline)) float port_size(float a)
{
	return __builtin_fabsf(a);
}

/* Return 1 if the cube map's squared change in texels stays within the limit (most) both across and
   down throughout the box. For a face coordinate u/a, a is the largest absolute direction component, so
   the change is bounded by (|u'| + |a'|) / a. The largest component change bounds |a'| for both
   face coordinates. The largest of the three minimum absolute component values bounds a from below.
   A component that crosses zero contributes no positive lower bound. */
static int port_cube_near(float const p[4][3], float const q[3], float const x[2], float const y[2], float far_x,
	float far_y, float over, float k, float half, float most)
{
	__m128 const sizes = _mm_castsi128_ps(_mm_setr_epi32(0x7fffffff, 0x7fffffff, 0x7fffffff, 0));
	__m128 p0 = _mm_setr_ps(p[0][0], p[1][0], p[2][0], 0.0f), p1 = _mm_setr_ps(p[0][1], p[1][1], p[2][1], 0.0f);
	__m128 p2 = _mm_setr_ps(p[0][2], p[1][2], p[2][2], 0.0f), overs = _mm_set1_ps(over), ks = _mm_set1_ps(k);
	__m128 q1 = _mm_set1_ps(q[1]), q2 = _mm_set1_ps(q[2]), sq1 = _mm_and_ps(q1, sizes), sq2 = _mm_and_ps(q2, sizes);
	__m128 x0 = _mm_mul_ps(p1, _mm_set1_ps(x[0])), x1 = _mm_mul_ps(p1, _mm_set1_ps(x[1]));
	__m128 at_y0 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[0]))),
		at_y1 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[1])));
	__m128 at_x0 = _mm_add_ps(p0, x0), at_x1 = _mm_add_ps(p0, x1);
	__m128 a = _mm_add_ps(at_y0, x0), b = _mm_add_ps(at_y0, x1), c = _mm_add_ps(at_y1, x0), d = _mm_add_ps(at_y1, x1);
	__m128 low = _mm_min_ps(_mm_min_ps(a, b), _mm_min_ps(c, d)), high = _mm_max_ps(_mm_max_ps(a, b), _mm_max_ps(c, d));
	__m128 size1 = _mm_and_ps(p1, sizes), size2 = _mm_and_ps(p2, sizes), far, part, across, down;
	float __attribute__((aligned(16))) l[4], s[2][4];
	float least, bound;
	int i;
	far = _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, sizes), _mm_mul_ps(size1, _mm_set1_ps(far_x))),
		_mm_mul_ps(size2, _mm_set1_ps(far_y)));
	/* each part's least size over w, less what rounding can take */
	part = _mm_sub_ps(_mm_max_ps(low, _mm_sub_ps(_mm_setzero_ps(), high)), _mm_mul_ps(far, _mm_set1_ps(2e-6f)));
	_mm_store_ps(l, part);
	least = port_most(port_most(l[0], l[1]), l[2]);
	if (!(least > 0.0f))
		return 0;
	/* the parts' changes, by the flat stages' steps below */
	across = _mm_max_ps(
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p1, _mm_set1_ps(q[0] + q[2] * y[0])), _mm_mul_ps(q1, at_y0)), sizes),
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p1, _mm_set1_ps(q[0] + q[2] * y[1])), _mm_mul_ps(q1, at_y1)), sizes));
	down = _mm_max_ps(
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p2, _mm_set1_ps(q[0] + q[1] * x[0])), _mm_mul_ps(q2, at_x0)), sizes),
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p2, _mm_set1_ps(q[0] + q[1] * x[1])), _mm_mul_ps(q2, at_x1)), sizes));
	far = _mm_mul_ps(far, overs);
	across = _mm_add_ps(_mm_mul_ps(across, overs), _mm_mul_ps(ks, _mm_add_ps(size1, _mm_mul_ps(far, sq1))));
	down = _mm_add_ps(_mm_mul_ps(down, overs), _mm_mul_ps(ks, _mm_add_ps(size2, _mm_mul_ps(far, sq2))));
	_mm_store_ps(s[0], across);
	_mm_store_ps(s[1], down);
	/* (one over w at the pixel divides both, and so leaves the quotient) */
	bound = half * 1.00001f / least;
	bound *= bound;
	for (i = 0; i < 2; i++)
	{
		float largest = port_most(port_most(s[i][0], s[i][1]), s[i][2]), sum = s[i][0] + s[i][1] + s[i][2];
		float squares = s[i][0] * s[i][0] + s[i][1] * s[i][1] + s[i][2] * s[i][2];
		if (!((squares + largest * (2.0f * sum - largest)) * bound <= most))
			return 0;
	}
	return 1;
}

/* Returns a mask of stages that can use level 0 throughout the box,
   inclusive of its edges. Either the level makes no difference
   (any_level) or the bound rules out minification. Flat stages use
   bit stage and cube maps use bit stage + PORT_LOD_NEAR_CUBES.
   A clear bit leaves the decision to the per-pixel calculation.

   The bound is on the changes in a texture coordinate P/Q over the box,
   where Q is the plane of 1/w. The change across is (p1 Q - q1 P) / Q^2.
   Its numerator is independent of the column, so its greatest magnitude
   is on the top or bottom row. For the change down it is on the left or
   right column. Q reaches its minimum at a corner. The factor k allows
   for rounding. */
DWORD port_pixel_plan_near(struct port_pixel_plan const *plan, struct port_lod_planes const *planes,
	long left, long right,
	long top, long bottom)
{
	float const *q = planes->q, rounds = 1e-6f;
	float x0 = (float)left - q[3], x1 = (float)right - q[3], y0 = (float)top - q[4], y1 = (float)bottom - q[4];
	float far_x = port_most(port_size(x0), port_size(x1)), far_y = port_most(port_size(y0), port_size(y1));
	float at_y0 = q[0] + q[2] * y0, at_y1 = q[0] + q[2] * y1, at_x0 = q[0] + q[1] * x0, at_x1 = q[0] + q[1] * x1;
	float whole = port_size(q[0]) + port_size(q[1]) * far_x + port_size(q[2]) * far_y;
	float least = -port_most(port_most(-(at_y0 + q[1] * x0), -(at_y0 + q[1] * x1)),
		port_most(-(at_y1 + q[1] * x0), -(at_y1 + q[1] * x1))) - rounds * whole;
	float over;
	/* a lane: u's change across, v's, u's change down, v's */
	__m128 const sizes = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff));
	__m128 along, at0, at1, d0, d1, far1, far2, overs, k;
	DWORD stage, near = 0, cubes = plan->cube_lods & planes->needs;
	if (plan->wide == 2 || !(planes->stages | cubes) || !(least > 0.0f))
		return 0;
	over = 1.0f / least;
	overs = _mm_set1_ps(over);
	k = _mm_set1_ps(4.0f * rounds * whole * over);
	along = _mm_setr_ps(q[1], q[1], q[2], q[2]);
	at0 = _mm_setr_ps(at_y0, at_y0, at_x0, at_x0);
	at1 = _mm_setr_ps(at_y1, at_y1, at_x1, at_x1);
	d0 = _mm_setr_ps(y0, y0, x0, x0);
	d1 = _mm_setr_ps(y1, y1, x1, x1);
	far1 = _mm_setr_ps(far_x, far_x, far_y, far_y);
	far2 = _mm_setr_ps(far_y, far_y, far_x, far_x);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture const *t = &plan->textures[stage];
		if (cubes & (1u << stage))
		{
			float const x[2] = { x0, x1 }, y[2] = { y0, y1 };
			if (t->any_level || (t->near_most > 0.0f && port_cube_near(planes->p[stage], q, x, y, far_x, far_y, over,
				4.0f * rounds * whole * over, 0.5f * port_most(t->numbers[0], t->numbers[1]), t->near_most)))
				near |= 1u << (stage + PORT_LOD_NEAR_CUBES);
			continue;
		}
		if (!(planes->stages & (1u << stage)))
			continue;
		if (!t->any_level)
		{
			/* u's three numbers and v's: at the corner, along the lane's
			   way (P1) and the other way (P2) */
			__m128 u = _mm_loadu_ps(planes->p[stage][0]), v = _mm_loadu_ps(planes->p[stage][1]);
			__m128 low = _mm_unpacklo_ps(u, v), high = _mm_unpackhi_ps(u, v);
			__m128 p0 = _mm_movelh_ps(low, low), p1 = _mm_shuffle_ps(low, high, _MM_SHUFFLE(1, 0, 3, 2));
			__m128 p2 = _mm_shuffle_ps(high, low, _MM_SHUFFLE(3, 2, 1, 0)), far_t, change0, change1, change;
			if (!(t->near_most > 0.0f))
				continue;
			far_t = _mm_mul_ps(overs, _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, sizes), _mm_mul_ps(_mm_and_ps(p1, sizes), far1)),
				_mm_mul_ps(_mm_and_ps(p2, sizes), far2)));
			change0 = _mm_sub_ps(_mm_mul_ps(p1, at0), _mm_mul_ps(along, _mm_add_ps(p0, _mm_mul_ps(p2, d0))));
			change1 = _mm_sub_ps(_mm_mul_ps(p1, at1), _mm_mul_ps(along, _mm_add_ps(p0, _mm_mul_ps(p2, d1))));
			change = _mm_mul_ps(_mm_max_ps(_mm_and_ps(change0, sizes), _mm_and_ps(change1, sizes)), overs);
			change = _mm_add_ps(change, _mm_mul_ps(k, _mm_add_ps(_mm_and_ps(p1, sizes),
				_mm_mul_ps(far_t, _mm_and_ps(along, sizes)))));
			change = _mm_mul_ps(_mm_mul_ps(change, overs),
				_mm_setr_ps(t->numbers[0], t->numbers[1], t->numbers[0], t->numbers[1]));
			change = _mm_mul_ps(change, change);
			/* across and down, each u's square plus v's */
			change = _mm_add_ps(change, _mm_shuffle_ps(change, change, _MM_SHUFFLE(2, 3, 0, 1)));
			if (_mm_movemask_ps(_mm_cmple_ps(change, _mm_set1_ps(t->near_most))) != 15)
				continue;
		}
		near |= 1u << stage;
	}
	return near;
}
