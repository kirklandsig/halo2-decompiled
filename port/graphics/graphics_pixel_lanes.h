/* port/graphics/graphics_pixel_lanes.h: shade a span of pixels side by side,
   one pixel per vector lane.
   Start at PORT_W(span). It calls PORT_W(levels_of) to get the texture
   levels. For independent stages it then calls PORT_W(shade), which has
   PORT_W(shade_of) run the texture stages and the color program.
   It also handles stages that use earlier texels and spans that need the
   single-pixel reader.

   IN holds a span's 25 inputs, a vector each: the first color's four parts
   from 0, the second color's from 4, stage N's four coordinates from
   8 + 4 * N, and the fog factor at 24. S holds the registers of the color
   program as S[register][part]. LIVE has a bit for each lane that holds a
   pixel of the span. ODD has a bit for each lane whose coordinates or
   shadow filter needed a separate read.

   graphics_wide.c includes this file once for each vector form defined
   in graphics_lanes.h. This file also supplies the steps the stages share.
   The following files handle the texture reads and full-screen passes:

     graphics_pixel_lanes_reads.h    the texels, each lane from its own level
     graphics_pixel_lanes_flat.h     a flat stage's eight pixels, level by level
     graphics_pixel_lanes_levels.h   levels of detail; cube maps, several reads
                                     a pixel, depth maps
     graphics_pixel_lanes_dots.h     the dot-product stages
     graphics_pixel_lanes_dark.h     how far a row's colors stay as they are, for
                                     eight lanes only
     graphics_pixel_lanes_passes.h   groups of eight pixels in a screen pass */

/* graphics_plan_levels.c can stand before this file in one translation unit.
   It has then included graphics_lanes.h for four lanes already, and
   PORT_FOUR_LEVEL_MATH is defined. */

#if PORT_WIDE_LANES != 4 || !defined(PORT_FOUR_LEVEL_MATH)
#include "graphics_lanes.h"
#endif

/* Give each lane the one of the eight NUMBERS that its COUNT (0 to 7) selects. */
PORT_W_INLINE wide_vec PORT_W(spread_pick)(float const numbers[8], wide_ivec count)
{
#if PORT_WIDE_LANES == 8
	return (wide_vec)PORT_M(permutevar8x32_ps)(PORT_M(load_ps)(numbers), (__m256i)count);
#else
	return (wide_vec){ numbers[count[0] & 7], numbers[count[1] & 7], numbers[count[2] & 7], numbers[count[3] & 7] };
#endif
}

/* Clamp each lane to 0 through 1, as port_vclamp(v, 0, 1) does. A NaN stays a
   NaN: the packed minimum and maximum then give their second operand, so
   the bounds stand first. */
PORT_W_INLINE wide_vec PORT_W(clamp)(wide_vec v)
{
	return port_w_most(port_w_splat(0.0f), port_w_least(port_w_splat(1.0f), v));
}

/* Divide each lane's number by 255 as in port_wide_part. An unsigned
   byte gives 0 to 255. A doubled signed byte gives -256 to 254.
   With AVX2 the first product goes straight into the sum.
   It needs no rounding because a float holds n * 257 exactly
   throughout both ranges. */
PORT_W_INLINE wide_vec PORT_W(part)(wide_ivec bytes)
{
	wide_vec n = port_w_float(bytes);
#if PORT_WIDE_LANES == 8
	return (wide_vec)PORT_M(fmadd_ps)((__m256)n, PORT_M(set1_ps)(PORT_WIDE_MOST), (__m256)(n * port_w_splat(PORT_WIDE_REST)));
#else
	return n * port_w_splat(PORT_WIDE_MOST) + n * port_w_splat(PORT_WIDE_REST);
#endif
}

/* a part's byte of each lane's word: red, green, blue, alpha */
PORT_W_INLINE wide_ivec PORT_W(byte_of)(wide_ivec words, int part)
{
	if (part == 3)
		return port_w_down(words, 24);
	if (part == 2)
		return words & 0xff;
#if PORT_WIDE_LANES == 8
	return (wide_ivec)PORT_M(shuffle_epi8)((__m256i)words, part ?
		PORT_M(setr_epi8)(1, -1, -1, -1, 5, -1, -1, -1, 9, -1, -1, -1, 13, -1, -1, -1, 1, -1, -1, -1, 5, -1, -1, -1, 9, -1, -1,
			-1, 13, -1, -1, -1) :
		PORT_M(setr_epi8)(2, -1, -1, -1, 6, -1, -1, -1, 10, -1, -1, -1, 14, -1, -1, -1, 2, -1, -1, -1, 6, -1, -1, -1, 10, -1,
			-1, -1, 14, -1, -1, -1));
#else
	return port_w_down(words, part ? 8 : 16) & 0xff;
#endif
}

/* a part of each lane's texel as its value: its byte over 255, or, where that
   byte is a signed number (its bit in SIGNS), twice the number over 255 */
PORT_W_INLINE wide_vec PORT_W(part_of)(wide_ivec words, int part, int signs)
{
	wide_ivec bytes = PORT_W(byte_of)(words, part);
	if ((signs >> part) & 1)
	{
		bytes -= (bytes > 127) & 256;
		bytes += bytes;
	}
	return PORT_W(part)(bytes);
}

