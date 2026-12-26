/* port/graphics/graphics_plan.c: what a draw's state asks of each of its pixels,
   worked out once a draw: its *plan*. Here a plan is made, begun by a band and
   ended, one pixel goes through it, and its check counts and reports. The steps
   a plan's pixels take are in files of their own:

     graphics_plan_reads.c      a pixel's texture reads
     graphics_plan_colour.c     the draw's colour program, for one pixel and
                                for a span of four
     graphics_plan_levels.c     the levels of detail
     graphics_plan_unchanged.c  the pixels a draw leaves as they were
     graphics_wide.c            four or eight pixels side by side from end to
                                end, the way nearly every draw goes

   Every step takes the same numbers in the same order as the plain way does
   (graphics_pixel.c), so each pixel has the same bytes, whatever the form. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"

/* ---- a draw's plan ----

   The plain way decodes each combiner stage's words, converts the constants
   from theirs, works out the stages' level-of-detail numbers and copies a sampler
   for levels that need one, pixel after pixel. A plan does that work once
   a draw (port_pixel_plan_begin):

   - the colour program decoded, its constants as floats (graphics_plan_colour.c);
   - each stage's level-of-detail numbers (port_stage_lod_numbers');
   - each level of a flat texture or of a cube map's face as a sampler of its own,
     with its swizzle's masks and how its texels are read;
   - whether the draw's spans may go side by side (graphics_wide.c).

   HALO2_PORT_PIXEL_PLAN: unset or 1, the plan (the default); 0, the plain way alone
   (the reference); check, both at every pixel, compared bit for bit (the level of
   detail at the pixel, the colour, the alpha test's and the blend's result, the
   bytes written), the plan's kept, the counts on the error output ("graphics:
   pixel plan check: ..."). */

/* the bands' own parts, one for each band, shared by every plan: with a
   set a plan, a band's thread would work in other memory at every draw,
   and each plan in the pool would cost a million bytes more. A band is
   drawn by one thread at a time, a draw after the other
   (graphics_bands.c; a draw drawn at once only when no queued draw is
   left), and port_pixel_plan_band sets a band's part for the draw before
   any pixel of it: the constants, the palettes' flags and, under the
   check, the interpreter's state. The next draw reads the masks of slots
   to clear. The checks' counts in a band's part only grow, and the totals are
   their sums, so no count is lost that a band adds for a later draw. */
struct port_plan_band port_plan_bands[PORT_PLAN_BANDS];

/* the plan of a draw drawn at once: a second such draw on another thread finds
   it busy and is interpreted */
static struct port_pixel_plan port_plan;
struct port_pixel_plan port_plan_pool[PORT_PLAN_POOL];
/* the draws given a plan, and those given machine code and left to the
   combiners, over every plan (the checks' lines count them) */
static unsigned long port_plan_draws_all;
unsigned long port_code_draws_all, port_code_refused_all;
/* the bands' waiting spans (the band's, whichever plan its draw has: a
   band draws one draw at a time) */
struct port_plan_wait port_plan_waits[PORT_PLAN_BANDS];

/* (whether the plan's and machine code's last report is registered) */
int port_plan_last_told;

int port_pixel_plan_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_PLAN");
		int got = !asked || strcmp(asked, "0") != 0 ? 1 : 0;
		if (asked && strcmp(asked, "check") == 0)
			got = 2;
		if (got == 2)
			port_at_end(port_plan_last_report, &port_plan_last_told);
		mode = got;
	}
	return mode;
}

/* HALO2_PORT_PIXEL_SPAN: unset or 1, a draw's pixels go through the plan's
   combiners a span (four or eight pixels) at a time; 0, one pixel at
   a time */
int port_pixel_span_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPAN");
		mode = asked && strcmp(asked, "0") == 0 ? 0 : 1;
	}
	return mode;
}

/* 1 when lrintf (the x87 unit's rounding on the 32-bit host) and a float
   added to 2^23 (the unit floats are added in) both round to the nearest,
   ties to even: the start-up's rounding, which the game keeps */
