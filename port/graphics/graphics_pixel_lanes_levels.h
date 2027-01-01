/* port/graphics/graphics_pixel_lanes_levels.h: choose a texture level for each
   pixel of a span. Start at PORT_W(lods) to see how the levels are chosen.
   PORT_W(cube) reads cube maps. PORT_W(spread) averages several samples
   along the longer side of a pixel in texture space. PORT_W(shadow)
   compares and filters depths from a shadow map.
   graphics_pixel_lanes.h includes this file once per vector form.
   graphics_plan_levels.c uses just the arithmetic below for four lanes. */

#include "graphics_shader_internal.h"   /* indices of port_stage_lod_numbers */

/* Both callers can share a translation unit. Define the four-lane
   arithmetic once and each eight-lane form under its own names. */
#if PORT_WIDE_LANES != 4 || !defined(PORT_FOUR_LEVEL_MATH)
#if PORT_WIDE_LANES == 4
#define PORT_FOUR_LEVEL_MATH
#endif

/* Approximate log2 in each lane using the exponent and a polynomial
   in the mantissa minus 1, in the same order as port_log2. */
PORT_W_INLINE wide_vec PORT_W(log2)(wide_vec x)
{
	wide_ivec bits = (wide_ivec)x;
	wide_vec exponent = port_w_float((port_w_down(bits, 23) & 0xff) - 127), x1, p;
	x1 = (wide_vec)((bits & 0x7fffff) | 0x3f800000) - port_w_splat(1.0f);
	p = port_w_splat(PORT_LOG2_P6);
	p = p * x1 + port_w_splat(PORT_LOG2_P5);
	p = p * x1 + port_w_splat(PORT_LOG2_P4);
	p = p * x1 + port_w_splat(PORT_LOG2_P3);
	p = p * x1 + port_w_splat(PORT_LOG2_P2);
	p = p * x1 + port_w_splat(PORT_LOG2_P1);
	p = p * x1 + port_w_splat(PORT_LOG2_P0);
	return exponent + x1 * p;
}

/* Choose each lane's level from the squared distance in texels (RHO),
   half its base 2 logarithm (HALF) and port_stage_lod_numbers' settings.
   Both 0 and 0.25 can select level 0. The former selects the magnifying
   filter. The latter selects the minifying filter and can blend in level 1. */
PORT_W_INLINE wide_vec PORT_W(stage_lod)(wide_vec rho, wide_vec half, float const numbers[PORT_LOD_FIELDS])
{
	wide_vec zero = port_w_splat(0.0f), quarter = port_w_splat(0.25f), exact = half + port_w_splat(numbers[PORT_LOD_BIAS]);
	wide_vec last, largest, x, whole, nearest;
	wide_ivec minified, small;
	if (numbers[PORT_LOD_HELD] > 0.5f)
		minified = port_w_splati(-1);
	else if (numbers[PORT_LOD_BIAS] != 0.0f)
		minified = exact > zero;
	else
		minified = rho > port_w_splat(1.0f);
	if (!(numbers[PORT_LOD_MIP_READS] > 0.5f))
		return (wide_vec)(minified & (wide_ivec)quarter);
	last = port_w_splat(numbers[PORT_LOD_LAST]);
	largest = port_w_splat(numbers[PORT_LOD_FIRST]);
	exact = port_w_select(exact < last, exact, last);
	exact = port_w_select(exact < largest, largest, exact);
	if (numbers[PORT_LOD_MIP_LINEAR] > 0.5f)
		return (wide_vec)(minified & (wide_ivec)exact);
	/* Round to the nearest level. Truncating x gives the same result
	   as floor wherever the result can reach 1. Smaller results all
	   select level 0. Outside (-2^23, 2^23), finite floats are already
	   whole. Pass zero to the integer conversion in those lanes and
	   in lanes with a NaN, then restore x. */
	x = exact + port_w_splat(0.5f);
	small = (x < port_w_splat(8388608.0f)) & (x > port_w_splat(-8388608.0f));
	whole = port_w_float(port_w_whole((wide_vec)(small & (wide_ivec)x)));
	nearest = port_w_select(small, whole, x);
	return (wide_vec)(minified & (wide_ivec)port_w_select(nearest >= port_w_splat(1.0f), nearest, quarter));
}

