/* port/graphics/graphics_pixel_lanes_flat.h: sample a flat texture or one
   cube face for eight pixels at once. Part of graphics_pixel_lanes.h.

   PORT_W(flat) reads compressed blocks, swizzled texels or rows. It
   gathers each corner's eight texels together for filtering. The lanes
   usually start at the same mip level (texture resolution).
   PORT_W(flat_two) also handles two adjacent starting levels. Each
   lane can blend in the next level.

   PORT_W(flat) and PORT_W(flat_spread) return 1 with the result in OUT.
   On failure they return 0. They may change OUT but leave the counts
   unchanged so the caller can retry with the general reader.
   That reader can choose a different level for every lane. */

#if PORT_WIDE_LANES == 8
/* Repeating byte N three times gives N * (2^24 - 1) / 255, an integer
   a float holds exactly. Adding 2^-24 of that number with one rounding
   gives the rounded value of N / 255 scaled by 2^24. port_wide_begin
   checks all 256 bytes.

   A part that is a signed number (SIGNED_PART) is twice that number over 255.
   Three times over, a byte of 128 or more has bit 23 set and is 0x01010100
   too large. The number and its double are exact in a float as well.

   This scale preserves the rounding of PORT_W(weigh). Keep it through
   filtering and remove it once per output component in PORT_W(flat_end). */
PORT_W_INLINE wide_vec PORT_W(scaled_part)(__m256i words, int part, int signed_part)
{
	wide_ivec thrice = (wide_ivec)PORT_M(shuffle_epi8)(words,
		PORT_M(broadcastsi128_si256)(_mm_load_si128(&port_wide_thrice[part])));
	__m256 n;
	if (signed_part)
	{
		thrice -= (thrice > 0x7fffff) & 0x01010100;
		thrice += thrice;
	}
	n = PORT_M(cvtepi32_ps)((__m256i)thrice);
	return (wide_vec)PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
}

/* The same for a channel that is no signed number. */
PORT_W_INLINE wide_vec PORT_W(scaled_channel)(__m256i words, int part)
{
	return PORT_W(scaled_part)(words, part, 0);
}

/* Apply the four-texel filter to each requested channel at the same scale. SIGNS marks the signed ones. */
static inline __attribute__((always_inline)) void PORT_W(weigh_large)(struct port_plan_texture const *t,
	wide_vec const words[4], wide_vec a, wide_vec b, int signs, wide_vec out[4])
{
	int part, k;
	for (part = 0; part < 4; part++)
	{
		wide_vec c[4];
		if (!((t->own >> part) & 1))
			continue;
		for (k = 0; k < 4; k++)
			c[k] = PORT_W(scaled_part)((__m256i)words[k], part, (signs >> part) & 1);
		out[part] = PORT_W(filter_channel)(c[0], c[1], c[2], c[3], a, b);
	}
}

struct PORT_W(flat_place)
{
	wide_ivec x0, x1, y0, y1;
	wide_vec a, b;
	int linear_bits;
};

/* Find the two columns, two rows and weights. Return 0 for nonfinite
   coordinates or a compressed level too small for wrapped block reads. */
PORT_W_INLINE int PORT_W(flat_coordinates)(struct port_plan_level const *l, wide_vec u, wide_vec v,
	wide_ivec linear, int linear_bits, enum port_flat_read flat, struct PORT_W(flat_place) *at)
{
	/* Beyond 2^23 every finite coordinate is whole and its weight is zero.
	   As in port_texel_whole, conversion outside the signed 32-bit range
	   gives the lowest integer. Menu fog can read the last row at
	   coordinates beyond ten million texels. */
	wide_vec a, b, most = port_w_splat(__builtin_inff());
	wide_ivec x0, y0, x1, y1, held;
	u *= port_w_splat(l->scale_and_wrap[0]);
	v *= port_w_splat(l->scale_and_wrap[1]);
	if (linear_bits)
	{
		wide_vec half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
		u -= half;
		v -= half;
	}
	if (port_w_bits(((wide_vec)((wide_ivec)u & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)v & 0x7fffffff) < most)) !=
			PORT_W_ALL || (flat == PORT_FLAT_BLOCKS && ((l->wrap_u & l->wrap_v) & 3) != 3))
		return 0;
	x0 = PORT_W(floor)(u, &a);
	y0 = PORT_W(floor)(v, &b);
	if (linear_bits != PORT_W_ALL)
	{
		a = (wide_vec)((wide_ivec)a & linear);
		b = (wide_vec)((wide_ivec)b & linear);
	}
	/* Leave wrapping to the reader. At a clamped edge both columns
	   can coincide. Give the second zero weight since a pair load
	   still fetches the adjacent texel. */
	x1 = x0 + 1;
	y1 = y0 + 1;
	if (l->wrap_u == ~(DWORD)0)
	{
		held = port_w_splati(l->limits_and_wrap_w[0]);
		x0 = PORT_W(hold)(x0, held);
		x1 = PORT_W(hold)(x1, held);
		a = (wide_vec)((wide_ivec)a & (x0 != x1));
	}
	if (l->wrap_v == ~(DWORD)0)
	{
		held = port_w_splati(l->limits_and_wrap_w[1]);
		y0 = PORT_W(hold)(y0, held);
		y1 = PORT_W(hold)(y1, held);
	}
	at->x0 = x0;
	at->x1 = x1;
	at->y0 = y0;
	at->y1 = y1;
	at->a = a;
	at->b = b;
	at->linear_bits = linear_bits;
	return 1;
}

