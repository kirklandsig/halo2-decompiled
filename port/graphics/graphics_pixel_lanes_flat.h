/* port/graphics/graphics_pixel_lanes_flat.h: sample a flat texture or one
   cube face for eight pixels at once. Part of graphics_pixel_lanes.h.

   Start at PORT_W(flat_of), the body of PORT_W(flat). It samples a level
   with PORT_W(flat_level), which finds the corners
   (PORT_W(flat_coordinates)), fetches their texels (PORT_W(flat_words)) and
   filters four (PORT_W(weigh_large)) or converts one (PORT_W(flat_point)).
   PORT_W(flat_level_dark) tests the chosen channels for zero.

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
/* Return channel PART of each word as its value, the byte over 255, times
   2^24. SIGNED_PART is set for a channel whose byte is a signed number.

   Repeating byte N three times gives N * (2^24 - 1) / 255, an integer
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

/* Apply the four-texel filter at the same scale to the channels in OWN. SIGNS marks the signed ones. Of the others,
   PORT_W(flat_end) fills in copies of red and an alpha of 1. A channel that the program does not read may stay unset. */
static inline __attribute__((always_inline)) void PORT_W(weigh_large)(int own,
	wide_vec const words[4], wide_vec a, wide_vec b, int signs, wide_vec out[4])
{
	int part, k;
	for (part = 0; part < 4; part++)
	{
		wide_vec c[4];
		if (!((own >> part) & 1))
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
};

/* Find the two columns, two rows and weights in level L at U, V. LINEAR
   selects lanes that blend four texels. LINEAR_BITS holds the same mask as
   one bit per lane. Return 0 for nonfinite coordinates. */
PORT_W_INLINE int PORT_W(flat_coordinates)(struct port_plan_level const *l, wide_vec u, wide_vec v,
	wide_ivec linear, int linear_bits, struct PORT_W(flat_place) *at)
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
			PORT_W_ALL)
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
	return 1;
}

/* The words of a swizzled level's texels, a vector per corner: columns X0 and X1 in row Y0, then the same in row Y1. Unless
   WEIGHS is set, the first corner alone. */
PORT_W_INLINE void PORT_W(flat_swizzled_words)(struct port_plan_level const *l,
	wide_ivec x0, wide_ivec x1, wide_ivec y0, wide_ivec y1, int weighs, int pairs, wide_vec words[4])
{
	__m256i mask = PORT_M(set1_epi32)((int)l->swizzle_mask), across, down, next;
	__m128i common = _mm_cvtsi32_si128((int)l->swizzle_common);
	across = PORT_W(spread_places)((__m256i)x0, mask, common, 0);
	down = PORT_W(spread_places)((__m256i)y0, mask, common, 1);
	words[0] = (wide_vec)PORT_W(texels_at)(&l->s, pairs, PORT_M(or_si256)(across, down));
	if (!weighs)
		return;
	next = PORT_W(spread_places)((__m256i)x1, mask, common, 0);
	words[1] = (wide_vec)PORT_W(texels_at)(&l->s, pairs, PORT_M(or_si256)(next, down));
	down = PORT_W(spread_places)((__m256i)y1, mask, common, 1);
	words[2] = (wide_vec)PORT_W(texels_at)(&l->s, pairs, PORT_M(or_si256)(across, down));
	words[3] = (wide_vec)PORT_W(texels_at)(&l->s, pairs, PORT_M(or_si256)(next, down));
}

/* Fetch the texels at AT as words, a vector per corner. WEIGHS is 0 when no lane blends.
   Return how many of the corners WORDS has: all four, the first alone, or none
   if this reader cannot handle the span. */