struct PORT_W(lod_place)
{
	wide_vec across, down;   /* distance from the triangle's first corner */
	wide_vec qx, qy, w;      /* changes of 1/w across and down, and w at each pixel */
};

struct PORT_W(coordinate)
{
	wide_vec value, dx, dy;
};

/* Evaluate a coordinate divided by 1/w and its two changes at the pixel. */
PORT_W_INLINE struct PORT_W(coordinate) PORT_W(evaluate_coordinate)(struct PORT_W(lod_place) const *at,
	wide_vec p0, wide_vec p1, wide_vec p2)
{
	struct PORT_W(coordinate) c;
	c.value = ((p0 + p1 * at->across) + p2 * at->down) * at->w;
	c.dx = (p1 - c.value * at->qx) * at->w;
	c.dy = (p2 - c.value * at->qy) * at->w;
	return c;
}

struct PORT_W(footprint)
{
	wide_vec change[2][2];   /* changes in u and v across and down one pixel */
	wide_vec x_squared, y_squared;   /* squared lengths of those steps in texels */
};

/* Measure the two steps in texels and return the larger squared length.
   Keep the unscaled changes for stages that take several samples. */
PORT_W_INLINE wide_vec PORT_W(measure_steps)(struct PORT_W(footprint) *f, wide_vec width, wide_vec height)
{
	wide_vec ux = f->change[0][0] * width, vx = f->change[1][0] * height;
	wide_vec uy = f->change[0][1] * width, vy = f->change[1][1] * height;
	f->x_squared = ux * ux + vx * vx;
	f->y_squared = uy * uy + vy * vy;
	return port_w_select(f->x_squared > f->y_squared, f->x_squared, f->y_squared);
}

/* Measure both sides of a pixel in texture space and return the longer side's squared length. */
PORT_W_INLINE wide_vec PORT_W(measure_flat)(struct PORT_W(lod_place) const *at, float const p[][3],
	float const n[PORT_LOD_FIELDS], struct PORT_W(footprint) *f)
{
	int k;
	for (k = 0; k < 2; k++)
	{
		struct PORT_W(coordinate) c = PORT_W(evaluate_coordinate)(at,
			port_w_splat(p[k][0]), port_w_splat(p[k][1]), port_w_splat(p[k][2]));
		f->change[k][0] = c.dx;
		f->change[k][1] = c.dy;
	}
	return PORT_W(measure_steps)(f, port_w_splat(n[PORT_LOD_U_SCALE]), port_w_splat(n[PORT_LOD_V_SCALE]));
}

/* Choose levels from the squared distances, taking logarithms only when they can affect the result. */
PORT_W_INLINE wide_vec PORT_W(choose_lod)(wide_vec rho, float const n[PORT_LOD_FIELDS])
{
	wide_vec half;
	if (n[PORT_LOD_MIP_READS] > 0.5f || (!(n[PORT_LOD_HELD] > 0.5f) && n[PORT_LOD_BIAS] != 0.0f))
		half = port_w_splat(0.5f) * PORT_W(log2)(rho);
	else
		half = port_w_splat(0.0f);
	return PORT_W(stage_lod)(rho, half, n);
}

#endif /* arithmetic for this vector form */