/* Fetch the corners from rows, a cached level, swizzled memory or blocks.
   Return the number of corners read, or 0 to retry with the general reader. */
PORT_W_INLINE int PORT_W(flat_words)(struct port_plan_texture const *t, struct port_plan_level const *l,
	struct PORT_W(flat_place) const *at, struct port_wide_tile *tiles, wide_vec words[4],
	enum port_flat_read flat)
{
	wide_ivec x0 = at->x0, x1 = at->x1, y0 = at->y0, y1 = at->y1;
	int linear_bits = at->linear_bits;
	struct port_kept_level const *kept;
	if (flat == PORT_FLAT_ROWS)
	{
		x0 &= port_w_splati(l->wrap_u);
		x1 &= port_w_splati(l->wrap_u);
		y0 &= port_w_splati(l->wrap_v);
		y1 &= port_w_splati(l->wrap_v);
		/* (every lane gives its first texel all the weight, as a pass
		   that copies pixel for pixel: that texel alone) */
		if (linear_bits && PORT_W(none)((wide_vec)((wide_ivec)at->a | (wide_ivec)at->b)))
			linear_bits = 0;
		if (!PORT_W(beside)(l, (__m256i)x0, (__m256i)x1, (__m256i)y0, (__m256i)y1, !linear_bits, t->rows_words, words))
			return 0;
		return linear_bits ? 4 : 1;
	}
	else if ((kept = port_kept_at(l)) != NULL)
	{
		/* the level's texels kept in rows */
		x0 &= port_w_splati(l->wrap_u);
		y0 &= port_w_splati(l->wrap_v);
		y1 &= port_w_splati(l->wrap_v);
		if (!linear_bits)
		{
			words[0] = (wide_vec)PORT_W(kept_one)(kept, (__m256i)x0, (__m256i)y0);
			return 1;
		}
		if (!PORT_W(kept_rows)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words))
			PORT_W(kept_beside)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words);
	}
	else if (flat == PORT_FLAT_SWIZZLED || flat == PORT_FLAT_PAIRS)
	{
		__m256i mask = PORT_M(set1_epi32)((int)l->swizzle_mask), across, down, next;
		__m128i common = _mm_cvtsi32_si128((int)l->swizzle_common);
		int const pairs = flat == PORT_FLAT_PAIRS;
		across = PORT_W(spread_places)((__m256i)(x0 & port_w_splati(l->wrap_u)), mask, common, 0);
		down = PORT_W(spread_places)((__m256i)(y0 & port_w_splati(l->wrap_v)), mask, common, 1);
		words[0] = (wide_vec)PORT_W(texels_at)(&l->s, pairs, PORT_M(or_si256)(across, down));
		if (!linear_bits)
			return 1;
		next = PORT_W(spread_places)((__m256i)(x1 & port_w_splati(l->wrap_u)), mask, common, 0);
		words[1] = (wide_vec)PORT_W(texels_at)(&l->s, pairs, PORT_M(or_si256)(next, down));
		down = PORT_W(spread_places)((__m256i)(y1 & port_w_splati(l->wrap_v)), mask, common, 1);
		words[2] = (wide_vec)PORT_W(texels_at)(&l->s, pairs, PORT_M(or_si256)(across, down));
		words[3] = (wide_vec)PORT_W(texels_at)(&l->s, pairs, PORT_M(or_si256)(next, down));
	}
	else if (!PORT_W(blocks_beside)(l, l->s.kind, tiles + l->tile, (__m256i)x0, (__m256i)x1,
			(__m256i)y0, (__m256i)y1, (__m256 *)words))
		return 0;
	return 4;
}