PORT_W_INLINE int PORT_W(flat_words)(struct port_wide_read const *r,
	struct port_plan_level const *l, struct PORT_W(flat_place) const *at, int weighs, wide_vec words[4],
	enum port_flat_read flat)
{
	struct port_kept_level const *kept = flat == PORT_FLAT_ROWS ? NULL : port_kept_at(l);
	wide_ivec x0 = at->x0, x1 = at->x1, y0 = at->y0, y1 = at->y1;
	/* (the blocks' own window wraps the places, by whole blocks alone, and always has all four corners) */
	if (flat == PORT_FLAT_BLOCKS && !kept)
		return ((l->wrap_u & l->wrap_v) & 3) == 3 &&
			PORT_W(blocks_beside)(l, l->s.kind, r->tiles + l->tile, (__m256i)x0, (__m256i)x1, (__m256i)y0, (__m256i)y1,
				(__m256 *)words) ? 4 : 0;
	x0 &= port_w_splati(l->wrap_u);
	x1 &= port_w_splati(l->wrap_u);
	y0 &= port_w_splati(l->wrap_v);
	y1 &= port_w_splati(l->wrap_v);
	if (flat == PORT_FLAT_ROWS)
	{
		/* (if every lane gives its first texel all the weight, as in a
		   pixel-for-pixel copy, read that texel alone) */
		if (weighs && PORT_W(none)((wide_vec)((wide_ivec)at->a | (wide_ivec)at->b)))
			weighs = 0;
		if (!PORT_W(beside)(l, (__m256i)x0, (__m256i)x1, (__m256i)y0, (__m256i)y1, !weighs, r->texture->rows_words, words))
			return 0;
	}
	else if (!kept)
		PORT_W(flat_swizzled_words)(l, x0, x1, y0, y1, weighs, flat == PORT_FLAT_PAIRS, words);
	else if (!weighs)
		words[0] = (wide_vec)PORT_W(kept_one)(kept, (__m256i)x0, (__m256i)y0);
	else if (!PORT_W(kept_rows)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words))
		PORT_W(kept_beside)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words);
	return weighs ? 4 : 1;
}

/* Convert the channels in OWN of a single texel per lane at the filter's scale. SIGNS marks the signed ones. */
PORT_W_INLINE void PORT_W(flat_point)(int own, wide_vec word, int signs, wide_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		if ((own >> part) & 1)
			out[part] = PORT_W(scaled_part)((__m256i)word, part, (signs >> part) & 1);
}

/* Find the corners of level L that each lane's read at U, V takes, with LINEAR and LINEAR_BITS as for
   PORT_W(flat_coordinates), and fetch their words. Return how many corners there are, 1 or 4, or 0 if this reader cannot
   handle the span. */
static inline __attribute__((always_inline)) int PORT_W(flat_level_words)(struct port_wide_read const *r,
	struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear, int linear_bits,
	struct PORT_W(flat_place) *at, wide_vec words[4], enum port_flat_read flat)
{
	return PORT_W(flat_coordinates)(l, u, v, linear, linear_bits, at) ?
		PORT_W(flat_words)(r, l, at, linear_bits != 0, words, flat) : 0;
}

/* Sample level L at each lane's U, V, with LINEAR and LINEAR_BITS as for PORT_W(flat_coordinates).
   On success return 1 with the components in OWN, the texture's, scaled by 2^24 in
   OUT. Return 0 if this reader cannot handle the span. */
static inline __attribute__((always_inline)) int PORT_W(flat_level)(struct port_wide_read const *r,
	struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear, int linear_bits, wide_vec out[4],
	enum port_flat_read flat, int own)
{
	/* (only a pair has signed parts: the other kinds' copies of this function ask for none) */
	int const signs = flat == PORT_FLAT_PAIRS ? r->texture->signs : 0;
	struct PORT_W(flat_place) at;
	wide_vec words[4];
	int const corners = PORT_W(flat_level_words)(r, l, u, v, linear, linear_bits, &at, words, flat);
	if (corners == 4)
		PORT_W(weigh_large)(own, words, at.a, at.b, signs, out);
	else if (corners)
		PORT_W(flat_point)(own, words[0], signs, out);
	return corners != 0;
}

/* Return 1 if every fetched texel has zero in the channels selected
   by r->zero_bits. Check every corner the reader supplies, even one with
   zero weight. Return 0 if a selected channel is nonzero or the reader
   cannot handle the span. */
