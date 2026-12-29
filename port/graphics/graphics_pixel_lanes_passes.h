/* port/graphics/graphics_pixel_lanes_passes.h: shade eight adjacent pixels
   of a screen pass together. Reuse texture reads across stages and rows.
   graphics_pixel_lanes.h includes this file once per vector form.

   Start with PORT_W(even_begin). It checks whether a triangle can use
   this path and prepares its texture reads. PORT_W(even_shade) uses
   that information for each group of eight pixels.
   PORT_W(even_unchanged) counts the groups that need no shading because
   their texels leave the pixels as they are (port_pixel_plan_dark).

   "Even" in these names means that the texture coordinates step evenly.
   They change by the same amount from each pixel to the next.

   At one texel per pixel, the texture column is the screen column plus
   a fixed offset. The same holds for rows. The whole part of each offset
   selects the texels and the fraction gives the filter weight. The four
   stages of a menu blur can share the texels they read in common.

   The result must match the ordinary path bit for bit. With q equal to 1,
   a power-of-two scale and the bounds in even_on_grid, the calculations
   stay on a grid of 1/256 below 2^15, which a float holds exactly.
   Groups that need columns beyond the texture use the ordinary path.

   When a pass resizes a picture, the source columns and their weights
   still repeat on every row. Each thread caches two horizontally filtered
   rows per stage, eight columns at a time. It then filters between rows,
   in the same order as PORT_W(weigh_large).

   Steps from 1/8 to 8 texels per pixel that are powers of two allow
   exact calculation on a finer grid. For other steps or off-grid
   coordinates, PLACES supplies the rasteriser's own rounded values.
   The horizontal coordinate depends only on the column and the vertical
   coordinate only on the row, so both can still be reused.

   For effects such as haze, stages 1 and 2 (modes 17 and 9) each take
   a dot product of their coordinates with a vector from an earlier
   stage. Stage 2 samples at the two results. The other stages are still
   read in one of the two ways above. If this read fails, the ordinary path shades the
   whole group again. HALO2_PORT_PIXEL_EVEN=0 selects it for every group. */

#if PORT_WIDE_LANES == 8
/* Return 1 for a power-of-two scale and bounded coordinates on the 1/256 grid. */
PORT_W_INLINE int PORT_W(even_on_grid)(float place, float scale, float f)
{
	uint32_t bits;
	memcpy(&bits, &scale, sizeof(bits));
	return !(bits & 0x7fffff) && scale >= 1.0f && scale <= PORT_EVEN_FAR &&
		place >= -PORT_EVEN_FAR && place <= PORT_EVEN_FAR && f >= -PORT_EVEN_FAR && f <= PORT_EVEN_FAR &&
		place * PORT_RASTER_STEP == (float)(int)(place * PORT_RASTER_STEP) &&
		f * PORT_RASTER_STEP == (float)(int)(f * PORT_RASTER_STEP);
}

/* Split the fixed offset into its floor (WHOLE) and fraction (PART).
   C is the first corner's texture coordinate, SCALE converts it to texels
   and F is its screen coordinate. HALF is 0.5 for linear filtering and
   0 for the nearest texel. Return 0 if the calculation may round. */
static inline int PORT_W(even_place)(float c, float scale, float f, float half, int *whole, float *part)
{
	float place = c * scale, k;
	if (!PORT_W(even_on_grid)(place, scale, f))
		return 0;
	k = place - f - half;
	*whole = (int)k;
	if ((float)*whole > k)
		--*whole;
	*part = k - (float)*whole;
	return 1;
}

/* Find the texture coordinate in texels at screen column or row 0.
   STEP is the number of texels per pixel. It must be a power of two
   from 1/8 through 8. Return 1 with the coordinate in START, or 0
   if the step is unsupported or the calculation may round. */
static inline int PORT_W(even_start)(float c, float scale, float f, float step, float half, float *start)
{
	uint32_t bits;
	float place = c * scale;
	if (!PORT_W(even_on_grid)(place, scale, f))
		return 0;
	memcpy(&bits, &step, sizeof(bits));
	if ((bits & 0x7fffff) || !(step >= 0.125f && step <= 8.0f))
		return 0;
	*start = place - step * f - half;
	return 1;
}

/* Store which two texel columns each pixel of group UNIT reads and the
   weight of the second. PLACE holds the eight coordinates in texels.
   Also store which loads PORT_W(even_fill) can use for the group. */