#ifndef PORT_PLAN_LEVEL_MATH_ONLY
/* graphics_lod.h's cube map steps at this width */
#undef LOD_T
#undef LOD_B
#undef LOD_FN
#undef LOD_CONST
#undef LOD_OVER
#undef LOD_ABS
#undef LOD_AND
#undef LOD_SEL
#define LOD_T wide_vec
#define LOD_B wide_ivec
#define LOD_FN(name) PORT_W(lod_##name)
#define LOD_CONST(x) port_w_splat(x)
#define LOD_OVER(a) (port_w_splat(1.0f) / (a))
#define LOD_ABS(a) ((wide_vec)((wide_ivec)(a) & 0x7fffffff))
#define LOD_AND(a, b) ((a) & (b))
#define LOD_SEL(condition, a, b) port_w_select((condition), (a), (b))
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "graphics_lod.h"
#pragma GCC diagnostic pop

/* Evaluate the triangle's 1/w plane for the span. Each caller shares the result across its stages. */
PORT_W_INLINE struct PORT_W(lod_place) PORT_W(locate_pixels)(struct port_lod_planes const *planes,
	int const *columns, int const *rows)
{
	struct PORT_W(lod_place) at;
	at.across = port_w_float(*(wide_ivec const *)columns) - port_w_splat(planes->q[3]);
	at.down = port_w_float(*(wide_ivec const *)rows) - port_w_splat(planes->q[4]);
	at.qx = port_w_splat(planes->q[1]);
	at.qy = port_w_splat(planes->q[2]);
	at.w = port_w_splat(1.0f) / ((port_w_splat(planes->q[0]) + at.qx * at.across) + at.qy * at.down);
	return at;
}

/* Give STAGE the levels of SOURCE_STAGE, and the count and the steps of its several reads if it takes them. The two have the
   same settings for levels and reads (port_wide_like_of) and the same planes for u and v (port_wide_triangle_begin). */
PORT_W_INLINE void PORT_W(copy_lod)(struct port_plan_texture const *t, DWORD stage, int source_stage,
	wide_vec lods[PORT_PIXEL_LEVELS])
{
	int k;
	lods[stage] = lods[source_stage];
	for (k = 0; k < 3 && t->most > 1; k++)
		lods[PORT_PIXEL_SPREAD(stage) + k] = lods[PORT_PIXEL_SPREAD(source_stage) + k];
}

/* Choose the sample count and direction for each lane and return the
   squared length used to select its texture level.
   Take one sample if the longer side covers at most one texel.
   Otherwise increase the count until the longer side divided by the
   count fits within the shorter side or the count reaches MOST.
   SPREAD holds the integer count followed by the changes in u and v
   along the longer side. Both changes are zero for a single sample.
   Mark lanes with a NaN in RHO in *ODD.
   For level selection, use the shorter side or the longer side
   divided by MOST, whichever is larger. */
PORT_W_INLINE wide_vec PORT_W(plan_spread)(struct PORT_W(footprint) const *f, wide_vec rho, int most,
	wide_vec spread[3], wide_ivec *odd)
{
	wide_vec a = f->x_squared, b = f->y_squared;
	wide_vec shorter = port_w_select(a > b, b, a), least = rho * port_w_splat(1.0f / (float)(most * most));
	wide_ivec count = port_w_splati(1), far = rho > port_w_splat(1.0f), many;
	int k;
	*odd |= rho != rho;
	for (k = 1; k < most; k++)
		count -= far & (rho > port_w_splat((float)(k * k)) * shorter);
	many = count > port_w_splati(1);
	spread[0] = (wide_vec)count;
	for (k = 0; k < 2; k++)
		spread[1 + k] = (wide_vec)(many & (wide_ivec)port_w_select(a > b, f->change[k][0], f->change[k][1]));
	return port_w_select(shorter > least, shorter, least);
}

/* Measure the squared texel distance on the cube face and flag NaNs in the direction or its changes. */
PORT_W_INLINE wide_vec PORT_W(measure_cube)(struct PORT_W(lod_place) const *at, float const p[][3],
	float const n[PORT_LOD_FIELDS], wide_ivec *odd)
{
	wide_vec d[3][3];
	int c;
	for (c = 0; c < 3; c++)
	{
		struct PORT_W(coordinate) direction = PORT_W(evaluate_coordinate)(at,
			port_w_splat(p[c][0]), port_w_splat(p[c][1]), port_w_splat(p[c][2]));
		d[0][c] = direction.value;
		d[1][c] = direction.dx;
		d[2][c] = direction.dy;
		*odd |= (d[0][c] != d[0][c]) | (d[1][c] != d[1][c]) | (d[2][c] != d[2][c]);
	}
	return PORT_W(lod_cube_rho)((wide_vec const (*)[3])d,
		port_w_splat(n[PORT_LOD_U_SCALE]), port_w_splat(n[PORT_LOD_V_SCALE]));
}

