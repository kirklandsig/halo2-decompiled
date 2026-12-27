/* port/graphics/graphics_raster_lanes.h draws a triangle's rows in one band,
   four or eight columns at a time. Start at PORT_W(rows_of) for the row
   loop. PORT_W(rows) chooses its form. PORT_W(covered) separately finds
   the rows of a small triangle that have a covered pixel.

   graphics_raster.c includes this file once for each form in graphics_lanes.h.
   Its section "the band walk four or eight columns at a time" explains
   what each lane does. */

#include "graphics_lanes.h"

/* the lanes' numbers */
PORT_W_INLINE wide_ivec PORT_W(count)(void)
{
#if PORT_WIDE_LANES == 8
	return (wide_ivec){ 0, 1, 2, 3, 4, 5, 6, 7 };
#else
	return (wide_ivec){ 0, 1, 2, 3 };
#endif
}

/* pixels waiting to be finished: up to a span, and room for one more
   group's lanes behind it */
struct __attribute__((aligned(32))) PORT_W(waiting)
{
	int column[2 * PORT_WIDE_LANES], row[2 * PORT_WIDE_LANES], depth[2 * PORT_WIDE_LANES];
	float edge[3][2 * PORT_WIDE_LANES];
};

/* below 0 gives 0, else above 1 gives 1, else the value (not a number: as
   it is), as port_clamp */
PORT_W_INLINE wide_vec PORT_W(clamp)(wide_vec v)
{
	return port_w_most(port_w_splat(0.0f), port_w_least(port_w_splat(1.0f), v));
}

/* the lanes of whole numbers A a compare function keeps against B: its
   answers above, equal and below as port_raster_compare_bits gives them */
PORT_W_INLINE wide_ivec PORT_W(compares)(unsigned bits, wide_ivec a, wide_ivec b)
{
	wide_ivec kept = { 0 };
	if (bits & 1)
		kept |= a > b;
	if (bits & 2)
		kept |= a == b;
	if (bits & 4)
		kept |= a < b;
	return kept;
}

/* the depth words WORDS after a stencil operation, a word a lane
   (port_pixel_stencil_word's steps) */
PORT_W_INLINE wide_ivec PORT_W(stencil)(struct port_pixel_state const *pixel, DWORD operation, wide_ivec words)
{
	wide_ivec old = words & 0xff, value, one = port_w_splati(1), mask = port_w_splati(pixel->stencil_write_mask);
	switch (operation)
	{
	case D3DSTENCILOP_REPLACE: value = port_w_splati(pixel->stencil_reference); break;
	case 0: value = old ^ old; break;
	case PORT_STENCIL_INCREMENT_SATURATE: value = old + (one & (old < 255)); break;
	case PORT_STENCIL_DECREMENT_SATURATE: value = old - (one & (old > 0)); break;
	case PORT_STENCIL_INVERT: value = ~old; break;
	case PORT_STENCIL_INCREMENT_WRAP: value = old + one; break;
	case PORT_STENCIL_DECREMENT_WRAP: value = old - one; break;
	default: return words;
	}
	return (words & ~mask) | (value & mask);
}

/* a blend factor's four parts, a pixel a lane (graphics_plan.c's port_plan_factor, a part a vector), of
   the draw's colors S, the target's D and the blend's own color K */
PORT_W_INLINE void PORT_W(factors)(DWORD factor, wide_vec const s[4], wide_vec const d[4], float const k[4], wide_vec out[4])
{
	wide_vec const one = port_w_splat(1.0f);
	int c;
#define PORT_W_PARTS(value) for (c = 0; c < 4; c++) out[c] = (value); break
	switch (factor)
	{
	case PORT_BLEND_ZERO: PORT_W_PARTS(port_w_splat(0.0f));
	case PORT_BLEND_SRC_COLOR: PORT_W_PARTS(s[c]);
	case PORT_BLEND_INV_SRC_COLOR: PORT_W_PARTS(one - s[c]);
	case D3DBLEND_SRCALPHA: PORT_W_PARTS(s[3]);
	case D3DBLEND_INVSRCALPHA: PORT_W_PARTS(one - s[3]);
	case PORT_BLEND_DEST_ALPHA: PORT_W_PARTS(d[3]);
	case PORT_BLEND_INV_DEST_ALPHA: PORT_W_PARTS(one - d[3]);
	case PORT_BLEND_DEST_COLOR: PORT_W_PARTS(d[c]);
	case PORT_BLEND_INV_DEST_COLOR: PORT_W_PARTS(one - d[c]);
	case PORT_BLEND_SRC_ALPHA_SAT:
		out[0] = out[1] = out[2] = port_w_select(s[3] < one - d[3], s[3], one - d[3]);
		out[3] = one;
		break;
	case D3DBLEND_CONSTANTCOLOR: PORT_W_PARTS(port_w_splat(k[c]));
	case PORT_BLEND_INV_CONSTANT_COLOR: PORT_W_PARTS(port_w_splat(1.0f - k[c]));
	case D3DBLEND_CONSTANTALPHA: PORT_W_PARTS(port_w_splat(k[3]));
	case D3DBLEND_INVCONSTANTALPHA: PORT_W_PARTS(port_w_splat(1.0f - k[3]));
	default: PORT_W_PARTS(one);
	}
#undef PORT_W_PARTS
}

/* a target word's byte (0 to 255, a lane each) over 255, as the pixel
   stage's table gives it (port_wide_part there, checked at the start for
   every byte before port_pixel_plan_wide allows a draw) */
PORT_W_INLINE wide_vec PORT_W(byte)(wide_ivec bytes)
{
	wide_vec n = port_w_float(bytes);
	return n * port_w_splat(1.0f / 256.0f + 1.0f / 65536.0f) +
		n * port_w_splat((float)(1.0 / 255.0 - (1.0 / 256.0 + 1.0 / 65536.0)));
}

/* a span's inputs from the triangle's corners, a part a vector. SKIP:
   the groups of parts to leave out, a bit a group */
PORT_W_INLINE void PORT_W(inputs_of)(struct port_raster_wide const *w, struct PORT_W(waiting) const *p, wide_vec in[25],
	unsigned skip)
{
	int i, k, c;
	if (w->perspective)
	{
		/* each corner's share: port_raster_band's steps */
		wide_vec share[3], sum;
		for (i = 0; i < 3; i++)
		{
			int corner = w->order[(i + 2) % 3];
			share[corner] = *(wide_vec const *)p->edge[i] * port_w_splat(w->over_area) * port_w_splat(w->over_w[corner]);
		}
		sum = share[0] + share[1] + share[2];
		sum = (wide_vec)((wide_ivec)(port_w_splat(1.0f) / sum) & (sum > port_w_splat(0.0f)));
		for (i = 0; i < 3; i++)
			share[i] *= sum;
#define PORT_W_SHARED(a, b, c) (port_w_splat(a) * share[0] + port_w_splat(b) * share[1] + port_w_splat(c) * share[2])
		if (w->reads & PORT_WIDE_READS_V0)
			for (c = 0; c < 4; c++)
				in[c] = PORT_W_SHARED(w->triangle->color[0][c], w->triangle->color[1][c], w->triangle->color[2][c]);
		if (w->reads & PORT_WIDE_READS_V1)
			for (c = 0; c < 4; c++)
				in[4 + c] = PORT_W_SHARED(w->triangle->specular[0][c], w->triangle->specular[1][c], w->triangle->specular[2][c]);
		for (k = 0; k < w->group_count; k++)
		{
			int const group = w->groups[k], stage = group - 1;
			float const *first, *second, *third;
			if (!group || (skip >> group & 1))
				continue;
			first = w->triangle->texture[0][stage];
			second = w->triangle->texture[1][stage];
			third = w->triangle->texture[2][stage];
			in[4 + 4 * group] = PORT_W_SHARED(first[0], second[0], third[0]);
			in[5 + 4 * group] = PORT_W_SHARED(first[1], second[1], third[1]);
			/* (few stages read a third coordinate) */
			if (w->reads & (PORT_WIDE_READS_R << stage))
				in[6 + 4 * group] = PORT_W_SHARED(first[2], second[2], third[2]);
			in[7 + 4 * group] = PORT_W_SHARED(first[3], second[3], third[3]);
		}
		if (w->fog_used)
			in[24] = PORT_W_SHARED(w->triangle->fog[0], w->triangle->fog[1], w->triangle->fog[2]);
#undef PORT_W_SHARED
	}
	else
	{
		wide_vec at = port_w_float(*(wide_ivec const *)p->column) - port_w_splat(w->fx);
		wide_vec down = port_w_float(*(wide_ivec const *)p->row) - port_w_splat(w->fy);
		if (w->reads & PORT_WIDE_READS_V0)
			for (c = 0; c < 4; c++)
				in[c] = port_w_splat(w->triangle->color[0][c]) + port_w_splat(w->color_dx[c]) * at +
					port_w_splat(w->color_dy[c]) * down;
		for (k = 0; k < w->group_count; k++)
		{
			int group = w->groups[k];
			float const *corner = port_part(w->triangle, 0, 4 * group);
			if ((!group && !(w->reads & PORT_WIDE_READS_V1)) || (skip >> group & 1))
				continue;
			for (c = 0; c < 4; c++)
				in[4 + 4 * group + c] = port_w_splat(corner[c]) + port_w_splat(w->part_dx[4 * group + c]) * at +
					port_w_splat(w->part_dy[4 * group + c]) * down;
		}
		if (w->fog_used)
			in[24] = port_w_splat(w->triangle->fog[0]) + port_w_splat(w->part_dx[PORT_PIXEL_FOG_PART]) * at +
				port_w_splat(w->part_dy[PORT_PIXEL_FOG_PART]) * down;
	}
}

PORT_W_INLINE void PORT_W(inputs)(struct port_raster_wide const *w, struct PORT_W(waiting) const *p, wide_vec in[25])
{
	PORT_W(inputs_of)(w, p, in, w->skip);
}

