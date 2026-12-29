/* port/graphics/graphics_raster_lanes_spans.h prepares and shades spans of pixels.
   Start at PORT_W(out). It computes inputs from the triangle's corners and
   sends the shaded span to graphics_raster_lanes_finish.h.
   PORT_W(even_run) draws whole groups in a pass that reads textures by row.
   PORT_W(still_run) draws whole groups of a single-color triangle.
   PORT_W(rest) handles pixels left over from a triangle. PORT_W(carry_out)
   shades pixels that wait for more triangles to fill a span.
   The shading itself is in graphics_pixel_lanes.h and the files it includes:
   PORT_W(span), PORT_W(shade), PORT_W(levels) and PORT_W(even_shade).
   graphics_stages.h declares them for each form.
   This file is part of graphics_raster_lanes.h. */

/* Compute a span's inputs from the triangle's corners, a part a vector.
   IN holds the first color at 0 to 3, the second color at 4 to 7, the four
   stages' coordinates at 8 to 23 and the fog factor at 24. The parts from 4
   to 23 form groups of four: group 0 is the second color and group 1 + N the
   coordinates of stage N. Group G begins at 4 + 4 * G.
   Set bits 1 through 4 in SKIP for the texture coordinate groups to
   leave out. Keep bit 0 clear. The perspective calculation handles the
   second color separately and ignores that bit. Flat interpolation
   fills all four parts of each included group. Perspective interpolation
   skips third texture coordinates that the draw does not read. */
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
		for (k = 0; k < w->weighed_count; k++)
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
		for (k = 0; k < w->weighed_count; k++)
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
	PORT_W(inputs_of)(w, p, in, 0);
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
	unchanged = PORT_W(span)(w->plan, w->band, lanes, w->pixel, p->column, p->row, in, out);
	return PORT_W(finish_shaded)(w, unchanged, p->column, p->row, p->depth, lanes, adjacent != 0, out);
}

/* Shade a full span of even columns and return its pixel count for
   the visibility test. Each lane supplies two columns in two rows.
   Always call PORT_W(finish) because even an unchanged color must
   reach the other three pixels. */
static __attribute__((noinline)) unsigned long PORT_W(out_apart)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p)
{
	wide_vec in[25], out[4];
	PORT_W(inputs)(w, p, in);
	PORT_W(span)(w->plan, w->band, PORT_WIDE_LANES, w->pixel, p->column, p->row, in, out);
	return PORT_W(finish)(w, p->column, p->row, p->depth, PORT_WIDE_LANES, 2, out);
}

#if PORT_WIDE_LANES == 8
/* Compute the inputs for eight consecutive pixels starting at COLUMN
   in ROW. OF points to the triangle's raster data. The texture reader
   calls this through port_even_places in graphics_wide_passes.h when it
   needs the same rounding as the ordinary pixel calculations. */
static void PORT_W(even_places)(void const *of, long column, long row, void *inputs)
{
	struct port_raster_wide const *w = (struct port_raster_wide const *)of;
	struct PORT_W(waiting) at;
	*(wide_ivec *)at.row = port_w_splati(row);
	*(wide_ivec *)at.column = port_w_splati(column) + PORT_W(count)();
	PORT_W(inputs)(w, &at, (wide_vec *)inputs);
}

/* Count the pixels of GROUPS whole groups of a pass that stay as they are,
   as shaded and as blended, and return how many pixels they are. */
PORT_W_INLINE unsigned long PORT_W(even_leave)(struct port_raster_wide const *w, unsigned groups)
{
	unsigned long const pixels = groups * (unsigned long)PORT_WIDE_LANES;
	w->pixel->counts->shaded += pixels;
	w->pixel->counts->blended += pixels;
	return pixels;
}

/* Draw the whole group P of a triangle whose stages read by rows and return
   the number of pixels that count for a visibility test. Only the two colors,
   the fog and the coordinates that w->even names are weighed. A group that
   PORT_W(even_shade) refuses goes through PORT_W(out). */
static __attribute__((noinline)) unsigned long PORT_W(out_even)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p)
{
	wide_vec in[25], out[4];
	if (w->even_dark == PORT_DARK_ALL)
		return PORT_W(even_leave)(w, 1);
	/* (w->even also holds the groups of coordinates that a dot-product read
	   needs, a bit a group: PORT_W(even_begin)) */
	PORT_W(inputs_of)(w, p, in, PORT_COORDINATE_GROUPS & ~w->even);
	switch (PORT_W(even_shade)(w->plan, w->band, w->pixel, p->column[0], p->row[0], w->even_dark == PORT_DARK_SOME, in, out))
	{
	case PORT_EVEN_UNCHANGED: return PORT_W(even_leave)(w, 1);
	case PORT_EVEN_SHADED: return PORT_W(finish)(w, p->column, p->row, p->depth, PORT_WIDE_LANES, 1, out);
	default: return PORT_W(out)(w, p, PORT_WIDE_LANES, 1);
	}
}

