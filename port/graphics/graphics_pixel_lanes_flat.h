/* port/graphics/graphics_pixel_lanes_flat.h: sample a flat texture or one
   cube face for eight pixels at once. Part of graphics_pixel_lanes.h.

   PORT_W(flat) reads compressed blocks, swizzled texels or rows. It
   gathers each corner's eight texels together for filtering. The lanes
   usually start at the same mip level. PORT_W(flat_two) also handles
   two adjacent starting levels. Each lane can blend in the next level.

   A return of 1 means OUT holds the result. A return of 0 may change
   OUT but leaves the counts unchanged so the caller can retry with the general reader.
   That reader can choose a different level for every lane. */

#if PORT_WIDE_LANES == 8
/* Repeating byte N three times gives N * (2^24 - 1) / 255, an integer
   a float holds exactly. Adding 2^-24 of that number with one rounding
   gives the rounded value of N / 255 scaled by 2^24. port_wide_begin
   checks all 256 bytes.

   This scale preserves the rounding of PORT_W(weigh). Keep it through
   filtering and remove it once per output component in PORT_W(flat_end). */
static inline __attribute__((always_inline)) void PORT_W(weigh_large)(struct port_plan_texture const *t,
	wide_vec const words[4], wide_vec a, wide_vec b, wide_vec out[4])
{
	int part, k;
	for (part = 0; part < 4; part++)
	{
		wide_vec c[4], top, bottom;
		__m256i thrice;
		if (!((t->own >> part) & 1))
			continue;
		thrice = PORT_M(broadcastsi128_si256)(_mm_load_si128(&port_wide_thrice[part]));
		for (k = 0; k < 4; k++)
		{
			__m256 n = PORT_M(cvtepi32_ps)(PORT_M(shuffle_epi8)((__m256i)words[k], thrice));
			c[k] = (wide_vec)PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
		}
		top = c[0] + (c[1] - c[0]) * a;
		bottom = c[2] + (c[3] - c[2]) * a;
		out[part] = top + (bottom - top) * b;
	}
}

/* Sample level L at each lane's U, V. LINEAR selects lanes that blend
   four texels. LINEAR_BITS holds the same mask as one bit per lane.
   On success return 1 with the components in t->own scaled by 2^24 in
   OUT. Return 0 if this reader cannot handle the span. */