int port_pixel_rounds_nearest(void)
{
	volatile float half = 2.5f, odd = 3.5f, big = 8388608.0f;
	float a = half, b = odd, c = big;
	return lrintf(a) == 2 && lrintf(b) == 4 && (a + c) - c == 2.0f && (b + c) - c == 4.0f;
}
/* one level of a stage's texture as the plan reads it, its sampler copy
   made (port_plan_level_of, port_plan_face_level_of) */
static void port_plan_level_finish(struct port_plan_level *l)
{
	float border[4];
	port_word_color(l->s.border, border);
	l->border = port_vload(border);
	l->width = (float)l->s.width;
	l->height = (float)l->s.height;
	l->wrap_u = l->s.address_u == 1 && !(l->s.width & (l->s.width - 1)) ? l->s.width - 1 : ~(DWORD)0;
	l->wrap_v = l->s.address_v == 1 && !(l->s.height & (l->s.height - 1)) ? l->s.height - 1 : ~(DWORD)0;
	l->wide_a[0] = l->s.linear ? 1.0f : l->width;
	l->wide_a[1] = l->s.linear ? 1.0f : l->height;
	memcpy(&l->wide_a[2], &l->wrap_u, sizeof(float));
	memcpy(&l->wide_a[3], &l->wrap_v, sizeof(float));
	l->wide_b[0] = (int)l->s.width - 1;
	l->wide_b[1] = (int)l->s.height - 1;
	l->wide_b[2] = (int)l->s.depth - 1;
	l->wide_b[3] = l->s.address_w == 1 && !(l->s.depth & (l->s.depth - 1)) ? (int)l->s.depth - 1 : -1;
	l->wide_c[0] = (float)l->s.depth;
	l->swizzle_mask = l->swizzle_common = l->swizzle_out = l->swizzle_extra = 0;
	__atomic_store_n(&l->kept, NULL, __ATOMIC_RELAXED);
	if (l->s.kind >= PORT_TEXEL_DXT1)
		l->read = PORT_PLAN_READ_BLOCKS;
	else if (!l->s.swizzled)
		l->read = PORT_PLAN_READ_ROWS;
	else if (l->s.depth > 1)
		l->read = PORT_PLAN_READ_TEXEL;
	else
	{
		/* port_swizzle's numbers for the level's size */
		DWORD wbits = port_size_bits(l->s.width), hbits = port_size_bits(l->s.height);
		DWORD common = wbits < hbits ? wbits : hbits;
		if (common > 16)
			l->read = PORT_PLAN_READ_TEXEL;
		else
		{
			l->read = PORT_PLAN_READ_SWIZZLED;
			l->swizzle_mask = (1u << common) - 1u;
			l->swizzle_common = common;
			l->swizzle_out = 2 * common;
			l->swizzle_extra = wbits > common ? 1 : hbits > common ? 2 : 0;
		}
	}
	port_plan_readers_of(l);
}

/* a stage's odd levels keep their compressed blocks' palettes and alpha
   values in four slots of their own (port_plan_level's slots), so the two
   levels a pixel weighs with the linear mip filter do not put out each
   other's blocks. A slot is worked out again whenever its block's end bytes
   are not the kept ones */
static unsigned port_plan_level_slots(DWORD level)
{
	return (level & 1) * 4;
}

void port_plan_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level)
{
	port_sampler_level_of(s, level, &l->s);
	port_plan_level_finish(l);
	l->slots = port_plan_level_slots(level);
}

/* one level of one face of a cube map */
static void port_plan_face_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level,
	size_t face_offset)
{
	port_sampler_face_level(s, level, face_offset, &l->s);
	port_plan_level_finish(l);
	l->slots = port_plan_level_slots(level);
}

/* 1 when the final combiner reads V1 + R0 as it is (not inverted, not its
   alpha) and the program does not hold the sum at 1: the sum then runs to
   2. No draw of the game is known to do so */
static int port_final_sum_open(struct port_pixel_state const *state)
{
	DWORD abcd = state->definition.PSFinalCombinerInputsABCD;
	int shift;
	if (!state->program || (state->definition.PSFinalCombinerInputsEFG & 0x80))
		return 0;
	for (shift = 0; shift < 32; shift += 8)
		if (((abcd >> shift) & 0x3f) == PORT_REG_V1R0)
			return 1;
	return 0;
}

