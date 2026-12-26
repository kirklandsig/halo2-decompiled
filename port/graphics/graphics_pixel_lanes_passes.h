/* port/graphics/graphics_pixel_lanes_passes.h: the stages of a pass over the screen
   as one step. A part of graphics_pixel_lanes.h, which includes it once a form.

   A pass over the screen (the menus' four blurs, a picture, the text's
   panels) reads each texture a whole texel further a pixel: across, a
   coordinate in texels is the column and a number K that is the same for
   the whole triangle, down the row and another. The coordinates are then
   not weighed at the pixels: K's whole part says which texel, its fraction
   is every pixel's weight, and eight pixels' texels are one load from the
   texture's row. The four stages of a blur read one texture a texel or two
   apart: a texel that two stages weigh is loaded and turned to numbers
   once.

   It must give each pixel the bits the longer way gives. That holds where
   every step of the longer way is exact: the step across is 1 and down 0
   (or the other way round) times a power of two, the corner's coordinate
   and place are multiples of 1/256 and at most PORT_EVEN_FAR, so every
   product, sum and difference on the way to the texel's number is a
   multiple of 1/256 below 2^15, which a float holds; q is 1. The weighing
   is PORT_W(weigh_large)'s. Stages of one colour are numbers in the
   program's code by now. The groups at a row's ends whose texels are
   held at the texture's edge, or come round, go the longer way.
   HALO2_PORT_PIXEL_EVEN=0: every group does

   A pass that makes a picture larger or smaller (the glow over the scene
   is a picture of 160 by 120 laid over 640 by 480, and is made by passes
   that step four texels a pixel) steps another power of two, from an
   eighth to eight. The sums are as exact, on a finer grid. Its pixels'
   weights along the row are not one number, but they are the same on every
   row, and so are the texels' columns: both are worked out once a draw. A
   row of the texture, weighed along itself for the pass's columns, eight at
   a time as they are asked for, is kept while the rows that weigh it are
   drawn: a picture made four times as high reads each of its rows four
   times and more, and only the weighing between two rows is left to a
   pixel. Each drawing thread has such rows of its own, two a stage, right
   for one draw. The steps are the longer way's in its order: along the row
   first, then between the rows.

   A place off that grid, or a step that is no power of two (half of the
   passes of a level's blur, the loading picture's), rounds at some pixels
   and not at others, so K and its like do not give it. But a coordinate
   that does not change down the screen is the same on every row as the
   longer way works it out, rounding and all, and one that does not change
   across it is the same in every column. So such a stage goes by rows too,
   with its places from the raster stage's own steps (PLACES, the function
   the longer way's coordinates come from): once a draw for the columns,
   once a row for the row.

   A pass may also move a picture's place by what it reads from another (the
   menus' background, the haze over a scene): stage 1 (mode 17) and stage 2
   (mode 9) each multiply the vector a texel of an earlier stage makes with
   their own coordinates, and stage 2 reads at the two products. Its other
   stages go by rows as above; the two products and the read are the longer
   way's own (port_wideN_dots), and need those two stages' coordinates
   weighed at the pixels. A group with a place the read does not take (a
   number that is none) goes the longer way from its start */

#if PORT_WIDE_LANES == 8
/* K, a coordinate's number of texels past the pixel's own place: from the
   first corner's coordinate C, SCALE texels a unit, and the corner's place
   F; its whole part and its fraction; 0 where a step may round */
static inline int PORT_W(even_place)(float c, float scale, float f, float half, int *whole, float *part)
{
	uint32_t bits;
	float place = c * scale, k;
	memcpy(&bits, &scale, sizeof(bits));
	if ((bits & 0x7fffff) || !(scale >= 1.0f && scale <= PORT_EVEN_FAR) || !(place >= -PORT_EVEN_FAR && place <= PORT_EVEN_FAR) ||
		!(f >= -PORT_EVEN_FAR && f <= PORT_EVEN_FAR) || place * 256.0f != (float)(int)(place * 256.0f) ||
		f * 256.0f != (float)(int)(f * 256.0f))
		return 0;
	k = place - f - half;
	*whole = (int)k;
	if ((float)*whole > k)
		--*whole;
	*part = k - (float)*whole;
	return 1;
}

/* the same for a step of STEP texels a pixel, a power of two from an eighth
   to eight: column 0's place; 0 where a step may round */
