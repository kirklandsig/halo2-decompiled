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

/* Use the same vector arithmetic as the four-pixel texture reader. */
#define PORT_WIDE_LANES 4
#include "graphics_lanes.h"
#define PORT_PLAN_LEVEL_MATH_ONLY
#include "graphics_pixel_lanes_levels.h"
#undef PORT_PLAN_LEVEL_MATH_ONLY
#undef PORT_WIDE_LANES

/* Compare the pixel's levels, coordinates and changes bit for bit with
   the plain way's results on its own copy of the state. */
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

/* Pack the triangle's planes for the band's pixel and span calculations.
   The u and v vectors hold one stage per lane. Each vector in need_p
   holds one coordinate per lane. The plain rasterizer packs the planes
   once per triangle in the band. port_wide_alone packs them for each
   group of pixels it handles when it has planes. */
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
		b->lod_n0[stage] = plan->textures[stage].numbers[PORT_LOD_U_SCALE];
		b->lod_n1[stage] = plan->textures[stage].numbers[PORT_LOD_V_SCALE];
		if (planes->needs & (1u << stage))
			for (k = 0; k < 3; k++)
				for (c = 0; c < 4; c++)
					b->need_p[stage][k][c] = planes->p[stage][c][k];
	}
}

/* Save the four coordinates of each requested stage, one per lane.
   Each lane follows port_lodc_value in order, first the value and then
   its changes in x and y. */
static inline __attribute__((always_inline)) void port_save_pixel_points(struct port_pixel_state *state,
	struct port_lod_planes const *planes, struct port_plan_band const *b, struct port_wide4_lod_place const *at)
{
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_wide4_coordinate c;
		if (!(planes->needs & (1u << stage)))
			continue;
		c = port_wide4_evaluate_coordinate(at, b->need_p[stage][0], b->need_p[stage][1], b->need_p[stage][2]);
		memcpy(state->point[stage][0], &c.value, sizeof(c.value));
		memcpy(state->point[stage][1], &c.dx, sizeof(c.dx));
		memcpy(state->point[stage][2], &c.dy, sizeof(c.dy));
	}
	state->point_set = 1;
}

/* Return the larger of the squared changes in texels across and down
   for each flat stage. A flat stage is one in planes->stages: its level
   comes from the changes of its own u and v, not from a direction in a
   cube map or from dot products. Each lane takes the same steps in the same order
   as port_pixel_lods_at. Unused lanes read zero planes supplied by
   port_pixel_plan_lods_triangle and their results are discarded. */
static inline __attribute__((always_inline)) port_vec port_measure_flat_rho(struct port_plan_band const *b,
	struct port_wide4_lod_place const *at)
{
	struct port_wide4_footprint f;
	int k;
	for (k = 0; k < 2; k++)
	{
		struct port_wide4_coordinate c = port_wide4_evaluate_coordinate(at, b->lod_p0[k], b->lod_p1[k], b->lod_p2[k]);
		f.change[k][0] = c.dx;
		f.change[k][1] = c.dy;
	}
	return port_wide4_measure_steps(&f, b->lod_n0, b->lod_n1);
}

/* Save each flat stage's level. The stages share one vector logarithm, a lane each. */
static inline __attribute__((always_inline)) void port_store_stage_levels(struct port_pixel_plan const *plan,
	struct port_lod_planes const *planes, struct port_plan_band const *b,
	struct port_wide4_lod_place const *at, float lods[PORT_TEXTURE_STAGES])
{
	DWORD stage;
	if (planes->stages)
	{
		port_vec const rho = port_measure_flat_rho(b, at), half = port_vsplat(0.5f) * port_wide4_log2(rho);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (planes->stages & (1u << stage))
				lods[stage] = port_stage_lod(rho[stage], half[stage], plan->textures[stage].numbers);
	}
}