/* Convert the requested channels of a single texel per lane at the filter's scale. SIGNS marks the signed ones. */
PORT_W_INLINE void PORT_W(flat_point)(struct port_plan_texture const *t, wide_vec word, int signs, wide_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
			out[part] = PORT_W(scaled_part)((__m256i)word, part, (signs >> part) & 1);
}

/* Sample level L at each lane's U, V. LINEAR selects lanes that blend
   four texels. LINEAR_BITS holds the same mask as one bit per lane.
   On success return 1 with the components in t->own scaled by 2^24 in
   OUT. Return 0 if this reader cannot handle the span. */
static inline __attribute__((always_inline)) int PORT_W(flat_level)(struct port_plan_texture const *t,
	struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear, int linear_bits,
	unsigned band, DWORD stage, wide_vec out[4], enum port_flat_read flat)
{
	/* (only a pair has signed parts: the other kinds' copies of this function ask for none) */
	int const signs = flat == PORT_FLAT_PAIRS ? t->signs : 0;
	struct PORT_W(flat_place) at;
	wide_vec words[4];
	int corners;
	if (!PORT_W(flat_coordinates)(l, u, v, linear, linear_bits, flat, &at))
		return 0;
	corners = PORT_W(flat_words)(t, l, &at, port_wide_tiles[band][stage], words, flat);
	if (!corners)
		return 0;
	if (corners == 1)
		PORT_W(flat_point)(t, words[0], signs, out);
	else
		PORT_W(weigh_large)(t, words, at.a, at.b, signs, out);
	return 1;
}

/* PORT_W(flat_level) out of line, for the rarer spans */
static __attribute__((noinline)) int PORT_W(flat_any)(struct port_plan_texture const *t,
	struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_ivec linear, int linear_bits, unsigned band, DWORD stage, wide_vec out[4],
	enum port_flat_read flat)
{
	return flat == PORT_FLAT_BLOCKS ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, PORT_FLAT_BLOCKS) :
		flat == PORT_FLAT_SWIZZLED ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, PORT_FLAT_SWIZZLED) :
		flat == PORT_FLAT_ROWS ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, PORT_FLAT_ROWS) :
		PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, PORT_FLAT_PAIRS);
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
	int linear_bits, wide_ivec first, wide_vec rest, int weighed, unsigned band, DWORD stage, wide_vec out[4],
	enum port_flat_read flat)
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

/* Sample a flat stage at each lane's mip level and blend in the next
   level where needed. FLAT gives the kind of read from t->flat.
   Return 1 with the result in OUT. Return 0 if the caller must retry
   with PORT_W(sample_of). On failure OUT may change but the counts
   stay unchanged. */
static inline __attribute__((always_inline)) int PORT_W(flat_of)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_vec const *level, int live, unsigned band, DWORD stage, wide_vec out[4],
	enum port_flat_read flat)
{
	struct PORT_W(level_filter) filter;
	wide_vec next[4];
	int weighed, part;
	if (!PORT_W(choose_filter)(s, *level, &filter))
	{
		if (!PORT_W(flat_level)(t, l, u, v, filter.linear, filter.linear_bits, band, stage, out, flat))
			return 0;
		goto scale;
	}
	weighed = port_w_bits(filter.rest > port_w_splat(0.0f));
	if (__builtin_expect(port_w_bits(filter.first != port_w_splati(filter.first[0])) != 0, 0))
		return PORT_W(flat_two)(state, t, l, u, v, filter.linear, filter.linear_bits, filter.first, filter.rest,
			weighed & live, band, stage, out, flat);
	l += filter.first[0];
	if (!PORT_W(flat_level)(t, l, u, v, filter.linear, filter.linear_bits, band, stage, out, flat))
		return 0;
	if (weighed)
	{
		if (!PORT_W(flat_level)(t, l + 1, u, v, filter.linear, filter.linear_bits, band, stage, next, flat))
			return 0;
		for (part = 0; part < 4; part++)
			if ((t->own >> part) & 1)
				out[part] = out[part] + (next[part] - out[part]) * filter.rest;
		state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed & live));
	}