/* Return 1 if every lane is sure to take level 0 under the magnifying filter, so
   that the caller can skip the logarithm. With no bias or forced minification
   that holds when RHO is above 1 in no lane. Dot-product reads can then also
   skip updating the two minification counts. */
PORT_W_INLINE int PORT_W(all_magnified)(wide_vec rho, float const n[PORT_LOD_FIELDS])
{
	return n[PORT_LOD_BIAS] == 0.0f && !(n[PORT_LOD_HELD] > 0.5f) && !port_w_bits(rho > port_w_splat(1.0f));
}

/* Compute the levels that vary from pixel to pixel in the band's triangle, one vector per stage,
   beside those that hold all over it (port_wide_triangle_begin). Stages with several reads
   also store the count and the steps in u and v at PORT_PIXEL_SPREAD(stage).
   Return 0 if a selected squared distance or a cube direction or its change is NaN.
   The caller then falls back to the pixel-by-pixel path. */
static __attribute__((noinline)) int PORT_W(lods)(struct port_pixel_plan const *plan, struct port_wide_band *b,
	int const *columns, int const *rows)
{
	struct port_lod_planes const *planes = b->planes;
	struct PORT_W(lod_place) at = PORT_W(locate_pixels)(planes, columns, rows);
	wide_vec *lods = (wide_vec *)(void *)b->levels;
	wide_ivec odd = { 0 };
	unsigned left;
	for (left = b->varies; left; left &= left - 1)
	{
		DWORD const stage = (DWORD)__builtin_ctz(left);
		struct port_plan_texture const *t = &plan->textures[stage];
		float const *n = t->numbers;
		wide_vec rho;
		if (b->like[stage])
		{
			PORT_W(copy_lod)(t, stage, b->like[stage] - 1, lods);
			continue;
		}
		if (planes->stages & (1u << stage))
		{
			struct PORT_W(footprint) footprint;
			rho = PORT_W(measure_flat)(&at, planes->p[stage], n, &footprint);
			if (t->most > 1)
				rho = PORT_W(plan_spread)(&footprint, rho, (int)t->most, &lods[PORT_PIXEL_SPREAD(stage)], &odd);
		}
		else
			rho = PORT_W(measure_cube)(&at, planes->p[stage], n, &odd);
		odd |= rho != rho;
		lods[stage] = PORT_W(all_magnified)(rho, n) ? port_w_splat(0.0f) : PORT_W(choose_lod)(rho, n);
	}
	return !port_w_bits(odd);
}

/* Read a cube map with all lanes together, where they all look at one face and the span has a reader for that. Return 1 with
   the result in OUT, or 0: then the lanes need the general reader. Four lanes always do. */
PORT_W_INLINE int PORT_W(try_one_face)(struct port_wide_read const *r, int const face[PORT_WIDE_LANES], wide_vec const place[2],
	wide_vec const *lod, int live, wide_vec out[4])
{
#if PORT_WIDE_LANES == 8
	struct port_plan_texture const *t = r->texture;
	return t->flat && port_w_bits(*(wide_ivec const *)face == port_w_splati(face[0])) == PORT_W_ALL &&
		PORT_W(flat)(r, t->faces[face[0]], place[0], place[1], *lod, live, out);
#else
	(void)r, (void)face, (void)place, (void)lod, (void)live, (void)out;
	return 0;
#endif
}