/* Compute the texture levels and coordinates the plan needs at one pixel. */
void port_pixel_plan_lods_at(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state,
	struct port_lod_planes const *planes, float column, float row, float lods[PORT_TEXTURE_STAGES])
{
	struct port_plan_band const *b = &port_plan_bands[band];
	float across = column - planes->q[3], down = row - planes->q[4];
	float w = 1.0f / ((planes->q[0] + planes->q[1] * across) + planes->q[2] * down);
	struct port_wide4_lod_place at;
	at.across = port_vsplat(across);
	at.down = port_vsplat(down);
	at.qx = port_vsplat(planes->q[1]);
	at.qy = port_vsplat(planes->q[2]);
	at.w = port_vsplat(w);
	state->point_set = 0;
	if (planes->needs)
		port_save_pixel_points(state, planes, b, &at);
	port_store_stage_levels(plan, planes, b, &at, lods);
	if (plan->check)
		port_plan_lods_check(band, state, planes, column, row, lods);
}

/* ---- a span's levels of detail at once, a pixel a lane ----

   port_pixel_plan_lods_at processes four stages of one pixel together.
   Here each vector holds four pixels of one stage, so even a draw with
   only one stage can use all four lanes.

   port_pixel_plan_span_wait saves each pixel's inputs. At four pixels
   or the end of the row, port_pixel_plan_span_lods computes the flat
   stages' levels. It computes the coordinates and their changes one pixel
   at a time, as port_pixel_plan_lods_at does. Unused lanes repeat the
   first pixel.

   With those values in place, port_pixel_plan_span_pixel reads each
   pixel's textures in turn. The combiners then run on the whole span. */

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
	struct port_wide4_lod_place pixels;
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
	at.pixels.across = __builtin_convertvector(column_bits, port_vec) - port_vsplat(planes->q[3]);
	at.pixels.down = port_vsplat((float)row - planes->q[4]);
	at.pixels.qx = port_vsplat(planes->q[1]);
	at.pixels.qy = port_vsplat(planes->q[2]);
	at.pixels.w = port_vsplat(1.0f) / ((port_vsplat(planes->q[0]) + at.pixels.qx * at.pixels.across) +
		at.pixels.qy * at.pixels.down);
	at.live = (port_ivec){ -1, lanes > 1 ? -1 : 0, lanes > 2 ? -1 : 0, lanes > 3 ? -1 : 0 };
	return at;
}

/* The next two functions return masks that flag NaNs. The caller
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
			struct port_wide4_lod_place pixel = at->pixels;
			pixel.across = port_vsplat(pixel.across[lane]);
			pixel.w = port_vsplat(pixel.w[lane]);
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				struct port_wide4_coordinate c;
				if (!(planes->needs & (1u << stage)))
					continue;
				c = port_wide4_evaluate_coordinate(&pixel, b->need_p[stage][0], b->need_p[stage][1], b->need_p[stage][2]);
				w->point[lane][stage][0] = c.value;
				w->point[lane][stage][1] = c.dx;
				w->point[lane][stage][2] = c.dy;
				odd |= (c.value != c.value) | (c.dx != c.dx) | (c.dy != c.dy);
			}
		}
	return odd;
}

/* Compute one flat stage's level for four pixels. The first two rows
   of plane describe u/w and v/w. */
static inline __attribute__((always_inline)) port_ivec port_span_flat(float const plane[][3], float const numbers[PORT_LOD_FIELDS],
	struct port_span_place const *at, float lods[PORT_SPAN])
{
	struct port_wide4_footprint f;
	port_vec rho = port_wide4_measure_flat(&at->pixels, plane, numbers, &f);
	port_vec lod = port_wide4_choose_lod(rho, numbers);
	memcpy(lods, &lod, sizeof(lod));
	return (rho != rho) & at->live;
}

/* Calculates a span's flat texture levels and the coordinates it needs with their changes. Returns zero for a NaN in a
   live pixel's saved coordinates, saved changes or rho so the caller retries pixel by pixel. The compiler can swap
   operands of a sum or product, changing which of two NaNs survives.
   A NaN propagates to a checked value unless the comparison between the two directions discards it.
   Both paths make that comparison the same way, so a discarded NaN cannot change the result. */
