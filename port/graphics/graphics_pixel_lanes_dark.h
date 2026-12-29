/* port/graphics/graphics_pixel_lanes_dark.h: find how far a row's pixels keep their colors, by the texels alone.
   Start at PORT_W(dark_way). graphics_pixel_lanes.h includes this file for eight lanes.

   Where a light ends, or beside the clouds or the stars of a sky, a texture has wide empty parts. Each group of pixels there
   works out its places and levels, reads its texels and finds that they add nothing. But a row of pixels crosses a
   texture in a straight line, also in perspective. So it is enough to follow that line over the texels to the first one
   that counts.

   A texel (one element of a texture) counts if any bit that must be zero to keep the pixel's color is set. We call a
   texture dark where no texel counts. A kept level is a level of the texture whose texels the port has in memory as
   32-bit words, row by row (graphics_kept.c). A look is one step along the line: it tests every texel that the filter
   can weigh for a place in that step. */

/* A look covers at most so many texels along either axis. With the filter's second texel and the margins,
   it covers at most sixteen along each axis. */
#define PORT_DARK_STEP 13.0f
/* The most looks along one line. They have one end more than there are looks, and 40 ends fill five vectors. What lies past
   the last of these looks is not known, so the way ends there. */
#define PORT_DARK_LOOKS 39
/* Each look goes this many texels further at both ends, since the places along the line are rounded. */
#define PORT_DARK_MARGIN 0.25f
/* The coordinates, in texels, up to which the rounding stays below PORT_DARK_MARGIN. A line past them is not followed. */
#define PORT_DARK_FAR 131072.0f

/* the line of a row of pixels over one level of a texture, along its two sides */
struct PORT_W(dark_line)
{
	struct port_kept_level const *kept;
	DWORD bits;               /* those of a texel that count */
	DWORD wrap[2];            /* the mask that wraps a texel's place, or all ones where places are held at the edge */
	float begin[2], way[2];   /* its first place, in texels, and from there to its last */
	/* for the end of each look, the first and the last texel that the filter can weigh there */
	int __attribute__((aligned(32))) low[2][PORT_DARK_LOOKS + 1], high[2][PORT_DARK_LOOKS + 1];
};

/* Set LINE to the path between FROM and TO on texture level L and return how many looks it takes.
   REACH bounds the absolute values of the triangle's u and v coordinates.
   Return 0 if the level is not kept or if REACH spans PORT_DARK_FAR texels
   or more along either axis. At that distance the rounding error can
   exceed the margin. */
PORT_W_INLINE int PORT_W(dark_line_of)(struct PORT_W(dark_line) *line, struct port_plan_level const *l, DWORD bits,
	float const from[2], float const to[2], float reach)
{
	float longer;
	int side;
	line->kept = port_kept_at(l);
	if (!line->kept || !(reach * l->scale_and_wrap[0] < PORT_DARK_FAR && reach * l->scale_and_wrap[1] < PORT_DARK_FAR))
		return 0;
	line->bits = bits;
	line->wrap[0] = l->wrap_u;
	line->wrap[1] = l->wrap_v;
	for (side = 0; side < 2; side++)
	{
		line->begin[side] = from[side] * l->scale_and_wrap[side] - 0.5f;
		line->way[side] = to[side] * l->scale_and_wrap[side] - 0.5f - line->begin[side];
	}
	longer = fabsf(line->way[0]) > fabsf(line->way[1]) ? fabsf(line->way[0]) : fabsf(line->way[1]);
	return (int)(longer / PORT_DARK_STEP) + 1;
}

/* Find the range of texels the filter can use at each end of a look.
   Divide LINE into LOOKS equal steps. Store the endpoints for at most
   the first PORT_DARK_LOOKS steps. */
PORT_W_INLINE void PORT_W(dark_looks_of)(struct PORT_W(dark_line) *line, int looks)
{
	wide_ivec const lanes = { 0, 1, 2, 3, 4, 5, 6, 7 };
	int const ends = looks < PORT_DARK_LOOKS ? looks : PORT_DARK_LOOKS;
	int side, k;
	for (side = 0; side < 2; side++)
	{
		wide_vec const begin = port_w_splat(line->begin[side]), step = port_w_splat(line->way[side] / (float)looks);
		wide_ivec const last = port_w_splati(side ? (long)line->kept->height - 1 : (long)line->kept->width - 1);
		for (k = 0; k <= ends; k += PORT_WIDE_LANES)
		{
			wide_vec const at = begin + step * port_w_float(lanes + k);
			wide_vec rest;
			wide_ivec low = PORT_W(floor)(at - port_w_splat(PORT_DARK_MARGIN), &rest);
			wide_ivec high = PORT_W(floor)(at + port_w_splat(PORT_DARK_MARGIN), &rest) + 1;
			if (line->wrap[side] == ~(DWORD)0)
			{
				low = PORT_W(hold)(low, last);
				high = PORT_W(hold)(high, last);
			}
			*(wide_ivec *)&line->low[side][k] = low;
			*(wide_ivec *)&line->high[side][k] = high;
		}
	}
}