static inline int PORT_W(even_start)(float c, float scale, float f, float step, float half, float *start)
{
	uint32_t bits;
	float place = c * scale;
	memcpy(&bits, &scale, sizeof(bits));
	if ((bits & 0x7fffff) || !(scale >= 1.0f && scale <= PORT_EVEN_FAR) || !(place >= -PORT_EVEN_FAR && place <= PORT_EVEN_FAR) ||
		!(f >= -PORT_EVEN_FAR && f <= PORT_EVEN_FAR) || place * 256.0f != (float)(int)(place * 256.0f) ||
		f * 256.0f != (float)(int)(f * 256.0f))
		return 0;
	memcpy(&bits, &step, sizeof(bits));
	if ((bits & 0x7fffff) || !(step >= 0.125f && step <= 8.0f))
		return 0;
	*start = place - step * f - half;
	return 1;
}

/* eight columns of a stage (the UNITth) at PLACE, in texels: which texels
   each reads, and the weight between them */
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
	PORT_M(store_ps)(&stage->a[8 * unit], (__m256)a);
	/* the texels all in eight beside each other; or each column's two
	   beside each other; or neither */
	stage->how[unit] = x0[0] <= across->last - 7 && !port_w_bits(((x0 - x0[0]) | (x1 - x0[0])) > 7) &&
		!port_w_bits(((x0 - x0[0]) | (x1 - x0[0])) < 0) ? 0 : port_w_bits(x1 == x0 + 1) == PORT_W_ALL ? 1 : 2;
}

/* a stage of such a pass: its columns' texels and weights, unless the
   thread's last such stage had the same, and its rows' source. 1: its
   columns are still to be given (PORT_W(even_give)) */
static __attribute__((noinline)) int PORT_W(even_stage_of)(struct port_even_stage *stage, struct port_even_across const *across,
	struct port_even_down const *down)
{
	long unit, units = (across->to - across->from) / 8 + 1;
	wide_vec const eight = (wide_vec){ 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f };
	int same = memcmp(&stage->across, across, sizeof(*across)) == 0;
	if (same && memcmp(&stage->down, down, sizeof(*down)) == 0)
		return 0;
	stage->down = *down;
	stage->of[0] = stage->of[1] = -1;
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

/* a coordinate's place in texels, with PORT_W(flat_level)'s steps */
static inline __attribute__((always_inline)) wide_vec PORT_W(even_texels)(wide_vec coordinate, float scale, int linear)
{
	coordinate *= port_w_splat(scale);
	if (linear)
		coordinate -= port_w_splat(0.5f);
	return coordinate;
}

/* the columns of the stages of WHICH, a bit each, from the raster stage's
   own coordinates; 0: one of them is no number */
static __attribute__((noinline)) int PORT_W(even_give)(struct port_wide_even *e, struct port_even_across const *columns, unsigned which)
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
		e->places(e->of, columns[0].from + 8 * unit, 0, in);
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

/* whether a coordinate from corner C, STEP a pixel, SCALE texels a unit, of a
   triangle whose corner lies at F may be given: every place on the way is a number */
static inline int PORT_W(even_may)(float c, float step, float scale, float f)
{
	return c >= -1e6f && c <= 1e6f && step >= -1e6f && step <= 1e6f && scale > 0.0f && scale <= PORT_EVEN_FAR && f >= -1e6f && f <= 1e6f;
}

/* whether the draw is a pass with a moved read, as the part above has it:
   stage 1 of mode 17 and stage 2 of mode 9, each on the texel of an earlier
   stage of mode 1 all of whose parts are in its register, and a read of one
   level */
static int PORT_W(even_moved)(struct port_pixel_plan const *plan, struct port_pixel_state const *state)
{
	struct port_plan_texture const *t = &plan->textures[2];
	DWORD stage;
	if (state->texture_modes[1] != 17 || state->texture_modes[2] != 9 || state->texture_modes[3] > 1 || !state->samplers[2].on ||
		!t->flat || !t->any_level || plan->points)
		return 0;
	for (stage = 1; stage <= 2; stage++)
	{
		DWORD from = state->input_textures[stage];
		struct port_plan_texture const *source = &plan->textures[from];
		if (from >= stage || state->texture_modes[from] != 1 || (plan->alike & (1u << from)) || !state->samplers[from].on ||
			source->grey || (source->alpha_one && state->dot_mappings[stage] >= 4))
			return 0;
	}
	return 1;
}

/* whether some stage steps other than a texel a pixel from a place on the grid */
static int PORT_W(even_scaled)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_even_triangle const *of)
{
	int scaled = 0, whole;
	float part;
	DWORD u;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u];
		float const *size = &plan->textures[stage].level[0].wide_a[0];
		if (!(plan->alike & (1u << stage)) && state->texture_modes[stage] == 1 && plan->textures[stage].flat)
			scaled |= of->across[stage][0] * size[0] != 1.0f || of->down[stage][1] * size[1] != 1.0f ||
				!PORT_W(even_place)(of->corner[stage][0], size[0], of->fx, 0.0f, &whole, &part) ||
				!PORT_W(even_place)(of->corner[stage][1], size[1], of->fy, 0.0f, &whole, &part);
	}
	return scaled;
}