static inline __attribute__((always_inline)) int PORT_W(flat_level)(struct port_plan_texture const *t,
	struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear, int linear_bits,
	unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	/* any number: past 2^23 a coordinate is whole, so its weight is 0, and
	   one no 32-bit whole number holds gives the lowest, as
	   port_texel_whole's (the figures' fog in the menus reads its texture's
	   last row at 10 million texels and more) */
	wide_vec a, b, most = port_w_splat(__builtin_inff()), words[4];
	wide_ivec x0, y0, x1, y1, held;
	struct port_kept_level const *kept;
	int part;
	u *= port_w_splat(l->wide_a[0]);
	v *= port_w_splat(l->wide_a[1]);
	if (linear_bits)
	{
		wide_vec half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
		u -= half;
		v -= half;
	}
	if (port_w_bits(((wide_vec)((wide_ivec)u & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)v & 0x7fffffff) < most)) !=
			PORT_W_ALL || (flat == 1 && ((l->wrap_u & l->wrap_v) & 3) != 3))
		return 0;
	x0 = PORT_W(floor)(u, &a);
	y0 = PORT_W(floor)(v, &b);
	if (linear_bits != PORT_W_ALL)
	{
		a = (wide_vec)((wide_ivec)a & linear);
		b = (wide_vec)((wide_ivec)b & linear);
	}
	/* counted on where the level wraps; else held at its edges, where a
	   pixel's two columns may be one: its weight along the row is 0 */
	x1 = x0 + 1;
	y1 = y0 + 1;
	if (l->wrap_u == ~(DWORD)0)
	{
		held = port_w_splati(l->wide_b[0]);
		x0 = PORT_W(hold)(x0, held);
		x1 = PORT_W(hold)(x1, held);
		a = (wide_vec)((wide_ivec)a & (x0 != x1));
	}
	if (l->wrap_v == ~(DWORD)0)
	{
		held = port_w_splati(l->wide_b[1]);
		y0 = PORT_W(hold)(y0, held);
		y1 = PORT_W(hold)(y1, held);
	}
	if (flat == 3)
	{
		x0 &= port_w_splati(l->wrap_u);
		x1 &= port_w_splati(l->wrap_u);
		y0 &= port_w_splati(l->wrap_v);
		y1 &= port_w_splati(l->wrap_v);
		/* (every lane gives its first texel all the weight, as a pass
		   that copies pixel for pixel: that texel alone) */
		if (linear_bits && PORT_W(none)((wide_vec)((wide_ivec)a | (wide_ivec)b)))
			linear_bits = 0;
		if (!PORT_W(beside)(l, (__m256i)x0, (__m256i)x1, (__m256i)y0, (__m256i)y1, !linear_bits, t->rows_words, words))
			return 0;
		if (!linear_bits)
			goto one;
	}
	else if ((kept = __atomic_load_n(&l->kept, __ATOMIC_ACQUIRE)) != port_kept_none &&
		(kept || (kept = port_kept_of(l)) != NULL) && kept != port_kept_none)
	{
		/* the level's texels kept in rows */
		x0 &= port_w_splati(l->wrap_u);
		y0 &= port_w_splati(l->wrap_v);
		y1 &= port_w_splati(l->wrap_v);
		if (!linear_bits)
		{
			words[0] = (wide_vec)PORT_W(kept_one)(kept, (__m256i)x0, (__m256i)y0);
			goto one;
		}
		if (!PORT_W(kept_rows)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words))
			PORT_W(kept_beside)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words);
	}
	else if (flat == 2)
	{
		__m256i mask = PORT_M(set1_epi32)((int)l->swizzle_mask), across, down, next;
		__m128i common = _mm_cvtsi32_si128((int)l->swizzle_common);
		int kind = l->s.kind;
		across = PORT_W(spread_places)((__m256i)(x0 & port_w_splati(l->wrap_u)), mask, common, 0);
		down = PORT_W(spread_places)((__m256i)(y0 & port_w_splati(l->wrap_v)), mask, common, 1);
		words[0] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(across, down));
		if (!linear_bits)
			goto one;
		next = PORT_W(spread_places)((__m256i)(x1 & port_w_splati(l->wrap_u)), mask, common, 0);
		words[1] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(next, down));
		down = PORT_W(spread_places)((__m256i)(y1 & port_w_splati(l->wrap_v)), mask, common, 1);
		words[2] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(across, down));
		words[3] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(next, down));
	}
	else if (!PORT_W(blocks_beside)(l, l->s.kind, port_wide_tiles[band][stage] + l->tile, (__m256i)x0, (__m256i)x1,
			(__m256i)y0, (__m256i)y1, (__m256 *)words))
		return 0;
	PORT_W(weigh_large)(t, (wide_vec const *)words, a, b, out);
	return 1;
one:
	/* one texel a lane */
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
		{
			__m256 n = PORT_M(cvtepi32_ps)(PORT_M(shuffle_epi8)((__m256i)words[0], PORT_M(broadcastsi128_si256)(
				_mm_load_si128(&port_wide_thrice[part]))));
			out[part] = (wide_vec)PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
		}
	return 1;
}

/* PORT_W(flat_level) out of line, for the rarer spans */
static __attribute__((noinline)) int PORT_W(flat_any)(struct port_plan_texture const *t,
	struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_ivec linear, int linear_bits, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	return flat == 1 ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 1) :
		flat == 2 ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 2) :
		PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 3);
}

/* the parts' scale taken off, and the parts that are copies or 1 */
static inline __attribute__((always_inline)) void PORT_W(flat_end)(struct port_plan_texture const *t, wide_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
			out[part] *= port_w_splat(PORT_WIDE_SMALL);
	for (part = 1; part < t->grey; part++)
		out[part] = out[0];
	if (t->alpha_one)
		out[3] = port_w_splat(1.0f);
}

/* Sample two adjacent starting mip levels and return 1 on success.
   FIRST gives each lane's starting level. Take the lower of the two
   end lanes' levels as the base. Return 0 if any lane starts outside
   that level and the next, even if the two levels are adjacent.
   Read both levels for every lane. Read a third if any lane starting
   at the second blends in the next. REST is each lane's weight for
   its next level. WEIGHED marks live lanes with a positive weight.
   Return 0 if any read fails. */