static int port_plan_span_levels(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_lod_planes const *planes, long const columns[], long row, float lods[][PORT_SPAN])
{
	struct port_plan_wait *w = &port_plan_waits[band];
	struct port_span_place const at = port_span_place_of(planes, lanes, columns, row);
	port_ivec odd = port_span_points(&port_plan_bands[band], w, planes, &at, lanes);
	DWORD stage;
	/* Keep one copy of the level calculation for all four stages. */
#pragma clang loop unroll(disable)
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (planes->stages & (1u << stage))
			odd |= port_span_flat(planes->p[stage], plan->textures[stage].numbers, &at, lods[stage]);
	return !(odd[0] | odd[1] | odd[2] | odd[3]);
}

/* Read one saved pixel's textures with the levels just set for its lane. */
static inline __attribute__((always_inline)) void port_span_saved_pixel(struct port_pixel_plan *plan, unsigned band,
	struct port_pixel_state const *state, struct port_plan_wait const *w, unsigned lane)
{
	port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
		w->texture[lane], w->fog[lane]);
}

void port_pixel_plan_span_lods(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, long const columns[], long row)
{
	DWORD stage;
	float lods[PORT_TEXTURE_STAGES][PORT_SPAN];
	struct port_plan_wait *w = &port_plan_waits[band];
	unsigned lane;
	w->spans++;
	if (!port_plan_span_levels(plan, band, lanes, planes, columns, row, lods))
	{
		/* a NaN: pixel by pixel */
		w->redone++;
		for (lane = 0; lane < lanes; lane++)
		{
			port_pixel_plan_lods_at(plan, band, state, planes, (float)columns[lane], (float)row, state->lods);
			port_span_saved_pixel(plan, band, state, w, lane);
		}
		return;
	}
	/* each pixel in its turn: its levels and places where
	   port_pixel_plan_lods_at leaves them, then its textures */
	for (lane = 0; lane < lanes; lane++)
	{
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (planes->stages & (1u << stage))
				state->lods[stage] = lods[stage][lane];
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
		port_span_saved_pixel(plan, band, state, w, lane);
	}
}

/* ---- level 0 for a whole box of pixels ---- */

static inline __attribute__((always_inline)) float port_most(float a, float b)
{
	return a > b ? a : b;
}

/* Return the smaller value. Take the second value on a tie or an
   unordered comparison, as port_most does. */
static inline __attribute__((always_inline)) float port_least(float a, float b)
{
	return a < b ? a : b;
}

static inline __attribute__((always_inline)) float port_size(float a)
{
	return __builtin_fabsf(a);
}

/* Return |P'Q - Q'P| at one edge of the box for each component of a cube map's direction.
   A component is P/Q: P is its plane over w (p) and Q the plane of 1/w (q). P' and Q' are their
   changes across or down one pixel (dp, dq). port_pixel_plan_near says why the edges are enough. */
static inline __attribute__((always_inline)) __m128 port_cube_change_at(__m128 dp, float q, __m128 dq, __m128 p,
	__m128 absolute_value_mask)
{
	__m128 change = _mm_sub_ps(_mm_mul_ps(dp, _mm_set1_ps(q)), _mm_mul_ps(dq, p));
	return _mm_and_ps(change, absolute_value_mask);
}

/* The box as port_cube_near takes it, in pixels relative to the plane origin.
   x and y hold the two edges each way, far_x and far_y the greatest distance each way.
   over is the reciprocal of the least 1/w in the box after subtracting a rounding margin.
   No w in the box is larger. allowance times the sizes of a change's terms is what rounding
   can add to that change. */
struct port_cube_box
{
	float x[2], y[2], far_x, far_y, over, allowance;
};