/* a texel's place held to 0 and the level's LAST */
PORT_W_INLINE wide_ivec PORT_W(hold)(wide_ivec at, wide_ivec last)
{
#if PORT_WIDE_LANES == 8
	return (wide_ivec)PORT_M(max_epi32)(PORT_M(min_epi32)((__m256i)at, (__m256i)last), PORT_M(setzero_si256)());
#else
	wide_ivec past = at > last;
	at = (at & ~past) | (last & past);
	return at & (at > -1);
#endif
}

/* Load four words from PORT_W_OF(lane) for each lane. Put the first
   word from every lane in out[0], the second in out[1], and so on. */
#if PORT_WIDE_LANES == 8
#define PORT_W_PAIR(lane) PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(_mm_loadu_ps(PORT_W_OF(lane))), \
	_mm_loadu_ps(PORT_W_OF(lane + 4)), 1)
#define PORT_W_FOUR \
	__m256 a = PORT_W_PAIR(0), b = PORT_W_PAIR(1), c = PORT_W_PAIR(2), d = PORT_W_PAIR(3); \
	__m256 ab = PORT_M(unpacklo_ps)(a, b), cd = PORT_M(unpacklo_ps)(c, d); \
	out[0] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0x44); \
	out[1] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0xee); \
	ab = PORT_M(unpackhi_ps)(a, b); \
	cd = PORT_M(unpackhi_ps)(c, d); \
	out[2] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0x44); \
	out[3] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0xee);
#else
#define PORT_W_FOUR \
	__m128 a = _mm_loadu_ps(PORT_W_OF(0)), b = _mm_loadu_ps(PORT_W_OF(1)), c = _mm_loadu_ps(PORT_W_OF(2)); \
	__m128 d = _mm_loadu_ps(PORT_W_OF(3)), ab = _mm_unpacklo_ps(a, b), cd = _mm_unpacklo_ps(c, d); \
	out[0] = (wide_vec)_mm_movelh_ps(ab, cd); \
	out[1] = (wide_vec)_mm_movehl_ps(cd, ab); \
	ab = _mm_unpackhi_ps(a, b); \
	cd = _mm_unpackhi_ps(c, d); \
	out[2] = (wide_vec)_mm_movelh_ps(ab, cd); \
	out[3] = (wide_vec)_mm_movehl_ps(cd, ab);
#endif

/* Read four words at byte offset PLACE in each lane's texture level.
   Put the first word from every lane in OUT[0], the second in OUT[1],
   and so on. */
PORT_W_INLINE void PORT_W(turn)(struct port_plan_level const *const levels[], size_t place, wide_vec out[4])
{
#define PORT_W_OF(lane) ((float const *)(void const *)((BYTE const *)levels[lane] + place))
	PORT_W_FOUR
#undef PORT_W_OF
}

/* the lanes' four texels */
PORT_W_INLINE void PORT_W(turn_texels)(uint32_t const (*t)[4], wide_vec out[4])
{
#define PORT_W_OF(lane) ((float const *)(void const *)t[lane])
	PORT_W_FOUR
#undef PORT_W_OF
}
#undef PORT_W_FOUR
#undef PORT_W_PAIR

/* 1 when every lane of a weight (0 to 1, from PORT_W(floor)) is +0: then
   what it weighs is its first number alone, c0 + (c1 - c0) * 0, the same
   bits for any two texels (a unit that rounds down would make two texels
   of 0 weigh to -0: port_plan_wide_of keeps such a draw off this path) */
PORT_W_INLINE int PORT_W(none)(wide_vec weight)
{
#if PORT_WIDE_LANES == 8
	return PORT_M(testz_si256)((__m256i)weight, (__m256i)weight);
#else
	return !port_w_bits((wide_ivec)weight != 0);
#endif
}

/* Interpolate one channel along each row by A and then between the rows by B. */
PORT_W_INLINE wide_vec PORT_W(filter_channel)(wide_vec c0, wide_vec c1, wide_vec c2, wide_vec c3, wide_vec a, wide_vec b)
{
	wide_vec top = c0 + (c1 - c0) * a;
	wide_vec bottom = c2 + (c3 - c2) * a;
	return top + (bottom - top) * b;
}

/* four texels (their words, a texel of each lane a vector) weighed along
   the row by A and between the rows by B */
PORT_W_INLINE void PORT_W(weigh)(struct port_plan_texture const *t, wide_vec const words[4],
	wide_vec a, wide_vec b, int signs, wide_vec out[4])
{
	int part, k;
	for (part = 0; part < 4; part++)
	{
		wide_vec c[4];
		if (part == 3 && t->alpha_one)
		{
			out[3] = port_w_splat(1.0f);
			break;
		}
		if (part && part < t->gray)
		{
			out[part] = out[0];
			continue;
		}
		if (!((t->parts >> part) & 1))
			continue;
		for (k = 0; k < 4; k++)
			c[k] = PORT_W(part_of)((wide_ivec)words[k], part, signs);
		out[part] = PORT_W(filter_channel)(c[0], c[1], c[2], c[3], a, b);
	}
}

/* Return each lane's floor as an integer and put the value minus its
   floor in REST. Within 2^31 of zero the floor agrees with port_floorf.
   With eight lanes the integer agrees with port_texel_whole(port_floorf(v))
   for any input v. */