/* a span's written words again in the row below (a draw whose even rows
   alone are worked out; the target has an even number of rows and the
   depth has at least as many, so there is one) */
static __attribute__((noinline)) void PORT_W(twice)(struct port_raster_wide const *w, DWORD *const *pixels,
	DWORD *const *depths, int bits, unsigned lanes, int adjacent)
{
	struct port_pixel_state const *pixel = w->pixel;
	size_t down = w->target->pitch, deep = pixel->depth_pitch;
	unsigned lane;
	if (adjacent && bits == PORT_W_ALL)
	{
		if (w->mask)
			port_w_store((DWORD *)((BYTE *)pixels[0] + down), port_w_load(pixels[0]));
		if (pixel->writes_depth || pixel->stencil)
			port_w_store((DWORD *)((BYTE *)depths[0] + deep), port_w_load(depths[0]));
		return;
	}
	for (lane = 0; lane < lanes; lane++)
		if (bits & (1 << lane))
		{
			DWORD *at = adjacent ? pixels[0] + lane : pixels[lane], *word = adjacent ? depths[0] + lane : depths[lane];
			if (w->mask)
				*(DWORD *)((BYTE *)at + down) = *at;
			if (pixel->writes_depth || pixel->stencil)
				*(DWORD *)((BYTE *)word + deep) = *word;
			/* (the column after it, in both rows) */
			if (w->half == 2)
			{
				if (w->mask)
					at[1] = ((DWORD *)((BYTE *)at + down))[1] = *at;
				if (pixel->writes_depth || pixel->stencil)
					word[1] = ((DWORD *)((BYTE *)word + deep))[1] = *word;
			}
		}
}

/* every second word from AT on, and a vector's words each in two columns of
   two rows, DOWN bytes apart (a draw whose even columns and rows alone are
   worked out) */
#if PORT_WIDE_LANES == 8
#define PORT_W_EVENS(a, b) __builtin_shufflevector(a, b, 0, 2, 4, 6, 8, 10, 12, 14)
#define PORT_W_FIRST_PAIRS(v) __builtin_shufflevector(v, v, 0, 0, 1, 1, 2, 2, 3, 3)
#define PORT_W_LAST_PAIRS(v) __builtin_shufflevector(v, v, 4, 4, 5, 5, 6, 6, 7, 7)
#else
#define PORT_W_EVENS(a, b) __builtin_shufflevector(a, b, 0, 2, 4, 6)
#define PORT_W_FIRST_PAIRS(v) __builtin_shufflevector(v, v, 0, 0, 1, 1)
#define PORT_W_LAST_PAIRS(v) __builtin_shufflevector(v, v, 2, 2, 3, 3)
#endif
PORT_W_INLINE wide_ivec PORT_W(evens)(DWORD const *at)
{
	return PORT_W_EVENS(port_w_load(at), port_w_load(at + PORT_WIDE_LANES));
}

PORT_W_INLINE void PORT_W(fours)(DWORD *at, size_t down, wide_ivec v)
{
	wide_ivec first = PORT_W_FIRST_PAIRS(v), last = PORT_W_LAST_PAIRS(v);
	port_w_store(at, first);
	port_w_store(at + PORT_WIDE_LANES, last);
	port_w_store((DWORD *)((BYTE *)at + down), first);
	port_w_store((DWORD *)((BYTE *)at + down) + PORT_WIDE_LANES, last);
}
#undef PORT_W_EVENS
#undef PORT_W_FIRST_PAIRS
#undef PORT_W_LAST_PAIRS

/* BITS marks the lanes that still write. ADJACENT is 1 for consecutive
   columns or 2 for a full span of even columns (APART), otherwise 0. */
struct PORT_W(writing)
{
	unsigned lanes;
	int bits, adjacent, apart;
};

/* Update the mask of lanes to write and return 1 if any survive.
   First discard pixels killed by a texel's zero alpha. Then count and
   discard pixels that fail the alpha test. If any lane drops out of a
   full group of even columns, mark the survivors for individual writes. */
PORT_W_INLINE int PORT_W(keep_alpha)(struct port_pixel_state *pixel, struct PORT_W(writing) *span, wide_vec const out[4])
{
	/* the pixels a texel's alpha of 0 leaves out (PORT_PIXEL_LEFT_OUT) */
	if (__builtin_expect(pixel->kill != 0, 0))
	{
		span->bits &= ~port_w_bits((wide_ivec)out[3] == port_w_splati(PORT_PIXEL_LEFT_OUT));
		if (!span->bits)
			return 0;
	}
	/* the alpha test (the alpha to the nearest whole 255th: a value that is
	   not a number converts to 0x80000000, above every reference) */
	if (pixel->alpha_test)
	{
		wide_ivec alpha = port_w_nearest(PORT_W(clamp)(out[3]) * port_w_splat(255.0f)), turn = port_w_splati(0x80000000u);
		int kept = port_w_bits(PORT_W(compares)(port_raster_compare_bits(pixel->alpha_function), alpha ^ turn,
			port_w_splati(pixel->alpha_reference) ^ turn));
		pixel->counts->alpha_tested_out += (unsigned long)__builtin_popcount((unsigned)(span->bits & ~kept));
		span->bits &= kept;
		if (!span->bits)
			return 0;
	}
	if (span->apart && span->bits != PORT_W_ALL)
		span->adjacent = span->apart = 0;
	return 1;
}

struct PORT_W(targets)
{
	DWORD *pixels[PORT_WIDE_LANES], *depths[PORT_WIDE_LANES];
};

/* Locate the first pair of colour and depth words or a pair per lane for scattered pixels.
   Unused lanes read the first pixel. */
PORT_W_INLINE void PORT_W(locate_pixels)(struct port_raster_wide const *w, struct PORT_W(writing) const *span,
	int const *column, int const *row, struct PORT_W(targets) *to)
{
	struct port_pixel_state const *pixel = w->pixel;
	DWORD **pixels = to->pixels, **depths = to->depths;
	unsigned lane;
	if (span->adjacent)
	{
		pixels[0] = (DWORD *)(w->target->bits + (size_t)row[0] * w->target->pitch) + column[0];
		depths[0] = pixel->depth || pixel->stencil ?
			(DWORD *)(pixel->depth_bits + (size_t)row[0] * pixel->depth_pitch) + column[0] : NULL;
	}
	else
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		{
			unsigned from = lane < span->lanes ? lane : 0;
			pixels[lane] = (DWORD *)(w->target->bits + (size_t)row[from] * w->target->pitch) + column[from];
			depths[lane] = pixel->depth || pixel->stencil ?
				(DWORD *)(pixel->depth_bits + (size_t)row[from] * pixel->depth_pitch) + column[from] : NULL;
		}
}

/* Blend the span's colours with the target and count the lanes that survived both alpha checks. */
PORT_W_INLINE void PORT_W(blend)(struct port_raster_wide const *w, struct PORT_W(writing) const *span,
	DWORD *const *pixels, wide_vec out[4])
{
	struct port_pixel_state *pixel = w->pixel;
	int c;
	wide_ivec words;
	wide_vec d[4];
	if (span->apart)
		words = PORT_W(evens)(pixels[0]);
	else if (span->adjacent)
		words = port_w_load(pixels[0]);
	else
#if PORT_WIDE_LANES == 8
		words = (wide_ivec){ (int)*pixels[0], (int)*pixels[1], (int)*pixels[2], (int)*pixels[3], (int)*pixels[4],
			(int)*pixels[5], (int)*pixels[6], (int)*pixels[7] };
#else
		words = (wide_ivec){ (int)*pixels[0], (int)*pixels[1], (int)*pixels[2], (int)*pixels[3] };
#endif
	d[0] = PORT_W(byte)(port_w_down(words, 16) & 0xff);
	d[1] = PORT_W(byte)(port_w_down(words, 8) & 0xff);
	d[2] = PORT_W(byte)(words & 0xff);
	d[3] = PORT_W(byte)(port_w_down(words, 24));
	if (pixel->operation == 0x8007 || pixel->operation == 0x8008)
		for (c = 0; c < 4; c++)
			out[c] = PORT_W(clamp)(pixel->operation == 0x8007 ? port_w_select(out[c] < d[c], out[c], d[c]) :
				port_w_select(out[c] > d[c], out[c], d[c]));
	else
	{
		wide_vec source[4], destination[4];
		PORT_W(factors)(pixel->source_factor, out, d, w->blend_constant, source);
		PORT_W(factors)(pixel->destination_factor, out, d, w->blend_constant, destination);
		for (c = 0; c < 4; c++)
		{
			wide_vec s, t;
			/* a part the target does not take is not worked out */
			if (!(w->mask & (c == 3 ? 0xff000000u : 0xff0000u >> (8 * c))))
				continue;
			s = out[c] * source[c];
			t = d[c] * destination[c];
			out[c] = PORT_W(clamp)(pixel->operation == 0x800a ? s - t : pixel->operation == 0x800b ? t - s : s + t);
		}
	}
	pixel->counts->blended += (unsigned long)__builtin_popcount((unsigned)span->bits);
}

/* Write the new depths, keeping the low byte of each word for the stencil. */
PORT_W_INLINE void PORT_W(write_depth)(struct port_pixel_state const *pixel, struct PORT_W(writing) const *span,
	DWORD *const *depths, int const *depth)
{
	unsigned lane;
	if (span->apart)
		PORT_W(fours)(depths[0], pixel->depth_pitch, (PORT_W(evens)(depths[0]) & 0xff) | port_w_up(*(wide_ivec const *)depth, 8));
	else if (span->adjacent && span->bits == PORT_W_ALL)
		port_w_store(depths[0], (port_w_load(depths[0]) & 0xff) | port_w_up(*(wide_ivec const *)depth, 8));
	else
		for (lane = 0; lane < span->lanes; lane++)
			if (span->bits & (1 << lane))
			{
				DWORD *word = span->adjacent ? depths[0] + lane : depths[lane];
				*word = ((DWORD)depth[lane] << 8) | (*word & 0xffu);
			}
}