/* Return 1 if the cube map's squared change in texels stays within the stage's limit both across and
   down throughout the box. For a face coordinate u/a, a is the largest absolute direction component, so
   the change is bounded by (|u'| + |a'|) / a. The largest component change bounds |a'| for both
   face coordinates. The largest of the three minimum absolute component values bounds a from below.
   A component that crosses zero contributes no positive lower bound. */
static inline __attribute__((always_inline)) int port_cube_near(float const p[4][3], float const q[3],
	struct port_plan_texture const *t, struct port_cube_box const *box)
{
	float const *x = box->x, *y = box->y;
	float const half_face_size = 0.5f * port_most(t->numbers[PORT_LOD_U_SCALE], t->numbers[PORT_LOD_V_SCALE]);
	__m128 const absolute_value_mask = _mm_castsi128_ps(_mm_setr_epi32(0x7fffffff, 0x7fffffff, 0x7fffffff, 0));
	__m128 p0 = _mm_setr_ps(p[0][0], p[1][0], p[2][0], 0.0f), p1 = _mm_setr_ps(p[0][1], p[1][1], p[2][1], 0.0f);
	__m128 p2 = _mm_setr_ps(p[0][2], p[1][2], p[2][2], 0.0f);
	__m128 overs = _mm_set1_ps(box->over), allowance = _mm_set1_ps(box->allowance);
	__m128 q1 = _mm_set1_ps(q[1]), q2 = _mm_set1_ps(q[2]);
	__m128 size_q1 = _mm_and_ps(q1, absolute_value_mask), size_q2 = _mm_and_ps(q2, absolute_value_mask);
	__m128 x0 = _mm_mul_ps(p1, _mm_set1_ps(x[0])), x1 = _mm_mul_ps(p1, _mm_set1_ps(x[1]));
	__m128 at_y0 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[0]))),
		at_y1 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[1])));
	__m128 at_x0 = _mm_add_ps(p0, x0), at_x1 = _mm_add_ps(p0, x1);
	/* a to d: the direction's components over w at the box's four corners; then the least and the greatest of the four */
	__m128 a = _mm_add_ps(at_y0, x0), b = _mm_add_ps(at_y0, x1), c = _mm_add_ps(at_y1, x0), d = _mm_add_ps(at_y1, x1);
	__m128 low = _mm_min_ps(_mm_min_ps(a, b), _mm_min_ps(c, d)), high = _mm_max_ps(_mm_max_ps(a, b), _mm_max_ps(c, d));
	__m128 size1 = _mm_and_ps(p1, absolute_value_mask), size2 = _mm_and_ps(p2, absolute_value_mask);
	__m128 far, part, across, down;
	float __attribute__((aligned(16))) minimum_magnitudes[4], change_bounds[2][4];
	float least, bound;
	int i;
	far = _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, absolute_value_mask), _mm_mul_ps(size1, _mm_set1_ps(box->far_x))),
		_mm_mul_ps(size2, _mm_set1_ps(box->far_y)));
	/* a lower bound on each part's size over w, less a rounding margin */
	part = _mm_sub_ps(_mm_max_ps(low, _mm_sub_ps(_mm_setzero_ps(), high)), _mm_mul_ps(far, _mm_set1_ps(2e-6f)));
	_mm_store_ps(minimum_magnitudes, part);
	least = port_most(port_most(minimum_magnitudes[0], minimum_magnitudes[1]), minimum_magnitudes[2]);
	if (!(least > 0.0f))
		return 0;
	/* the parts' changes, by the flat stages' steps below */
	across = _mm_max_ps(
		port_cube_change_at(p1, q[0] + q[2] * y[0], q1, at_y0, absolute_value_mask),
		port_cube_change_at(p1, q[0] + q[2] * y[1], q1, at_y1, absolute_value_mask));
	down = _mm_max_ps(
		port_cube_change_at(p2, q[0] + q[1] * x[0], q2, at_x0, absolute_value_mask),
		port_cube_change_at(p2, q[0] + q[1] * x[1], q2, at_x1, absolute_value_mask));
	far = _mm_mul_ps(far, overs);
	across = _mm_add_ps(_mm_mul_ps(across, overs), _mm_mul_ps(allowance, _mm_add_ps(size1, _mm_mul_ps(far, size_q1))));
	down = _mm_add_ps(_mm_mul_ps(down, overs), _mm_mul_ps(allowance, _mm_add_ps(size2, _mm_mul_ps(far, size_q2))));
	_mm_store_ps(change_bounds[0], across);
	_mm_store_ps(change_bounds[1], down);
	/* The loop adds the largest change to each of the other two and sums the two squares, multiplied
	   out. That is never less than (|u'| + |a'|)^2 + (|v'| + |a'|)^2.
	   (One over w at the pixel divides both, and so leaves the quotient.) */
	bound = half_face_size * 1.00001f / least;
	bound *= bound;
	for (i = 0; i < 2; i++)
	{
		float const *change = change_bounds[i];
		float largest = port_most(port_most(change[0], change[1]), change[2]);
		float sum = change[0] + change[1] + change[2];
		float squares = change[0] * change[0] + change[1] * change[1] + change[2] * change[2];
		if (!((squares + largest * (2.0f * sum - largest)) * bound <= t->near_most))
			return 0;
	}
	return 1;
}