static inline __attribute__((always_inline)) void PORT_W(even_columns)(struct port_even_stage *stage,
	struct port_even_across const *across, long unit, wide_vec place)
{
	wide_ivec last = port_w_splati(across->last), wrap = port_w_splati(across->wrap);
	wide_vec a;
	wide_ivec x0 = PORT_W(floor)(place, &a), x1 = x0 + 1;
	if (!across->linear)
		a = port_w_splat(0.0f);
	x0 = PORT_W(hold)(x0 & wrap, last);
	x1 = PORT_W(hold)(x1 & wrap, last);
	PORT_M(store_si256)((__m256i *)(void *)&stage->at[0][8 * unit], (__m256i)x0);
	PORT_M(store_si256)((__m256i *)(void *)&stage->at[1][8 * unit], (__m256i)x1);
	PORT_M(store_ps)(&stage->weight_x[8 * unit], (__m256)a);
	/* Choose the loads for even_fill. 0 means one run of eight texels
	   covers all the pairs, 1 means each pair is adjacent, 2 means
	   the texels need separate loads. */
	stage->how[unit] = x0[0] <= across->last - 7 && !port_w_bits(((x0 - x0[0]) | (x1 - x0[0])) > 7) &&
		!port_w_bits(((x0 - x0[0]) | (x1 - x0[0])) < 0) ? 0 : port_w_bits(x1 == x0 + 1) == PORT_W_ALL ? 1 : 2;
}

/* Prepare a stage's cache for the columns in ACROSS and the rows in DOWN.
   Reuse the cached columns if ACROSS matches. Reuse the filtered rows
   only if DOWN also matches. Return 1 if PORT_W(even_give) still has
   to supply the columns from the rasteriser. */
static __attribute__((noinline)) int PORT_W(even_stage_of)(struct port_even_stage *stage,
	struct port_even_across const *across,
	struct port_even_down const *down)
{
	long unit, units = (across->to - across->from) / 8 + 1;
	wide_vec const eight = (wide_vec){ 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f };
	int same = memcmp(&stage->across, across, sizeof(*across)) == 0;
	if (same && memcmp(&stage->down, down, sizeof(*down)) == 0)
		return 0;
	stage->down = *down;
	stage->source_rows[0] = stage->source_rows[1] = -1;
	if (same)
		return 0;
	if (across->given)
	{
		/* (no columns are right until they are all given) */
		stage->across.to = -1;
		return 1;
	}
	stage->across = *across;
	for (unit = 0; unit < units; unit++)
		PORT_W(even_columns)(stage, across, unit, port_w_splat(across->x) +
			port_w_splat(across->step) * (eight + port_w_splat((float)(across->from + 8 * unit))));
	return 0;
}

/* Return a coordinate's place in texels, less half a texel if LINEAR is
   set. The steps are those of PORT_W(flat_coordinates). */
static inline __attribute__((always_inline)) wide_vec PORT_W(even_texels)(wide_vec coordinate, float scale, int linear)
{
	coordinate *= port_w_splat(scale);
	if (linear)
		coordinate -= port_w_splat(0.5f);
	return coordinate;
}

/* Fill the columns for the stages marked in WHICH from the rasteriser's
   coordinates. Return 0 if any texel coordinate is infinite or NaN.
   Mark the columns reusable only after every group succeeds. */
static __attribute__((noinline)) int PORT_W(even_give)(struct port_wide_even *e,
	struct port_even_across const *columns, unsigned which)
{
	wide_vec in[25];
	long unit, units = 0;
	int k;
	for (k = 0; k < e->stages; k++)
		if (which >> k & 1)
			units = (columns[k].to - columns[k].from) / 8 + 1;
	for (unit = 0; unit < units; unit++)
	{
		/* (any row: these do not change down the screen) */
		e->places(e->triangle_data, columns[0].from + 8 * unit, 0, in);
		for (k = 0; k < e->stages; k++)
			if (which >> k & 1)
			{
				wide_vec place = PORT_W(even_texels)(in[8 + 4 * (e->stage[k].slot - PORT_REG_T0)], columns[k].scale, columns[k].linear);
				if (port_w_bits((wide_vec)((wide_ivec)place & 0x7fffffff) < port_w_splat(__builtin_inff())) != PORT_W_ALL)
					return 0;
				PORT_W(even_columns)(&e->rows->stage[k], &columns[k], unit, place);
			}
	}
	for (k = 0; k < e->stages; k++)
		if (which >> k & 1)
			e->rows->stage[k].across = columns[k];
	return 1;
}

/* Bound the inputs to the rasteriser's coordinate calculation so its
   intermediate values stay finite. STEP is the change per screen pixel. */
static inline int PORT_W(even_in_range)(float c, float step, float scale, float f)
{
	return c >= -1e6f && c <= 1e6f && step >= -1e6f && step <= 1e6f &&
		scale > 0.0f && scale <= PORT_EVEN_FAR && f >= -1e6f && f <= 1e6f;
}