/* Draw COUNT full groups starting at COLUMN in ROW and return the number
   of pixels that count for a visibility test: those written, and those
   that keep their color. The texture stages read by rows. The caller knows
   that every pixel in these groups is covered. The draw has no depth
   or stencil test. The loop can advance by a whole group without
   checking edges or testing individual pixels.

   When every stage reads all four parts and none is gray, unscaled reads
   take all four together (port_wide_even.plain in graphics_wide_passes.h).
   These reads take much of the time even with the shorter row loop.
   Finish each group before advancing because a draw that interpolates
   color needs each group's own color (port/speed/host/row_reads_test.c). */
static __attribute__((noinline)) unsigned long PORT_W(even_run)(struct port_raster_wide const *w, long column, long row,
	unsigned count)
{
	struct PORT_W(waiting) at;
	wide_vec in[25], out[4];
	unsigned long written = 0;
	int weighs = w->fog_used || (w->reads & (PORT_WIDE_READS_V0 | PORT_WIDE_READS_V1)) || (w->even & PORT_COORDINATE_GROUPS);
	if (w->even_dark == PORT_DARK_ALL)
		return PORT_W(even_leave)(w, count);
	*(wide_ivec *)at.row = port_w_splati(row);
	for (; count; count--, column += PORT_WIDE_LANES)
	{
		unsigned more;
		*(wide_ivec *)at.column = port_w_splati(column) + PORT_W(count)();
		if (weighs)
			PORT_W(inputs_of)(w, &at, in, PORT_COORDINATE_GROUPS & ~w->even);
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

/* Shade the first whole group P of a triangle of one color
   (port_raster_still_of) and save the color in STILL_OUT of NUMBERS.
   STILL becomes PORT_STILL_BLEND_READY where PORT_W(still_run) can draw the
   groups: no alpha, depth or stencil test, every byte written, and no blend
   or a sum whose factors do not read the target. STILL_ADDS and STILL_KEEPS
   then hold how the pixels are blended. Else STILL becomes
   PORT_STILL_COLOR_READY and each group goes through PORT_W(out_still).
   The function writes to NUMBERS despite the const qualifier. */
static __attribute__((noinline)) void PORT_W(still_begin)(struct port_raster_wide const *numbers, struct PORT_W(waiting) const *p)
{
	struct port_raster_wide *w = (struct port_raster_wide *)numbers;
	struct port_pixel_state const *pixel = w->pixel;
	wide_vec in[25], out[4], none[4] = { { 0 } }, source[4], destination[4];
	int c;
	unsigned long shaded = pixel->counts->shaded;
	PORT_W(inputs)(w, p, in);
	PORT_W(span)(w->plan, w->band, PORT_WIDE_LANES, w->pixel, p->column, p->row, in, out);
	/* (each group is counted where it is drawn) */
	pixel->counts->shaded = shaded;
	for (c = 0; c < 4; c++)
		w->still_out[c] = out[c][0];
	w->still = PORT_STILL_COLOR_READY;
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
	w->still = PORT_STILL_BLEND_READY;
}

/* Draw COUNT whole groups of a triangle of one color from COLUMN of ROW on
   and return the number of pixels written. W's STILL must be
   PORT_STILL_BLEND_READY (PORT_W(still_begin)). The blend and the bytes are
   PORT_W(finish)'s sums. */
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
		wide_ivec word = PORT_W(pack_colour)(adds);
		for (; at < end; at += PORT_WIDE_LANES)
			port_w_store(at, word);
		return count * PORT_WIDE_LANES;
	}
	for (; at < end; at += PORT_WIDE_LANES)
	{
		/* Blend and pack one channel at a time to reduce spills from
		   vector registers on 32-bit hosts drawing eight pixels as two fours. */
		wide_ivec words = port_w_load(at), word = { 0 };
		word |= PORT_W(channel_bytes)(PORT_W(clamp)(adds[0] + PORT_W(byte)(port_w_down(words, 16) & 0xff) * keeps[0]), 16);
		word |= PORT_W(channel_bytes)(PORT_W(clamp)(adds[1] + PORT_W(byte)(port_w_down(words, 8) & 0xff) * keeps[1]), 8);
		word |= PORT_W(channel_bytes)(PORT_W(clamp)(adds[2] + PORT_W(byte)(words & 0xff) * keeps[2]), 0);
		word |= PORT_W(channel_bytes)(PORT_W(clamp)(adds[3] + PORT_W(byte)(port_w_down(words, 24)) * keeps[3]), 24);
		port_w_store(at, word);
	}
	return count * PORT_WIDE_LANES;
}

/* Use the triangle's saved color for every lane of a full group.
   Run the usual finish and return the number of pixels that count
   toward visibility. */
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

/* List the numbers that a waiting pixel of the draw keeps in the carry's
   USED, and their count in USED_COUNT. PORT_W(rest) calls this once, for the
   draw's first waiting pixels in the band. */