/* Apply the stencil pass operation to the surviving lanes. */
PORT_W_INLINE void PORT_W(write_stencil)(struct port_pixel_state const *pixel, struct PORT_W(writing) const *span,
	DWORD *const *depths)
{
	unsigned lane;
	if (!pixel->stencil)
		return;
	if (span->apart)
		PORT_W(fours)(depths[0], pixel->depth_pitch, PORT_W(stencil)(pixel, pixel->stencil_pass, PORT_W(evens)(depths[0])));
	else if (span->adjacent && span->bits == PORT_W_ALL)
		port_w_store(depths[0], PORT_W(stencil)(pixel, pixel->stencil_pass, port_w_load(depths[0])));
	else
		for (lane = 0; lane < span->lanes; lane++)
			if (span->bits & (1 << lane))
			{
				DWORD *word = span->adjacent ? depths[0] + lane : depths[lane];
				*word = port_pixel_stencil_word(pixel, pixel->stencil_pass, *word);
			}
}

/* Round and saturate one channel as in port_word_nearest, then shift
   its bytes into position in the colour words. */
PORT_W_INLINE wide_ivec PORT_W(channel_bytes)(wide_vec value, int shift)
{
	wide_vec v = value - port_w_splat(PORT_RASTER_NUDGE);
	wide_vec sum = v * port_w_splat(255.0f) + port_w_splat(8388608.0f);
	wide_ivec byte = ((wide_ivec)sum | (v >= port_w_splat(1.0f))) & 0xff & (v > port_w_splat(0.0f));
	return port_w_up(byte, shift);
}

/* Round each channel as in port_word_nearest and write only the bytes selected by the draw's mask. */
PORT_W_INLINE void PORT_W(write_colour)(struct port_raster_wide const *w, struct PORT_W(writing) const *span,
	DWORD *const *pixels, wide_vec const out[4])
{
	int c;
	unsigned lane;
	wide_ivec word = { 0 };
	DWORD __attribute__((aligned(32))) words[PORT_WIDE_LANES];
	for (c = 0; c < 4; c++)
		word |= PORT_W(channel_bytes)(out[c], c == 3 ? 24 : 16 - 8 * c);
	if (span->apart)
	{
		if (w->mask != 0xffffffffu)
			word = (word & port_w_splati(w->mask)) | (PORT_W(evens)(pixels[0]) & port_w_splati(~w->mask));
		PORT_W(fours)(pixels[0], w->target->pitch, word);
	}
	else if (span->adjacent && span->bits == PORT_W_ALL)
	{
		if (w->mask != 0xffffffffu)
			word = (word & port_w_splati(w->mask)) | (port_w_load(pixels[0]) & port_w_splati(~w->mask));
		port_w_store(pixels[0], word);
	}
	else
	{
		port_w_store(words, word);
		for (lane = 0; lane < span->lanes; lane++)
			if (span->bits & (1 << lane))
			{
				DWORD *at = span->adjacent ? pixels[0] + lane : pixels[lane];
				*at = (*at & ~w->mask) | (words[lane] & w->mask);
			}
	}
}

/* Write a shaded span and return the number of pixels it contributes to a visibility test.
   ADJACENT 2 means a whole span whose columns are two apart. */
PORT_W_INLINE unsigned long PORT_W(finish)(struct port_raster_wide const *w, int const *column, int const *row,
	int const *depth, unsigned lanes, int adjacent, wide_vec out[4])
{
	struct port_pixel_state *pixel = w->pixel;
	struct PORT_W(targets) to;
	struct PORT_W(writing) span = { lanes, (1 << lanes) - 1, adjacent, adjacent == 2 };
	if (!PORT_W(keep_alpha)(pixel, &span, out))
		return 0;
	PORT_W(locate_pixels)(w, &span, column, row, &to);
	if (pixel->blend)
		PORT_W(blend)(w, &span, to.pixels, out);
	if (pixel->depth && pixel->writes_depth)
		PORT_W(write_depth)(pixel, &span, to.depths, depth);
	PORT_W(write_stencil)(pixel, &span, to.depths);
	if (w->mask)
		PORT_W(write_colour)(w, &span, to.pixels, out);
	if (span.apart)
		return 4ul * PORT_WIDE_LANES;
	if (w->half)
	{
		/* Count both rows and, for half == 2, both columns. */
		PORT_W(twice)(w, to.pixels, to.depths, span.bits, span.lanes, span.adjacent);
		return (w->half == 2 ? 4ul : 2ul) * (unsigned long)__builtin_popcount((unsigned)span.bits);
	}
	return (unsigned long)__builtin_popcount((unsigned)span.bits);
}

/* PORT_W(finish) for a span whose pixels may be UNCHANGED: of those that have nothing written but
   their color, only the counts are left to do. */
PORT_W_INLINE unsigned long PORT_W(finish_shaded)(struct port_raster_wide const *w, int unchanged,
	int const *column, int const *row, int const *depth, unsigned lanes, int adjacent, wide_vec out[4])
{
	if (unchanged && w->color_alone)
	{
		w->pixel->counts->blended += lanes;
		return lanes;
	}
	return PORT_W(finish)(w, column, row, depth, lanes, adjacent, out);
}

/* Compute the inputs for one triangle's span, shade it and write the
   surviving pixels. Return the number of pixels that count toward
   visibility. Set ADJACENT for consecutive columns. Use out_apart
   for a full span of even columns two apart. */
static __attribute__((noinline)) unsigned long PORT_W(out)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p, unsigned lanes, int adjacent)
{
	wide_vec in[25], out[4];
	int unchanged;
	PORT_W(inputs)(w, p, in);
	unchanged = PORT_W(span)(w->plan, w->band, lanes, w->pixel, w->planes, p->column, p->row, in, out);
	return PORT_W(finish_shaded)(w, unchanged, p->column, p->row, p->depth, lanes, adjacent != 0, out);
}

/* a whole span whose columns are two apart */
static __attribute__((noinline)) unsigned long PORT_W(out_apart)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p)
{
	wide_vec in[25], out[4];
	PORT_W(inputs)(w, p, in);
	PORT_W(span)(w->plan, w->band, PORT_WIDE_LANES, w->pixel, w->planes, p->column, p->row, in, out);
	return PORT_W(finish)(w, p->column, p->row, p->depth, PORT_WIDE_LANES, 2, out);
}

#if PORT_WIDE_LANES == 8
/* Compute the inputs for eight consecutive pixels starting at COLUMN
   in ROW. OF points to the triangle's raster data. The texture reader
   calls this through port_even_places in graphics_wide.c when it needs
   the same rounding as the ordinary pixel calculations. */
static void PORT_W(even_places)(void const *of, long column, long row, void *inputs)
{
	struct port_raster_wide const *w = (struct port_raster_wide const *)of;
	struct PORT_W(waiting) at;
	*(wide_ivec *)at.row = port_w_splati(row);
	*(wide_ivec *)at.column = port_w_splati(column) + PORT_W(count)();
	PORT_W(inputs)(w, &at, (wide_vec *)inputs);
}

/* GROUPS of a pass that stay as they are: their pixels counted, and how many */
PORT_W_INLINE unsigned long PORT_W(even_leave)(struct port_raster_wide const *w, unsigned groups)
{
	unsigned long const pixels = groups * (unsigned long)PORT_WIDE_LANES;
	w->pixel->counts->shaded += pixels;
	w->pixel->counts->blended += pixels;
	return pixels;
}

/* a whole group of a triangle whose stages read by rows: the two
   colors and the fog are weighed */
static __attribute__((noinline)) unsigned long PORT_W(out_even)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p)
{
	wide_vec in[25], out[4];
	if (w->even_dark == PORT_DARK_ALL)
		return PORT_W(even_leave)(w, 1);
	/* (and the coordinates of the stages a moved read needs) */
	PORT_W(inputs_of)(w, p, in, 0x1e & ~w->even);
	switch (PORT_W(even_shade)(w->plan, w->band, w->pixel, p->column[0], p->row[0], w->even_dark == PORT_DARK_SOME, in, out))
	{
	case PORT_EVEN_UNCHANGED: return PORT_W(even_leave)(w, 1);
	case PORT_EVEN_SHADED: return PORT_W(finish)(w, p->column, p->row, p->depth, PORT_WIDE_LANES, 1, out);
	default: return PORT_W(out)(w, p, PORT_WIDE_LANES, 1);
	}
}

/* Draw COUNT full groups starting at COLUMN in ROW and return the number
   of pixels written. The texture stages read by rows. The caller knows
   that every pixel in these groups is covered. The draw has no depth
   or stencil test. The loop can advance by a whole group without
   checking edges or testing individual pixels.

   When every stage reads all four parts and none is gray, unscaled reads
   take all four together (port_wide_even.plain in graphics_wide.c).
   These reads take much of the time even with the shorter row loop.
   Finish each group before advancing because a draw that interpolates
   color needs each group's own color (port/speed/host/row_reads_test.c). */
static __attribute__((noinline)) unsigned long PORT_W(even_run)(struct port_raster_wide const *w, long column, long row,
	unsigned count)
{
	struct PORT_W(waiting) at;
	wide_vec in[25], out[4];
	unsigned long written = 0;
	int weighs = w->fog_used || (w->reads & (PORT_WIDE_READS_V0 | PORT_WIDE_READS_V1)) || (w->even & 0x1e);
	if (w->even_dark == PORT_DARK_ALL)
		return PORT_W(even_leave)(w, count);
	*(wide_ivec *)at.row = port_w_splati(row);
	for (; count; count--, column += PORT_WIDE_LANES)
	{
		unsigned more;
		*(wide_ivec *)at.column = port_w_splati(column) + PORT_W(count)();
		if (weighs)
			PORT_W(inputs_of)(w, &at, in, 0x1e & ~w->even);
		switch (PORT_W(even_shade)(w->plan, w->band, w->pixel, column, row, w->even_dark == PORT_DARK_SOME, in, out))
		{
		case PORT_EVEN_UNCHANGED:
			/* (often those after it do too) */
			more = PORT_W(even_unchanged)(w->band, column + PORT_WIDE_LANES, row, count - 1);
			written += PORT_W(even_leave)(w, 1 + more);
			count -= more;
			column += more * (long)PORT_WIDE_LANES;
			break;
		case PORT_EVEN_SHADED:
			written += PORT_W(finish)(w, at.column, at.row, at.depth, PORT_WIDE_LANES, 1, out);
			break;
		default:
			written += PORT_W(out)(w, &at, PORT_WIDE_LANES, 1);
		}
	}
	return written;
}
#endif