/* Return 1 if the pass can use the dot products of stages 1 and 2
   as the two coordinates for a single-level read at stage 2.
   Stage 1 makes a product alone and stage 2 reads a flat texture at both. Each needs an earlier
   flat stage with the required channels already in its register. */
static int PORT_W(even_moved)(struct port_pixel_plan const *plan, struct port_pixel_state const *state)
{
	struct port_plan_texture const *t = &plan->textures[2];
	DWORD stage;
	if (state->texture_modes[1] != PORT_MODE_DOT || state->texture_modes[2] != PORT_MODE_DOT_FLAT ||
		state->texture_modes[3] > PORT_MODE_FLAT || !state->samplers[2].on || !t->flat || t->signs || !t->any_level || plan->points)
		return 0;
	for (stage = 1; stage <= 2; stage++)
	{
		DWORD from = state->input_textures[stage];
		struct port_plan_texture const *source = &plan->textures[from];
		if (from >= stage || state->texture_modes[from] != PORT_MODE_FLAT || (plan->alike & (1u << from)) ||
			!state->samplers[from].on || source->grey ||
			(source->alpha_one && port_dot_mapping_takes_alpha(state->dot_mappings[stage])))
			return 0;
	}
	return 1;
}

/* whether some stage steps other than a texel a pixel or starts off the grid */
static int PORT_W(even_scaled)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_even_triangle const *of)
{
	int scaled = 0, whole;
	float part;
	DWORD u;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u];
		float const *size = &plan->textures[stage].level[0].scale_and_wrap[0];
		if (!(plan->alike & (1u << stage)) && state->texture_modes[stage] == PORT_MODE_FLAT && plan->textures[stage].flat)
			scaled |= of->across[stage][0] * size[0] != 1.0f || of->down[stage][1] * size[1] != 1.0f ||
				!PORT_W(even_place)(of->corner[stage][0], size[0], of->fx, 0.0f, &whole, &part) ||
				!PORT_W(even_place)(of->corner[stage][1], size[1], of->fy, 0.0f, &whole, &part);
	}
	return scaled;
}

/* Return 1 if the pass can read STAGE, by shared texels or by cached rows.
   It must be a flat texture without signed channels. Its q must be 1 all
   over the triangle. Its u may change only across and its v only down.
   Every pixel must read level 0 under the magnifying filter, unless the
   texels are the same at any level (any_level). */
static int PORT_W(even_serves)(struct port_plan_texture const *t, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, struct port_even_triangle const *of, DWORD stage)
{
	float const *dx = of->across[stage], *dy = of->down[stage];
	if (state->texture_modes[stage] != PORT_MODE_FLAT || !state->samplers[stage].on || !t->flat || t->signs ||
		of->corner[stage][3] != 1.0f || dx[3] != 0.0f || dy[3] != 0.0f || dx[1] != 0.0f || dy[0] != 0.0f)
		return 0;
	return t->any_level || !((planes && (planes->stages & (1u << stage))) || !(state->lods[stage] <= 0.0f));
}

/* Prepare the next stage to cache rows of horizontally filtered texels.
   Save its column settings in GIVEN. Set its bit in WHICH if even_give
   must fill the columns from the rasterizer's coordinates.
   Return 0 if the coordinates are out of range or the texture is
   unavailable as rows of 32-bit texels. Return 1 on success. */
static int PORT_W(even_add_rows)(struct port_wide_even *e, struct port_pixel_plan const *plan,
	struct port_even_triangle const *of, DWORD stage, float half, struct port_even_across *given, unsigned *which)
{
	struct port_plan_texture const *t = &plan->textures[stage];
	struct port_plan_level const *l = &t->level[0];
	float const *c = of->corner[stage];
	struct port_even_across columns;
	struct port_even_down rows;
	memset(&columns, 0, sizeof(columns));
	memset(&rows, 0, sizeof(rows));
	columns.step = of->across[stage][0] * l->scale_and_wrap[0];
	rows.step = of->down[stage][1] * l->scale_and_wrap[1];
	if (!PORT_W(even_start)(c[0], l->scale_and_wrap[0], of->fx, columns.step, half, &columns.x) ||
		!PORT_W(even_start)(c[1], l->scale_and_wrap[1], of->fy, rows.step, half, &rows.y))
	{
		if (!PORT_W(even_in_range)(c[0], of->across[stage][0], l->scale_and_wrap[0], of->fx) ||
			!PORT_W(even_in_range)(c[1], of->down[stage][1], l->scale_and_wrap[1], of->fy))
			return 0;
		columns.given = rows.given = 1;
		columns.x = of->fx;
		columns.step = of->across[stage][0];
		columns.corner = c[0];
		columns.scale = l->scale_and_wrap[0];
		rows.y = of->fy;
		rows.step = of->down[stage][1];
		rows.corner = c[1];
		rows.scale = l->scale_and_wrap[1];
	}
	if (!port_even_words(t, &rows.bits, &rows.pitch))
		return 0;
	columns.from = of->left & ~7l;
	columns.to = of->right;
	columns.last = l->limits_and_wrap_w[0];
	columns.wrap = (int)l->wrap_u;
	columns.linear = half > 0.0f;
	rows.draw = plan->draws;
	rows.last = l->limits_and_wrap_w[1];
	rows.wrap = (int)l->wrap_v;
	rows.own = t->own;
	rows.dark = port_even_dark_bits(plan, stage);
	*which |= (unsigned)PORT_W(even_stage_of)(&e->rows->stage[e->stages], &columns, &rows) << e->stages;
	*given = columns;
	e->given |= rows.given;
	return 1;
}