PORT_W_INLINE wide_ivec PORT_W(floor)(wide_vec v, wide_vec *rest)
{
#if PORT_WIDE_LANES == 8
	/* (rounding down keeps -0, so -0 minus its floor gives +0
	   under the span's rounding to nearest) */
	__m256 below = PORT_M(round_ps)((__m256)v, 1);   /* 1: down (the Windows headers leave the name out) */
	*rest = v - (wide_vec)below;
	return (wide_ivec)PORT_M(cvtps_epi32)(below);
#else
	wide_ivec i = port_w_whole(v), down;
	wide_vec whole = port_w_float(i);
	down = whole > v;
	whole -= (wide_vec)(down & (wide_ivec)port_w_splat(1.0f));
	*rest = v - whole;
	return i + down;
#endif
}

#include "graphics_pixel_lanes_reads.h"
#include "graphics_pixel_lanes_flat.h"
#include "graphics_pixel_lanes_levels.h"

/* Divide the first two of a stage's coordinates AT by q and put them in PLACE.
   Return 1 / q for each lane. q is the fourth coordinate. A q of 0 counts
   as 1. */
PORT_W_INLINE wide_vec PORT_W(project)(wide_vec const at[4], wide_vec place[2])
{
	wide_vec const one = port_w_splat(1.0f), q = port_w_select(at[3] != port_w_splat(0.0f), at[3], one);
	wide_vec over = one;
	place[0] = at[0];
	place[1] = at[1];
	if (port_w_bits(q != one))
	{
		over = one / q;
		place[0] *= over;
		place[1] *= over;
	}
	return over;
}

/* whether any lane takes several samples of stage STAGE along the slant of its triangle (graphics_pixel_lanes_levels.h) */
PORT_W_INLINE int PORT_W(takes_several)(struct port_plan_texture const *t, DWORD stage, wide_vec const *lods)
{
	return t->most > 1 && port_w_bits((wide_ivec)lods[PORT_PIXEL_SPREAD(stage)] > port_w_splati(1));
}

/* Read a flat texture with all lanes together, where the span has a reader for that. Return 1 with the result in OUT, or 0:
   then the lanes need the general reader. Four lanes always do. */
PORT_W_INLINE int PORT_W(try_flat)(struct port_wide_read const *r, wide_vec const place[3], wide_vec const *lod, int live,
	wide_vec out[4])
{
#if PORT_WIDE_LANES == 8
	struct port_plan_texture const *t = r->texture;
	return t->flat && PORT_W(flat)(r, t->level, place[0], place[1], *lod, live, out);
#else
	(void)r, (void)place, (void)lod, (void)live, (void)out;
	return 0;
#endif
}

/* Sample a flat texture at PLACE: the stage's own coordinates for mode 1,
   or those that modes 6 and 9 get from an earlier texel. Return a bit for each lane whose
   coordinates fall outside the vector reader's range at either level.
   Return 0 if all lanes are read together. Reading all lanes separately
   because the texture has no vector reader sets no bits by itself. */
PORT_W_INLINE int PORT_W(placed)(struct port_wide_read const *r, wide_vec const place[3], wide_vec const *lod, int live,
	wide_vec out[4])
{
	struct port_plan_level const *base[PORT_WIDE_LANES];
	if (PORT_W(try_flat)(r, place, lod, live, out))
		return 0;
	PORT_W(base_levels)(r->texture, base);
	return PORT_W(sample)(r, base, place, lod, live, out);
}

/* Sample a flat texture or volume at the stage's coordinates AT divided by q.
   Return a bit for each lane whose coordinates require a separate read.
   A texture that always reads lanes separately sets bits only for those
   exceptions. */
PORT_W_INLINE int PORT_W(projected)(struct port_wide_read const *r, wide_vec const at[4], wide_vec const *lods, int live,
	wide_vec out[4])
{
	struct port_plan_texture const *t = r->texture;
	struct port_plan_level const *base[PORT_WIDE_LANES];
	wide_vec const *lod = &lods[r->stage];
	wide_vec place[3], over = PORT_W(project)(at, place);
	if (PORT_W(takes_several)(t, r->stage, lods))
		return PORT_W(spread)(r, place, lod, &lods[PORT_PIXEL_SPREAD(r->stage)], live, out);
	if (r->gets == PORT_GETS_FLAT)
		return PORT_W(placed)(r, place, lod, live, out);
	PORT_W(base_levels)(t, base);
	place[2] = at[2] * over;
	return PORT_W(sample_volume)(r, base, place, lod, live, out);
}

/* Run one texture stage of mode 1 through 4 on the span.
   Return a bit for each lane whose coordinates or shadow filter
   require a separate read. A stage that always reads lanes separately
   sets bits only for those exceptions. */
PORT_W_INLINE int PORT_W(texture)(struct port_wide_read const *r, wide_vec const *in,
	wide_vec const lods[PORT_PIXEL_LEVELS], int live, wide_vec (*s)[4])
{
	wide_vec const *at = &in[8 + 4 * r->stage], *lod = &lods[r->stage];
	wide_vec *out = s[PORT_REG_T0 + r->stage];
	int part;
	switch (r->gets)
	{
	case PORT_GETS_FLAT:
	case PORT_GETS_VOLUME:
		return PORT_W(projected)(r, at, lods, live, out);
	case PORT_GETS_CUBE:
		/* port_lookup_lod's counts (0 where the triangle's levels are its own: none counted) */
		PORT_W(count_lod)(r->state, *lod, live);
		return PORT_W(cube)(r, at, lod, live, out);
	case PORT_GETS_SHADOW:
		return PORT_W(shadow)(r, at, lod, live, out);
	case PORT_GETS_PLACE:
		for (part = 0; part < 4; part++)
			out[part] = PORT_W(clamp)(at[part]);
		return 0;
	case PORT_GETS_ONE_COLOR:
		/* (eight pixels' registers keep it from the draw's start; the combiners for four write over theirs) */
		for (part = 0; PORT_WIDE_LANES == 4 && part < 4; part++)
			out[part] = port_w_splat(r->color[part]);
		return 0;
	case PORT_GETS_NOTHING:
		return 0;
	}
	return 0;
}