/* whether STAGE may go by rows: a flat texture, its coordinates changing along one
   side each, read at level 0 under the magnifying filter at every pixel */
static int PORT_W(even_serves)(struct port_plan_texture const *t, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, struct port_even_triangle const *of, DWORD stage)
{
	float const *dx = of->across[stage], *dy = of->down[stage];
	if (state->texture_modes[stage] != 1 || !state->samplers[stage].on || !t->flat || of->corner[stage][3] != 1.0f ||
		dx[3] != 0.0f || dy[3] != 0.0f || dx[1] != 0.0f || dy[0] != 0.0f)
		return 0;
	return t->any_level || !((planes && (planes->stages & (1u << stage))) || !(state->lods[stage] <= 0.0f));
}

/* the pass's next stage as one whose rows are weighed along themselves; its bit in
   WHICH when its columns (GIVEN) are to be worked out. 0 when it cannot go so */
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
	columns.step = of->across[stage][0] * l->wide_a[0];
	rows.step = of->down[stage][1] * l->wide_a[1];
	if (!PORT_W(even_start)(c[0], l->wide_a[0], of->fx, columns.step, half, &columns.x) ||
		!PORT_W(even_start)(c[1], l->wide_a[1], of->fy, rows.step, half, &rows.y))
	{
		if (!PORT_W(even_may)(c[0], of->across[stage][0], l->wide_a[0], of->fx) ||
			!PORT_W(even_may)(c[1], of->down[stage][1], l->wide_a[1], of->fy))
			return 0;
		columns.given = rows.given = 1;
		columns.x = of->fx;
		columns.step = of->across[stage][0];
		columns.corner = c[0];
		columns.scale = l->wide_a[0];
		rows.y = of->fy;
		rows.step = of->down[stage][1];
		rows.corner = c[1];
		rows.scale = l->wide_a[1];
	}
	if (!port_even_words(t, &rows.bits, &rows.pitch))
		return 0;
	columns.from = of->left & ~7l;
	columns.to = of->right;
	columns.last = l->wide_b[0];
	columns.wrap = (int)l->wrap_u;
	columns.linear = half > 0.0f;
	rows.draw = plan->draws;
	rows.last = l->wide_b[1];
	rows.wrap = (int)l->wrap_v;
	rows.own = t->own;
	*which |= (unsigned)PORT_W(even_stage_of)(&e->rows->stage[e->stages], &columns, &rows) << e->stages;
	*given = columns;
	e->given |= rows.given;
	return 1;
}

/* the pass's next stage as one that steps a texel a pixel: its four texels among the
   pass's, their weights, and the columns LEAST to MOST where they are all inside the
   texture. 0 when it cannot go so */
static int PORT_W(even_add_texels)(struct port_wide_even *e, struct port_plan_texture const *t,
	struct port_even_triangle const *of, DWORD stage, float half, long *least, long *most)
{
	struct port_plan_level const *l = &t->level[0];
	BYTE const *bits;
	size_t pitch;
	float a, b;
	int x, y, k, last;
	if (!PORT_W(even_place)(of->corner[stage][0], l->wide_a[0], of->fx, half, &x, &a) ||
		!PORT_W(even_place)(of->corner[stage][1], l->wide_a[1], of->fy, half, &y, &b) || !port_even_words(t, &bits, &pitch))
		return 0;
	/* (the nearest texel weighs no other) */
	if (half == 0.0f)
		a = b = 0.0f;
	if (-x > *least)
		*least = -x;
	last = l->wide_b[0] - (PORT_WIDE_LANES - 1) - (a > 0.0f) - x;
	if (last < *most)
		*most = last;
	e->stage[e->stages].weighed = a > 0.0f || b > 0.0f;
	e->stage[e->stages].a = a;
	e->stage[e->stages].b = b;
	for (k = 0; k < 4; k++)
	{
		int const j = port_even_texel(e, t, bits, pitch, x + ((k & 1) && a > 0.0f), y + ((k & 2) && b > 0.0f));
		if (a > 0.0f || b > 0.0f)
			e->texel[j].parts |= (unsigned)t->own;
		e->stage[e->stages].from[k] = j;
	}
	return 1;
}