/* Return 1 if the filter meets no texel that counts at the LINE's look K. 0 says only that it may: whole vectors are read,
   so a texel beside the look can cause it too. */
PORT_W_INLINE int PORT_W(dark_look)(struct PORT_W(dark_line) const *line, int k)
{
	struct port_kept_level const *kept = line->kept;
	int const right = line->way[0] >= 0.0f, down = line->way[1] >= 0.0f;
	int const x0 = line->low[0][k + !right], x1 = line->high[0][k + right];
	int const y0 = line->low[1][k + !down], y1 = line->high[1][k + down];
	DWORD const first = (DWORD)x0 & line->wrap[0];
	__m256i any = PORT_M(setzero_si256)();
	int x, y;
	/* (the words past a row's last column are not those that come round) */
	if (first + (DWORD)(x1 - x0) >= kept->width)
	{
		for (y = y0; y <= y1; y++)
			for (x = x0; x <= x1; x++)
				if (kept->texels[(size_t)((DWORD)y & line->wrap[1]) * kept->row + ((DWORD)x & line->wrap[0])] & line->bits)
					return 0;
		return 1;
	}
	for (y = y0; y <= y1; y++)
	{
		uint32_t const *row = kept->texels + (size_t)((DWORD)y & line->wrap[1]) * kept->row + first;
		for (x = x0; x <= x1; x += PORT_WIDE_LANES, row += PORT_WIDE_LANES)
			any = PORT_M(or_si256)(any, PORT_M(loadu_si256)((__m256i const *)(void const *)row));
	}
	return PORT_M(testz_si256)(any, PORT_M(set1_epi32)((int)line->bits));
}

/* Return how far the ROW keeps its colors from the group at column LEFT to the pixel at column RIGHT: 1 for all of the way,
   0 if nothing is known. It is a share of the texels that lie between the two, not of the pixels, which perspective spreads
   unevenly over them.
   The texels of the group at LEFT have just left it as it is. FIRST and LAST are the inputs of the groups at the two ends
   (PORT_W(span)'s), a vector each, with stage N's four coordinates from vector 8 + 4 * N on. This reads the coordinates
   of the stages in port_wide_dark_stages at LEFT and at RIGHT. The caller has seen to it that both ends lie in the
   triangle. For each stage whose coordinates it interpolates,
   every corner has a q of 1 and absolute values of u and v at most REACH (port_raster_dark_reach). */
float PORT_W(dark_way)(struct port_pixel_plan const *plan, unsigned band, long left, long right, long row,
	void const *first, void const *last, float reach)
{
	struct port_wide_band const *b = &port_wide_bands[band];
	unsigned const varies = b->varies & b->dark_stages;
	struct PORT_W(dark_line) lines[2 * PORT_TEXTURE_STAGES];
	int count = 0, looks = 1, needed, k, n;
	unsigned rest;
	/* (a stage whose level varies is taken only where it is not minified at all. There a pixel takes one read of it, too) */
	if (varies && (varies & ~port_pixel_plan_near(plan, b->planes, left, right, row, row)))
		return 0.0f;
	for (rest = b->dark_stages; rest; rest &= rest - 1)
	{
		int const stage = __builtin_ctz(rest);
		struct port_wide_read const *r = &b->reads[stage];
		wide_vec const *at_left = (wide_vec const *)first + 8 + 4 * stage, *at_right = (wide_vec const *)last + 8 + 4 * stage;
		float const from[2] = { at_left[0][0], at_left[1][0] };
		float const to[2] = { at_right[0][PORT_WIDE_LANES - 1], at_right[1][PORT_WIDE_LANES - 1] };
		float const lod = varies >> stage & 1 ? 0.0f : b->levels[stage * PORT_WIDE_LANES];
		int const deepest = (int)r->sampler->mip_levels - 1, level = (int)lod < deepest ? (int)lod : deepest;
		for (k = level; k <= level + (lod > 0.0f && level < deepest); k++)
		{
			needed = PORT_W(dark_line_of)(&lines[count++], &r->texture->level[k], r->zero_bits, from, to, reach);
			if (!needed)
				return 0.0f;
			looks = needed > looks ? needed : looks;
		}
	}
	for (n = 0; n < count; n++)
		PORT_W(dark_looks_of)(&lines[n], looks);
	/* (all the lines together, as the first texel that counts ends the way) */
	for (k = 0; k < looks; k++)
		for (n = 0; n < count; n++)
			if (k == PORT_DARK_LOOKS || !PORT_W(dark_look)(&lines[n], k))
				return (float)k / (float)looks;
	return count ? 1.0f : 0.0f;
}