scale:
	PORT_W(flat_end)(t, out);
	return 1;
}

/* a function a kind: compressed blocks, a swizzled level's texels, rows, a swizzled level's pairs */
#define PORT_WIDE_FLAT(name, flat) \
	static __attribute__((noinline)) int name(struct port_pixel_state const *state, struct port_plan_texture const *t, \
		struct port_sampler const *s, struct port_plan_level const *l, wide_vec u, wide_vec v, wide_vec const *level, \
		int live, unsigned band, DWORD stage, wide_vec out[4]) \
	{ \
		return PORT_W(flat_of)(state, t, s, l, u, v, level, live, band, stage, out, flat); \
	}
PORT_WIDE_FLAT(PORT_W(flat_blocks), PORT_FLAT_BLOCKS)
PORT_WIDE_FLAT(PORT_W(flat_swizzled), PORT_FLAT_SWIZZLED)
PORT_WIDE_FLAT(PORT_W(flat_rows), PORT_FLAT_ROWS)
PORT_WIDE_FLAT(PORT_W(flat_pairs), PORT_FLAT_PAIRS)
#undef PORT_WIDE_FLAT

static inline __attribute__((always_inline)) int PORT_W(flat)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_vec const *level, int live, unsigned band, DWORD stage, wide_vec out[4])
{
	static __typeof__(&PORT_W(flat_blocks)) const ways[] = { PORT_W(flat_blocks), PORT_W(flat_swizzled), PORT_W(flat_rows),
		PORT_W(flat_pairs) };
	return ways[t->flat - PORT_FLAT_BLOCKS](state, t, s, l, u, v, level, live, band, stage, out);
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
	wide_vec const how[3], int live, unsigned band, DWORD stage, wide_vec out[4],
	enum port_flat_read flat)
{
	struct port_plan_level const *l = t->level;
	wide_vec const none = port_w_splat(0.0f);
	struct PORT_W(level_filter) filter;
	wide_vec read[4], next[4], first[4], sum[4], over;
	wide_ivec count = (wide_ivec)how[0], on = port_w_splati(-1);
	int weighed = 0, part, i;
	unsigned long counted = 0;
	if (PORT_W(choose_filter)(s, *level, &filter))
	{
		if (port_w_bits(filter.first != port_w_splati(filter.first[0])))
			return 0;
		weighed = port_w_bits(filter.rest > none);
		l += filter.first[0];
	}
	for (i = 0; i < (int)t->most; i++)
	{
		wide_vec along, u, v;
		if (i && !port_w_bits(on = count > port_w_splati(i)))
			break;
		along = PORT_W(spread_pick)(port_spread_at[i], count);
		u = place[0] + how[1] * along;
		v = place[1] + how[2] * along;
		if (!PORT_W(flat_level)(t, l, u, v, filter.linear, filter.linear_bits, band, stage, read, flat))
			return 0;
		if (weighed)
		{
			if (!PORT_W(flat_level)(t, l + 1, u, v, filter.linear, filter.linear_bits, band, stage, next, flat))
				return 0;
			for (part = 0; part < 4; part++)
				if ((t->own >> part) & 1)
					read[part] = read[part] + (next[part] - read[part]) * filter.rest;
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
PORT_WIDE_SPREAD(PORT_W(flat_spread_blocks), PORT_FLAT_BLOCKS)
PORT_WIDE_SPREAD(PORT_W(flat_spread_swizzled), PORT_FLAT_SWIZZLED)
PORT_WIDE_SPREAD(PORT_W(flat_spread_rows), PORT_FLAT_ROWS)
PORT_WIDE_SPREAD(PORT_W(flat_spread_pairs), PORT_FLAT_PAIRS)
#undef PORT_WIDE_SPREAD

static inline __attribute__((always_inline)) int PORT_W(flat_spread)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const place[2], wide_vec const *level,
	wide_vec const how[3], int live, unsigned band, DWORD stage, wide_vec out[4])
{
	static __typeof__(&PORT_W(flat_spread_blocks)) const ways[] = { PORT_W(flat_spread_blocks),
		PORT_W(flat_spread_swizzled), PORT_W(flat_spread_rows), PORT_W(flat_spread_pairs) };
	return ways[t->flat - PORT_FLAT_BLOCKS](state, t, s, place, level, how, live, band, stage, out);
}
#endif