/* 1 when a stage's texture has signed parts outside a pair (port_sampler_signs) */
static int port_pixel_signs(struct port_pixel_state const *state)
{
	unsigned signs = 0, stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		signs |= state->texture_modes[stage] && state->samplers[stage].on ? state->samplers[stage].signs : 0;
	return signs != 0;
}

/* the stages whose texel's alpha of 0 leaves a pixel out (state->kill), side
   by side: the span's texels are read, a lane with such a texel is marked,
   and the rest of the span goes on as any other. The mark is the pixel's
   alpha: a number that is none, of a kind (its top fraction bit 0) no sum,
   product or bound ever makes, so graphics_raster_lanes.h, which finishes the
   span, tells such a lane by its bits alone (PORT_PIXEL_LEFT_OUT). A draw goes so where each of these stages reads a flat
   texture at its own coordinates; another, and every triangle that goes a
   pixel at a time, goes through port_pixel_shade.
   HALO2_PORT_PIXEL_KILL: unset or 1, so; 0, every such draw a pixel at a
   time */
static int port_pixel_kill_value = -1;

static int port_plan_kill_of(struct port_pixel_state const *state)
{
	DWORD stage;
	if (port_pixel_kill_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_KILL");
		port_pixel_kill_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (!port_pixel_kill_value || !state->program || !port_pixel_wide_mode())
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((state->kill >> stage & 1) && (state->texture_modes[stage] != 1 || !state->samplers[stage].on ||
			state->samplers[stage].kind == PORT_TEXEL_DEPTH24))
			return 0;
	return 1;
}

/* a texture stage: whether its mode reads anything, and its levels where the
   plan's own reads take them (a flat texture's, or each face's of a cube map) */
static void port_plan_texture_begin(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD stage,
	int spreads)
{
	struct port_plan_texture *t = &plan->textures[stage];
	struct port_sampler const *s = &state->samplers[stage];
	DWORD const mode = state->texture_modes[stage];
	int const own = state->program && s->on && s->kind != PORT_TEXEL_DEPTH24 && s->mip_levels >= 1;
	DWORD level, face;
	port_stage_lod_numbers(s, t->numbers);
	t->most = spreads ? port_sampler_spread(s) : 1;
	if (mode == 3 || mode == 9 || mode == 11 || mode == 12 || mode == 17)
		plan->looks_up = 1;
	if (mode == 3 && s->on)
		plan->cube_lods |= 1u << stage;
	/* port_plan_textures' cases (any other mode leaves the stage's register as
	   it is) */
	if ((mode >= 1 && mode <= 4) || mode == 6 || mode == 9 || mode == 11 || mode == 12 || mode == 17)
		plan->used[plan->used_count++] = stage;
	t->fast = own && (mode == 1 || mode == 6 || mode == 9) && !s->cube;
	if (t->fast)
		for (level = 0; level < s->mip_levels && level < PORT_SAMPLER_LEVELS; level++)
			port_plan_level_of(&t->level[level], s, level);
	t->cube_fast = own && (mode == 3 || mode == 11 || mode == 12) && s->cube;
	if (t->cube_fast)
		for (face = 0; face < 6; face++)
			for (level = 0; level < s->mip_levels && level < PORT_SAMPLER_LEVELS; level++)
				port_plan_face_level_of(&t->faces[face][level], s, level, (size_t)face * s->face_bytes);
}

/* whether every stage that is read takes its mode 1 path through the plan's own
   reads (port_plan_textures_flat) */
static int port_plan_flat_of(struct port_pixel_plan const *plan, struct port_pixel_state const *state)
{
	DWORD u;
	for (u = 0; u < plan->used_count; u++)
		if (state->texture_modes[plan->used[u]] != 1 || !plan->textures[plan->used[u]].fast)
			return 0;
	return plan->used_count > 0;
}

/* a plan made for a draw; NULL for a draw that has to go a pixel at a time, or
   when the plan is another's */
static struct port_pixel_plan *port_plan_begin_in(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	int const mode = port_pixel_plan_mode();
	unsigned const spreads = port_pixel_spreads(state);
	DWORD stage;
	/* (a V1 + R0 past 1 and a colour sign on a texture that is not a pair are
	   port_pixel_shade's alone so far: such a draw goes a pixel at a time) */
	if (!mode || (state->kill && !port_plan_kill_of(state)) || port_final_sum_open(state) ||
		port_pixel_signs(state) || __sync_lock_test_and_set(&plan->busy, 1))
		return NULL;
	plan->kill = state->kill;
	plan->check = mode == 2;
	plan->nearest = port_pixel_rounds_nearest();
	plan->program = state->program;
	plan->fog = state->fog;
	plan->looks_up = 0;
	plan->used_count = 0;
	plan->cube_lods = 0;
	plan->count = 0;
	plan->blend_color = port_plan_color(state->blend_color);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		port_plan_texture_begin(plan, state, stage, spreads >> stage & 1);
	if (state->program)
		port_plan_program_of(plan, state);
	plan->flat = port_plan_flat_of(plan, state);
	plan->spans = state->program && port_pixel_span_mode();
	/* the combiners as machine code; for eight pixels where the draw's
	   spans go eight side by side, and for four where they do not, or both
	   ways are drawn and compared */
	plan->code = NULL;
	plan->code_check = 0;
	if (port_pixel_code_mode() == 2)
		port_plan_code_of(plan);
	/* the spans' pixels side by side */
	port_plan_wide_of(plan, state);
	plan->alike = 0;
	plan->dark = 0;
	/* (an alpha kill has no other way through the plan) */
	if (plan->kill && plan->wide != 1 && plan->wide != 3)
	{
		__sync_lock_release(&plan->busy);
		return NULL;
	}
	if (plan->wide)
	{
		port_kept_ahead(plan, state);
		port_plan_alike_of(plan, state);
	}
	if (!plan->code && (!port_plan_eight_of(plan, state) || port_pixel_wide_mode() == 2))
		port_plan_code_of(plan);
	/* (one step, plans being begun on several threads) */
	plan->draws = __atomic_add_fetch(&port_plan_draws_all, 1, __ATOMIC_RELAXED);
	return plan;
}

struct port_pixel_plan *port_pixel_plan_begin(struct port_pixel_state const *state)
{
	return port_plan_begin_in(&port_plan, state);
}

/* a queued draw's plan, the pool's plan WHICH (modulo its size); NULL as
   port_pixel_plan_begin's */
struct port_pixel_plan *port_pixel_plan_begin_at(struct port_pixel_state const *state, unsigned which)
{
	return port_plan_begin_in(&port_plan_pool[which % PORT_PLAN_POOL], state);
}

/* a drawing thread starts on the draw with its own state */
void port_pixel_plan_band(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state)
{
	struct port_plan_band *b = &port_plan_bands[band];
	unsigned made;
	/* the palettes are worked out again for each draw (a draw's level may
	   be another format: DXT1's colours depend on its kind). Only the slots
	   made valid since the band's last start are cleared: the bands' parts
	   are static, so every flag starts at 0, and a flag is set only where
	   its bit is. Clearing all 64 would be as many stores to as many cache
	   lines, often in another processor's cache (a band is taken by
	   whichever thread comes, draw by draw) */
	for (made = b->palettes_made; made; made &= made - 1)
	{
		unsigned k = (unsigned)__builtin_ctz(made);
		b->palettes[k >> 3][k & 7].valid = 0;
	}
	for (made = b->alphas_made; made; made &= made - 1)
	{
		unsigned k = (unsigned)__builtin_ctz(made);
		b->alphas[k >> 3][k & 7].valid = 0;
	}
	b->palettes_made = b->alphas_made = 0;
	port_wide_band_begin(plan, band);
	/* the draw's constants in the band's slots, and in the span's slots,
	   each part in every pixel's lane */
	if (plan->program)
	{
		unsigned i;
		int part;
		for (i = PORT_PLAN_C0(0); i < PORT_PLAN_SLOTS; i++)
		{
			b->r[i] = plan->constants[i];
			for (part = 0; part < 4; part++)
				b->s[i][part] = port_vsplat(plan->constants[i][part]);
		}
	}
	if (plan->check)
	{
		b->shadow = *state;
		memset(&b->shadow_counts, 0, sizeof(b->shadow_counts));
		b->shadow.counts = &b->shadow_counts;
	}
}

int port_pixel_plan_checking(struct port_pixel_plan const *plan)
{
	return plan->check;
}

/* ---- the check's reports ---- */

static unsigned long port_code_totals[2];   /* spans run both ways, different */
static unsigned long port_plan_totals[6];   /* compared, colour, level of detail, alpha test and blend, bytes, bytes compared */
static unsigned port_plan_reported;

void port_plan_report_difference(char const *what, struct port_pixel_state const *state, float const plan_value[4],
	float const reference[4])
{
	unsigned a[4], b[4];
	if (__sync_fetch_and_add(&port_plan_reported, 1) >= 20)
		return;
	memcpy(a, plan_value, sizeof(a));
	memcpy(b, reference, sizeof(b));
	fprintf(stderr, "graphics: pixel plan check: %s differs: plan %08x %08x %08x %08x, interpreter %08x %08x %08x %08x "
		"(program %d, stages %u, modes %u %u %u %u)\n", what, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], state->program,
		(unsigned)(state->definition.PSCombinerCount & 0xff), (unsigned)state->texture_modes[0],
		(unsigned)state->texture_modes[1], (unsigned)state->texture_modes[2], (unsigned)state->texture_modes[3]);
}