static __attribute__((noinline)) void PORT_W(carry_begin)(struct port_raster_wide const *w)
{
	struct port_raster_carry *carry = w->carry;
	int k, c, count = 0;
	if (w->reads & PORT_WIDE_READS_V0)
		for (c = 0; c < 4; c++)
			carry->used[count++] = (unsigned char)c;
	for (k = 0; k < w->weighed_count; k++)
	{
		int group = w->groups[k];
		if (!group && !(w->reads & PORT_WIDE_READS_V1))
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

/* Return the vector that the waiting pixels keep under number WHICH (PORT_RASTER_CARRY_), a pixel in each lane: an input, a
   level, the count or a step of a stage's several reads, or the column, the row or the depth. Whole numbers keep their bits. */
PORT_W_INLINE wide_vec PORT_W(carry_value)(unsigned which, wide_vec const *in, wide_vec const *lods,
	struct PORT_W(waiting) const *p)
{
	if (which < PORT_RASTER_CARRY_LEVELS)
		return in[which];
	if (which < PORT_RASTER_CARRY_COLUMN)
		return lods[which - PORT_RASTER_CARRY_LEVELS];
	if (which == PORT_RASTER_CARRY_COLUMN)
		return *(wide_vec const *)p->column;
	if (which == PORT_RASTER_CARRY_ROW)
		return *(wide_vec const *)p->row;
	return *(wide_vec const *)p->depth;
}

/* Add the triangle's remaining pixels in this band to the draw's waiting
   pixels. Return the number of pixels finished now. There are too few new
   pixels for a full span, so unused lanes take the first pixel's values.
   If a squared distance used to choose a level, a cube map direction or
   its change is NaN, draw the new pixels in a span of their own. Do the
   same if a stage uses an earlier stage's texel. */
static __attribute__((noinline)) unsigned long PORT_W(rest)(struct port_raster_wide const *w, struct PORT_W(waiting) *p,
	unsigned lanes)
{
	struct port_raster_carry *carry = w->carry;
	wide_ivec past = PORT_W(count)() > port_w_splati((int)lanes - 1), column, row;
	wide_vec in[25];
	wide_vec const *lods;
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
	lods = (wide_vec const *)PORT_W(levels)(w->plan, w->band, p->column, p->row);
	if (!lods)
		return PORT_W(out)(w, p, lanes, 0);
	PORT_W(inputs)(w, p, in);
	if (!carry->used_count)
		PORT_W(carry_begin)(w);
	for (k = 0; k < carry->used_count; k++)
	{
		unsigned which = carry->used[k];
		port_w_store(carry->numbers[which] + from, PORT_W(carry_value)(which, in, lods, p));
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

/* Append the lanes selected by BITS to the PENDING pixels in P and
   return the new number of waiting pixels. BITS must select at least
   one lane. All lanes must have the same row because the function
   copies ROW without rearranging its lanes.
   The caller keeps PENDING below PORT_WIDE_LANES because the function
   stores a whole vector after the waiting pixels. */
#if PORT_WIDE_LANES == 8
PORT_W_INLINE unsigned PORT_W(wait)(struct PORT_W(waiting) *p, unsigned pending, int bits, wide_ivec column, wide_ivec row,
	wide_ivec depth, wide_vec const edge[3], int perspective)
{
	int i;
	__m256i left = PORT_M(cvtepu8_epi32)(_mm_loadl_epi64((__m128i const *)(void const *)port_wide_left[bits]));
	PORT_M(storeu_si256)((__m256i *)(void *)(p->column + pending), PORT_M(permutevar8x32_epi32)((__m256i)column, left));
	PORT_M(storeu_si256)((__m256i *)(void *)(p->row + pending), (__m256i)row);
	PORT_M(storeu_si256)((__m256i *)(void *)(p->depth + pending), PORT_M(permutevar8x32_epi32)((__m256i)depth, left));
	if (perspective)
		for (i = 0; i < 3; i++)
			PORT_M(storeu_ps)(p->edge[i] + pending, PORT_M(permutevar8x32_ps)((__m256)edge[i], left));
	return pending + (unsigned)__builtin_popcount((unsigned)bits);
}
#else
PORT_W_INLINE unsigned PORT_W(wait)(struct PORT_W(waiting) *p, unsigned pending, int bits, wide_ivec column, wide_ivec row,
	wide_ivec depth, wide_vec const edge[3], int perspective)
{
	int i;
	int __attribute__((aligned(16))) columns[4], depths[4];
	float __attribute__((aligned(16))) own_edge[3][4];
	*(wide_ivec *)columns = column;
	*(wide_ivec *)depths = depth;
	if (perspective)
		for (i = 0; i < 3; i++)
			*(wide_vec *)own_edge[i] = edge[i];
	port_w_store(p->row + pending, row);
	do
	{
		int lane = __builtin_ctz((unsigned)bits);
		bits &= bits - 1;
		p->column[pending] = columns[lane];
		p->depth[pending] = depths[lane];
		if (perspective)
			for (i = 0; i < 3; i++)
				p->edge[i][pending] = own_edge[i][lane];
		pending++;
	} while (bits);
	return pending;
}
#endif