/* whether every stage of the triangle's pixels goes this way: its first
   corner's four stages' coordinates, their planes, and that corner's place
   (FX, FY); its columns, from LEFT to RIGHT. LEAST and MOST: the first and
   the last column a group of eight may start at. PLACES, asked with OF: the
   pixels' inputs, for a stage whose places are off the grid. The answer's
   bits 2 and 3: the stages (1 and 2) whose coordinates the pixels need */
int PORT_W(even_begin)(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float const (*corner)[4], float const (*across)[4], float const (*down)[4],
	float fx, float fy, long left, long right, long *least, long *most, port_even_places places, void const *of)
{
	struct port_even_triangle const triangle = { corner, across, down, fx, fy, left, right };
	struct port_wide_even *e = &port_wide_evens[band];
	struct port_even_across given[PORT_TEXTURE_STAGES];
	unsigned which = 0;
	DWORD u;
	int k;
	if (!port_even_on() || !(plan->wide == 1 || plan->wide == 3) || plan->kill)
		return 0;
	e->moved = plan->wide == 3;
	if (e->moved && !PORT_W(even_moved)(plan, state))
		return 0;
	e->texels = e->stages = e->given = 0;
	e->places = places;
	e->of = of;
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
		e->stages++;
	}
	if (which && !PORT_W(even_give)(e, given, which))
		return 0;
	e->plain = 1;
	for (k = 0; k < e->stages; k++)
		e->plain &= e->stage[k].own == 15 && e->stage[k].grey <= 1;
	return *least > *most ? 0 : e->moved ? 1 | 1 << 2 | 1 << 3 : 1;
}

/* the moved read of eight pixels (port_wideN_dots' steps for modes 17 and
   9), the stages it takes its vectors from in their registers; 0, with
   nothing counted: the read does not take these places */
static inline __attribute__((always_inline)) int PORT_W(even_move)(struct port_pixel_plan const *plan, struct port_pixel_state *state,
	unsigned band, wide_vec const *in, wide_vec (*s)[4])
{
	struct port_plan_texture const *t = &plan->textures[2];
	wide_vec vector[3], place[2], lod = port_w_splat(0.0f);
	PORT_W(dot_vector)((wide_vec const *)s[PORT_REG_T0 + state->input_textures[1]], state->dot_mappings[1], 0, vector);
	place[0] = PORT_W(dot)(&in[8 + 4 * 1], vector);
	/* (most often the same vector) */
	if (state->input_textures[2] != state->input_textures[1] || state->dot_mappings[2] != state->dot_mappings[1])
		PORT_W(dot_vector)((wide_vec const *)s[PORT_REG_T0 + state->input_textures[2]], state->dot_mappings[2], 0, vector);
	place[1] = PORT_W(dot)(&in[8 + 4 * 2], vector);
	if (!PORT_W(flat)(state, t, &state->samplers[2], t->level, place[0], place[1], &lod, (1 << PORT_WIDE_LANES) - 1, band, 2,
			s[PORT_REG_T0 + 2]))
		return 0;
	state->counts->dot_lookups += PORT_WIDE_LANES;
	return 1;
}

/* a part of eight texels, 2^24 times as large (PORT_W(weigh_large)) */
#define PORT_EVEN_NUMBER(words, part) ((wide_vec)PORT_W(even_number)(PORT_M(shuffle_epi8)((words), PORT_M(broadcastsi128_si256)( \
	_mm_load_si128(&port_wide_thrice[part])))))
static inline __attribute__((always_inline)) __m256 PORT_W(even_number)(__m256i thrice)
{
	__m256 n = PORT_M(cvtepi32_ps)(thrice);
	return PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
}