/* Return a safe number of whole groups to draw together, starting at AT.
   The first group is whole. Try the last of GROUPS and then the one
   before it. If neither is whole, return 1 even if more groups are whole.
   The covered columns form one run, so every group between two whole
   groups is whole. When the edge values do not fit in 32 bits, the caller
   already has only covered columns and can take every full group. */
PORT_W_INLINE int PORT_W(whole_groups)(wide_ivec const at[3], wide_ivec const ahead[3],
	wide_ivec const edge_threshold[3], long groups)
{
	int by = (int)groups - 1, tries;
	for (tries = 0; tries < 2 && by > 0; tries++, by--)
		if (port_w_bits((at[0] - ahead[0] * by > edge_threshold[0]) & (at[1] - ahead[1] * by > edge_threshold[1]) &
				(at[2] - ahead[2] * by > edge_threshold[2])) == PORT_W_ALL)
			return by + 1;
	return 1;
}

/* Can the span reuse this blend factor without reading the destination? */
PORT_W_INLINE int PORT_W(source_only)(DWORD factor)
{
	return factor <= D3DBLEND_ONE || (factor >= PORT_BLEND_SRC_COLOR && factor <= D3DBLEND_INVSRCALPHA) ||
		(factor >= D3DBLEND_CONSTANTCOLOR && factor <= D3DBLEND_INVCONSTANTALPHA);
}

/* the color of a triangle of one color, from its first whole group P, and
   how its pixels are blended (port_raster_still_of), saved in NUMBERS */
static __attribute__((noinline)) void PORT_W(still_begin)(struct port_raster_wide const *numbers, struct PORT_W(waiting) const *p)
{
	struct port_raster_wide *w = (struct port_raster_wide *)numbers;
	struct port_pixel_state const *pixel = w->pixel;
	wide_vec in[25], out[4], none[4] = { { 0 } }, source[4], destination[4];
	int c;
	unsigned long shaded = pixel->counts->shaded;
	PORT_W(inputs)(w, p, in);
	PORT_W(span)(w->plan, w->band, PORT_WIDE_LANES, w->pixel, w->planes, p->column, p->row, in, out);
	/* (each group is counted where it is drawn) */
	pixel->counts->shaded = shaded;
	for (c = 0; c < 4; c++)
		w->still_out[c] = out[c][0];
	w->still = 2;
	if (pixel->alpha_test || pixel->depth || pixel->stencil || w->mask != 0xffffffffu)
		return;
	if (pixel->blend && (pixel->operation != D3DBLENDOP_ADD || !PORT_W(source_only)(pixel->source_factor) ||
			!PORT_W(source_only)(pixel->destination_factor)))
		return;
	PORT_W(factors)(pixel->source_factor, out, none, w->blend_constant, source);
	PORT_W(factors)(pixel->destination_factor, out, none, w->blend_constant, destination);
	for (c = 0; c < 4; c++)
	{
		wide_vec adds = pixel->blend ? out[c] * source[c] : out[c];
		wide_vec keeps = pixel->blend ? destination[c] : none[c];
		w->still_adds[c] = adds[0];
		w->still_keeps[c] = keeps[0];
	}
	w->still = 3;
}

/* COUNT whole groups of a triangle of one colour from COLUMN of ROW on,
   their blend and bytes (PORT_W(finish)'s sums); the pixels written */
static __attribute__((noinline)) unsigned long PORT_W(still_run)(struct port_raster_wide const *w, long column, long row,
	unsigned long count)
{
	struct port_pixel_state *pixel = w->pixel;
	DWORD *at = (DWORD *)(w->target->bits + (size_t)row * w->target->pitch) + column, *end = at + count * PORT_WIDE_LANES;
	wide_vec adds[4], keeps[4];
	int c, blend = pixel->blend;
	for (c = 0; c < 4; c++)
	{
		adds[c] = port_w_splat(w->still_adds[c]);
		keeps[c] = port_w_splat(w->still_keeps[c]);
	}
	pixel->counts->shaded += count * PORT_WIDE_LANES;
	pixel->counts->blended += blend ? count * PORT_WIDE_LANES : 0;
	PORT_TEST_STILL(&test_run_pixels, count * PORT_WIDE_LANES);
	if (!blend)
	{
		wide_ivec word = { 0 };
		for (c = 0; c < 4; c++)
			word |= PORT_W(channel_bytes)(adds[c], c == 3 ? 24 : 16 - 8 * c);
		for (; at < end; at += PORT_WIDE_LANES)
			port_w_store(at, word);
		return count * PORT_WIDE_LANES;
	}
	for (; at < end; at += PORT_WIDE_LANES)
	{
		wide_ivec words = port_w_load(at), word = { 0 };
		word |= PORT_W(channel_bytes)(PORT_W(clamp)(adds[0] + PORT_W(byte)(port_w_down(words, 16) & 0xff) * keeps[0]), 16);
		word |= PORT_W(channel_bytes)(PORT_W(clamp)(adds[1] + PORT_W(byte)(port_w_down(words, 8) & 0xff) * keeps[1]), 8);
		word |= PORT_W(channel_bytes)(PORT_W(clamp)(adds[2] + PORT_W(byte)(words & 0xff) * keeps[2]), 0);
		word |= PORT_W(channel_bytes)(PORT_W(clamp)(adds[3] + PORT_W(byte)(port_w_down(words, 24)) * keeps[3]), 24);
		port_w_store(at, word);
	}
	return count * PORT_WIDE_LANES;
}

/* a whole group of a triangle of one color that needs the usual finish */
static __attribute__((noinline)) unsigned long PORT_W(out_still)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p)
{
	wide_vec out[4];
	int c;
	for (c = 0; c < 4; c++)
		out[c] = port_w_splat(w->still_out[c]);
	w->pixel->counts->shaded += PORT_WIDE_LANES;
	PORT_TEST_STILL(&test_groups, 1);
	return PORT_W(finish)(w, p->column, p->row, p->depth, PORT_WIDE_LANES, 1, out);
}

/* Shade and finish up to one span of pixels waiting from this draw's
   triangles. Return the number of pixels that count toward visibility.
   Move any remaining pixels to the front of the queue. If the span
   is short, fill unused lanes with the first pixel's values. */
static __attribute__((noinline)) unsigned long PORT_W(carry_out)(struct port_raster_wide const *w)
{
	struct port_raster_carry *carry = w->carry;
	unsigned lanes = carry->pending < PORT_WIDE_LANES ? carry->pending : PORT_WIDE_LANES, k;
	wide_ivec past = PORT_W(count)() > port_w_splati((int)lanes - 1);
	wide_vec block[PORT_RASTER_CARRY_ALL], out[4];
	int unchanged;
	carry->pending -= lanes;
	for (k = 0; k < carry->used_count; k++)
	{
		float *numbers = carry->numbers[carry->used[k]];
		wide_vec v = *(wide_vec *)numbers;
		if (lanes < PORT_WIDE_LANES)
			v = port_w_select(past, port_w_splat(numbers[0]), v);
		else
			*(wide_vec *)numbers = *(wide_vec *)(numbers + PORT_WIDE_LANES);
		block[carry->used[k]] = v;
	}
	unchanged = PORT_W(shade)(w->plan, w->band, lanes, w->pixel, block, &block[PORT_RASTER_CARRY_LEVELS], out);
	return PORT_W(finish_shaded)(w, unchanged, (int const *)(void const *)&block[PORT_RASTER_CARRY_COLUMN],
		(int const *)(void const *)&block[PORT_RASTER_CARRY_ROW], (int const *)(void const *)&block[PORT_RASTER_CARRY_DEPTH],
		lanes, 0, out);
}

/* the numbers a waiting pixel of the draw keeps */
static __attribute__((noinline)) void PORT_W(carry_begin)(struct port_raster_wide const *w)
{
	struct port_raster_carry *carry = w->carry;
	int k, c, count = 0;
	if (w->reads & PORT_WIDE_READS_V0)
		for (c = 0; c < 4; c++)
			carry->used[count++] = (unsigned char)c;
	for (k = 0; k < w->group_count; k++)
	{
		int group = w->groups[k];
		if ((!group && !(w->reads & PORT_WIDE_READS_V1)) || (w->skip >> group & 1))
			continue;
		for (c = 0; c < 4; c++)
			if (!(c == 2 && group && !(w->reads & (PORT_WIDE_READS_R << (group - 1)))))
				carry->used[count++] = (unsigned char)(4 + 4 * group + c);
	}
	if (w->fog_used)
		carry->used[count++] = 24;
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		carry->used[count++] = (unsigned char)(PORT_RASTER_CARRY_LEVELS + k);
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		for (c = 0; c < 3 && (w->spreads >> k & 1); c++)
			carry->used[count++] = (unsigned char)(PORT_RASTER_CARRY_LEVELS + PORT_TEXTURE_STAGES + 3 * k + c);
	for (k = PORT_RASTER_CARRY_COLUMN; k <= PORT_RASTER_CARRY_DEPTH; k++)
		carry->used[count++] = (unsigned char)k;
	carry->used_count = (unsigned)count;
}

/* Add the triangle's remaining pixels in this band to the draw's waiting
   pixels. Return the number of pixels finished now. There are too few new
   pixels for a full span, so unused lanes take the first pixel's values.
   If a level of detail is NaN or a stage uses an earlier stage's texel,
   draw the new pixels in a span of their own. */