/* Prepare the next stage for a step of one texel per pixel.
   Record its four indices in the pass's shared texel list and its
   filter weights. Narrow LEAST through MOST to the starting columns
   where all eight pixels read within the texture's width.
   Return 0 if an offset may round or the texture is unavailable
   as rows of 32-bit texels. Return 1 on success. */
static int PORT_W(even_add_texels)(struct port_wide_even *e, struct port_plan_texture const *t,
	struct port_even_triangle const *of, DWORD stage, float half, long *least, long *most)
{
	struct port_plan_level const *l = &t->level[0];
	BYTE const *bits;
	size_t pitch;
	float a, b;
	int x, y, k, last;
	if (!PORT_W(even_place)(of->corner[stage][0], l->scale_and_wrap[0], of->fx, half, &x, &a) ||
		!PORT_W(even_place)(of->corner[stage][1], l->scale_and_wrap[1], of->fy, half, &y, &b) || !port_even_words(t, &bits, &pitch))
		return 0;
	/* (the nearest texel weighs no other) */
	if (half == 0.0f)
		a = b = 0.0f;
	if (-x > *least)
		*least = -x;
	last = l->limits_and_wrap_w[0] - (PORT_WIDE_LANES - 1) - (a > 0.0f) - x;
	if (last < *most)
		*most = last;
	e->stage[e->stages].weighed = a > 0.0f || b > 0.0f;
	e->stage[e->stages].weight_x = a;
	e->stage[e->stages].weight_y = b;
	for (k = 0; k < 4; k++)
	{
		int const j = port_even_texel(e, t, bits, pitch, x + ((k & 1) && a > 0.0f), y + ((k & 2) && b > 0.0f));
		if (a > 0.0f || b > 0.0f)
			e->texel[j].parts |= (unsigned)t->own;
		e->stage[e->stages].from[k] = j;
	}
	return 1;
}

/* Prepare a triangle for even_shade. CORNER holds the texture coordinates
   at (FX, FY). ACROSS and DOWN give their changes per pixel. PLACES uses
   TRIANGLE_DATA to supply the rasterizer's inputs when rounding matters.
   The caller keeps TRIANGLE_DATA until the last even_shade of the triangle.
   LEAST and MOST bound the starting columns of groups of eight.
   Return 0 if the ordinary path is needed. Bit 0 marks success. Bits 2
   and 3 ask the rasterizer for the coordinates of stages 1 and 2. */
int PORT_W(even_begin)(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float const (*corner)[4], float const (*across)[4], float const (*down)[4],
	float fx, float fy, long left, long right, long *least, long *most, port_even_places places, void const *triangle_data)
{
	struct port_even_triangle const triangle = { corner, across, down, fx, fy, left, right };
	struct port_wide_even *e = &port_wide_evens[band];
	struct port_even_across given[PORT_TEXTURE_STAGES];
	unsigned which = 0;
	DWORD u;
	int k;
	if (!port_even_on() || !plan->wide || plan->kill)
		return 0;
	e->moved = plan->wide == PORT_WIDE_FED;
	if (e->moved && !PORT_W(even_moved)(plan, state))
		return 0;
	e->texels = e->stages = e->given = 0;
	e->places = places;
	e->triangle_data = triangle_data;
	e->row = -1;
	*least = 0;
	*most = 1l << 20;
	e->scaled = PORT_W(even_scaled)(plan, state, &triangle);
	if (e->scaled)
	{
		if (left < 0 || right - (left & ~7l) >= PORT_EVEN_COLUMNS || !(e->rows = port_even_rows_ready()))
			return 0;
		*least = left;
		*most = right - (PORT_WIDE_LANES - 1);
	}
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u];
		struct port_plan_texture const *t = &plan->textures[stage];
		float const half = state->samplers[stage].mag_filter == D3DTEXF_LINEAR ? 0.5f : 0.0f;
		if ((plan->alike & (1u << stage)) || (e->moved && (stage == 1 || stage == 2)))
			continue;
		if (!PORT_W(even_serves)(t, state, planes, &triangle, stage) ||
			!(e->scaled ? PORT_W(even_add_rows)(e, plan, &triangle, stage, half, &given[e->stages], &which) :
				PORT_W(even_add_texels)(e, t, &triangle, stage, half, least, most)))
			return 0;
		e->stage[e->stages].slot = PORT_REG_T0 + (int)stage;
		e->stage[e->stages].own = t->own;
		e->stage[e->stages].grey = t->grey;
		e->stage[e->stages].dark = port_even_dark_bits(plan, stage);
		e->stages++;
	}
	if (which && !PORT_W(even_give)(e, given, which))
		return 0;
	e->plain = 1;
	for (k = 0; k < e->stages; k++)
		e->plain &= e->stage[k].own == 15 && e->stage[k].grey <= 1;
	return *least > *most ? 0 : e->moved ? 1 | 1 << 2 | 1 << 3 : 1;
}