/* Run the span's texture stages when none uses an earlier texel.
   Return the combined lane masks from PORT_W(texture). A stage that
   always reads lanes separately does not by itself set any bits. */
PORT_W_INLINE int PORT_W(textures)(struct port_pixel_plan const *plan, wide_vec const *in,
	wide_vec const lods[PORT_PIXEL_LEVELS], int live, unsigned band, wide_vec (*s)[4])
{
	DWORD u;
	int odd = 0;
	for (u = 0; u < plan->used_count; u++)
		odd |= PORT_W(texture)(&port_wide_bands[band].reads[plan->used[u]], in, lods, live, s);
	return odd;
}

/* Add to mip_weighed what a flat stage would have added if it had been read,
   so that a skipped read leaves the counts the same. PORT_W(sample_of) and
   PORT_W(spread) count each live lane that blends in a second level, once
   for each of its samples. Other kinds of stage add nothing here. */
PORT_W_INLINE void PORT_W(count_unread)(struct port_wide_read const *r, wide_vec const lods[PORT_PIXEL_LEVELS], int live)
{
	struct port_sampler const *s = r->sampler;
	struct port_pixel_counts *counts = r->state->counts;
	wide_vec lod = lods[r->stage], rest;
	wide_ivec first;
	int weighed, i;
	if (r->gets != PORT_GETS_FLAT || s->mip_filter != D3DTEXF_LINEAR)
		return;
	lod = (wide_vec)((wide_ivec)lod & (lod > port_w_splat(0.0f)));
	first = port_w_whole(lod);
	rest = (wide_vec)((wide_ivec)(lod - port_w_float(first)) & (first < port_w_splati(s->mip_levels - 1)));
	weighed = port_w_bits(rest > port_w_splat(0.0f)) & live;
	if (!weighed)
		return;
	counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)weighed);
	for (i = 1; i < (int)r->texture->most; i++)
		counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed &
			port_w_bits((wide_ivec)lods[PORT_PIXEL_SPREAD(r->stage)] > port_w_splati(i))));
}

/* the lanes whose parts PARTS of a register are all 0 */
PORT_W_INLINE int PORT_W(none_of)(wide_vec const r[4], unsigned parts)
{
	wide_ivec none = port_w_splati(-1);
	int part;
	for (part = 0; part < 4; part++)
		if (parts >> part & 1)
			none &= r[part] == port_w_splat(0.0f);
	return port_w_bits(none);
}

/* Return a mask of lanes whose inputs pass the checks for skipping work
   in PORT_W(textures_dark). Multiplying a NaN by zero still gives a NaN.
   The sum of the colors, fog factor and absolute coordinate values used
   here must be less than 2^40. A NaN fails that test.
   Where the stage divides by q, its absolute value must exceed 2^-40.
   A smaller divisor can make the projected coordinates too large.
   Lanes that fail either check still run through the pixel program. */
static __attribute__((noinline)) int PORT_W(numbers)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec (*s)[4])
{
	wide_vec const most = port_w_splat(1099511627776.0f), least = port_w_splat(1.0f / 1099511627776.0f);
	wide_vec all = port_w_splat(0.0f);
	wide_ivec sound = port_w_splati(-1);
	DWORD u;
	int part;
#define PORT_W_SIZE(v) ((wide_vec)((wide_ivec)(v) & 0x7fffffff))
	for (part = 0; part < 4; part++)
	{
		if (plan->wide_reads & PORT_WIDE_READS_V0)
			all += s[PORT_REG_V0][part];
		if (plan->wide_reads & PORT_WIDE_READS_V1)
			all += s[PORT_REG_V1][part];
	}
	if (plan->fog)
		all += s[PORT_REG_FOG][3];
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		wide_vec const *at = &in[8 + 4 * stage];
		if (plan->alike & (1u << stage))
			continue;
		all += PORT_W_SIZE(at[0]) + PORT_W_SIZE(at[1]);
		/* A flat stage needs no third coordinate except for shadows.
		   Even a NaN reference gives 0 or 1 in a shadow comparison. */
		if (mode != PORT_MODE_FLAT)
			all += PORT_W_SIZE(at[2]);
		if (mode == PORT_MODE_COORDINATES)
			all += PORT_W_SIZE(at[3]);
		else if (mode != PORT_MODE_CUBE)
			sound &= PORT_W_SIZE(at[3]) > least;
	}
#undef PORT_W_SIZE
	return port_w_bits(sound & (all < most));
}

#if PORT_WIDE_LANES == 8
/* Return 1 if the flat stage is sure to give zero in every channel
   selected by r->zero_bits in every lane. Check the texels at the common
   starting level and, if any lane blends levels, at the next level too.
   Return 0 if the starting levels differ, a lane takes several samples,
   or the texels do not establish that the channels are zero. */
