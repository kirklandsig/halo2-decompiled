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

/* the plan's check of a pixel's levels of detail and places for a span's
   pixels (port_pixel_plan_lods_at has its own written out): the
   interpreter's steps (port_pixel_lods_at) on its own copy of the state,
   compared bit for bit with what the plan left */
static void port_plan_lods_check(unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float column, float row, float const lods[PORT_TEXTURE_STAGES])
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

/* the triangle's planes set out for port_pixel_plan_lods_at once a
   triangle (graphics_raster.c calls it where it takes the triangle's
   planes), so no pixel gathers them into the vectors again */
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

void port_pixel_plan_lods_at(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state,
	struct port_lod_planes const *planes, float column, float row, float lods[PORT_TEXTURE_STAGES])
{
	float across = column - planes->q[3], down = row - planes->q[4];
	float w = 1.0f / ((planes->q[0] + planes->q[1] * across) + planes->q[2] * down);
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage, cubes = plan->cube_lods & planes->needs;
	state->point_set = 0;
	/* port_lodc_value's steps on a stage's four coordinates at once, a
	   coordinate a lane (each lane the same steps on the same numbers in
	   the same order: the value, then its changes in x and in y) */
	if (planes->needs)
	{
		port_vec va = port_vsplat(across), vd = port_vsplat(down), vw = port_vsplat(w);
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
		/* each cube map stage's rho from those coordinates (port_plan_cube_rho:
	   port_lookup_lod_with's for mode 3), worked out here so that its
	   logarithm takes the stage's own lane below, which no flat stage
	   uses */
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				b->cube_rho[stage] = port_plan_cube_rho((float const (*)[4])state->point[stage],
					plan->textures[stage].numbers[0], plan->textures[stage].numbers[1]);
	}
	/* the stages side by side, a stage a lane: each lane takes the steps
	   port_pixel_lods_at takes for the stage alone, on the same values in
	   the same order; a stage the triangle has no planes for reads planes
	   of 0 and is not kept */
	if (planes->stages)
	{
		port_vec change[2][2], ux, vx, uy, vy, a, b2, rho, half;
		port_vec vw = port_vsplat(w), vq1 = port_vsplat(planes->q[1]), vq2 = port_vsplat(planes->q[2]);
		port_vec va = port_vsplat(across), vd = port_vsplat(down);
		int k;
		/* the planes as the triangle's setting out left them
		   (port_pixel_plan_lods_triangle) */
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
		a = ux * ux + vx * vx;
		b2 = uy * uy + vy * vy;
		rho = port_vselect(a > b2, a, b2);
		/* a cube map stage's rho in its own lane (a stage that looks up has no
		   flat planes: planes->stages leaves it out), so one logarithm
		   serves both; each lane's steps are port_log2's */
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
	if (plan->check)
	{
		struct port_plan_band *bb = &port_plan_bands[band];
		int differs = 0;
		/* the interpreter's steps on its own copy of the state */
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
}

/* ---- a span's levels of detail at once, a pixel a lane ----

   port_pixel_plan_lods_at works out one pixel's levels with its stages
   side by side (a stage a lane), and the pixel's textures are read right
   after. Here graphics_raster.c gives each pixel of a span to
   port_pixel_plan_span_wait, which keeps its inputs and reads nothing;
   when the span's last pixel has come, or its row ends,
   port_pixel_plan_span_lods works out the levels of all its pixels at
   once, a pixel a lane:
     - each flat stage: its planes over w, rho, the logarithm and the
       stage's rule (port_stage_lod's steps on each lane);
     - each cube map stage that reads at its own coordinates (mode 3): its
       rho (graphics_lod.h's cube_rho, compiled once more with each step
       on four pixels) and the logarithm;
     - the coordinates the dot-product and cube map reads need, pixel by
       pixel as port_pixel_plan_lods_at works them out.
   Each lane takes the steps its pixel took alone, on the same numbers in
   the same order, so each level is the same number. Then each pixel's
   textures are read in the pixel's turn (port_pixel_plan_span_pixel),
   with its own levels and places, and the span goes on to its
   combiners. A span of fewer pixels fills its other lanes with its first
   pixel's, worked out and never kept. A draw with only one stage pays a
   quarter of the steps a pixel; one with four, the
   same, without the per-pixel rule's branches. */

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

/* port_stage_lod's steps on four pixels of one stage: the stage's numbers
   choose the same branch for every lane, and each pixel's own values
   choose among the outcomes lane by lane */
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
	/* port_floorf's value wherever it can be 1 or more: within 2^23 of 0
	   the truncation (the same whole number for 1 or more, and below 1
	   for anything below 1), the number itself elsewhere (whole already,
	   or not a number, which is not 1 or more either way); the lanes
	   outside are converted as 0, never as themselves */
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

static inline __attribute__((always_inline)) struct port_span_place port_span_place_of(struct port_lod_planes const *planes,
	unsigned lanes, long const columns[], long row)
{
	struct port_span_place at;
	port_ivec column_bits;
	unsigned lane;
	/* (each column as the raster stage hands it over: a float of it) */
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

/* Each of the next three gives a bit set in some lane where one of its numbers is
   none. */

/* the coordinates the dot-product and cube map reads need, into the waiting span:
   port_pixel_plan_lods_at's steps pixel by pixel, a coordinate a lane */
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

/* a cube map stage's rho and its logarithm, from the coordinates just worked out,
   turned to a coordinate a vector */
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

/* a flat stage's level: port_pixel_plan_lods_at's steps for its lane, in each of
   the four. PLANE: its two coordinates' */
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
	   port_stage_lod's value comes from rho alone, and the half it is given goes
	   unread) */
	if (numbers[5] > 0.5f || (!(numbers[6] > 0.5f) && numbers[2] != 0.0f))
		half = port_vsplat(0.5f) * port_vlog2(rho);
	lod = port_stage_vlod(rho, half, numbers);
	memcpy(lods, &lod, sizeof(lod));
	return (rho != rho) & at->live;
}

/* the span's levels: lods[stage] for each flat stage, cube_rho[stage]
   and cube_half[stage] for each cube map stage, a pixel a lane; and
   each pixel's coordinates for the reads that need them, into the band's
   waiting span. 1 when every rho and every coordinate of the span's
   pixels is a number; 0 when one is not.

   Why that test makes the span exact: a sum or a product of two numbers
   is the same number whichever operand comes first, and each lane takes
   its pixel's steps on its pixel's numbers. Only where both operands are
   not numbers does the order count (the first one's is kept), and the
   port's C build orders each function's operands its own way. A value
   that is not a number in any step reaches the rho or the coordinate it
   goes into (a select between the two directions' sizes keeps the larger
   by a test, and the test is the same in both), so when none of them is
   not a number, none of the steps had one either way, and every kept
   value is the same bits as port_pixel_plan_lods_at's. When one is not,
   port_pixel_plan_span_lods does the span pixel by pixel with
   port_pixel_plan_lods_at itself. */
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
		/* a value that is not a number: pixel by pixel */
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

/* the stages of PLANES (a bit each) whose level of detail is 0 at every
   pixel of columns LEFT to RIGHT and rows TOP to BOTTOM: no pixel there is
   minified, by a bound on the changes PORT_W(lods) would work out at each.
   With P and Q a coordinate's plane and the plane of 1/w, a coordinate's
   change across is (p1 Q - q1 P) / Q^2; its numerator does not depend on
   the column, so its largest is at the top or the bottom row, and Q's
   least is at a corner (the change down the same way, by columns). K
   bounds what the steps' rounding, whichever way the unit rounds, can add
   to either; a number that is not one fails the tests, and its stage
   stays. The cube map stages of PLANES->needs likewise (most of their
   levels come to 0), their bits PORT_LOD_NEAR_CUBES further up */

/* a cube map stage's: with d the direction, its place on a face is u / a
   (a the largest part's size, so the place is 1 at most), and the place's
   change (u' - place a') / a, at most (|u'| + |a'|) / a. Of the three
   parts' changes the sum of the two squares is largest with the largest
   change as a'. The least a is the largest of the parts' least sizes; a
   part that changes its sign in the box has none */
static int port_cube_near(float const p[4][3], float const q[3], float const x[2], float const y[2], float far_x,
	float far_y, float over, float k, float half, float most)
{
	__m128 const sizes = _mm_castsi128_ps(_mm_setr_epi32(0x7fffffff, 0x7fffffff, 0x7fffffff, 0));
	__m128 p0 = _mm_setr_ps(p[0][0], p[1][0], p[2][0], 0.0f), p1 = _mm_setr_ps(p[0][1], p[1][1], p[2][1], 0.0f);
	__m128 p2 = _mm_setr_ps(p[0][2], p[1][2], p[2][2], 0.0f), overs = _mm_set1_ps(over), ks = _mm_set1_ps(k);
	__m128 q1 = _mm_set1_ps(q[1]), q2 = _mm_set1_ps(q[2]), sq1 = _mm_and_ps(q1, sizes), sq2 = _mm_and_ps(q2, sizes);
	__m128 x0 = _mm_mul_ps(p1, _mm_set1_ps(x[0])), x1 = _mm_mul_ps(p1, _mm_set1_ps(x[1]));
	__m128 at_y0 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[0]))), at_y1 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[1])));
	__m128 at_x0 = _mm_add_ps(p0, x0), at_x1 = _mm_add_ps(p0, x1);
	__m128 a = _mm_add_ps(at_y0, x0), b = _mm_add_ps(at_y0, x1), c = _mm_add_ps(at_y1, x0), d = _mm_add_ps(at_y1, x1);
	__m128 low = _mm_min_ps(_mm_min_ps(a, b), _mm_min_ps(c, d)), high = _mm_max_ps(_mm_max_ps(a, b), _mm_max_ps(c, d));
	__m128 size1 = _mm_and_ps(p1, sizes), size2 = _mm_and_ps(p2, sizes), far, part, across, down;
	float __attribute__((aligned(16))) l[4], s[2][4];
	float least, bound;
	int i;
	far = _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, sizes), _mm_mul_ps(size1, _mm_set1_ps(far_x))), _mm_mul_ps(size2, _mm_set1_ps(far_y)));
	/* each part's least size over w, less what rounding can take */
	part = _mm_sub_ps(_mm_max_ps(low, _mm_sub_ps(_mm_setzero_ps(), high)), _mm_mul_ps(far, _mm_set1_ps(2e-6f)));
	_mm_store_ps(l, part);
	least = port_most(port_most(l[0], l[1]), l[2]);
	if (!(least > 0.0f))
		return 0;
	/* the parts' changes, by the flat stages' steps above */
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

DWORD port_pixel_plan_near(struct port_pixel_plan const *plan, struct port_lod_planes const *planes, long left, long right,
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