/* Sample stage 2 for eight pixels at the coordinates given by the two
   dot products of modes 17 and 9, as in PORT_W(dots). The earlier
   stages must have their vectors in their registers.
   Return 1 with the texels in stage 2's register. Return 0 without
   updating the counts if the flat reader cannot handle the coordinates. */
static inline __attribute__((always_inline)) int PORT_W(even_move)(struct port_pixel_state *state,
	unsigned band, wide_vec const *in, wide_vec (*s)[4])
{
	struct port_wide_read const *r = &port_wide_bands[band].reads[2];
	wide_vec vector[3], place[2];
	PORT_W(dot_vector)((wide_vec const *)s[PORT_REG_T0 + state->input_textures[1]], state->dot_mappings[1], 0, vector);
	place[0] = PORT_W(dot)(&in[8 + 4 * 1], vector);
	/* (most often the same vector) */
	if (state->input_textures[2] != state->input_textures[1] || state->dot_mappings[2] != state->dot_mappings[1])
		PORT_W(dot_vector)((wide_vec const *)s[PORT_REG_T0 + state->input_textures[2]], state->dot_mappings[2], 0, vector);
	place[1] = PORT_W(dot)(&in[8 + 4 * 2], vector);
	if (!PORT_W(flat)(r, r->texture->level, place[0], place[1], port_w_splat(0.0f), PORT_W_ALL,
			s[PORT_REG_T0 + 2]))
		return 0;
	state->counts->dot_lookups += PORT_WIDE_LANES;
	return 1;
}

/* Filter eight columns along the texture row in cache slot WHICH.
   UNIT selects the group of eight. Store the results in that slot.
   Mark the group PORT_EVEN_DARK if its texels leave the pixels as they
   are, else PORT_EVEN_LIT. The group's number in stage->how selects the
   loads: 0 takes all texels from one run of eight, 1 loads adjacent
   pairs and 2 loads each texel by itself. */
static __attribute__((noinline)) void PORT_W(even_fill)(struct port_even_stage *stage, int which, long unit)
{
	int const *words = (int const *)(void const *)(stage->down.bits + (size_t)stage->source_rows[which] * stage->down.pitch);
	int const *at = &stage->at[0][8 * unit], *beside = &stage->at[1][8 * unit];
	int part, own = stage->down.own;
	__m256i first, second, dark = PORT_M(set1_epi32)((int)stage->down.dark);
	wide_vec a = (wide_vec)PORT_M(load_ps)(&stage->weight_x[8 * unit]);
	if (stage->how[unit] == 0)
	{
		__m256i row = PORT_M(loadu_si256)((__m256i const *)(void const *)(words + at[0])), from = PORT_M(set1_epi32)(at[0]);
		first = PORT_M(permutevar8x32_epi32)(row, PORT_M(sub_epi32)(PORT_M(load_si256)((__m256i const *)(void const *)at), from));
		second = PORT_M(permutevar8x32_epi32)(row, PORT_M(sub_epi32)(PORT_M(load_si256)((__m256i const *)(void const *)beside), from));
	}
	else if (stage->how[unit] == 1)
	{
#define PORT_EVEN_TWO(k) _mm_loadh_pi(_mm_loadl_pi(_mm_setzero_ps(), (__m64 const *)(void const *)(words + at[k])), \
	(__m64 const *)(void const *)(words + at[k + 1]))
		__m256 p = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_EVEN_TWO(0)), PORT_EVEN_TWO(4), 1);
		__m256 q = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_EVEN_TWO(2)), PORT_EVEN_TWO(6), 1);