static __attribute__((noinline)) unsigned long PORT_W(rest)(struct port_raster_wide const *w, struct PORT_W(waiting) *p,
	unsigned lanes)
{
	struct port_raster_carry *carry = w->carry;
	wide_ivec past = PORT_W(count)() > port_w_splati((int)lanes - 1), column, row;
	wide_vec in[25], lods[PORT_PIXEL_LEVELS];
	unsigned k, from = carry->pending;
	int i;
	column = (wide_ivec)port_w_select(past, (wide_vec)port_w_splati(p->column[0]), *(wide_vec *)p->column);
	row = (wide_ivec)port_w_select(past, (wide_vec)port_w_splati(p->row[0]), *(wide_vec *)p->row);
	*(wide_ivec *)p->column = column;
	*(wide_ivec *)p->row = row;
	*(wide_vec *)p->depth = port_w_select(past, (wide_vec)port_w_splati(p->depth[0]), *(wide_vec *)p->depth);
	if (w->perspective)
		for (i = 0; i < 3; i++)
			*(wide_vec *)p->edge[i] = port_w_select(past, port_w_splat(p->edge[i][0]), *(wide_vec *)p->edge[i]);
	for (i = 0; i < PORT_PIXEL_LEVELS; i++)
		lods[i] = port_w_splat(0.0f);
	if (!PORT_W(levels)(w->plan, w->pixel, w->planes, p->column, p->row, lods))
		return PORT_W(out)(w, p, lanes, 0);
	PORT_W(inputs)(w, p, in);
	if (!carry->used_count)
		PORT_W(carry_begin)(w);
	for (k = 0; k < carry->used_count; k++)
	{
		unsigned which = carry->used[k];
		wide_vec v = which < PORT_RASTER_CARRY_LEVELS ? in[which] : which < PORT_RASTER_CARRY_COLUMN ?
			lods[which - PORT_RASTER_CARRY_LEVELS] : which == PORT_RASTER_CARRY_COLUMN ? (wide_vec)column :
			which == PORT_RASTER_CARRY_ROW ? (wide_vec)row : *(wide_vec *)p->depth;
		port_w_store(carry->numbers[which] + from, v);
	}
	if (!from)
	{
		carry->left = w->left;
		carry->right = w->right;
		carry->top = w->top;
		carry->bottom = w->bottom;
	}
	else
	{
		carry->left = w->left < carry->left ? w->left : carry->left;
		carry->right = w->right > carry->right ? w->right : carry->right;
		carry->top = w->top < carry->top ? w->top : carry->top;
		carry->bottom = w->bottom > carry->bottom ? w->bottom : carry->bottom;
	}
	carry->pending = from + lanes;
	return carry->pending >= PORT_WIDE_LANES ? PORT_W(carry_out)(w) : 0;
}

/* a group's lanes BITS put behind the PENDING pixels waiting; the pixels
   that wait now */
PORT_W_INLINE unsigned PORT_W(wait)(struct PORT_W(waiting) *p, unsigned pending, int bits, wide_ivec column, wide_ivec row,
	wide_ivec depth, wide_vec const edge[3], int perspective)
{
	int i;
#if PORT_WIDE_LANES == 8
	__m256i left = PORT_M(cvtepu8_epi32)(_mm_loadl_epi64((__m128i const *)(void const *)port_wide_left[bits]));
	PORT_M(storeu_si256)((__m256i *)(void *)(p->column + pending), PORT_M(permutevar8x32_epi32)((__m256i)column, left));
	PORT_M(storeu_si256)((__m256i *)(void *)(p->row + pending), (__m256i)row);
	PORT_M(storeu_si256)((__m256i *)(void *)(p->depth + pending), PORT_M(permutevar8x32_epi32)((__m256i)depth, left));
	if (perspective)
		for (i = 0; i < 3; i++)
			PORT_M(storeu_ps)(p->edge[i] + pending, PORT_M(permutevar8x32_ps)((__m256)edge[i], left));
	return pending + (unsigned)__builtin_popcount((unsigned)bits);
#else
	int __attribute__((aligned(16))) own[2][4];
	float __attribute__((aligned(16))) own_edge[3][4];
	*(wide_ivec *)own[0] = column;
	*(wide_ivec *)own[1] = depth;
	if (perspective)
		for (i = 0; i < 3; i++)
			*(wide_vec *)own_edge[i] = edge[i];
	port_w_store(p->row + pending, row);
	do
	{
		int lane = __builtin_ctz((unsigned)bits);
		bits &= bits - 1;
		p->column[pending] = own[0][lane];
		p->depth[pending] = own[1][lane];
		if (perspective)
			for (i = 0; i < 3; i++)
				p->edge[i][pending] = own_edge[i][lane];
		pending++;
	} while (bits);
	return pending;
#endif
}

/* the rows of a small triangle's box (at most eight columns and
   PORT_RASTER_COVERED_ROWS rows) with a pixel its edges keep, a bit a row
   from the box's first; every bit where its numbers may not fit. HALF: 1,
   the even rows alone; 2, those with a pixel kept in an even column */
static __attribute__((noinline)) unsigned PORT_W(covered)(struct port_raster_corners const *c, int half)
{
	wide_ivec at[3], down[3], edge_threshold[3], ahead[3];
	wide_ivec inside = PORT_W(count)() < port_w_splati((int)(c->right - c->left) + 1);
	unsigned rows = 0, bit = 1, all = 2u << (c->bottom - c->top);
	int turned = c->area < 0, i, two = c->right - c->left >= PORT_WIDE_LANES;
	int order[3] = { 0, turned ? 2 : 1, turned ? 1 : 2 };
	wide_ivec rest = PORT_W(count)() < port_w_splati((int)(c->right - c->left) + 1 - PORT_WIDE_LANES);
	if (!port_raster_covered_fits(c))
		return ~0u;
	if (half == 2)
	{
		wide_ivec even = ((PORT_W(count)() + (int)(c->left & 1)) & 1) == 0;
		inside &= even;
		rest &= even;
	}
	for (i = 0; i < 3; i++)
	{
		int a = order[i], b = order[(i + 1) % 3];
		int across = (int)(c->y[b] - c->y[a]) * PORT_RASTER_STEP;
		at[i] = port_w_splati((c->x[b] - c->x[a]) * (c->top * PORT_RASTER_STEP - c->y[a]) -
			(c->y[b] - c->y[a]) * (c->left * PORT_RASTER_STEP - c->x[a])) - PORT_W(count)() * port_w_splati(across);
		down[i] = port_w_splati((c->x[b] - c->x[a]) * PORT_RASTER_STEP);
		ahead[i] = port_w_splati(across * PORT_WIDE_LANES);
		edge_threshold[i] = port_w_splati(port_top_left(c->x[a], c->y[a], c->x[b], c->y[b]) ? -1 : 0);
	}
	for (; bit != all; bit += bit)
	{
		if (port_w_bits((at[0] > edge_threshold[0]) & (at[1] > edge_threshold[1]) &
				(at[2] > edge_threshold[2]) & inside) ||
			(two && port_w_bits((at[0] - ahead[0] > edge_threshold[0]) & (at[1] - ahead[1] > edge_threshold[1]) &
				(at[2] - ahead[2] > edge_threshold[2]) & rest)))
			rows |= bit;
		for (i = 0; i < 3; i++)
			at[i] += down[i];
	}
	return half ? rows & (c->top & 1 ? 0xaaaaaaaau : 0x55555555u) : rows;
}

/* ---- a triangle's rows in this band ----

   What stays the same over the triangle is worked out first (edges_of). Each
   row then finds its columns (row_near, or row_far where the edges' values
   are too large for 32 bits), and each group of them loses lanes to the
   edges, the pattern of holes, the depth and the stencil. What is left goes
   to the pixel stage: a whole group at once (whole_out), else behind the
   lanes that wait until they fill one (part_out). Every step is a part of
   rows_of's loop, so each form has them all in one function. */

/* the triangle's three edges, in the order the walk takes them (w->order):
   an edge's value at the box's first pixel, what it loses a column and what
   it gains a row */
struct PORT_W(edges)
{
	long long start[3], step[3], down[3];
	int top_left[3];
	/* where the values FIT 32 bits everywhere in the box and two groups to its
	   right: the same in those, and a group at a time, what its lanes lose,
	   the value a kept pixel must exceed, and what the next group loses. SMALL: two
	   groups across at most, so every group of the box is taken; else 1 over
	   a column's step finds where a row begins and ends */
	int fits, small;
	int narrow_start[3], narrow_step[3], narrow_down[3];
	double over_step[3];
	wide_ivec steps[3], edge_threshold[3], ahead[3];
};

/* a row: its first and last column to check, from the box's left side, and
   the edges' values at the group's lanes, in 32 bits (NARROW) or in doubles,
   half a group each, with what the next group loses */
struct PORT_W(row)
{
	long first, last;
	int narrow;
	wide_ivec at[3];
#if PORT_WIDE_LANES == 8
	__m256d low[3], high[3], over[3];
#else
	__m128d low[3], high[3], over[3];
#endif
};

/* whether the edges' values, given in 64 bits, fit 32 */
PORT_W_INLINE int PORT_W(edges_fit)(struct PORT_W(edges) const *e, long across_columns, long down_rows)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		long long across = e->step[i] * across_columns, down = e->down[i] * down_rows;
		long long a = e->start[i], b = a - across, c = a + down, d = c - across, low = a, high = a;
		low = b < low ? b : low;
		low = c < low ? c : low;
		low = d < low ? d : low;
		high = b > high ? b : high;
		high = c > high ? c : high;
		high = d > high ? d : high;
		if (low < INT_MIN || high > INT_MAX || across < INT_MIN || across > INT_MAX || down < INT_MIN || down > INT_MAX)
			return 0;
	}
	return 1;
}