static __attribute__((noinline)) int PORT_W(flat_two)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear,
	int linear_bits, wide_ivec first, wide_vec rest, int weighed, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	wide_vec read[3][4];
	wide_ivec further;
	int part, low = first[0] < first[7] ? first[0] : first[7], any;
	further = first - port_w_splati(low);
	if (port_w_bits((further & ~port_w_splati(1)) != port_w_splati(0)))
		return 0;
	further = further != port_w_splati(0);
	/* (a lane on the last level weighs no other: its REST is 0
	   there, so the third level is one the texture has) */
	any = port_w_bits((wide_vec)(further & (rest > port_w_splat(0.0f))));
	l += low;
	if (!PORT_W(flat_any)(t, l, u, v, linear, linear_bits, band, stage, read[0], flat) ||
		!PORT_W(flat_any)(t, l + 1, u, v, linear, linear_bits, band, stage, read[1], flat) ||
		(any && !PORT_W(flat_any)(t, l + 2, u, v, linear, linear_bits, band, stage, read[2], flat)))
		return 0;
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
		{
			wide_vec from = port_w_select(further, read[1][part], read[0][part]);
			wide_vec to = any ? port_w_select(further, read[2][part], read[1][part]) : read[1][part];
			out[part] = from + (to - from) * rest;
		}
	state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)weighed);
	PORT_W(flat_end)(t, out);
	return 1;
}

/* PORT_W(sample_of) for a flat stage; FLAT: the stage's kind of read (t->flat) */
static inline __attribute__((always_inline)) int PORT_W(flat_of)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_vec const *level, int live, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	wide_vec lod = *level, rest, next[4];
	wide_ivec minified = lod > port_w_splat(0.0f), all = port_w_splati(-1), first, last, linear;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR, min = s->min_filter == D3DTEXF_LINEAR;
	int linear_bits, weighed, part;
	if (!bits)
	{
		if (!PORT_W(flat_level)(t, l, u, v, mag ? all : all ^ all, mag ? PORT_W_ALL : 0, band, stage, out, flat))
			return 0;
		goto scale;
	}
	linear = (min ? minified : all ^ all) | (mag ? ~minified : all ^ all);
	linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0);
	lod = (wide_vec)((wide_ivec)lod & minified);
	first = port_w_whole(lod);
	rest = lod - port_w_float(first);
	last = port_w_splati(s->mip_levels - 1);
	rest = s->mip_filter == D3DTEXF_LINEAR ? (wide_vec)((wide_ivec)rest & (first < last)) : port_w_splat(0.0f);
	first = (wide_ivec)PORT_M(min_epi32)((__m256i)first, (__m256i)last);
	weighed = port_w_bits(rest > port_w_splat(0.0f));
	if (__builtin_expect(port_w_bits(first != port_w_splati(first[0])) != 0, 0))
		return PORT_W(flat_two)(state, t, l, u, v, linear, linear_bits, first, rest, weighed & live, band, stage, out, flat);
	l += first[0];
	if (!PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, flat))
		return 0;
	if (weighed)
	{
		if (!PORT_W(flat_level)(t, l + 1, u, v, linear, linear_bits, band, stage, next, flat))
			return 0;
		for (part = 0; part < 4; part++)
			if ((t->own >> part) & 1)
				out[part] = out[part] + (next[part] - out[part]) * rest;
		state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed & live));
	}
scale:
	PORT_W(flat_end)(t, out);
	return 1;
}

/* a function a kind: compressed blocks, a swizzled level's texels, rows */
#define PORT_WIDE_FLAT(name, flat) \
	static __attribute__((noinline)) int name(struct port_pixel_state const *state, struct port_plan_texture const *t, \
		struct port_sampler const *s, struct port_plan_level const *l, wide_vec u, wide_vec v, wide_vec const *level, \
		int live, unsigned band, DWORD stage, wide_vec out[4]) \
	{ \
		return PORT_W(flat_of)(state, t, s, l, u, v, level, live, band, stage, out, flat); \
	}
PORT_WIDE_FLAT(PORT_W(flat_blocks), 1)
PORT_WIDE_FLAT(PORT_W(flat_swizzled), 2)
PORT_WIDE_FLAT(PORT_W(flat_rows), 3)
#undef PORT_WIDE_FLAT

static inline __attribute__((always_inline)) int PORT_W(flat)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_vec const *level, int live, unsigned band, DWORD stage, wide_vec out[4])
{
	return (t->flat == 1 ? PORT_W(flat_blocks) : t->flat == 2 ? PORT_W(flat_swizzled) : PORT_W(flat_rows))(state, t,
		s, l, u, v, level, live, band, stage, out);
}