#undef PORT_EVEN_TWO
		first = PORT_M(castps_si256)(PORT_M(shuffle_ps)(p, q, 0x88));
		second = PORT_M(castps_si256)(PORT_M(shuffle_ps)(p, q, 0xdd));
	}
	else
	{
		first = PORT_M(setr_epi32)(words[at[0]], words[at[1]], words[at[2]], words[at[3]], words[at[4]], words[at[5]],
			words[at[6]], words[at[7]]);
		second = PORT_M(setr_epi32)(words[beside[0]], words[beside[1]], words[beside[2]], words[beside[3]], words[beside[4]],
			words[beside[5]], words[beside[6]], words[beside[7]]);
	}
	stage->have[which][unit] = stage->down.dark && PORT_M(testz_si256)(PORT_M(or_si256)(first, second), dark) ?
		PORT_EVEN_DARK : PORT_EVEN_LIT;
	for (part = 0; part < 4; part++)
		if ((own >> part) & 1)
		{
			wide_vec c0 = PORT_W(scaled_channel)(first, part), c1 = PORT_W(scaled_channel)(second, part);
			PORT_M(store_ps)(&stage->filtered[which][part][8 * unit], (__m256)(c0 + (c1 - c0) * a));
		}
}

/* Assign texture row AT to cache slot WHICH. Mark every group of
   columns in that slot as still needing filtering. */
static inline void PORT_W(even_row)(struct port_even_stage *stage, int which, long at)
{
	stage->source_rows[which] = at;
	memset(stage->have[which], 0, sizeof(stage->have[which]));
}

/* Select the cached texture rows for each stage at screen row ROW.
   Reuse matching rows and assign slots to any missing rows. Record
   the slots and the weight between them. A bottom slot of -1 means
   the top row alone supplies the result. */
static __attribute__((noinline)) void PORT_W(even_between)(struct port_wide_even *e, long row)
{
	int k, n;
	wide_vec in[25];
	if (e->given)
		e->places(e->triangle_data, e->rows->stage[0].across.from, row, in);
	for (k = 0; k < e->stages; k++)
	{
		struct port_even_stage *stage = &e->rows->stage[k];
		float b;
		long at[2], last = stage->down.last;
		int top, bottom = -1;
		if (stage->down.given)
		{
			wide_vec weight;
			/* (any column: these do not change across it) */
			at[0] = PORT_W(floor)(PORT_W(even_texels)(in[8 + 4 * (e->stage[k].slot - PORT_REG_T0) + 1], stage->down.scale,
				stage->across.linear), &weight)[0];
			b = stage->across.linear ? weight[0] : 0.0f;
		}
		else
		{
			float place = stage->down.y + stage->down.step * (float)row;
			at[0] = (long)place;
			at[0] -= (float)at[0] > place;
			b = stage->across.linear ? place - (float)at[0] : 0.0f;
		}
		at[1] = at[0] + 1;
		for (n = 0; n < 2; n++)
		{
			at[n] &= stage->down.wrap;
			at[n] = at[n] < 0 ? 0 : at[n] > last ? last : at[n];
		}
		top = stage->source_rows[1] == at[0];
		if (stage->source_rows[top] != at[0])
		{
			/* (not over the one the second row is in) */
			top = b > 0.0f && stage->source_rows[0] == at[1];
			PORT_W(even_row)(stage, top, at[0]);
		}
		if (b > 0.0f)
		{
			bottom = at[1] == at[0] ? top : !top;
			if (stage->source_rows[bottom] != at[1])
				PORT_W(even_row)(stage, bottom, at[1]);
		}
		e->between[k].top = top;
		e->between[k].bottom = bottom;
		e->between[k].weight_bottom = b;
	}
}

/* Select the texture rows and starting texels for a new screen row. */
static inline __attribute__((always_inline)) void PORT_W(even_prepare_row)(struct port_wide_even *e, long row)
{
	int k;
	if (e->scaled)
		PORT_W(even_between)(e, row);
	for (k = 0; k < e->texels; k++)
	{
		long y = row + e->texel[k].y, last = e->texel[k].last;
		y = !e->texel[k].hold ? y & last : y < 0 ? 0 : y > last ? last : y;
		e->texel[k].at = (uint32_t const *)(void const *)(e->texel[k].bits + (size_t)y * e->texel[k].pitch) + e->texel[k].x;
	}
	e->row = row;
}

/* Work out what the stage K lacks of its two rows for the eight pixels from COLUMN on, which can
   span two groups of cached columns. Return 1 if these texels leave the pixels as they are. */