PORT_W_INLINE void PORT_W(edges_of)(struct port_raster_wide const *w, struct PORT_W(edges) *e, wide_ivec columns, int span)
{
	long const left = w->left, right = w->right;
	/* a triangle within PORT_RASTER_NARROW steps of its box's corner whose
	   box is no larger: every value below is a sum of two products of at
	   most 2^27 and two steps' under 2^28 (32 columns and two groups
	   across, 32 rows down), so it fits, and is worked out in 32 bits (64
	   are two or more instructions each here) */
	int i, near = right - left <= PORT_RASTER_NARROW / PORT_RASTER_STEP && w->bottom - w->top <= PORT_RASTER_NARROW / PORT_RASTER_STEP;
	for (i = 0; i < 3; i++)
	{
		unsigned long over = PORT_RASTER_NARROW, twice = 2ul * PORT_RASTER_NARROW;
		near &= (unsigned long)(w->x[i] - left * PORT_RASTER_STEP) + over <= twice &&
			(unsigned long)(w->y[i] - w->top * PORT_RASTER_STEP) + over <= twice;
	}
	for (i = 0; i < 3; i++)
	{
		int a = w->order[i], b = w->order[(i + 1) % 3];
		e->top_left[i] = port_top_left(w->x[a], w->y[a], w->x[b], w->y[b]);
		if (near)
		{
			int dx = (int)(w->x[b] - w->x[a]), dy = (int)(w->y[b] - w->y[a]);
			e->narrow_step[i] = dy * PORT_RASTER_STEP;
			e->narrow_down[i] = dx * PORT_RASTER_STEP;
			e->narrow_start[i] = dx * (int)(w->top * PORT_RASTER_STEP - w->y[a]) - dy * (int)(left * PORT_RASTER_STEP - w->x[a]);
			continue;
		}
		e->step[i] = (long long)(w->y[b] - w->y[a]) * PORT_RASTER_STEP;
		e->down[i] = (long long)(w->x[b] - w->x[a]) * PORT_RASTER_STEP;
		e->start[i] = port_edge(w->x[a], w->y[a], w->x[b], w->y[b], left * PORT_RASTER_STEP, w->top * PORT_RASTER_STEP);
	}
	e->small = right - left < 2 * span;
	e->fits = near || PORT_W(edges_fit)(e, right - left + 2 * span, w->bottom - w->top);
	if (!e->fits)
		return;
	for (i = 0; i < 3; i++)
	{
		if (!near)
		{
			e->narrow_start[i] = (int)e->start[i];
			e->narrow_down[i] = (int)e->down[i];
			e->narrow_step[i] = (int)e->step[i];
		}
		e->steps[i] = columns * port_w_splati(e->narrow_step[i]);
		e->edge_threshold[i] = port_w_splati(e->top_left[i] ? -1 : 0);
		e->ahead[i] = port_w_splati(span * e->narrow_step[i]);
		e->over_step[i] = e->small || !e->narrow_step[i] ? 0.0 : 1.0 / (double)e->narrow_step[i];
	}
}

/* a row whose edges' values fit 32 bits: the columns may be a few too many at
   both ends, as each group asks the edges; 0 where the bounds cross */
PORT_W_INLINE int PORT_W(row_near)(struct port_raster_wide const *w, struct PORT_W(edges) const *e, struct PORT_W(row) *r,
	long row, int apart)
{
	int from[3], i;
	for (i = 0; i < 3; i++)
		from[i] = e->narrow_start[i] + e->narrow_down[i] * (int)(row - w->top);
	if (!e->small)
	{
		/* (an edge's crossing is worked out within a thousandth of a
		   column: two more on its side hold every column kept) */
		for (i = 0; i < 3; i++)
		{
			double q = (double)from[i] * e->over_step[i];
			long k;
			if (e->narrow_step[i] == 0)
				continue;
			q = q > 1e9 ? 1e9 : q < -1e9 ? -1e9 : q;
			k = (long)q;
			if (e->narrow_step[i] > 0 && k + 2 < r->last)
				r->last = k + 2;
			else if (e->narrow_step[i] < 0 && k - 2 > r->first)
				r->first = k - 2;
		}
		if (r->first > r->last)
			return 0;
	}
	/* (from an even column) */
	if (apart == 2)
		r->first += (w->left + r->first) & 1;
	for (i = 0; i < 3; i++)
		r->at[i] = port_w_splati(from[i] - (int)r->first * e->narrow_step[i]) - e->steps[i];
	return 1;
}

/* the lanes' values of a row whose edges' do not fit, for the shares: in 32
   bits where the row's own do, else in doubles */
PORT_W_INLINE void PORT_W(row_far_lanes)(struct PORT_W(edges) *e, struct PORT_W(row) *r, long long const edge[3],
	wide_ivec columns, int apart)
{
	int const span = PORT_WIDE_LANES * apart;
	int i;
	for (i = 0; i < 3; i++)
	{
		long long at_last = edge[i] - (long long)(r->last - r->first) * e->step[i];
		if (edge[i] < INT_MIN || edge[i] > INT_MAX || at_last < INT_MIN || at_last > INT_MAX)
			r->narrow = 0;
	}
	for (i = 0; i < 3; i++)
		if (r->narrow)
		{
			/* (a lane past the row's last column may wrap: it is never
			   used) */
			r->at[i] = (wide_ivec)((PORT_W(uvec))port_w_splati(edge[i]) -
				(PORT_W(uvec))columns * (PORT_W(uvec))port_w_splati(e->step[i]));
			e->ahead[i] = port_w_splati((long long)span * e->step[i]);
		}
		else
		{
			double from = (double)edge[i], by = (double)e->step[i] * apart;
#if PORT_WIDE_LANES == 8
			r->low[i] = PORT_M(setr_pd)(from, from - by, from - 2.0 * by, from - 3.0 * by);
			r->high[i] = PORT_M(setr_pd)(from - 4.0 * by, from - 5.0 * by, from - 6.0 * by, from - 7.0 * by);
			r->over[i] = PORT_M(set1_pd)(8.0 * by);
#else
			r->low[i] = _mm_setr_pd(from, from - by);
			r->high[i] = _mm_setr_pd(from - 2.0 * by, from - 3.0 * by);
			r->over[i] = _mm_set1_pd(4.0 * by);
#endif
		}
}

/* a row whose edges' values do not fit: its columns narrowed and then
   trimmed to exactly those kept, as the plain way does; 0 where it has none */
PORT_W_INLINE int PORT_W(row_far)(struct port_raster_wide const *w, struct PORT_W(edges) *e, struct PORT_W(row) *r,
	long row, wide_ivec columns, int apart)
{
	long long edge[3];   /* at the row's first column */
	int i;
	for (i = 0; i < 3; i++)
		edge[i] = e->start[i] + e->down[i] * (row - w->top);
	for (i = 0; i < 3; i++)
	{
		double q;
		long k;
		if (e->step[i] == 0)
			continue;
		q = (double)edge[i] / (double)e->step[i];
		q = q > 1e9 ? 1e9 : q < -1e9 ? -1e9 : q;
		k = (long)q;
		if (e->step[i] > 0 && k + 1 < r->last)
			r->last = k + 1;
		else if (e->step[i] < 0 && k - 1 > r->first)
			r->first = k - 1;
	}
	if (r->first > r->last)
		return 0;
	for (i = 0; i < 3; i++)
		edge[i] -= (long long)r->first * e->step[i];
	while (r->first <= r->last && !port_raster_edges_keep(edge, e->step, e->top_left, 0))
	{
		for (i = 0; i < 3; i++)
			edge[i] -= e->step[i];
		r->first++;
	}
	while (r->last >= r->first && !port_raster_edges_keep(edge, e->step, e->top_left, r->last - r->first))
		r->last--;
	if (apart == 2 && ((w->left + r->first) & 1))
	{
		for (i = 0; i < 3; i++)
			edge[i] -= e->step[i];
		r->first++;
	}
	if (r->first > r->last)
		return 0;
	if (w->perspective)
		PORT_W(row_far_lanes)(e, r, edge, columns, apart);
	return 1;
}

/* the edges' values at the group's lanes as floats, for the shares */
PORT_W_INLINE void PORT_W(row_shares)(struct PORT_W(row) const *r, wide_vec edge[3])
{
	int i;
	for (i = 0; i < 3; i++)
#if PORT_WIDE_LANES == 8
		edge[i] = r->narrow ? port_w_float(r->at[i]) : (wide_vec)PORT_M(insertf128_ps)(
			PORT_M(castps128_ps256)(PORT_M(cvtpd_ps)(r->low[i])), PORT_M(cvtpd_ps)(r->high[i]), 1);
#else
		edge[i] = r->narrow ? port_w_float(r->at[i]) :
			(wide_vec)_mm_movelh_ps(_mm_cvtpd_ps(r->low[i]), _mm_cvtpd_ps(r->high[i]));
#endif
}

/* Advance all three edge values to the next group of columns. */
PORT_W_INLINE void PORT_W(row_on)(struct PORT_W(row) *r, struct PORT_W(edges) const *e)
{
	int i;
	if (r->narrow)
		for (i = 0; i < 3; i++)
			r->at[i] = (wide_ivec)((PORT_W(uvec))r->at[i] - (PORT_W(uvec))e->ahead[i]);
	else
		for (i = 0; i < 3; i++)
		{
			r->low[i] -= r->over[i];
			r->high[i] -= r->over[i];
		}
}

/* the lanes the stipple pattern keeps: its row, turned to the group's first
   column (columns start at 0) */
PORT_W_INLINE int PORT_W(holes_keep)(DWORD pattern, long column, int apart)
{
	DWORD turned = pattern >> (column & 31) | pattern << (-column & 31);
	if (apart == 2)
	{
		/* (the even columns' bits side by side) */
		turned &= 0x5555;
		turned = (turned | turned >> 1) & 0x3333;
		turned = (turned | turned >> 2) & 0x0f0f;
		turned |= turned >> 4;
	}
	return (int)turned;
}