PORT_W_INLINE int PORT_W(flat_dark)(struct port_wide_read const *r, wide_vec const at[4], wide_vec const *lods)
{
	struct port_plan_texture const *t = r->texture;
	struct port_plan_level const *l = t->level;
	struct PORT_W(level_filter) filter;
	wide_vec place[2];
	int weighed;
	if (PORT_W(takes_several)(t, r->stage, lods) || !PORT_W(common_level)(r->sampler, lods[r->stage], &l, &filter, &weighed))
		return 0;
	(void)PORT_W(project)(at, place);
	return PORT_W(flat_level_dark)(r, l, place[0], place[1], &filter) &&
		(!weighed || PORT_W(flat_level_dark)(r, l + 1, place[0], place[1], &filter));
}

/* Return 1 if the stages that left the last tested span's color unchanged
   also leave this span's color unchanged. Check their texels before
   filtering and check the inputs of every live lane. On success, count
   the reads that would blend two levels.
   Such spans often lie side by side along a light's black border or
   in the sky beyond a cloud. */
static __attribute__((noinline)) int PORT_W(still_dark)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_wide_band const *b, wide_vec const *in, wide_vec const *lods, int live, wide_vec (*s)[4])
{
	unsigned left;
	DWORD u;
	for (left = b->dark_stages; left; left &= left - 1)
	{
		int const stage = __builtin_ctz(left);
		if (!PORT_W(flat_dark)(&b->reads[stage], &in[8 + 4 * stage], lods))
			return 0;
	}
	if (live & ~PORT_W(numbers)(plan, state, in, s))
		return 0;
	for (u = 0; u < plan->used_count; u++)
		PORT_W(count_unread)(&b->reads[plan->used[u]], lods, live);
	return 1;
}
#else
/* (the four lanes have no such test) */
PORT_W_INLINE int PORT_W(still_dark)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_wide_band const *b, wide_vec const *in, wide_vec const *lods, int live, wide_vec (*s)[4])
{
	(void)plan, (void)state, (void)b, (void)in, (void)lods, (void)live, (void)s;
	return 0;
}
#endif

/* Run the texture stages and skip optional reads when every live
   pixel is sure to stay unchanged. Return the combined lane masks
   from PORT_W(texture) for the stages read.
   port_pixel_plan_dark identifies which parts of one texel, two
   texels or an interpolated vertex color must be zero. Set *DARK to 1 if every
   live lane passes a zero test and the checks in PORT_W(numbers),
   otherwise 0. The number checks matter because zero times a NaN
   is still a NaN. */
PORT_W_INLINE int PORT_W(textures_dark)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec const lods[PORT_PIXEL_LEVELS], int live, unsigned band, wide_vec (*s)[4], int *dark)
{
	struct port_wide_band *b = &port_wide_bands[band];
	DWORD u;
	/* (SOUND: PORT_W(numbers)' lanes, asked for once, when it matters) */
	int odd = 0, none = 0, sound = PORT_W_ALL, asked = 0, black[PORT_TEXTURE_STAGES] = { 0 };
	unsigned dark_stages = 0;   /* the stage or the two whose texels alone leave every lane as it is */
	if (b->dark_stages && PORT_W(still_dark)(plan, state, b, in, lods, live, s))
	{
		*dark = 1;
		return 0;
	}
	if (plan->dark_parts[PORT_TEXTURE_STAGES])
		none |= PORT_W(none_of)(s[PORT_REG_V0], plan->dark_parts[PORT_TEXTURE_STAGES]);
	if (plan->dark_parts[PORT_TEXTURE_STAGES + 1])
		none |= PORT_W(none_of)(s[PORT_REG_V1], plan->dark_parts[PORT_TEXTURE_STAGES + 1]);
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->dark_order[u];
		struct port_wide_read const *r = &b->reads[stage];
		if (u >= plan->dark_read && !(live & ~none))
		{
			if (!asked)
				sound = PORT_W(numbers)(plan, state, in, s);
			asked = 1;
			if (!(live & ~(none & sound)))
			{
				PORT_W(count_unread)(r, lods, live);
				continue;
			}
		}
		odd |= PORT_W(texture)(r, in, lods, live, s);
		if (plan->dark_parts[stage])
		{
			int const own = PORT_W(none_of)(s[PORT_REG_T0 + stage], plan->dark_parts[stage]);
			none |= own;
			dark_stages = own == PORT_W_ALL ? 1u << stage : dark_stages;
		}
		else if (plan->dark_twos[stage])
		{
			unsigned with = plan->dark_twos[stage];
			black[stage] = PORT_W(none_of)(s[PORT_REG_T0 + stage], (unsigned)plan->textures[stage].held & PORT_PARTS_RGB);
			for (; with && black[stage]; with &= with - 1)
			{
				int const other = __builtin_ctz(with), both = black[stage] & black[other];
				none |= both;
				dark_stages = both == PORT_W_ALL ? 1u << stage | 1u << other : dark_stages;
			}
		}
	}
	if (!(live & ~none) && !asked)
		sound = PORT_W(numbers)(plan, state, in, s);
	*dark = !(live & ~(none & sound));
	b->dark_stages = *dark && !(dark_stages & ~b->zero_tests) ? dark_stages : 0;
	return odd;
}

#include "graphics_pixel_lanes_dots.h"