static inline __attribute__((always_inline)) int PORT_W(even_rows_have)(struct port_wide_even const *e, int k, long column)
{
	struct port_even_stage *stage = &e->rows->stage[k];
	int top = e->between[k].top, bottom = e->between[k].bottom, dark = 1;
	long at = column - stage->across.from, unit;
	for (unit = at >> 3; unit <= (at + 7) >> 3; unit++)
	{
		if (!stage->have[top][unit])
			PORT_W(even_fill)(stage, top, unit);
		dark &= stage->have[top][unit] == PORT_EVEN_DARK;
		if (bottom < 0)
			continue;
		if (!stage->have[bottom][unit])
			PORT_W(even_fill)(stage, bottom, unit);
		dark &= stage->have[bottom][unit] == PORT_EVEN_DARK;
	}
	return dark;
}

/* Filter between the cached rows of each stage into its register in S. First fill any columns that the rows still lack.
   SMALL is 2^-24 in every lane and takes off the scale of the cached values.
   For grey textures the program reads the first channel. */
static inline __attribute__((always_inline)) void PORT_W(even_filter_rows)(struct port_wide_even const *e,
	long column, wide_vec (*s)[4], __m256 small)
{
	int k, part;
	for (k = 0; k < e->stages; k++)
	{
		struct port_even_stage *stage = &e->rows->stage[k];
		wide_vec *out = s[e->stage[k].slot], b = port_w_splat(e->between[k].weight_bottom);
		int own = e->stage[k].own, top = e->between[k].top, bottom = e->between[k].bottom;
		long at = column - stage->across.from;
		(void)PORT_W(even_rows_have)(e, k, column);
		for (part = 0; part < 4; part++)
			if ((own >> part) & 1)
			{
				wide_vec along = (wide_vec)PORT_M(loadu_ps)(&stage->filtered[top][part][at]);
				if (bottom >= 0)
					along = along + ((wide_vec)PORT_M(loadu_ps)(&stage->filtered[bottom][part][at]) - along) * b;
				out[part] = along * (wide_vec)small;
			}
	}
}

/* Filter one channel and undo the scale used by scaled_channel. */
PORT_W_INLINE wide_vec PORT_W(even_channel)(wide_vec c0, wide_vec c1, wide_vec c2, wide_vec c3, wide_vec a, wide_vec b)
{
	return PORT_W(filter_channel)(c0, c1, c2, c3, a, b) * port_w_splat(PORT_WIDE_SMALL);
}

/* Read all four channels together when every stage needs them, saving a test per channel. */
static inline __attribute__((always_inline)) void PORT_W(even_read_rgba)(struct port_wide_even const *e,
	long column, wide_vec (*s)[4], __m256 small)
{
	wide_vec c[PORT_EVEN_TEXELS][4];
	int k, part;
	for (k = 0; k < e->texels; k++)
		if (e->texel[k].parts)
		{
			__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[k].at + column));
			c[k][0] = PORT_W(scaled_channel)(words, 0);
			c[k][1] = PORT_W(scaled_channel)(words, 1);
			c[k][2] = PORT_W(scaled_channel)(words, 2);
			c[k][3] = PORT_W(scaled_channel)(words, 3);
		}
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot];
		if (!e->stage[k].weighed)
		{
			__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[e->stage[k].from[0]].at + column));
			out[0] = PORT_W(scaled_channel)(words, 0) * (wide_vec)small;
			out[1] = PORT_W(scaled_channel)(words, 1) * (wide_vec)small;
			out[2] = PORT_W(scaled_channel)(words, 2) * (wide_vec)small;
			out[3] = PORT_W(scaled_channel)(words, 3) * (wide_vec)small;
		}
		else
		{
			wide_vec const *c0 = c[e->stage[k].from[0]], *c1 = c[e->stage[k].from[1]], *c2 = c[e->stage[k].from[2]],
				*c3 = c[e->stage[k].from[3]];
			wide_vec a = port_w_splat(e->stage[k].weight_x), b = port_w_splat(e->stage[k].weight_y);
#pragma clang loop unroll(full)
			for (part = 0; part < 4; part++)
				out[part] = PORT_W(even_channel)(c0[part], c1[part], c2[part], c3[part], a, b);
		}
	}
}

/* Read only the channels each stage needs and copy grey values to the other colour channels. */
static inline __attribute__((always_inline)) void PORT_W(even_read_channels)(struct port_wide_even const *e,
	long column, wide_vec (*s)[4], __m256 small)
{
	wide_vec c[PORT_EVEN_TEXELS][4];
	int k, part;
	for (k = 0; k < e->texels; k++)
	{
		__m256i words;
		if (!e->texel[k].parts)
			continue;
		words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[k].at + column));
		for (part = 0; part < 4; part++)
			if ((e->texel[k].parts >> part) & 1)
				c[k][part] = PORT_W(scaled_channel)(words, part);
	}
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot], a = port_w_splat(e->stage[k].weight_x), b = port_w_splat(e->stage[k].weight_y);
		wide_vec const *c0 = c[e->stage[k].from[0]], *c1 = c[e->stage[k].from[1]], *c2 = c[e->stage[k].from[2]],
			*c3 = c[e->stage[k].from[3]];
		if (!e->stage[k].weighed)
		{
			/* (one texel a pixel: straight to the register) */
			__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[e->stage[k].from[0]].at + column));
			for (part = 0; part < 4; part++)
				if ((e->stage[k].own >> part) & 1)
					out[part] = PORT_W(scaled_channel)(words, part) * (wide_vec)small;
		}
		else
			for (part = 0; part < 4; part++)
				if ((e->stage[k].own >> part) & 1)
					out[part] = PORT_W(even_channel)(c0[part], c1[part], c2[part], c3[part], a, b);
		for (part = 1; part < e->stage[k].grey; part++)
			out[part] = out[0];
	}
}