/* the lanes where a pixel of an earlier triangle waits (a lane of the
   record's past those that wait counts for nothing) */
PORT_W_INLINE int PORT_W(waits_here)(struct port_raster_carry const *carry, long column, wide_ivec rows_at, int apart)
{
	wide_ivec from = *(wide_ivec const *)(void const *)carry->numbers[PORT_RASTER_CARRY_COLUMN] - port_w_splati(column);
	wide_ivec here = (*(wide_ivec const *)(void const *)carry->numbers[PORT_RASTER_CARRY_ROW] == rows_at) &
		(from > -1) & (from < PORT_WIDE_LANES * apart) & (PORT_W(count)() < (int)carry->pending);
	int waiting = port_w_bits(here), hit = 0;
	for (; waiting; waiting &= waiting - 1)
		hit |= 1 << from[__builtin_ctz((unsigned)waiting)] / apart;
	return hit;
}

/* the pixels the tests left out, for the draw's counts */
struct PORT_W(left_out)
{
	unsigned long clipped, tested, stencil;
};

/* the depths D as a depth buffer keeps them (DEPTH_KIND 2: on w, clipped at
   the near and the far end); the lanes of BITS that are left */
PORT_W_INLINE int PORT_W(depths_of)(struct port_pixel_state const *pixel, DWORD depth_kind, wide_vec d, int bits,
	wide_ivec *depth, struct PORT_W(left_out) *out)
{
	wide_ivec inside;
	if (depth_kind == 2)
	{
		int kept;
		d = (wide_vec)((wide_ivec)(port_w_splat(1.0f) / d) & (d > port_w_splat(0.0f)));
		kept = port_w_bits((d >= port_w_splat(pixel->depth_near_test)) & (d <= port_w_splat(pixel->depth_far)));
		if (bits & ~kept)
			out->clipped += (unsigned long)__builtin_popcount((unsigned)(bits & ~kept));
		bits &= kept;
		/* the depth offset on w, as the plain way adds it */
		if (pixel->depth_offset)
			d += port_w_splat(pixel->depth_offset_units);
	}
	/* held at 0 and the largest, else add half and cut toward 0 */
	inside = d > port_w_splat(0.0f);
	*depth = port_w_whole(d + port_w_splat(0.5f)) & (inside | (d != d));
	inside = d >= port_w_splat(16777215.0f);
	*depth = (*depth & ~inside) | (inside & 16777215);
	return bits;
}

/* the group's words of the depth buffer (0 past its last column) */
PORT_W_INLINE wide_ivec PORT_W(words_at)(DWORD const *depths, long column, long width, int apart)
{
	DWORD __attribute__((aligned(32))) own[PORT_WIDE_LANES] = { 0 };
	int lane;
	if (column + PORT_WIDE_LANES * apart <= width)
		return apart == 2 ? PORT_W(evens)(depths + column) : port_w_load(depths + column);
	for (lane = 0; column + lane * apart < width; lane++)
		own[lane] = depths[column + lane * apart];
	return *(wide_ivec const *)own;
}

/* the lanes whose depth passes the draw's test */
PORT_W_INLINE int PORT_W(depth_passes)(struct port_raster_wide const *w, wide_ivec depth, wide_ivec words)
{
	wide_ivec turn = port_w_splati(0x80000000u);
	return port_w_bits(PORT_W(compares)(w->test_bits & 7u, depth ^ turn, port_w_down(words, 8) ^ turn));
}

/* AFTER back into the depth buffer, into a skipped row too; with columns
   skipped, only changed words, each in two columns of two rows */
PORT_W_INLINE void PORT_W(words_back)(struct port_raster_wide const *w, DWORD *depths, long column, wide_ivec words,
	wide_ivec after, int apart)
{
	struct port_pixel_state const *pixel = w->pixel;
	long const width = (long)pixel->depth_width;
	int lane;
	if (apart == 2)
	{
		/* (a word that changed, in two columns of two rows) */
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (after[lane] != words[lane])
			{
				DWORD *word = depths + column + 2 * lane;
				word[0] = word[1] = (DWORD)after[lane];
				word = (DWORD *)((BYTE *)word + pixel->depth_pitch);
				word[0] = word[1] = (DWORD)after[lane];
			}
	}
	else if (column + PORT_WIDE_LANES <= width)
		port_w_store(depths + column, after);
	else
		for (lane = 0; column + lane < width; lane++)
			depths[column + lane] = (DWORD)after[lane];
	if (w->half == 1)
		for (lane = 0; lane < PORT_WIDE_LANES && column + lane < width; lane++)
			*(DWORD *)((BYTE *)(depths + column + lane) + pixel->depth_pitch) = (DWORD)after[lane];
}

/* the stencil test, then the depth test: a lane that fails either does its
   operation on its word. The lanes of BITS that pass both */
PORT_W_INLINE int PORT_W(stencil_passes)(struct port_raster_wide const *w, DWORD *depths, long column, DWORD depth_kind,
	wide_ivec depth, wide_ivec words, int bits, int apart, struct PORT_W(left_out) *out)
{
#if PORT_WIDE_LANES == 8
	wide_ivec const lane_bit = { 1, 2, 4, 8, 16, 32, 64, 128 };
#else
	wide_ivec const lane_bit = { 1, 2, 4, 8 };
#endif
	struct port_pixel_state const *pixel = w->pixel;
	wide_ivec after = words, lost;
	int kept = port_w_bits(PORT_W(compares)(w->test_bits >> 3, port_w_splati(pixel->stencil_reference & pixel->stencil_mask),
		words & port_w_splati(pixel->stencil_mask)));
	int failed = bits & ~kept;
	if (failed)
	{
		out->stencil += (unsigned long)__builtin_popcount((unsigned)failed);
		lost = (port_w_splati(failed) & lane_bit) != 0;
		after = (PORT_W(stencil)(pixel, pixel->stencil_fail, words) & lost) | (after & ~lost);
		bits &= kept;
	}
	if (depth_kind && bits)
	{
		kept = PORT_W(depth_passes)(w, depth, words);
		failed = bits & ~kept;
		if (failed)
		{
			out->tested += (unsigned long)__builtin_popcount((unsigned)failed);
			lost = (port_w_splati(failed) & lane_bit) != 0;
			after = (PORT_W(stencil)(pixel, pixel->stencil_depth_fail, words) & lost) | (after & ~lost);
			bits &= kept;
		}
	}
	if (port_w_bits(after != words))
		PORT_W(words_back)(w, depths, column, words, after, apart);
	return bits;
}

/* Draw a full group and return the number of pixels written. Its pixels
   occupy different places from the waiting pixels, so either order gives
   the same bytes.
   The caller sets *RUN to 1. FREE means there is no stipple pattern,
   no possible overlap with waiting pixels from earlier triangles and
   no depth or stencil test. A single-color triangle or a screen pass
   can then draw several full groups together, up to column END.
   *RUN gives the number of groups drawn. */
PORT_W_INLINE unsigned long PORT_W(whole_out)(struct port_raster_wide const *w, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(waiting) *whole, long column, long row, long end, int apart, int free, int *run)
{
	if (apart == 2)
		return PORT_W(out_apart)(w, whole);
	if (w->still)
	{
		/* one colour */
		if (w->still == 1)
			PORT_W(still_begin)(w, whole);
		if (w->still != 3)
			return PORT_W(out_still)(w, whole);
		if (free)
			*run = !e->fits ? (int)((end - column + 1) / PORT_WIDE_LANES) :
				PORT_W(whole_groups)(r->at, e->ahead, e->edge_threshold, (end - column + 1) / PORT_WIDE_LANES);
		return PORT_W(still_run)(w, column, row, (unsigned long)*run);
	}
#if PORT_WIDE_LANES == 8
	if (w->even && column >= w->even_least && column <= w->even_most)
	{
		long last = w->even_most + PORT_WIDE_LANES - 1;
		if (!free)
			return PORT_W(out_even)(w, whole);
		*run = (int)(((end < last ? end : last) - column + 1) / PORT_WIDE_LANES);
		if (e->fits)
			*run = PORT_W(whole_groups)(r->at, e->ahead, e->edge_threshold, *run);
		return PORT_W(even_run)(w, column, row, (unsigned)*run);
	}
#endif
	return PORT_W(out)(w, whole, PORT_WIDE_LANES, 1);
}

/* a span of those that wait goes, and those past it move up */
PORT_W_INLINE unsigned long PORT_W(part_out)(struct port_raster_wide const *w, struct PORT_W(waiting) *waits, unsigned *pending)
{
	unsigned long written = PORT_W(out)(w, waits, PORT_WIDE_LANES, 0);
	int i;
	*pending -= PORT_WIDE_LANES;
	if (*pending)
	{
		*(wide_ivec *)waits->column = *(wide_ivec *)(waits->column + PORT_WIDE_LANES);
		*(wide_ivec *)waits->row = *(wide_ivec *)(waits->row + PORT_WIDE_LANES);
		*(wide_ivec *)waits->depth = *(wide_ivec *)(waits->depth + PORT_WIDE_LANES);
		for (i = 0; i < 3; i++)
			*(wide_vec *)waits->edge[i] = *(wide_vec *)(waits->edge[i] + PORT_WIDE_LANES);
	}
	return written;
}

/* SPAN is the width of a group in columns. APART is the step between lanes.
   BITS marks the surviving lanes. PLACES and DOWN give the horizontal
   positions and the row's contribution to the depth plane. */
struct PORT_W(group)
{
	long column, row, end;
	DWORD *depths;
	int apart, span, bits;
	wide_ivec columns, rows_at, depth;
	wide_vec places, down;
};

/* Keep the lanes inside the triangle and on a set bit of the stipple pattern.
   For edges that need more than 32 bits, row_far already trimmed the row. */