/* The box and its 1/w plane, shared by all flat stages. The first two lanes are for the
   changes of u and v across one pixel, the last two for their changes down one pixel.
   A lane's own way is across in the first two and down in the last two.
   along: the change of 1/w along the lane's way.
   at0, at1: 1/w at the box's two edges the other way, without the part along the lane's way.
   d0, d1: the distances of these two edges from the plane origin.
   far1, far2: the greatest distance along the lane's way, and the other way.
   overs, allowance: those of struct port_cube_box, in every lane. */
struct port_flat_box
{
	__m128 along, at0, at1, d0, d1, far1, far2, overs, allowance;
};

/* Return 1 when both squared changes in texels stay within the stage's limit throughout the box. */
static inline __attribute__((always_inline)) int port_flat_near(float const p[4][3],
	struct port_plan_texture const *t, struct port_flat_box const *box)
{
	__m128 const absolute_value_mask = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff));
	if (!(t->near_most > 0.0f))
		return 0;
	/* u's three numbers and v's: at the corner, along the lane's
	   way (P1) and the other way (P2) */
	__m128 u = _mm_loadu_ps(p[0]), v = _mm_loadu_ps(p[1]);
	__m128 low = _mm_unpacklo_ps(u, v), high = _mm_unpackhi_ps(u, v);
	__m128 p0 = _mm_movelh_ps(low, low), p1 = _mm_shuffle_ps(low, high, _MM_SHUFFLE(1, 0, 3, 2));
	__m128 p2 = _mm_shuffle_ps(high, low, _MM_SHUFFLE(3, 2, 1, 0)), far_t, change0, change1, change;
	far_t = _mm_mul_ps(box->overs, _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, absolute_value_mask),
		_mm_mul_ps(_mm_and_ps(p1, absolute_value_mask), box->far1)),
		_mm_mul_ps(_mm_and_ps(p2, absolute_value_mask), box->far2)));
	change0 = _mm_sub_ps(_mm_mul_ps(p1, box->at0), _mm_mul_ps(box->along, _mm_add_ps(p0, _mm_mul_ps(p2, box->d0))));
	change1 = _mm_sub_ps(_mm_mul_ps(p1, box->at1), _mm_mul_ps(box->along, _mm_add_ps(p0, _mm_mul_ps(p2, box->d1))));
	change = _mm_max_ps(_mm_and_ps(change0, absolute_value_mask), _mm_and_ps(change1, absolute_value_mask));
	change = _mm_mul_ps(change, box->overs);
	change = _mm_add_ps(change, _mm_mul_ps(box->allowance, _mm_add_ps(_mm_and_ps(p1, absolute_value_mask),
		_mm_mul_ps(far_t, _mm_and_ps(box->along, absolute_value_mask)))));
	change = _mm_mul_ps(_mm_mul_ps(change, box->overs),
		_mm_setr_ps(t->numbers[PORT_LOD_U_SCALE], t->numbers[PORT_LOD_V_SCALE],
			t->numbers[PORT_LOD_U_SCALE], t->numbers[PORT_LOD_V_SCALE]));
	change = _mm_mul_ps(change, change);
	/* across and down, each u's square plus v's */
	change = _mm_add_ps(change, _mm_shuffle_ps(change, change, _MM_SHUFFLE(2, 3, 0, 1)));
	return _mm_movemask_ps(_mm_cmple_ps(change, _mm_set1_ps(t->near_most))) == 15;
}