/* Use each lane's direction to select a face and a place on it, then
   sample at LOD. Invalid directions give zero and count toward neither
   cube_lookups nor mip_weighed.
   Return a bit for each lane whose face coordinates fall outside the
   vector reader's range at either level. A cube map that always reads
   lanes separately sets bits only for those exceptions. */
static __attribute__((noinline)) int PORT_W(cube)(struct port_wide_read const *r, wide_vec const direction[3],
	wide_vec const *lod, int live, wide_vec out[4])
{
	struct port_plan_texture const *t = r->texture;
	struct port_plan_level const *base[PORT_WIDE_LANES];
	int __attribute__((aligned(32))) face[PORT_WIDE_LANES];
	wide_vec index, place[3];
	wide_ivec valid;
	int counted, part, lane, odd = 0;
	PORT_W(lod_cube_place)(direction, &index, &place[0], &place[1], &valid);
	*(wide_ivec *)face = port_w_whole(index);
	counted = live & port_w_bits(valid);
	if (!PORT_W(try_one_face)(r, face, place, lod, counted, out))
	{
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			base[lane] = t->faces[face[lane]];
		odd = PORT_W(sample)(r, base, place, lod, counted, out);
	}
	for (part = 0; part < 4; part++)
		out[part] = (wide_vec)((wide_ivec)out[part] & valid);
	r->state->counts->cube_lookups += (unsigned long)__builtin_popcount((unsigned)counted);
	return odd;
}

/* Count live lanes with LOD above 0 and above 0.25, as port_lookup_lod does.
   The first count measures minification. The second excludes 0.25, which
   can mean minification at level 0 alone. Linear mip filtering can still
   blend in level 1 at a positive LOD of 0.25 or less. */
PORT_W_INLINE void PORT_W(count_lod)(struct port_pixel_state const *state, wide_vec lod, int live)
{
	state->counts->lookups_minified += (unsigned long)__builtin_popcount((unsigned)(live &
		port_w_bits(lod > port_w_splat(0.0f))));
	state->counts->lookups_past_level0 += (unsigned long)__builtin_popcount((unsigned)(live &
		port_w_bits(lod > port_w_splat(0.25f))));
}

/* Give each lane the texture's own levels. */
PORT_W_INLINE void PORT_W(base_levels)(struct port_plan_texture const *t, struct port_plan_level const *base[PORT_WIDE_LANES])
{
	int lane;
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		base[lane] = t->level;
}

/* Average each lane's samples of a flat texture. HOW holds the count
   and the steps in u and v. Add differences from the first sample so
   identical samples keep their exact value. Ignore further samples
   once a lane reaches its count. Return a bit for each lane whose
   coordinates fall outside the vector reader's range on any read.
   A texture that always reads lanes separately sets bits only for
   those exceptions. */
static __attribute__((noinline)) int PORT_W(spread)(struct port_wide_read const *r, wide_vec const place[2],
	wide_vec const *lod, wide_vec const how[3], int live, wide_vec out[4])
{
	struct port_plan_texture const *t = r->texture;
	struct port_plan_level const *base[PORT_WIDE_LANES];
	wide_ivec count = (wide_ivec)how[0], on = port_w_splati(-1);
	wide_vec read[4], sum[4], at[3], over;
	int part, i, odd = 0;
#if PORT_WIDE_LANES == 8
	if (t->flat && t->together && PORT_W(flat_spread)(r, place, lod, how, live, out))
		return 0;
#endif
	PORT_W(base_levels)(t, base);
	for (part = 0; part < 4; part++)
		sum[part] = port_w_splat(0.0f);
	for (i = 0; i < (int)t->most; i++)
	{
		wide_vec *to = i ? read : out, along;
		if (i && !port_w_bits(on = count > port_w_splati(i)))
			break;
		along = PORT_W(spread_pick)(port_spread_at[i], count);
		at[0] = place[0] + how[1] * along;
		at[1] = place[1] + how[2] * along;
#if PORT_WIDE_LANES == 8
		if (!(t->flat && PORT_W(flat)(r, t->level, at[0], at[1], *lod, live & port_w_bits(on), to)))
#endif
			odd |= PORT_W(sample)(r, base, at, lod, live & port_w_bits(on), to);
		if (i)
			for (part = 0; part < 4; part++)
				if ((t->held >> part) & 1)
					sum[part] += (wide_vec)(on & (wide_ivec)(read[part] - out[part]));
	}
	over = PORT_W(spread_pick)(port_spread_over, count);
	for (part = 0; part < 4; part++)
		if ((t->held >> part) & 1)
			out[part] = out[part] + sum[part] * over;
	return odd;
}