PORT_W_INLINE int PORT_W(flat_level_dark)(struct port_wide_read const *r, struct port_plan_level const *l, wide_vec u,
	wide_vec v, struct PORT_W(level_filter) const *filter)
{
	struct PORT_W(flat_place) at;
	wide_vec words[4];
	__m256i all;
	int const corners = PORT_W(flat_level_words)(r, l, u, v, filter->linear, filter->linear_bits, &at, words,
		r->texture->flat);
	int k;
	if (!corners)
		return 0;
	all = (__m256i)words[0];
	for (k = 1; k < corners; k++)
		all = PORT_M(or_si256)(all, (__m256i)words[k]);
	return PORT_M(testz_si256)(all, PORT_M(set1_epi32)((int)r->zero_bits));
}

/* PORT_W(flat_level) out of line, for the rarer spans */
static __attribute__((noinline)) int PORT_W(flat_any)(struct port_wide_read const *r, struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_ivec linear, int linear_bits, wide_vec out[4], enum port_flat_read flat)
{
	int const own = r->texture->own;
	return flat == PORT_FLAT_BLOCKS ? PORT_W(flat_level)(r, l, u, v, linear, linear_bits, out, PORT_FLAT_BLOCKS, own) :
		flat == PORT_FLAT_SWIZZLED ? PORT_W(flat_level)(r, l, u, v, linear, linear_bits, out, PORT_FLAT_SWIZZLED, own) :
		flat == PORT_FLAT_ROWS ? PORT_W(flat_level)(r, l, u, v, linear, linear_bits, out, PORT_FLAT_ROWS, own) :
		PORT_W(flat_level)(r, l, u, v, linear, linear_bits, out, PORT_FLAT_PAIRS, own);
}

/* the parts' scale taken off, and the parts that are copies or 1 */
static inline __attribute__((always_inline)) void PORT_W(flat_end)(struct port_plan_texture const *t, int own, wide_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		if ((own >> part) & 1)
			out[part] *= port_w_splat(PORT_WIDE_SMALL);
	for (part = 1; part < t->gray; part++)
		out[part] = out[0];
	if (t->alpha_one)
		out[3] = port_w_splat(1.0f);
}

/* Sample two adjacent starting mip levels and return 1 on success.
   FILTER gives each lane's starting level and its weight for the next.
   Take the lower of the two end lanes' levels as the base. Return 0 if
   any lane starts outside that level and the next, even if the two
   levels are adjacent. Read both levels for every lane. Read a third if
   any lane starting at the second blends in the next. WEIGHED marks live
   lanes with a positive weight.
   Return 0 if any read fails. */
static __attribute__((noinline)) int PORT_W(flat_two)(struct port_wide_read const *r,
	struct port_plan_level const *l, wide_vec u, wide_vec v, struct PORT_W(level_filter) const *filter,
	int weighed, wide_vec out[4], enum port_flat_read flat)
{
	struct port_plan_texture const *t = r->texture;
	wide_vec const rest = filter->rest;
	wide_ivec const first = filter->first, linear = filter->linear;
	int const linear_bits = filter->linear_bits;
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
	if (!PORT_W(flat_any)(r, l, u, v, linear, linear_bits, read[0], flat) ||
		!PORT_W(flat_any)(r, l + 1, u, v, linear, linear_bits, read[1], flat) ||
		(any && !PORT_W(flat_any)(r, l + 2, u, v, linear, linear_bits, read[2], flat)))
		return 0;
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
		{
			wide_vec from = port_w_select(further, read[1][part], read[0][part]);
			wide_vec to = any ? port_w_select(further, read[2][part], read[1][part]) : read[1][part];
			out[part] = from + (to - from) * rest;
		}
	r->state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)weighed);
	PORT_W(flat_end)(t, t->own, out);
	return 1;
}

/* Choose the filter for LOD. *WEIGHED gets a bit for each lane that blends the next level in. If all lanes start at one level,
   move *L there and return 1. If they start at different ones, return 0 and leave *L alone. */
PORT_W_INLINE int PORT_W(common_level)(struct port_sampler const *sampler, wide_vec lod, struct port_plan_level const **l,
	struct PORT_W(level_filter) *filter, int *weighed)
{
	*weighed = 0;
	if (!PORT_W(choose_filter)(sampler, lod, filter))
		return 1;
	*weighed = port_w_bits(filter->rest > port_w_splat(0.0f));
	if (__builtin_expect(port_w_bits(filter->first != port_w_splati(filter->first[0])) != 0, 0))
		return 0;
	*l += filter->first[0];
	return 1;
}