/* under the plan's check, the spans whose levels of detail were worked out
   at once, and those handed back to be worked out pixel by pixel (a value
   that was not a number: port_pixel_plan_span_lods) */
static void port_plan_span_lods_report(char const *when)
{
	unsigned long spans = 0, redone = 0;
	DWORD band;
	for (band = 0; band < PORT_PLAN_BANDS; band++)
	{
		spans += port_plan_waits[band].spans;
		redone += port_plan_waits[band].redone;
	}
	fprintf(stderr, "graphics: pixel span levels: %s%lu spans worked out at once, %lu of them redone pixel by pixel\n",
		when, spans, redone);
}

/* the checks' totals, the sums of the bands' counts (each count grows
   only, written by the thread that holds its band; a sum taken while bands
   draw may lack their last counts, and the next has them) */
static void port_plan_sum_totals(void)
{
	unsigned long plan_sums[6] = { 0, 0, 0, 0, 0, 0 }, code_sums[2] = { 0, 0 };
	DWORD band;
	for (band = 0; band < PORT_PLAN_BANDS; band++)
	{
		struct port_plan_band const *b = &port_plan_bands[band];
		plan_sums[0] += __atomic_load_n(&b->compared, __ATOMIC_RELAXED);
		plan_sums[1] += __atomic_load_n(&b->colour_different, __ATOMIC_RELAXED);
		plan_sums[2] += __atomic_load_n(&b->lod_different, __ATOMIC_RELAXED);
		plan_sums[3] += __atomic_load_n(&b->finish_different, __ATOMIC_RELAXED);
		plan_sums[4] += __atomic_load_n(&b->bytes_different, __ATOMIC_RELAXED);
		plan_sums[5] += __atomic_load_n(&b->bytes_compared, __ATOMIC_RELAXED);
		code_sums[0] += __atomic_load_n(&b->code_compared, __ATOMIC_RELAXED);
		code_sums[1] += __atomic_load_n(&b->code_different, __ATOMIC_RELAXED);
	}
	memcpy(port_plan_totals, plan_sums, sizeof(port_plan_totals));
	memcpy(port_code_totals, code_sums, sizeof(port_code_totals));
}