/* Shade a span for which PORT_W(levels_of) found a NaN, reading its textures
   one pixel at a time. port_wide_alone takes up to four pixels of one row
   at a time. Lanes past the span's LANES pixels get 0 in OUT. */
static __attribute__((noinline)) void PORT_W(alone)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, int const *columns, int const *rows, wide_vec const *in, wide_vec *out)
{
	unsigned from = 0, lane, i;
	while (from < lanes)
	{
		port_vec part[25], got[4];
		int __attribute__((aligned(16))) own[PORT_SPAN];
		unsigned count = 1;
		while (count < PORT_SPAN && from + count < lanes && rows[from + count] == rows[from])
			count++;
		for (lane = 0; lane < PORT_SPAN; lane++)
		{
			unsigned which = from + (lane < count ? lane : 0);
			own[lane] = columns[which];
			for (i = 0; i < 25; i++)
				((float *)&part[i])[lane] = ((float const *)&in[i])[which];
			/* Use finite coordinates for a stage of one color to avoid NaN weights. */
			for (i = 0; plan->alike >> i; i++)
				if (plan->alike & (1u << i))
				{
					((float *)&part[8 + 4 * i])[lane] = ((float *)&part[9 + 4 * i])[lane] = ((float *)&part[10 + 4 * i])[lane] = 0.0f;
					((float *)&part[11 + 4 * i])[lane] = 1.0f;
				}
		}
		port_wide_alone(plan, band, count, state, port_wide_bands[band].planes, own, rows[from], part, got);
		for (lane = 0; lane < count; lane++)
			for (i = 0; i < 4; i++)
				((float *)&out[i])[from + lane] = ((float const *)&got[i])[lane];
		from += count;
	}
	for (; from < PORT_WIDE_LANES; from++)
		for (i = 0; i < 4; i++)
			((float *)&out[i])[from] = 0.0f;
}

/* Return the band's texture levels for this span. port_wide_triangle_begin
   sets the levels that hold throughout the triangle, using level 0 for
   cube maps. Compute the varying levels at each pixel.
   Return NULL if PORT_W(lods) detects a NaN. The band reuses this
   storage for later spans and triangles. */
PORT_W_INLINE wide_vec const *PORT_W(levels_of)(struct port_pixel_plan const *plan, unsigned band, int const *columns,
	int const *rows)
{
	struct port_wide_band *b = &port_wide_bands[band];
	return b->varies && !PORT_W(lods)(plan, b, columns, rows) ? NULL : (wide_vec const *)(void const *)b->levels;
}

/* Return the band's PORT_PIXEL_LEVELS vectors for port_wideN_shade,
   including sample counts and steps for stages with several reads.
   Copy any values needed after the band reuses the storage.
   Return NULL if PORT_W(levels_of) fails or a stage uses an earlier
   stage's texel. In either case use port_wideN_span instead. */
void const *PORT_W(levels)(struct port_pixel_plan const *plan, unsigned band, int const *columns, int const *rows)
{
	return plan->wide == PORT_WIDE_PLAIN ? PORT_W(levels_of)(plan, band, columns, rows) : NULL;
}

#if PORT_WIDE_LANES == 8
/* Run the draw's color program on eight pixels. V holds the span's
   registers followed by the values that the steps keep.
   Each step jumps directly to the operation named by its work field.
   The operation reads only the operands it needs and stores its result
   in V at the index given by into. OUT copies a result to the output.
   END stops the program.
   See graphics_combiners_eight_list.h. */
static __attribute__((noinline)) void PORT_W(steps)(struct port_mix_do const *step, wide_vec *v, wide_vec *out)
{
#define PORT_DO_LABEL(name) &&name,
	static void const *const works[PORT_DO_COUNT] = { PORT_DO_WORKS(PORT_DO_LABEL) };
#undef PORT_DO_LABEL
#define PORT_DO(name, value) name: v[step->into] = (wide_vec)(value); step++; goto *works[step->work]
#define PORT_DO_A v[step->a]
#define PORT_DO_B v[step->b]
#define PORT_DO_C v[step->c]
	goto *works[step->work];
	PORT_DO(ADD, PORT_DO_A + PORT_DO_B);
	PORT_DO(ADD_NUMBER, PORT_DO_A + port_w_splat(step->number));
	PORT_DO(SUB, PORT_DO_A - PORT_DO_B);
	PORT_DO(NUMBER_SUB, port_w_splat(step->number) - PORT_DO_A);
	PORT_DO(MUL, PORT_DO_A * PORT_DO_B);
	PORT_DO(MUL_NUMBER, PORT_DO_A * port_w_splat(step->number));
	PORT_DO(MUL_ADD, PORT_DO_A * PORT_DO_B + PORT_DO_C);
	PORT_DO(MUL_ADD_NUMBER, PORT_DO_A * port_w_splat(step->number) + port_w_splat(step->second));
	PORT_DO(LEAST, port_w_least(port_w_splat(step->number), PORT_DO_A));
	PORT_DO(MOST, port_w_most(port_w_splat(step->number), PORT_DO_A));
	PORT_DO(BOUNDS, port_w_most(port_w_splat(step->second), port_w_least(port_w_splat(step->number), PORT_DO_A)));
	/* (all ones where the bit is clear, and AB taken there) */
	PORT_DO(BIT, (port_w_whole(PORT_DO_A) & (wide_ivec)port_w_splat(step->number)) == 0);
	PORT_DO(PICK, port_w_select((wide_ivec)PORT_DO_A, PORT_DO_B, PORT_DO_C));
	PORT_DO(NUMBER, port_w_splat(step->number));
OUT:
	out[step->into] = PORT_DO_A;
	step++;
	goto *works[step->work];
END:
	return;
#undef PORT_DO
#undef PORT_DO_A
#undef PORT_DO_B
#undef PORT_DO_C
}