/* Fill the four-pixel combiners' registers with the channels the eight-pixel
   program supplies itself. */
static inline __attribute__((always_inline)) void PORT_W(even_complete_registers)(struct port_wide_even const *e,
	struct port_pixel_plan const *plan, wide_vec (*s)[4])
{
	int k, part;
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot];
		for (part = 1; part < e->stage[k].grey; part++)
			out[part] = out[0];
		if (plan->textures[e->stage[k].slot - PORT_REG_T0].alpha_one)
			out[3] = port_w_splat(1.0f);
	}
}

/* Return 1 if the texels of one stage leave all eight pixels from COLUMN on as they are
   (port_pixel_plan_dark). */
static inline __attribute__((always_inline)) int PORT_W(even_texels_dark)(struct port_wide_even const *e, long column)
{
	int k, n, dark = 0;
	for (k = 0; k < e->stages && !dark; k++)
	{
		int const *from = e->stage[k].from;
		__m256i words;
		if (!e->stage[k].dark)
			continue;
		if (e->scaled)
		{
			dark = PORT_W(even_rows_have)(e, k, column);
			continue;
		}
		words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[from[0]].at + column));
		for (n = 1; n < 4 && e->stage[k].weighed; n++)
			words = PORT_M(or_si256)(words, PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[from[n]].at + column)));
		dark = PORT_M(testz_si256)(words, PORT_M(set1_epi32)((int)e->stage[k].dark));
	}
	return dark;
}

/* Return the number of consecutive groups of eight pixels whose texels
   alone prove that the pixels stay unchanged. Start at COLUMN on ROW.
   Stop at the first group that fails this test or after COUNT groups.
   The row cache tests whole groups of columns, so a texel outside the
   requested eight pixels can stop the count. The colors and fog must
   be finite throughout the requested groups. */
unsigned PORT_W(even_unchanged)(unsigned band, long column, long row, unsigned count)
{
	struct port_wide_even *e = &port_wide_evens[band];
	unsigned unchanged = 0;
	if (row != e->row)
		PORT_W(even_prepare_row)(e, row);
	while (unchanged < count && PORT_W(even_texels_dark)(e, column + 8l * unchanged))
		unchanged++;
	return unchanged;
}

/* Shade eight pixels starting at COLUMN on ROW. INPUTS uses PORT_W(span)'s
   layout for the colours, fog and any coordinates requested by even_begin.
   TEXELS_TELL allows the texels to say that the group stays as it is, for a
   draw that writes nothing but color. The result is in COLOURS if the pass
   shades the group. If it refuses, the whole group takes the ordinary path. */
enum port_even_end PORT_W(even_shade)(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state,
	long column, long row, int texels_tell, void const *inputs, void *colours)
{
	struct port_wide_even *e = &port_wide_evens[band];
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_wide_registers[band].s;
	wide_vec const *in = (wide_vec const *)inputs;
	__m256 const small = PORT_M(set1_ps)(PORT_WIDE_SMALL);

	if (row != e->row)
		PORT_W(even_prepare_row)(e, row);
	if (texels_tell && PORT_W(even_texels_dark)(e, column))
		return PORT_EVEN_UNCHANGED;
	PORT_W(load_inputs)(plan, in, s);
	if (e->scaled)
		PORT_W(even_filter_rows)(e, column, s, small);
	else if (e->plain)
		PORT_W(even_read_rgba)(e, column, s, small);
	else
		PORT_W(even_read_channels)(e, column, s, small);
	if (e->moved && !PORT_W(even_move)(state, band, in, s))
		return PORT_EVEN_REFUSED;

	state->counts->shaded += PORT_WIDE_LANES;
	if (PORT_W(has_program)(plan))
	{
		PORT_W(program)(plan, s, colours);
		return PORT_EVEN_SHADED;
	}
	PORT_W(even_complete_registers)(e, plan, s);
	PORT_W(combine)(plan, band, s, (wide_vec *)colours);
	return PORT_EVEN_SHADED;
}
#endif