void port_pixel_plan_end(struct port_pixel_plan *plan)
{
	if (!plan)
		return;
	if (plan->check)
	{
		static unsigned long last_different, printed_draws;
		unsigned long different;
		port_plan_sum_totals();
		different = port_plan_totals[1] + port_plan_totals[2] + port_plan_totals[3] + port_plan_totals[4];
		if (different != last_different || plan->draws - printed_draws >= 500 || printed_draws == 0)
		{
			fprintf(stderr, "graphics: pixel plan check: %lu draws, %lu pixels shaded both ways, %lu different "
				"(colour %lu, level of detail %lu, alpha test and blend %lu); %lu pixels' bytes compared, %lu different\n",
				plan->draws, port_plan_totals[0], port_plan_totals[1] + port_plan_totals[2] + port_plan_totals[3],
				port_plan_totals[1], port_plan_totals[2], port_plan_totals[3], port_plan_totals[5], port_plan_totals[4]);
			port_plan_span_lods_report("");
			last_different = different;
			printed_draws = plan->draws;
		}
	}
	/* the machine code's check */
	if (plan->code_check)
	{
		static unsigned long last_different, printed_draws;
		port_plan_sum_totals();
		if (port_code_totals[1] != last_different || port_code_draws_all - printed_draws >= 500 || printed_draws == 0)
		{
			fprintf(stderr, "graphics: pixel code check: %lu draws with code (%lu left to the combiners), "
				"%lu spans run both ways, %lu different\n", port_code_draws_all, port_code_refused_all,
				port_code_totals[0], port_code_totals[1]);
			last_different = port_code_totals[1];
			printed_draws = port_code_draws_all;
		}
	}
	__sync_lock_release(&plan->busy);
}