/* Return a mask of stages that can use level 0 throughout the box,
   inclusive of its edges. Either the level makes no difference
   (any_level) or the bound rules out minification. Flat stages use
   bit stage and direct cube reads use bit stage + PORT_LOD_NEAR_CUBES.
   A clear bit leaves the decision to the per-pixel calculation.

   How the changes are bounded: a texture coordinate is P/Q, where Q is
   the plane of 1/w. Its change across is (p1 Q - q1 P) / Q^2. The
   numerator is independent of the column, so its greatest magnitude is
   on the top or bottom row; for the change down it is on the left or
   right column. Q reaches its minimum at a corner. The allowance accounts
   for rounding. */
DWORD port_pixel_plan_near(struct port_pixel_plan const *plan, struct port_lod_planes const *planes,
	long left, long right, long top, long bottom)
{
	float const *q = planes->q, rounds = 1e-6f;
	float x0 = (float)left - q[3], x1 = (float)right - q[3], y0 = (float)top - q[4], y1 = (float)bottom - q[4];
	float far_x = port_most(port_size(x0), port_size(x1)), far_y = port_most(port_size(y0), port_size(y1));
	float at_y0 = q[0] + q[2] * y0, at_y1 = q[0] + q[2] * y1, at_x0 = q[0] + q[1] * x0, at_x1 = q[0] + q[1] * x1;
	float whole = port_size(q[0]) + port_size(q[1]) * far_x + port_size(q[2]) * far_y;
	float least = port_least(port_least(at_y0 + q[1] * x0, at_y0 + q[1] * x1),
		port_least(at_y1 + q[1] * x0, at_y1 + q[1] * x1)) - rounds * whole;
	float over, allowance;
	struct port_flat_box box;
	DWORD stage, near = 0, cubes = plan->cube_lods & planes->needs;
	if (!(planes->stages | cubes) || !(least > 0.0f))
		return 0;
	over = 1.0f / least;
	allowance = 4.0f * rounds * whole * over;
	struct port_cube_box const cube = { {x0, x1}, {y0, y1}, far_x, far_y, over, allowance };
	box.overs = _mm_set1_ps(over);
	box.allowance = _mm_set1_ps(allowance);
	box.along = _mm_setr_ps(q[1], q[1], q[2], q[2]);
	box.at0 = _mm_setr_ps(at_y0, at_y0, at_x0, at_x0);
	box.at1 = _mm_setr_ps(at_y1, at_y1, at_x1, at_x1);
	box.d0 = _mm_setr_ps(y0, y0, x0, x0);
	box.d1 = _mm_setr_ps(y1, y1, x1, x1);
	box.far1 = _mm_setr_ps(far_x, far_x, far_y, far_y);
	box.far2 = _mm_setr_ps(far_y, far_y, far_x, far_x);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture const *t = &plan->textures[stage];
		if (cubes & (1u << stage))
		{
			if (t->any_level || (t->near_most > 0.0f && port_cube_near(planes->p[stage], q, t, &cube)))
				near |= 1u << (stage + PORT_LOD_NEAR_CUBES);
			continue;
		}
		if (!(planes->stages & (1u << stage)))
			continue;
		if (t->any_level || port_flat_near(planes->p[stage], t, &box))
			near |= 1u << stage;
	}
	return near;
}