PORT_W_INLINE void PORT_W(keep_covered)(struct port_raster_wide const *w, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(group) *g, int holes)
{
	long remaining = g->end - g->column;
	g->bits = remaining >= g->span - g->apart ? PORT_W_ALL : (1 << (remaining / g->apart + 1)) - 1;
	g->depth = (wide_ivec){ 0 };
	if (e->fits)
		g->bits &= port_w_bits((r->at[0] > e->edge_threshold[0]) & (r->at[1] > e->edge_threshold[1]) &
			(r->at[2] > e->edge_threshold[2]));
	if (holes)
		g->bits &= PORT_W(holes_keep)(w->holes[g->row & 31], g->column, g->apart);
}

/* Keep the lanes that pass the stencil and depth tests and count the failures. */
PORT_W_INLINE void PORT_W(test_group)(struct port_raster_wide const *w, struct PORT_W(group) *g,
	DWORD depth_kind, int stencil, struct PORT_W(left_out) *out)
{
	wide_ivec words = PORT_W(words_at)(g->depths, g->column, (long)w->pixel->depth_width, g->apart);
	if (stencil)
		g->bits = PORT_W(stencil_passes)(w, g->depths, g->column, depth_kind, g->depth, words, g->bits, g->apart, out);
	else
	{
		int kept = PORT_W(depth_passes)(w, g->depth, words);
		if (g->bits & ~kept)
			out->tested += (unsigned long)__builtin_popcount((unsigned)(g->bits & ~kept));
		g->bits &= kept;
	}
}

/* Whole groups go straight to the pixel stage. Other lanes wait here
   across rows until they fill a span or the triangle ends in this band. */
struct PORT_W(spans)
{
	struct PORT_W(waiting) waits, whole;
	unsigned pending;
	unsigned long written;
	int perspective, holes, meets, tested;
};

/* Draw a whole group or queue the surviving lanes and draw any span they complete.
   Return the number of groups to advance, including any drawn in the same run. */
PORT_W_INLINE int PORT_W(draw_group)(struct port_raster_wide const *w, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(group) const *g, struct PORT_W(spans) *s)
{
	wide_vec edge[3];
	/* Set up the triangle at its first surviving pixel. */
	if (w->late)
		port_raster_set_up(w);
	if (s->perspective)
		PORT_W(row_shares)(r, edge);
	if (g->bits == PORT_W_ALL)
	{
		int i;
		struct PORT_W(waiting) *whole = &s->whole;
		int run = 1;
		*(wide_ivec *)whole->column = port_w_splati(g->column) + g->columns;
		*(wide_ivec *)whole->row = g->rows_at;
		*(wide_ivec *)whole->depth = g->depth;
		if (s->perspective)
			for (i = 0; i < 3; i++)
				*(wide_vec *)whole->edge[i] = edge[i];
		s->written += PORT_W(whole_out)(w, e, r, whole, g->column, g->row, g->end, g->apart,
			!s->holes && !s->meets && !s->tested, &run);
		return run;
	}
	else
	{
		s->pending = PORT_W(wait)(&s->waits, s->pending, g->bits, port_w_splati(g->column) + g->columns,
			g->rows_at, g->depth, edge, s->perspective);
		if (s->pending >= PORT_WIDE_LANES)
			s->written += PORT_W(part_out)(w, &s->waits, &s->pending);
		return 1;
	}
}

/* Find the candidate columns for this row and prepare the edges and
   depth plane at the first group. Return 0 to skip the row. Return 1
   to check the candidate groups. When the edges fit in 32 bits,
   keep_covered can still reject every pixel in the row. */
PORT_W_INLINE int PORT_W(begin_row)(struct port_raster_wide const *w, struct PORT_W(edges) *e, struct PORT_W(row) *r,
	struct PORT_W(group) *g, int tested)
{
	struct port_pixel_state const *pixel = w->pixel;
	if (w->half && (g->row & 1))
		return 0;
	r->narrow = 1;
	r->first = 0;
	r->last = w->right - w->left;
	if (!(e->fits ? PORT_W(row_near)(w, e, r, g->row, g->apart) :
			PORT_W(row_far)(w, e, r, g->row, g->columns, g->apart)))
		return 0;
	g->depths = tested ? (DWORD *)(pixel->depth_bits + (size_t)g->row * pixel->depth_pitch) : NULL;
	g->places = port_w_float(port_w_splati(w->left + r->first) + g->columns);
	g->down = port_w_splat(w->dddy * ((float)g->row - w->fy));
	g->rows_at = port_w_splati(g->row);
	g->end = w->left + r->last;
	return 1;
}

/* Add the triangle's rejected pixels in this band to the draw's counts. */
PORT_W_INLINE void PORT_W(count_rejected)(struct port_pixel_counts *counts, struct PORT_W(left_out) const *out)
{
	counts->depth_clipped += out->clipped;
	counts->depth_tested_out += out->tested;
	counts->stencil_tested_out += out->stencil;
}

/* Draw the triangle's rows in this band and return the number of pixels
   finished during this call. The count includes any waiting pixels from
   earlier triangles finished here. It excludes pixels left waiting for
   the next triangle.
   APART is the distance between columns, 1 normally or 2 for even columns only. */
PORT_W_INLINE unsigned long PORT_W(rows_of)(struct port_raster_wide const *w, DWORD depth_kind, int stencil, int holes,
	int apart)
{
	struct PORT_W(spans) s;
	struct PORT_W(edges) e;
	struct PORT_W(group) g;
	struct PORT_W(left_out) left_out = { 0, 0, 0 };
	struct port_pixel_state *pixel = w->pixel;
	struct port_raster_carry *carry = w->carry;
	long skipped;
	wide_vec step, depth0, dddx, fx;
	g.span = PORT_WIDE_LANES * apart;
	s.written = 0;
	s.pending = 0;
	s.holes = holes;
	s.tested = depth_kind || stencil;
	s.perspective = w->perspective;
	g.row = port_raster_first_row(w->top, w->band, w->bands, &skipped);
	step = port_w_splat((float)g.span);
	depth0 = port_w_splat(w->depth0);
	dddx = port_w_splat(w->dddx);
	fx = port_w_splat(w->fx);
	g.apart = apart;
	g.columns = PORT_W(count)() * apart;
	if (g.row > w->bottom)
		return 0;
	/* A waiting pixel of an earlier triangle may cover the same spot. */
	s.meets = carry->pending && w->left <= carry->right && w->right >= carry->left && w->top <= carry->bottom &&
		w->bottom >= carry->top;
	PORT_W(edges_of)(w, &e, g.columns, g.span);
	for (; g.row <= w->bottom; g.row += (g.row + 1) % PORT_RASTER_BAND_ROWS ? 1 : 1 + skipped)
	{
		struct PORT_W(row) r;
		if (!PORT_W(begin_row)(w, &e, &r, &g, s.tested))
			continue;
		for (g.column = w->left + r.first; g.column <= g.end; g.column += g.span)
		{
			PORT_W(keep_covered)(w, &e, &r, &g, s.holes);
			if (s.meets && g.bits && (PORT_W(waits_here)(carry, g.column, g.rows_at, apart) & g.bits))
			{
				s.written += PORT_W(carry_out)(w);
				s.meets = 0;
			}
			if (depth_kind && g.bits)
				g.bits = PORT_W(depths_of)(pixel, depth_kind, (depth0 + dddx * (g.places - fx)) + g.down,
					g.bits, &g.depth, &left_out);
			if (s.tested && g.bits)
				PORT_W(test_group)(w, &g, depth_kind, stencil, &left_out);
			if (g.bits)
			{
				int run = PORT_W(draw_group)(w, &e, &r, &g, &s);
				if (run > 1)
				{
					int i;
					g.column += --run * g.span;
					g.places += step * (float)run;
					for (i = 0; i < 3 && e.fits; i++)
						r.at[i] -= e.ahead[i] * run;
				}
			}
			g.places += step;
			if (s.perspective || e.fits)
				PORT_W(row_on)(&r, &e);
		}
	}
	if (s.pending)
		s.written += PORT_W(rest)(w, &s.waits, s.pending);
	if (s.tested)
		PORT_W(count_rejected)(pixel->counts, &left_out);
	return s.written;
}

/* most draws test a depth on w and no stencil: their rows with nothing else
   to ask at each group */
static __attribute__((noinline)) unsigned long PORT_W(rows_w)(struct port_raster_wide const *w)
{
	return PORT_W(rows_of)(w, 2, 0, 0, 1);
}

/* and those that test a stencil too, as most solid things in a level do */
static __attribute__((noinline)) unsigned long PORT_W(rows_w_stencil)(struct port_raster_wide const *w)
{
	return PORT_W(rows_of)(w, 2, 1, 0, 1);
}

/* a draw with a pattern of holes */
static __attribute__((noinline)) unsigned long PORT_W(rows_holes)(struct port_raster_wide const *w)
{
	return PORT_W(rows_of)(w, w->pixel->depth, w->pixel->stencil != 0, 1, 1);
}

/* the even columns alone, and most draws' own form of it */
static __attribute__((noinline)) unsigned long PORT_W(rows_apart_w)(struct port_raster_wide const *w)
{
	return PORT_W(rows_of)(w, 2, 0, 0, 2);
}

static __attribute__((noinline)) unsigned long PORT_W(rows_apart)(struct port_raster_wide const *w)
{
	if (w->pixel->depth == 2 && !w->pixel->stencil && !w->holes)
		return PORT_W(rows_apart_w)(w);
	return PORT_W(rows_of)(w, w->pixel->depth, w->pixel->stencil != 0, w->holes != NULL, 2);
}

static __attribute__((noinline)) unsigned long PORT_W(rows)(struct port_raster_wide const *w)
{
	struct port_pixel_state const *pixel = w->pixel;
	if (w->half == 2)
		return PORT_W(rows_apart)(w);
	if (w->holes)
		return PORT_W(rows_holes)(w);
	if (pixel->depth == 2)
		return pixel->stencil ? PORT_W(rows_w_stencil)(w) : PORT_W(rows_w)(w);
	return PORT_W(rows_of)(w, pixel->depth, pixel->stencil != 0, 0, 1);
}