/* the check's last counts when the program ends normally (a run stopped
   by a signal it cannot take ends without them: the lines above every 500 draws
   and when a draw ends with new differences stand) */
void port_plan_last_report(void)
{
	/* the plans' draws over every plan (the pool's too) */
	int checked = port_pixel_plan_mode() == 2;
	port_plan_sum_totals();   /* the bands' counts as they stand at the end */
	if (checked && port_plan_draws_all)
		fprintf(stderr, "graphics: pixel plan check: at the end, %lu draws, %lu pixels shaded both ways, %lu different "
			"(colour %lu, level of detail %lu, alpha test and blend %lu); %lu pixels' bytes compared, %lu different\n",
			port_plan_draws_all, port_plan_totals[0], port_plan_totals[1] + port_plan_totals[2] + port_plan_totals[3],
			port_plan_totals[1], port_plan_totals[2], port_plan_totals[3], port_plan_totals[5], port_plan_totals[4]);
	if (checked && port_plan_draws_all)
		port_plan_span_lods_report("at the end, ");
	if (port_pixel_code_mode() == 2 && port_plan_draws_all)
		fprintf(stderr, "graphics: pixel code check: at the end, %lu draws with code (%lu left to the combiners), "
			"%lu spans run both ways, %lu different\n", port_code_draws_all, port_code_refused_all, port_code_totals[0],
			port_code_totals[1]);
}

void port_pixel_plan_bytes(unsigned band, int same)
{
	port_plan_bands[band].bytes_compared++;
	if (!same)
		port_plan_bands[band].bytes_different++;
}

/* ---- one pixel through the plan: port_pixel_shade's steps ---- */

int port_pixel_plan_shade(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	float const diffuse[4], float const specular[4], float const texture[4][4], float fog, float out[4])
{
	struct port_plan_band *b = &port_plan_bands[band];
	port_vec *r = b->r;
	DWORD i;
	if (!plan->program)
		memcpy(out, diffuse, 4 * sizeof(float));
	else
	{
		for (i = 0; i < 16; i++)
			r[i] = port_vsplat(0.0f);
		r[PORT_REG_V0] = port_vclamp(port_vload(diffuse), 0.0f, 1.0f);
		r[PORT_REG_V1] = port_vclamp(port_vload(specular), 0.0f, 1.0f);
		r[PORT_REG_FOG] = plan->fog_color;
		if (plan->fog)
			r[PORT_REG_FOG][3] = port_clamp(fog, 0.0f, 1.0f);
		if (plan->flat)
			port_plan_textures_flat(plan, b, state, texture, r);
		else
			port_plan_textures(plan, b, state, texture, r);
		/* R0 starts with stage 0's alpha */
		r[PORT_REG_R0][3] = r[PORT_REG_T0][3];
		port_plan_combine(plan, r, out);
		state->counts->shaded++;
	}
	if (plan->check)
	{
		float reference[4];
		memcpy(b->shadow.lods, state->lods, sizeof(b->shadow.lods));
		memcpy(b->shadow.point, state->point, sizeof(b->shadow.point));
		b->shadow.point_set = state->point_set;
		port_pixel_shade(&b->shadow, diffuse, specular, texture, fog, reference);
		b->compared++;
		if (memcmp(reference, out, sizeof(reference)) != 0)
		{
			b->colour_different++;
			port_plan_report_difference("a colour", state, out, reference);
		}
	}
	return 1;
}