/* eight columns (the UNITth) of one of a stage's rows, weighed along the row */
static __attribute__((noinline)) void PORT_W(even_fill)(struct port_even_stage *stage, int which, long unit)
{
	int const *words = (int const *)(void const *)(stage->down.bits + (size_t)stage->of[which] * stage->down.pitch);
	int const *at = &stage->at[0][8 * unit], *beside = &stage->at[1][8 * unit];
	int part, own = stage->down.own;
	__m256i first, second;
	wide_vec a = (wide_vec)PORT_M(load_ps)(&stage->a[8 * unit]);
	stage->have[which][unit] = 1;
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
	for (part = 0; part < 4; part++)
		if ((own >> part) & 1)
		{
			wide_vec c0 = PORT_EVEN_NUMBER(first, part), c1 = PORT_EVEN_NUMBER(second, part);
			PORT_M(store_ps)(&stage->number[which][part][8 * unit], (__m256)(c0 + (c1 - c0) * a));
		}
}

/* row AT of a stage's texture into one of its two, nothing of it worked out yet */
static inline void PORT_W(even_row)(struct port_even_stage *stage, int which, long at)
{
	stage->of[which] = at;
	memset(stage->have[which], 0, sizeof(stage->have[which]));
}

/* a row of the pass: each stage's two rows of its texture, and the weight
   between them */
static __attribute__((noinline)) void PORT_W(even_between)(struct port_wide_even *e, long row)
{
	int k, n;
	wide_vec in[25];
	if (e->given)
		e->places(e->of, e->rows->stage[0].across.from, row, in);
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
		top = stage->of[1] == at[0];
		if (stage->of[top] != at[0])
		{
			/* (not over the one the second row is in) */
			top = b > 0.0f && stage->of[0] == at[1];
			PORT_W(even_row)(stage, top, at[0]);
		}
		if (b > 0.0f)
		{
			bottom = at[1] == at[0] ? top : !top;
			if (stage->of[bottom] != at[1])
				PORT_W(even_row)(stage, bottom, at[1]);
		}
		e->between[k].top = top;
		e->between[k].bottom = bottom;
		e->between[k].b = b;
	}
}

/* eight pixels' colours, from COLUMN of ROW on; IN: the two colours, the
   fog and the coordinates of a moved read's stages as PORT_W(span)'s, where
   the draw reads them. 0: the longer way has to give them */