/* Sample the common starting level and blend in its successor for lanes in WEIGHED.
   Leave the channels scaled for averaging. Return 0 if either read fails. */
PORT_W_INLINE int PORT_W(sample_flat_levels)(struct port_wide_read const *r, struct port_plan_level const *l,
	wide_vec const place[2], struct PORT_W(level_filter) const *filter, int weighed, wide_vec out[4],
	enum port_flat_read flat, int own)
{
	wide_vec next[4];
	int part;
	if (!PORT_W(flat_level)(r, l, place[0], place[1], filter->linear, filter->linear_bits, out, flat, own))
		return 0;
	if (!weighed)
		return 1;
	if (!PORT_W(flat_level)(r, l + 1, place[0], place[1], filter->linear, filter->linear_bits, next, flat, own))
		return 0;
	for (part = 0; part < 4; part++)
		if ((own >> part) & 1)
			out[part] = out[part] + (next[part] - out[part]) * filter->rest;
	return 1;
}

/* Sample a flat texture at each lane's mip level and blend in the next
   level where needed. FLAT selects the reader. OWN marks the channels
   to compute before filling in copies and constant alpha.
   Return 1 with the result in OUT, or 0 if this reader cannot take the
   span. PORT_W(sample_of) takes any. On failure OUT may change but the
   counts stay unchanged. */
static inline __attribute__((always_inline)) int PORT_W(flat_of)(struct port_wide_read const *r,
	struct port_plan_level const *l, wide_vec u, wide_vec v, wide_vec lod, int live, wide_vec out[4],
	enum port_flat_read flat, int own)
{
	struct PORT_W(level_filter) filter;
	wide_vec const place[2] = { u, v };
	int weighed;
	if (!PORT_W(common_level)(r->sampler, lod, &l, &filter, &weighed))
		return PORT_W(flat_two)(r, l, u, v, &filter, weighed & live, out, flat);
	if (!PORT_W(sample_flat_levels)(r, l, place, &filter, weighed, out, flat, own))
		return 0;
	if (weighed)
		r->state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed & live));
	PORT_W(flat_end)(r->texture, own, out);
	return 1;
}

#define PORT_PARTS_RGBA 15

/* One reader for each kind of texture: compressed blocks, a swizzled level's texels, rows, a swizzled level's pairs. Nearly
   every texture is of the first two. Their readers (SPECIALIZE) have the steps once more for a texture with all four
   channels of its own and for one with the three colors, so that the compiler can leave out the question at each channel. */
#define PORT_WIDE_FLAT(name, flat, specialize) \
	static __attribute__((noinline)) int name(struct port_wide_read const *r, struct port_plan_level const *l, \
		wide_vec u, wide_vec v, wide_vec lod, int live, wide_vec out[4]) \
	{ \
		int const own = r->texture->own; \
		if (specialize && own == PORT_PARTS_RGBA) \
			return PORT_W(flat_of)(r, l, u, v, lod, live, out, flat, PORT_PARTS_RGBA); \
		if (specialize && own == PORT_PARTS_RGB) \
			return PORT_W(flat_of)(r, l, u, v, lod, live, out, flat, PORT_PARTS_RGB); \
		return PORT_W(flat_of)(r, l, u, v, lod, live, out, flat, own); \
	}
PORT_WIDE_FLAT(PORT_W(flat_blocks), PORT_FLAT_BLOCKS, 1)
PORT_WIDE_FLAT(PORT_W(flat_swizzled), PORT_FLAT_SWIZZLED, 1)
PORT_WIDE_FLAT(PORT_W(flat_rows), PORT_FLAT_ROWS, 0)
PORT_WIDE_FLAT(PORT_W(flat_pairs), PORT_FLAT_PAIRS, 0)
#undef PORT_WIDE_FLAT

/* Sample a flat texture or one cube face, whose levels start at L, with the
   reader for its kind. Return 1 with the result in OUT, or 0 if the lanes
   need the general reader. The caller first checks that the texture's FLAT
   is not PORT_FLAT_NONE. */