/* ---- the plan's alpha test and blend: port_pixel_finish's steps, the
   blend colour converted once ---- */

/* port_factor's four parts at once, a part a lane (each lane the value
   port_factor gives that part: the same steps on the same numbers; a value
   of one part, as the source's alpha, worked out once and given to every
   lane) */
static inline __attribute__((always_inline)) port_vec port_plan_factor(DWORD factor, port_vec s, port_vec d, port_vec k)
{
	port_vec one = port_vsplat(1.0f);
	switch (factor)
	{
	case 0: return port_vsplat(0.0f);
	case 1: return one;
	case 0x300: return s;
	case 0x301: return one - s;
	case 0x302: return port_vsplat(s[3]);
	case 0x303: return port_vsplat(1.0f - s[3]);
	case 0x304: return port_vsplat(d[3]);
	case 0x305: return port_vsplat(1.0f - d[3]);
	case 0x306: return d;
	case 0x307: return one - d;
	case 0x308:
	{
		float rest = 1.0f - d[3], v = s[3] < rest ? s[3] : rest;
		return (port_vec){ v, v, v, 1.0f };
	}
	case 0x8001: return k;
	case 0x8002: return one - k;
	case 0x8003: return port_vsplat(k[3]);
	case 0x8004: return port_vsplat(1.0f - k[3]);
	default: return one;
	}
}

static int port_plan_finish_run(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	float color[4], DWORD destination)
{
	if (state->alpha_test)
	{
		DWORD alpha = (DWORD)port_plan_whole_of(plan, port_clamp(color[3], 0.0f, 1.0f) * 255.0f);
		if (!port_compare(state->alpha_function, alpha, state->alpha_reference))
		{
			state->counts->alpha_tested_out++;
			return 0;
		}
	}
	/* the blend's four parts at once, each part the steps port_pixel_finish
	   takes on it (the products, the operation, port_clamp's two choices) */
	if (state->blend)
	{
		float d[4];
		port_vec c, dv, v;
		port_word_color(destination, d);
		c = port_vload(color);
		dv = port_vload(d);
		switch (state->operation)
		{
		case 0x8007: v = port_vselect(c < dv, c, dv); break;
		case 0x8008: v = port_vselect(c > dv, c, dv); break;
		default:
		{
			port_vec s = c * port_plan_factor(state->source_factor, c, dv, plan->blend_color);
			port_vec t = dv * port_plan_factor(state->destination_factor, c, dv, plan->blend_color);
			v = state->operation == 0x800a ? s - t : state->operation == 0x800b ? t - s : s + t;
			break;
		}
		}
		v = port_vclamp(v, 0.0f, 1.0f);
		memcpy(color, &v, sizeof(v));
		state->counts->blended++;
	}
	return 1;
}

int port_pixel_plan_finish(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	float color[4], DWORD destination)
{
	float before[4];
	int kept;
	if (plan->check)
		memcpy(before, color, sizeof(before));
	kept = port_plan_finish_run(plan, state, color, destination);
	if (plan->check)
	{
		struct port_plan_band *b = &port_plan_bands[band];
		int reference_kept = port_pixel_finish(&b->shadow, before, destination);
		if (reference_kept != kept || memcmp(before, color, sizeof(before)) != 0)
		{
			b->finish_different++;
			port_plan_report_difference("an alpha test or blend", state, color, before);
		}
	}
	return kept;
}