/* Load two adjacent texels per lane into separate vectors for the first and second texels.
   Two-word loads need no padding around the pairs. */
PORT_W_INLINE void PORT_W(load_pairs_at)(__m64 const *const pairs[PORT_WIDE_LANES], wide_ivec out[2])
{
#define PORT_W_TWO(lane) _mm_loadh_pi(_mm_loadl_pi(_mm_setzero_ps(), pairs[lane]), pairs[lane + 1])
#if PORT_WIDE_LANES == 8
	__m256 p = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_W_TWO(0)), PORT_W_TWO(4), 1);
	__m256 q = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_W_TWO(2)), PORT_W_TWO(6), 1);
	out[0] = (wide_ivec)PORT_M(shuffle_ps)(p, q, 0x88);
	out[1] = (wide_ivec)PORT_M(shuffle_ps)(p, q, 0xdd);
#else
	__m128 p = PORT_W_TWO(0), q = PORT_W_TWO(2);
	out[0] = (wide_ivec)_mm_shuffle_ps(p, q, 0x88);
	out[1] = (wide_ivec)_mm_shuffle_ps(p, q, 0xdd);
#endif
#undef PORT_W_TWO
}

/* Shadow maps give offsets in bytes, including each row's pitch. */
PORT_W_INLINE void PORT_W(beside_two)(BYTE const *bits, int const place[PORT_WIDE_LANES], wide_ivec out[2])
{
	__m64 const *pairs[PORT_WIDE_LANES];
#pragma clang loop unroll(full)
	for (int lane = 0; lane < PORT_WIDE_LANES; lane++)
		pairs[lane] = (__m64 const *)(void const *)(bits + place[lane]);
	PORT_W(load_pairs_at)(pairs, out);
}

/* Return 1 where the depth passes port_shadow_test's comparison and 0 elsewhere.
   Each lane of WORDS holds its depth in the top 24 bits, above the stencil byte. */
PORT_W_INLINE wide_vec PORT_W(compare)(DWORD function, wide_ivec words, wide_vec reference)
{
	wide_vec depth = port_w_float(port_w_down(words, 8));
	wide_ivec holds = { 0 };
	switch (function)
	{
	case PORT_SHADER_COMPARE_LESS: holds = depth < reference; break;
	case D3DCMP_EQUAL: holds = depth == reference; break;
	case D3DCMP_LESSEQUAL: holds = depth <= reference; break;
	case D3DCMP_GREATER: holds = depth > reference; break;
	case D3DCMP_NOTEQUAL: holds = depth != reference; break;
	case D3DCMP_GREATEREQUAL: holds = depth >= reference; break;
	case D3DCMP_ALWAYS: holds = port_w_splati(-1); break;
	}
	return (wide_vec)(holds & (wide_ivec)port_w_splat(1.0f));
}

/* Keep the unprojected coordinates and levels for lanes that need a second read. */
struct PORT_W(shadow_input)
{
	wide_vec const *at, *lod;
};

struct PORT_W(shadow_filter)
{
	wide_vec reference, a, b;   /* projected depth and filter weights across and down */
	wide_ivec i, j, linear;     /* first column and row, and lanes that need four texels */
	wide_ivec last_x, last_y, wrap_u, wrap_v;
	int borders, odd;           /* whether the map has a border, and lanes to sample separately */
};