/* Return 1 if the draw has a color program for eight pixels, as machine code or
   as a list of steps. PORT_W(program), below, runs it on the registers S and
   puts the colors in OUT. In the form of two halves the machine code does
   four pixels, so it runs once for each half. */
PORT_W_INLINE int PORT_W(has_program)(struct port_pixel_plan const *plan)
{
	return plan->code_eight || plan->steps;
}

PORT_W_INLINE void PORT_W(program)(struct port_pixel_plan const *plan, wide_vec (*s)[4], void *out)
{
	if (!plan->code_eight)
	{
		PORT_W(steps)(plan->steps, s[0], (wide_vec *)out);
		return;
	}
	plan->code_eight(s, out);
#ifdef PORT_WIDE_HALVES
	plan->code_eight((port_vec *)(void *)s + 1, (port_vec *)out + 1);
#endif
}
#endif

/* Run the color program on the registers S with the four-pixel combiners and
   put the colors in OUT. The combiners are the plan's machine code, or
   port_span_combine where it has none. First set the registers that the
   textures and colors do not fill: to 0, to the fog color, and R0's alpha
   to stage 0's alpha. */
PORT_W_INLINE void PORT_W(combine)(struct port_pixel_plan *plan, unsigned band, wide_vec (*s)[4], wide_vec *out)
{
	unsigned zero;
	int part;
#if PORT_WIDE_LANES == 8
	/* a half after the other, in the registers for four. What the textures'
	   parts do not hold (port_mix_make found that nothing comes of them) is
	   0 here and not what an earlier draw left: these combiners work it out
	   all the same, and 0 times a value that is NaN would be NaN */
	port_vec (*four)[4] = port_plan_bands[band].s, got[4], none = port_vsplat(0.0f);
	int half, stage, slot;
	for (half = 0; half < 2; half++)
	{
		for (zero = plan->span_zero | plan->wide_zero; zero; zero &= zero - 1)
		{
			port_vec *r = four[__builtin_ctz(zero)];
			r[0] = r[1] = r[2] = r[3] = none;
		}
		for (slot = PORT_REG_V0; slot <= PORT_REG_V1; slot++)
			for (part = 0; part < 4; part++)
				four[slot][part] = plan->wide_reads & (PORT_WIDE_READS_V0 << (slot - PORT_REG_V0)) ?
					((port_vec const *)&s[slot][part])[half] : none;
		for (part = 0; part < 3 + !plan->fog; part++)
			four[PORT_REG_FOG][part] = port_vsplat(plan->fog_color[part]);
		if (plan->fog)
			four[PORT_REG_FOG][3] = ((port_vec const *)&s[PORT_REG_FOG][3])[half];
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			unsigned held = plan->alike >> stage & 1 ? 15 : (unsigned)plan->textures[stage].held;
			slot = PORT_REG_T0 + stage;
			if (!(plan->wide_zero >> slot & 1))
				for (part = 0; part < 4; part++)
					four[slot][part] = held >> part & 1 ? ((port_vec const *)&s[slot][part])[half] : none;
		}
		four[PORT_REG_R0][3] = four[PORT_REG_T0][3];
		if (plan->code)
		{
			plan->code(four);
			memcpy(got, &port_plan_bands[band].span_work[12], sizeof(got));
		}
		else
			port_span_combine(plan, four, got);
		for (part = 0; part < 4; part++)
			((port_vec *)&out[part])[half] = got[part];
	}
#else
	for (zero = plan->span_zero | plan->wide_zero; zero; zero &= zero - 1)
	{
		wide_vec *r = s[__builtin_ctz(zero)];
		r[0] = r[1] = r[2] = r[3] = port_w_splat(0.0f);
	}
	for (part = 0; part < 3 + !plan->fog; part++)
		s[PORT_REG_FOG][part] = port_w_splat(plan->fog_color[part]);
	s[PORT_REG_R0][3] = s[PORT_REG_T0][3];
	if (plan->code)
	{
		plan->code(s);
		for (part = 0; part < 4; part++)
			out[part] = (wide_vec)port_plan_bands[band].span_work[12 + part];
	}
	else
		port_span_combine(plan, port_plan_bands[band].s, (port_vec *)out);
#endif
}

/* Clamp the vertex colors and fog factor that the pixel program reads. */
PORT_W_INLINE void PORT_W(load_inputs)(struct port_pixel_plan const *plan,
	wide_vec const *in, wide_vec (*s)[4])
{
	int part;
	if (plan->wide_reads & PORT_WIDE_READS_V0)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V0][part] = PORT_W(clamp)(in[part]);
	if (plan->wide_reads & PORT_WIDE_READS_V1)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V1][part] = PORT_W(clamp)(in[4 + part]);
	if (plan->fog)
		s[PORT_REG_FOG][3] = PORT_W(clamp)(in[24]);
}

