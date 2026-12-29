/* port/graphics/graphics_raster_lanes_finish.h writes shaded spans to the target.
   Start at PORT_W(finish). It discards pixels killed by a texel's alpha,
   applies the alpha test, blends colors and writes the depth, stencil and
   color words. PORT_W(finish_shaded) can skip color writes when the colors
   stay the same. This file is part of graphics_raster_lanes.h. */

/* the depth words WORDS after a stencil operation, a word a lane
   (port_pixel_stencil_word's steps) */
PORT_W_INLINE wide_ivec PORT_W(stencil)(struct port_pixel_state const *pixel, DWORD operation, wide_ivec words)
{
	enum { PORT_STENCIL_ZERO = 0 };
	wide_ivec old = words & 0xff, value, one = port_w_splati(1), mask = port_w_splati(pixel->stencil_write_mask);
	switch (operation)
	{
	case D3DSTENCILOP_REPLACE: value = port_w_splati(pixel->stencil_reference); break;
	case PORT_STENCIL_ZERO: value = port_w_splati(0); break;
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
	return n * port_w_splat(PORT_WIDE_MOST) + n * port_w_splat(PORT_WIDE_REST);
}

/* Copy a span's written words to the row below. Where the even columns alone
   are worked out too (w->half is 2), copy them to the next column in both
   rows as well. This is for a draw whose even rows alone are worked out. The
   target has an even number of rows and the depth has at least as many, so
   there is a row below. ADJACENT is set only where w->half is 1, so a whole
   span side by side needs no second column. */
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

/* the choices of lanes for PORT_W(evens) and PORT_W(fours), which serve a
   draw whose even columns and rows alone are worked out */
#if PORT_WIDE_LANES == 8
#define PORT_W_EVENS(a, b) __builtin_shufflevector(a, b, 0, 2, 4, 6, 8, 10, 12, 14)
#define PORT_W_FIRST_PAIRS(v) __builtin_shufflevector(v, v, 0, 0, 1, 1, 2, 2, 3, 3)
#define PORT_W_LAST_PAIRS(v) __builtin_shufflevector(v, v, 4, 4, 5, 5, 6, 6, 7, 7)
#else
#define PORT_W_EVENS(a, b) __builtin_shufflevector(a, b, 0, 2, 4, 6)
#define PORT_W_FIRST_PAIRS(v) __builtin_shufflevector(v, v, 0, 0, 1, 1)
#define PORT_W_LAST_PAIRS(v) __builtin_shufflevector(v, v, 2, 2, 3, 3)
#endif
/* Return every second word from AT on, one a lane. */
PORT_W_INLINE wide_ivec PORT_W(evens)(DWORD const *at)
{
	return PORT_W_EVENS(port_w_load(at), port_w_load(at + PORT_WIDE_LANES));
}

/* Write each lane of V to two columns of two rows, from AT on. The rows are
   DOWN bytes apart. */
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
   First discard pixels killed by a texel's alpha in the range from
   -PORT_ALPHA_KILLED inclusive to PORT_ALPHA_KILLED exclusive. Then count and
   discard pixels that fail the alpha test. If any lane drops out of a
   full group of even columns, mark the survivors for individual writes. */
PORT_W_INLINE int PORT_W(keep_alpha)(struct port_pixel_state *pixel, struct PORT_W(writing) *span, wide_vec const out[4])
{
	/* the pixels marked by the texel alpha kill test (PORT_PIXEL_LEFT_OUT) */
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

/* Locate a pixel's color word and its depth word if either test needs it. */
PORT_W_INLINE void PORT_W(locate_pixel)(struct port_raster_wide const *w, int column, int row,
	struct PORT_W(targets) *to, unsigned lane)
{
	struct port_pixel_state const *pixel = w->pixel;
	to->pixels[lane] = (DWORD *)(w->target->bits + (size_t)row * w->target->pitch) + column;
	to->depths[lane] = pixel->depth || pixel->stencil ?
		(DWORD *)(pixel->depth_bits + (size_t)row * pixel->depth_pitch) + column : NULL;
}

/* Adjacent pixels need only the first address pair. Keep the scattered loop
   at a fixed length so the compiler can unroll it without testing adjacency
   again in each lane. Unused lanes read the first pixel. */
PORT_W_INLINE void PORT_W(locate_pixels)(struct port_raster_wide const *w, struct PORT_W(writing) const *span,
	int const *column, int const *row, struct PORT_W(targets) *to)
{
	unsigned lane;
	if (span->adjacent)
		PORT_W(locate_pixel)(w, column[0], row[0], to, 0);
	else
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		{
			unsigned const from = lane < span->lanes ? lane : 0;
			PORT_W(locate_pixel)(w, column[from], row[from], to, lane);
		}
}

/* a word from a place of its own for each lane */
PORT_W_INLINE wide_ivec PORT_W(words_one_by_one)(DWORD *const *places)
{
#if PORT_WIDE_LANES == 8
	return (wide_ivec){ (int)*places[0], (int)*places[1], (int)*places[2], (int)*places[3], (int)*places[4],
		(int)*places[5], (int)*places[6], (int)*places[7] };
#else
	return (wide_ivec){ (int)*places[0], (int)*places[1], (int)*places[2], (int)*places[3] };
#endif
}

/* the words at a span's places: side by side from the first (ADJACENT, or two columns APART), or one a lane */
PORT_W_INLINE wide_ivec PORT_W(words_of)(struct PORT_W(writing) const *span, DWORD *const *places)
{
	if (span->apart)
		return PORT_W(evens)(places[0]);
	if (span->adjacent)
		return port_w_load(places[0]);
	return PORT_W(words_one_by_one)(places);
}

/* Blend the span's colors with the target and count the lanes that survived both alpha checks. */
PORT_W_INLINE void PORT_W(blend)(struct port_raster_wide const *w, struct PORT_W(writing) const *span,
	DWORD *const *pixels, wide_vec out[4])
{
	struct port_pixel_state *pixel = w->pixel;
	int c;
	wide_ivec words = PORT_W(words_of)(span, pixels);
	wide_vec d[4];
	d[0] = PORT_W(byte)(port_w_down(words, 16) & 0xff);
	d[1] = PORT_W(byte)(port_w_down(words, 8) & 0xff);
	d[2] = PORT_W(byte)(words & 0xff);
	d[3] = PORT_W(byte)(port_w_down(words, 24));
	if (pixel->operation == PORT_BLEND_OP_MIN || pixel->operation == PORT_BLEND_OP_MAX)
		for (c = 0; c < 4; c++)
			out[c] = PORT_W(clamp)(pixel->operation == PORT_BLEND_OP_MIN ? port_w_select(out[c] < d[c], out[c], d[c]) :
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
			out[c] = PORT_W(clamp)(pixel->operation == PORT_BLEND_OP_SUBTRACT ? s - t :
				pixel->operation == PORT_BLEND_OP_REVERSE_SUBTRACT ? t - s : s + t);
		}
	}
	pixel->counts->blended += (unsigned long)__builtin_popcount((unsigned)span->bits);
}

/* Write the surviving lanes' depths, and in the low byte of the same words what the stencil's pass operation makes of it. */
PORT_W_INLINE void PORT_W(write_depth_stencil)(struct port_pixel_state const *pixel, struct PORT_W(writing) const *span,
	DWORD *const *depths, int const *depth)
{
	int const new_depth = pixel->depth && pixel->writes_depth;
	int const new_stencil = pixel->stencil && pixel->stencil_pass != D3DSTENCILOP_KEEP;
	DWORD __attribute__((aligned(32))) words[PORT_WIDE_LANES];
	wide_ivec after;
	unsigned lane;
	if (!new_depth && !new_stencil)
		return;
	after = PORT_W(words_of)(span, depths);
	if (new_depth)
		after = (after & 0xff) | port_w_up(*(wide_ivec const *)depth, 8);
	if (new_stencil)
		after = PORT_W(stencil)(pixel, pixel->stencil_pass, after);
	if (span->apart)
		PORT_W(fours)(depths[0], pixel->depth_pitch, after);
	else if (span->adjacent && span->bits == PORT_W_ALL)
		port_w_store(depths[0], after);
	else
	{
		port_w_store(words, after);
		for (lane = 0; lane < span->lanes; lane++)
			if (span->bits & (1 << lane))
				*(span->adjacent ? depths[0] + lane : depths[lane]) = words[lane];
	}
}

/* Round and saturate one channel as in port_word_nearest, then shift
   its bytes into position in the color words.
   Between 2^23 and 2^24, consecutive floats differ by one. Adding
   2^23 rounds the scaled channel to an integer, ties to even. Since
   2^23 has zero fraction bits, the low byte holds that integer for
   channels in range (0 to 255). */
PORT_W_INLINE wide_ivec PORT_W(channel_bytes)(wide_vec value, int shift)
{
	wide_vec v = value - port_w_splat(PORT_RASTER_NUDGE);
	wide_vec sum = v * port_w_splat(255.0f) + port_w_splat(8388608.0f);
	wide_ivec byte = ((wide_ivec)sum | (v >= port_w_splat(1.0f))) & 0xff & (v > port_w_splat(0.0f));
	return port_w_up(byte, shift);
}

/* Pack one color word per lane with alpha in the high byte and blue in the low byte. */
PORT_W_INLINE wide_ivec PORT_W(pack_colour)(wide_vec const out[4])
{
	wide_ivec word = { 0 };
	int c;
	for (c = 0; c < 4; c++)
		word |= PORT_W(channel_bytes)(out[c], c == 3 ? 24 : 16 - 8 * c);
	return word;
}

/* Round each channel as in port_word_nearest and update the bytes selected by the draw's mask.
   For a full span of even columns, copy each resulting word to both columns of both rows. */
PORT_W_INLINE void PORT_W(write_colour)(struct port_raster_wide const *w, struct PORT_W(writing) const *span,
	DWORD *const *pixels, wide_vec const out[4])
{
	unsigned lane;
	wide_ivec word = PORT_W(pack_colour)(out);
	DWORD __attribute__((aligned(32))) words[PORT_WIDE_LANES];
	if (span->adjacent && span->bits == PORT_W_ALL)
	{
		if (w->mask != 0xffffffffu)
			word = (word & port_w_splati(w->mask)) | (PORT_W(words_of)(span, pixels) & port_w_splati(~w->mask));
		if (span->apart)
			PORT_W(fours)(pixels[0], w->target->pitch, word);
		else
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
	PORT_W(write_depth_stencil)(pixel, &span, to.depths, depth);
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

/* Finish a shaded span and return its pixel count for the visibility test.
   When UNCHANGED is set, count the pixels and write only the depth and
   stencil values the draw updates. If the draw copies a row to the row
   below, use PORT_W(finish) even when the colors stay the same. The copy
   must include the color words. */
PORT_W_INLINE unsigned long PORT_W(finish_shaded)(struct port_raster_wide const *w, int unchanged,
	int const *column, int const *row, int const *depth, unsigned lanes, int adjacent, wide_vec out[4])
{
	if (!unchanged || w->half)
		return PORT_W(finish)(w, column, row, depth, lanes, adjacent, out);
	if (!w->color_alone)
	{
		struct PORT_W(targets) to;
		struct PORT_W(writing) const span = { lanes, (1 << lanes) - 1, adjacent, 0 };
		PORT_W(locate_pixels)(w, &span, column, row, &to);
		PORT_W(write_depth_stencil)(w->pixel, &span, to.depths, depth);
	}
	w->pixel->counts->blended += lanes;
	return lanes;
}