/* Project the coordinates and find the first texel and filter weights in each lane.
   Set a bit in F->odd for each lane out of range: after the half-texel adjustment,
   u or v is NaN or at least 2^23 from 0. A zero q puts the lane out of range.
   port_sample_shadow then uses the original coordinates. */
PORT_W_INLINE void PORT_W(project_shadow)(struct port_plan_texture const *t, struct port_sampler const *s,
	struct PORT_W(shadow_input) const *in, struct PORT_W(shadow_filter) *f)
{
	wide_vec const one = port_w_splat(1.0f), most = port_w_splat(8388608.0f);
	wide_vec q = in->at[3], u = in->at[0], v = in->at[1], half;
	wide_ivec minified;
	f->reference = in->at[2];
	minified = *in->lod > port_w_splat(0.0f);
	f->last_x = port_w_splati((int)s->width - 1);
	f->last_y = port_w_splati((int)s->height - 1);
	f->wrap_u = port_w_splati(t->shadow_wrap[0]);
	f->wrap_v = port_w_splati(t->shadow_wrap[1]);
	f->borders = s->address_u == D3DTADDRESS_BORDER || s->address_v == D3DTADDRESS_BORDER;
	if (port_w_bits(q != one))
	{
		wide_vec over = one / q;
		u *= over;
		v *= over;
		f->reference *= over;
	}
	wide_ivec zero_mask = port_w_splati(0);
	f->linear = (s->min_filter == D3DTEXF_LINEAR ? minified : zero_mask) |
		(s->mag_filter == D3DTEXF_LINEAR ? ~minified : zero_mask);
	half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & f->linear);
	u -= half;
	v -= half;
	f->odd = port_w_bits(((wide_vec)((wide_ivec)u & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)v & 0x7fffffff) < most)) ^
		PORT_W_ALL;
	f->i = PORT_W(floor)(u, &f->a) & f->wrap_u;
	f->j = PORT_W(floor)(v, &f->b) & f->wrap_v;
	f->a = (wide_vec)((wide_ivec)f->a & f->linear);
	f->b = (wide_vec)((wide_ivec)f->b & f->linear);
}

/* Compare two adjacent depths per row and select the four results for filtering.
   At a clamped edge either texel can stand for both. At the last column
   the first requested texel is the second one loaded.
   Add a bit to F->odd for each lane that filters and whose second column is
   neither of the two loaded, as where it wraps to the other side. */
PORT_W_INLINE void PORT_W(compare_shadow_texels)(struct port_sampler const *s, DWORD function,
	struct PORT_W(shadow_filter) *f, wide_vec c[4])
{
	wide_ivec x1, y0, y1, base, words[2], over0, over1, apart;
	int __attribute__((aligned(32))) place[2][PORT_WIDE_LANES], rows[2][PORT_WIDE_LANES], from[PORT_WIDE_LANES];
	int row, lane;
	base = PORT_W(hold)(f->i, f->last_x - 1);
	x1 = PORT_W(hold)((f->i + 1) & f->wrap_u, f->last_x);
	over0 = PORT_W(hold)(f->i, f->last_x) > base;
	over1 = x1 > base;
	apart = (((x1 - base) & ~1) != 0) & f->linear;
	f->odd |= port_w_bits(apart);
	y0 = PORT_W(hold)(f->j, f->last_y);
	y1 = PORT_W(hold)((f->j + 1) & f->wrap_v, f->last_y);
	*(wide_ivec *)from = base;
	*(wide_ivec *)rows[0] = y0;
	*(wide_ivec *)rows[1] = y1;
	for (row = 0; row < 2; row++)
	{
		wide_vec left, right;
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			place[row][lane] = rows[row][lane] * (int)s->pitch + from[lane] * 4;
		PORT_W(beside_two)(s->bits, place[row], words);
		left = PORT_W(compare)(function, words[0], f->reference);
		right = PORT_W(compare)(function, words[1], f->reference);
		c[2 * row] = port_w_select(over0, right, left);
		c[2 * row + 1] = port_w_select(over1, right, left);
	}
}