/* Average several samples along each pixel's longer step. HOW holds
   each lane's sample count and the step's U and V components.
   All lanes must start at the same mip level. Choose the levels once
   and keep the 2^24 scale until the mean is complete.

   As in port_sample_flat, add the mean difference from the first sample
   to that sample. Identical samples then keep their exact value.
   Return 0 without updating counts if the starting levels differ or a
   read fails. PORT_W(spread) then handles one sample at a time. */
static inline __attribute__((always_inline)) int PORT_W(flat_spread_of)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const place[2], wide_vec const *level,
	wide_vec const how[3], int live, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	struct port_plan_level const *l = t->level;
	wide_vec const none = port_w_splat(0.0f);
	wide_vec lod = *level, rest = none, read[4], next[4], first[4], sum[4], over;
	wide_ivec count = (wide_ivec)how[0], all = port_w_splati(-1), minified = lod > none, on = all, linear;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR, min = s->min_filter == D3DTEXF_LINEAR;
	int linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0), weighed = 0, part, i;
	unsigned long counted = 0;
	linear = (min ? minified : all ^ all) | (mag ? ~minified : all ^ all);
	if (bits)
	{
		wide_ivec low, last = port_w_splati(s->mip_levels - 1);
		lod = (wide_vec)((wide_ivec)lod & minified);
		low = port_w_whole(lod);
		if (s->mip_filter == D3DTEXF_LINEAR)
			rest = (wide_vec)((wide_ivec)(lod - port_w_float(low)) & (low < last));
		low = (wide_ivec)PORT_M(min_epi32)((__m256i)low, (__m256i)last);
		if (port_w_bits(low != port_w_splati(low[0])))
			return 0;
		weighed = port_w_bits(rest > none);
		l += low[0];
	}
	for (i = 0; i < (int)t->most; i++)
	{
		wide_vec along, u, v;
		if (i && !port_w_bits(on = count > port_w_splati(i)))
			break;
		along = PORT_W(spread_pick)(port_spread_at[i], count);
		u = place[0] + how[1] * along;
		v = place[1] + how[2] * along;
		if (!PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, read, flat))
			return 0;
		if (weighed)
		{
			if (!PORT_W(flat_level)(t, l + 1, u, v, linear, linear_bits, band, stage, next, flat))
				return 0;
			for (part = 0; part < 4; part++)
				if ((t->own >> part) & 1)
					read[part] = read[part] + (next[part] - read[part]) * rest;
			counted += (unsigned long)__builtin_popcount((unsigned)(weighed & live & port_w_bits(on)));
		}
		for (part = 0; part < 4; part++)
			if ((t->own >> part) & 1)
			{
				if (i)
					sum[part] += (wide_vec)(on & (wide_ivec)(read[part] - first[part]));
				else
				{
					first[part] = read[part];
					sum[part] = none;
				}
			}
	}
	over = PORT_W(spread_pick)(port_spread_over, count);
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
			out[part] = first[part] + sum[part] * over;
	state->counts->mip_weighed += counted;
	PORT_W(flat_end)(t, out);
	return 1;
}

#define PORT_WIDE_SPREAD(name, flat) \
	static __attribute__((noinline)) int name(struct port_pixel_state const *state, struct port_plan_texture const *t, \
		struct port_sampler const *s, wide_vec const place[2], wide_vec const *level, wide_vec const how[3], int live, \
		unsigned band, DWORD stage, wide_vec out[4]) \
	{ \
		return PORT_W(flat_spread_of)(state, t, s, place, level, how, live, band, stage, out, flat); \
	}
PORT_WIDE_SPREAD(PORT_W(flat_spread_blocks), 1)
PORT_WIDE_SPREAD(PORT_W(flat_spread_swizzled), 2)
PORT_WIDE_SPREAD(PORT_W(flat_spread_rows), 3)
#undef PORT_WIDE_SPREAD

static inline __attribute__((always_inline)) int PORT_W(flat_spread)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const place[2], wide_vec const *level,
	wide_vec const how[3], int live, unsigned band, DWORD stage, wide_vec out[4])
{
	return (t->flat == 1 ? PORT_W(flat_spread_blocks) :
		t->flat == 2 ? PORT_W(flat_spread_swizzled) : PORT_W(flat_spread_rows))(state,
		t, s, place, level, how, live, band, stage, out);
}
#endif