int PORT_W(even_shade)(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state, long column, long row,
	void const *inputs, void *colours)
{
	struct port_wide_even *e = &port_wide_evens[band];
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_wide_registers[band].s, c[PORT_EVEN_TEXELS][4];
	wide_vec const *in = (wide_vec const *)inputs;
	__m256 const small = PORT_M(set1_ps)(PORT_WIDE_SMALL);
	int k, part;
	if (row != e->row)
	{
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
	if (plan->wide_reads & PORT_WIDE_READS_V0)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V0][part] = PORT_W(clamp)(in[part]);
	if (plan->wide_reads & PORT_WIDE_READS_V1)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V1][part] = PORT_W(clamp)(in[4 + part]);
	if (plan->fog)
		s[PORT_REG_FOG][3] = PORT_W(clamp)(in[24]);
	if (e->scaled)
	{
		for (k = 0; k < e->stages; k++)
		{
			struct port_even_stage *stage = &e->rows->stage[k];
			wide_vec *out = s[e->stage[k].slot], b = port_w_splat(e->between[k].b);
			int own = e->stage[k].own, top = e->between[k].top, bottom = e->between[k].bottom;
			long at = column - stage->across.from, unit;
			/* (a group may lie over two eights) */
			for (unit = at >> 3; unit <= (at + 7) >> 3; unit++)
			{
				if (!stage->have[top][unit])
					PORT_W(even_fill)(stage, top, unit);
				if (bottom >= 0 && !stage->have[bottom][unit])
					PORT_W(even_fill)(stage, bottom, unit);
			}
			for (part = 0; part < 4; part++)
				if ((own >> part) & 1)
				{
					wide_vec along = (wide_vec)PORT_M(loadu_ps)(&stage->number[top][part][at]);
					if (bottom >= 0)
						along = along + ((wide_vec)PORT_M(loadu_ps)(&stage->number[bottom][part][at]) - along) * b;
					out[part] = along * (wide_vec)small;
				}
			/* (a grey's other parts: the program reads the first) */
		}
		goto made;
	}
	if (e->plain)
	{
		/* every stage's four parts, as most passes read them: the same sums
		   with nothing asked at each part */
		for (k = 0; k < e->texels; k++)
			if (e->texel[k].parts)
			{
				__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[k].at + column));
				c[k][0] = PORT_EVEN_NUMBER(words, 0);
				c[k][1] = PORT_EVEN_NUMBER(words, 1);
				c[k][2] = PORT_EVEN_NUMBER(words, 2);
				c[k][3] = PORT_EVEN_NUMBER(words, 3);
			}
		for (k = 0; k < e->stages; k++)
		{
			wide_vec *out = s[e->stage[k].slot];
			if (!e->stage[k].weighed)
			{
				__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[e->stage[k].from[0]].at + column));
				out[0] = PORT_EVEN_NUMBER(words, 0) * (wide_vec)small;
				out[1] = PORT_EVEN_NUMBER(words, 1) * (wide_vec)small;
				out[2] = PORT_EVEN_NUMBER(words, 2) * (wide_vec)small;
				out[3] = PORT_EVEN_NUMBER(words, 3) * (wide_vec)small;
			}
			else
			{
				wide_vec const *c0 = c[e->stage[k].from[0]], *c1 = c[e->stage[k].from[1]], *c2 = c[e->stage[k].from[2]],
					*c3 = c[e->stage[k].from[3]];
				wide_vec a = port_w_splat(e->stage[k].a), b = port_w_splat(e->stage[k].b);
#pragma clang loop unroll(full)
				for (part = 0; part < 4; part++)
				{
					wide_vec top = c0[part] + (c1[part] - c0[part]) * a;
					wide_vec bottom = c2[part] + (c3[part] - c2[part]) * a;
					out[part] = (top + (bottom - top) * b) * (wide_vec)small;
				}
			}
		}
		goto made;
	}
	for (k = 0; k < e->texels; k++)
	{
		__m256i words;
		if (!e->texel[k].parts)
			continue;
		words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[k].at + column));
		for (part = 0; part < 4; part++)
			if ((e->texel[k].parts >> part) & 1)
				c[k][part] = PORT_EVEN_NUMBER(words, part);
	}
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot], a = port_w_splat(e->stage[k].a), b = port_w_splat(e->stage[k].b);
		wide_vec const *c0 = c[e->stage[k].from[0]], *c1 = c[e->stage[k].from[1]], *c2 = c[e->stage[k].from[2]],
			*c3 = c[e->stage[k].from[3]];
		if (!e->stage[k].weighed)
		{
			/* (one texel a pixel: straight to the register) */
			__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[e->stage[k].from[0]].at + column));
			for (part = 0; part < 4; part++)
				if ((e->stage[k].own >> part) & 1)
					out[part] = PORT_EVEN_NUMBER(words, part) * (wide_vec)small;
		}
		else
			for (part = 0; part < 4; part++)
				if ((e->stage[k].own >> part) & 1)
				{
					wide_vec top = c0[part] + (c1[part] - c0[part]) * a;
					wide_vec bottom = c2[part] + (c3[part] - c2[part]) * a;
					out[part] = (top + (bottom - top) * b) * (wide_vec)small;
				}
		for (part = 1; part < e->stage[k].grey; part++)
			out[part] = out[0];
	}
made:
	if (e->moved && !PORT_W(even_move)(plan, state, band, in, s))
		return 0;
	state->counts->shaded += PORT_WIDE_LANES;
	if (PORT_W(has_program)(plan))
	{
		PORT_W(program)(plan, s, colours);
		return 1;
	}
	/* (what the wide code knows by itself, the combiners for four read: a
	   grey's other parts, an alpha of 1, a texture of one colour) */
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot];
		for (part = 1; part < e->stage[k].grey; part++)
			out[part] = out[0];
		if (plan->textures[e->stage[k].slot - PORT_REG_T0].alpha_one)
			out[3] = port_w_splat(1.0f);
	}
	for (k = 0; plan->alike >> k; k++)
		if (plan->alike >> k & 1)
			for (part = 0; part < 4; part++)
				s[PORT_REG_T0 + k][part] = port_w_splat(plan->alike_value[k][part]);
	PORT_W(combine)(plan, band, s, (wide_vec *)colours);
	return 1;
}
#undef PORT_EVEN_NUMBER
#endif