/* Substitute the border color for texels beyond the map and reuse the filtered result for equal adjacent components. */
PORT_W_INLINE void PORT_W(apply_shadow_border)(struct port_sampler const *s, struct PORT_W(shadow_filter) const *f,
	wide_vec const c[4], wide_vec out[4])
{
	wide_ivec on_u = port_w_splati(-(s->address_u == D3DTADDRESS_BORDER));
	wide_ivec on_v = port_w_splati(-(s->address_v == D3DTADDRESS_BORDER)), x[2], y[2];
	unsigned previous = 0;
	int part, texel;
	x[0] = ((f->i < 0) | (f->i > f->last_x)) & on_u;
	x[1] = ((f->i + 1 < 0) | (f->i + 1 > f->last_x)) & on_u;
	y[0] = ((f->j < 0) | (f->j > f->last_y)) & on_v;
	y[1] = ((f->j + 1 < 0) | (f->j + 1 > f->last_y)) & on_v;
	if (!port_w_bits(x[0] | x[1] | y[0] | y[1]))
		return;
	for (part = 0; part < 4; part++)
	{
		unsigned number = s->border >> (part == 3 ? 24 : 16 - 8 * part) & 0xff;
		wide_vec border, d[4];
		if (part && number == previous)
		{
			out[part] = out[part - 1];
			continue;
		}
		previous = number;
		border = port_w_splat(port_over_255[number]);
		for (texel = 0; texel < 4; texel++)
			d[texel] = port_w_select(x[texel & 1] | y[texel >> 1], border, c[texel]);
		out[part] = PORT_W(filter_channel)(d[0], d[1], d[2], d[3], f->a, f->b);
	}
}

/* Resample the marked lanes one pixel at a time using their original coordinates.
   Undo port_sample_shadow's individual counts so the caller counts each live lane just once. */
PORT_W_INLINE void PORT_W(retry_shadow)(struct port_pixel_state const *state, struct port_sampler const *s,
	struct PORT_W(shadow_input) const *in, int odd, wide_vec out[4])
{
	unsigned long lookups = state->counts->shadow_lookups;
	int lane, part;
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		if (odd & (1 << lane))
		{
			float coordinates[4], got[4];
			for (part = 0; part < 4; part++)
				coordinates[part] = in->at[part][lane];
			port_sample_shadow(state, s, coordinates, (*in->lod)[lane], got);
			for (part = 0; part < 4; part++)
				out[part][lane] = got[part];
		}
	state->counts->shadow_lookups = lookups;
}

/* Read a shadow map at AT = (u, v, reference, q), comparing depths before filtering.
   Return a bit for each lane sampled separately because its columns wrap apart
   or its projected coordinates are out of range. */
static __attribute__((noinline)) int PORT_W(shadow)(struct port_wide_read const *r, wide_vec const at[4],
	wide_vec const *lod, int live, wide_vec out[4])
{
	struct port_sampler const *s = r->sampler;
	DWORD function = s->shadow_function;
	struct PORT_W(shadow_input) in = { at, lod };
	struct PORT_W(shadow_filter) filter;
	wide_vec c[4];
	PORT_W(project_shadow)(r->texture, s, &in, &filter);
	PORT_W(compare_shadow_texels)(s, function, &filter, c);
	out[0] = PORT_W(filter_channel)(c[0], c[1], c[2], c[3], filter.a, filter.b);
	out[1] = out[2] = out[3] = out[0];
	if (filter.borders)
		PORT_W(apply_shadow_border)(s, &filter, c, out);
	if (__builtin_expect(filter.odd, 0))
		PORT_W(retry_shadow)(r->state, s, &in, filter.odd, out);
	r->state->counts->shadow_lookups += (unsigned long)__builtin_popcount((unsigned)live);
	return filter.odd;
}

#endif /* PORT_PLAN_LEVEL_MATH_ONLY */