static inline __attribute__((always_inline)) int PORT_W(flat)(struct port_wide_read const *r,
	struct port_plan_level const *l, wide_vec u, wide_vec v, wide_vec lod, int live, wide_vec out[4])
{
	static __typeof__(&PORT_W(flat_blocks)) const ways[] = { PORT_W(flat_blocks), PORT_W(flat_swizzled), PORT_W(flat_rows),
		PORT_W(flat_pairs) };
	return ways[r->texture->flat - PORT_FLAT_BLOCKS](r, l, u, v, lod, live, out);
}

/* Average several samples along each pixel's longer step. HOW holds
   each lane's sample count and the step's U and V components.
   All lanes must start at the same mip level. Choose the levels once
   and keep the 2^24 scale until the mean is complete.

   As in port_sample_flat, add the mean difference from the first sample
   to that sample. Identical samples then keep their exact value.
   Return 0 without updating counts if the starting levels differ or a
   read fails. PORT_W(spread) then handles one sample at a time. */
static inline __attribute__((always_inline)) int PORT_W(flat_spread_of)(struct port_wide_read const *r,
	wide_vec const place[2], wide_vec const *level, wide_vec const how[3], int live, wide_vec out[4],
	enum port_flat_read flat)
{
	struct port_plan_texture const *t = r->texture;
	struct port_plan_level const *l = t->level;
	int const own = t->own;
	wide_vec const none = port_w_splat(0.0f);
	struct PORT_W(level_filter) filter;
	wide_vec read[4], first[4], sum[4], over;
	wide_ivec count = (wide_ivec)how[0], on = port_w_splati(-1);
	int weighed, part, i;
	unsigned long counted = 0;
	if (!PORT_W(common_level)(r->sampler, *level, &l, &filter, &weighed))
		return 0;
	for (i = 0; i < (int)t->most; i++)
	{
		wide_vec along, at[2];
		if (i && !port_w_bits(on = count > port_w_splati(i)))
			break;
		along = PORT_W(spread_pick)(port_spread_at[i], count);
		at[0] = place[0] + how[1] * along;
		at[1] = place[1] + how[2] * along;
		if (!PORT_W(sample_flat_levels)(r, l, at, &filter, weighed, read, flat, own))
			return 0;
		if (weighed)
			counted += (unsigned long)__builtin_popcount((unsigned)(weighed & live & port_w_bits(on)));
		for (part = 0; part < 4; part++)
			if ((own >> part) & 1)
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
		if ((own >> part) & 1)
			out[part] = first[part] + sum[part] * over;
	r->state->counts->mip_weighed += counted;
	PORT_W(flat_end)(t, own, out);
	return 1;
}

#define PORT_WIDE_SPREAD(name, flat) \
	static __attribute__((noinline)) int name(struct port_wide_read const *r, wide_vec const place[2], \
		wide_vec const *level, wide_vec const how[3], int live, wide_vec out[4]) \
	{ \
		return PORT_W(flat_spread_of)(r, place, level, how, live, out, flat); \
	}
PORT_WIDE_SPREAD(PORT_W(flat_spread_blocks), PORT_FLAT_BLOCKS)
PORT_WIDE_SPREAD(PORT_W(flat_spread_swizzled), PORT_FLAT_SWIZZLED)
PORT_WIDE_SPREAD(PORT_W(flat_spread_rows), PORT_FLAT_ROWS)
PORT_WIDE_SPREAD(PORT_W(flat_spread_pairs), PORT_FLAT_PAIRS)
#undef PORT_WIDE_SPREAD

/* Average several samples a pixel, as PORT_W(flat_spread_of) does, with the
   reader for the texture's kind. Return 1 with the result in OUT, or 0 if
   the lanes need PORT_W(spread)'s single samples. The caller first checks
   that the texture's FLAT is not PORT_FLAT_NONE. */

static inline __attribute__((always_inline)) int PORT_W(flat_spread)(struct port_wide_read const *r,
	wide_vec const place[2], wide_vec const *level, wide_vec const how[3], int live, wide_vec out[4])
{
	static __typeof__(&PORT_W(flat_spread_blocks)) const ways[] = { PORT_W(flat_spread_blocks),
		PORT_W(flat_spread_swizzled), PORT_W(flat_spread_rows), PORT_W(flat_spread_pairs) };
	return ways[r->texture->flat - PORT_FLAT_BLOCKS](r, place, level, how, live, out);
}
#endif