/* Compute the span's colors from its inputs and texture levels.
   Return 1 if the tests of PORT_W(textures_dark) show that every pixel
   keeps its color. OUT is then all 0. Otherwise return 0.
   Set DOTS for draws whose stages use earlier texels. PORT_W(dots)
   uses POINT for the coordinates and their changes at each pixel.
   Without POINT, dot-product lookups use level 0. */
PORT_W_INLINE int PORT_W(shade_of)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, wide_vec const *in, wide_vec const *lods, wide_vec const (*point)[3][4], int dots,
	wide_vec *out)
{
#if PORT_WIDE_LANES == 8
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_wide_registers[band].s;
#else
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_plan_bands[band].s;
#endif
	wide_ivec left_out = { 0 };
	int part, odd;
	PORT_W(load_inputs)(plan, in, s);
	state->counts->shaded += lanes;
	if (!dots && plan->dark)
	{
		int dark;
		odd = PORT_W(textures_dark)(plan, state, in, lods, (1 << lanes) - 1, band, s, &dark);
		if (dark)
		{
			for (part = 0; part < 4; part++)
				out[part] = port_w_splat(0.0f);
			return 1;
		}
	}
	else
		odd = dots ? PORT_W(dots)(plan, state, in, lods, point, (1 << lanes) - 1, band, s) :
			PORT_W(textures)(plan, in, lods, (1 << lanes) - 1, band, s);
	/* Mark alpha in [-PORT_ALPHA_KILLED, PORT_ALPHA_KILLED) before the
	   program can overwrite the texture registers. */
	if (__builtin_expect(plan->kill != 0, 0))
	{
		int killing_stage;
		for (killing_stage = 0; plan->kill >> killing_stage; killing_stage++)
			if (plan->kill >> killing_stage & 1)
				left_out |= (s[PORT_REG_T0 + killing_stage][3] < port_w_splat(PORT_ALPHA_KILLED)) &
					(s[PORT_REG_T0 + killing_stage][3] >= port_w_splat(-PORT_ALPHA_KILLED));
		state->counts->shaded -= (unsigned long)__builtin_popcount((unsigned)port_w_bits(left_out) & ((1u << lanes) - 1));
	}
	(void)odd;
#if PORT_WIDE_LANES == 8
	/* (its code knows the registers that hold one number, and an alpha of
	   1, which a lane read by itself may not have) */
	if (PORT_W(has_program)(plan) && !odd)
		PORT_W(program)(plan, s, out);
	else
#endif
	{
		PORT_W(combine)(plan, band, s, out);
	}
	if (__builtin_expect(plan->kill != 0, 0))
		out[3] = (wide_vec)((left_out & port_w_splati(PORT_PIXEL_LEFT_OUT)) | (~left_out & (wide_ivec)out[3]));
	return 0;
}

/* Compute a span's colors from INPUTS, laid out as for port_wideN_span, and
   LEVELS, as port_wideN_levels gives them. Its pixels may be of several
   triangles. Killed pixels have PORT_PIXEL_LEFT_OUT for alpha.
   Return 1 if the zero tests show that every pixel keeps its color. COLORS is then all 0.
   Otherwise return 0. */
int PORT_W(shade)(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	void const *inputs, void const *levels, void *colors)
{
	return PORT_W(shade_of)(plan, band, lanes, state, (wide_vec const *)inputs, (wide_vec const *)levels, NULL, 0,
		(wide_vec *)colors);
}

/* the span of a draw with stages that look at an earlier one's texel */
static __attribute__((noinline)) void PORT_W(span_dots)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, int const *columns, int const *rows, wide_vec const *in, wide_vec const *lods,
	wide_vec *out)
{
	struct port_lod_planes const *planes = port_wide_bands[band].planes;
	wide_vec point[PORT_TEXTURE_STAGES][3][4];
	int points = plan->points && planes && planes->needs;
	if (points)
		PORT_W(points)(planes, columns, rows, point);
	PORT_W(shade_of)(plan, band, lanes, state, in, lods, points ? (wide_vec const (*)[3][4])point : NULL, 1, out);
}

/* a span's colors. INPUTS: a vector a part (a pixel a lane; a lane past
   the span's LANES pixels holds its first pixel's): the first color's
   four parts, the second's, the four stages' coordinates, the fog factor;
   those port_pixel_plan_wide leaves out may hold anything.
   COLUMNS and ROWS: the pixels' places in the triangle begun
   (port_wide_triangle_begin). COLORS: red, green, blue, alpha
   (PORT_PIXEL_LEFT_OUT for a killed pixel's alpha).
   Return 1 if the zero tests show that every pixel keeps its color. COLORS is then all 0.
   Otherwise return 0. */
int PORT_W(span)(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	int const *columns, int const *rows, void const *inputs, void *colors)
{
	wide_vec const *lods = PORT_W(levels_of)(plan, band, columns, rows);
	if (lods && plan->wide == PORT_WIDE_PLAIN)
		return PORT_W(shade)(plan, band, lanes, state, inputs, lods, colors);
	if (lods)
		PORT_W(span_dots)(plan, band, lanes, state, columns, rows, (wide_vec const *)inputs, lods, (wide_vec *)colors);
	else
		PORT_W(alone)(plan, band, lanes, state, columns, rows, (wide_vec const *)inputs, (wide_vec *)colors);
	return 0;
}

#if PORT_WIDE_LANES == 8
#include "graphics_pixel_lanes_dark.h"
#endif
#include "graphics_pixel_lanes_passes.h"
