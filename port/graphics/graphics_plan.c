/* port/graphics/graphics_plan.c: what a draw's state asks of each of its pixels,
   worked out once a draw: its *plan*. Start with port_plan_begin_in, which makes
   a plan. port_pixel_plan_band begins it on a band, and port_pixel_plan_end ends
   it. port_pixel_plan_shade takes one pixel through it, and
   port_pixel_plan_finish does a pixel's alpha test and blend. The plan's check
   counts and reports here too. The other steps a plan's pixels take are in files
   of their own:

     graphics_plan_colour.c     the draw's colour program, for one pixel and
                                for a span of four
     graphics_plan_levels.c     the levels of detail
     graphics_plan_unchanged.c  the pixels a draw leaves as they were
     graphics_wide.c            four or eight pixels side by side from end to
                                end, the way nearly every draw goes

   Each form aims to give each pixel the same bytes as the plain way
   (graphics_pixel.c). Some steps can skip work that cannot change them. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_combiners.h"
#include "graphics_shader_internal.h"   /* final combiner flags */

/* ---- a draw's plan ----

   The plain way decodes each combiner stage's words, converts the constants
   from theirs, works out the stages' level-of-detail numbers and copies a sampler
   for levels that need one, pixel after pixel. A plan prepares the following
   once a draw (port_pixel_plan_begin). Paths that use port_pixel_textures
   can still work out level-of-detail numbers and copy samplers per pixel:

   - the colour program decoded, its constants as floats (graphics_plan_colour.c);
   - each stage's level-of-detail numbers (port_stage_lod_numbers');
   - each level of a flat texture or of a cube map's face as a sampler of its own,
     with its swizzle's masks and how its texels are read;
   - whether the draw's spans may go side by side (graphics_wide.c).

   HALO2_PORT_PIXEL_PLAN selects how to draw. Unset or 1 uses the plan by default.
   Set it to 0 to use the plain way alone as the reference. Set it to check to
   run both ways on draws that get a plan. The check compares levels of detail,
   colors, alpha tests and blend results bit for bit. When the plain rasterizer
   uses the faster rounding to the nearest integer, it also compares the two
   ways of packing a color into bytes before it applies the write mask.
   It keeps the plan's result and prints the counts on the error output
   ("graphics: pixel plan check: ..."). */

/* the bands' own parts, one for each band, shared by every plan: with a
   set a plan, a band's thread would work in other memory at every draw,
   and each plan in the pool would cost 600,000 bytes more. A band is
   drawn by one thread at a time, a draw after the other
   (graphics_bands.c; a draw drawn at once only when no queued draw is
   left), and port_pixel_plan_band sets a band's part for the draw before
   any pixel of it: the constants and, under the check, the plain way's
   state. The checks' counts in a band's part only grow, and the totals are
   their sums, so no count is lost that a band adds for a later draw. */
struct port_plan_band port_plan_bands[PORT_PLAN_BANDS];

/* the plan of a draw drawn at once: a second such draw on another thread finds
   it busy and goes the plain way */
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

enum { PORT_PIXEL_PLAN_CHECK = 2 };

/* Return what HALO2_PORT_PIXEL_PLAN asks for: 0 the plain way alone, 1 plans,
   2 plans compared with the plain way (the check). With the check on, the first
   call also registers the last report for the program's end. */
int port_pixel_plan_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		int const asked = port_graphics_check_mode(getenv("HALO2_PORT_PIXEL_PLAN"));
		if (asked == PORT_PIXEL_PLAN_CHECK)
			port_at_end(port_plan_last_report, &port_plan_last_told);
		mode = asked;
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

/* 1 when lrintf and a float added to 2^23 both round to the nearest,
   ties to even: the start-up's rounding, which the game keeps.
   On 32-bit x86 these tests check x87 and SSE rounding separately. */
int port_pixel_rounds_nearest(void)
{
	volatile float half = 2.5f, odd = 3.5f, big = 8388608.0f;
	float a = half, b = odd, c = big;
	return lrintf(a) == 2 && lrintf(b) == 4 && (a + c) - c == 2.0f && (b + c) - c == 4.0f;
}

/* A power-of-two size wraps by masking. All other cases leave the coordinate unchanged. */
static inline __attribute__((always_inline)) DWORD port_wrap_mask(DWORD address, DWORD size)
{
	return address == D3DTADDRESS_WRAP && !(size & (size - 1)) ? size - 1 : ~(DWORD)0;
}

/* Finish the level after the caller fills in its sampler l->s. Set the
   size as floats, wrap masks, limits and texel reader. Alternate tiles so
   adjacent levels can keep their compressed blocks at the same time.
   Leave the choice of a cached level open. */
static void port_plan_level_finish(struct port_plan_level *l, DWORD level)
{
	l->width = (float)l->s.width;
	l->height = (float)l->s.height;
	l->wrap_u = port_wrap_mask(l->s.address_u, l->s.width);
	l->wrap_v = port_wrap_mask(l->s.address_v, l->s.height);
	l->scale_and_wrap[0] = l->s.linear ? 1.0f : l->width;
	l->scale_and_wrap[1] = l->s.linear ? 1.0f : l->height;
	memcpy(&l->scale_and_wrap[2], &l->wrap_u, sizeof(float));
	memcpy(&l->scale_and_wrap[3], &l->wrap_v, sizeof(float));
	l->limits_and_wrap_w[0] = (int)l->s.width - 1;
	l->limits_and_wrap_w[1] = (int)l->s.height - 1;
	l->limits_and_wrap_w[2] = (int)l->s.depth - 1;
	l->limits_and_wrap_w[3] = (int)port_wrap_mask(l->s.address_w, l->s.depth);
	l->depth_scale[0] = (float)l->s.depth;
	l->swizzle_mask = l->swizzle_common = 0;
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
		}
	}
	l->tile = level & 1;
}

void port_plan_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level)
{
	port_sampler_level_of(s, level, &l->s);
	port_plan_level_finish(l, level);
}

/* one level of one face of a cube map */
static void port_plan_face_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level,
	size_t face_offset)
{
	port_sampler_face_level(s, level, face_offset, &l->s);
	port_plan_level_finish(l, level);
}

/* 1 when the final combiner reads V1 + R0 as it is (not inverted, not its
   alpha) and the program does not hold the sum at 1: the sum then runs to
   2. No draw of the game is known to do so */
static int port_final_sum_open(struct port_pixel_state const *state)
{
	DWORD abcd = state->definition.PSFinalCombinerInputsABCD;
	int shift;
	if (!state->program || (state->definition.PSFinalCombinerInputsEFG & PORT_FINAL_CLAMP_SUM))
		return 0;
	for (shift = 0; shift < 32; shift += 8)
		if (((abcd >> shift) & PORT_FINAL_INPUT_MASK) == PORT_REG_V1R0)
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

/* port_plan_kill_of returns 1 if the stages in state->kill allow the plan
   to test several pixels together. Each such stage must read a flat texture
   at its own coordinates or at shifted coordinates, as the water does.
   The draw must also pass port_plan_wide_of's checks. Other draws with
   alpha kill and triangles drawn one pixel at a time use port_pixel_shade.

   A stage discards a pixel if the texel's alpha is at least -PORT_ALPHA_KILLED
   and less than PORT_ALPHA_KILLED. The span marks that lane and continues
   with the others. The mark replaces the pixel's alpha with PORT_PIXEL_LEFT_OUT,
   a NaN whose top fraction bit is 0. No sum, product or bound produces that
   kind of NaN, so graphics_raster_lanes_finish.h recognizes it by its bits alone
   when it finishes the span.

   HALO2_PORT_PIXEL_KILL allows this test when unset or 1. Set it to 0 to
   draw every such draw one pixel at a time. */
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
		if ((state->kill >> stage & 1) && ((state->texture_modes[stage] != PORT_MODE_FLAT &&
			state->texture_modes[stage] != PORT_MODE_BUMP) || !state->samplers[stage].on || state->samplers[stage].kind == PORT_TEXEL_DEPTH24))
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
	if (mode == PORT_MODE_CUBE && s->on)
		plan->cube_lods |= 1u << stage;
	/* (any other mode leaves the stage's register as it is) */
	if (port_pixel_mode_reads(mode) || mode == PORT_MODE_COORDINATES || mode == PORT_MODE_DOT)
		plan->used[plan->used_count++] = stage;
	t->fast = own && port_pixel_mode_reads_flat(mode) && !s->cube;
	if (t->fast)
		for (level = 0; level < s->mip_levels && level < PORT_SAMPLER_LEVELS; level++)
			port_plan_level_of(&t->level[level], s, level);
	t->cube_fast = own && port_pixel_mode_reads_cube(mode) && s->cube;
	if (t->cube_fast)
		for (face = 0; face < 6; face++)
			for (level = 0; level < s->mip_levels && level < PORT_SAMPLER_LEVELS; level++)
				port_plan_face_level_of(&t->faces[face][level], s, level, (size_t)face * s->face_bytes);
}

/* Prepare and return the draw's plan. Return NULL if plans are off, the
   draw needs the plain way, or another draw holds this plan. A plan can
   shade one pixel at a time or several together. */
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
	plan->check = mode == PORT_PIXEL_PLAN_CHECK;
	plan->nearest = port_pixel_rounds_nearest();
	plan->program = state->program;
	plan->fog = state->fog;
	plan->used_count = 0;
	plan->cube_lods = 0;
	plan->count = 0;
	plan->blend_color = port_plan_color(state->blend_color);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		port_plan_texture_begin(plan, state, stage, spreads >> stage & 1);
	if (state->program)
		port_plan_program_of(plan, state);
	plan->spans = state->program && port_pixel_span_mode();
	/* the combiners as machine code; for eight pixels where the draw's
	   spans go eight side by side, and for four where they do not, or both
	   ways are drawn and compared */
	plan->code = NULL;
	plan->code_check = 0;
	if (port_pixel_code_mode() == PORT_PIXEL_CODE_CHECK)
		port_plan_code_of(plan);
	/* the spans' pixels side by side */
	port_plan_wide_of(plan, state);
	plan->alike = 0;
	plan->dark = 0;
	/* (an alpha kill has no other way through the plan) */
	if (plan->kill && !plan->wide)
	{
		__sync_lock_release(&plan->busy);
		return NULL;
	}
	if (plan->wide)
	{
		port_kept_ahead(plan, state);
		port_plan_alike_of(plan, state);
	}
	if (!plan->code && (!port_plan_eight_of(plan, state) || port_pixel_wide_mode() == PORT_PIXEL_WIDE_CHECK))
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
	port_wide_band_begin(plan, band, state);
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

struct port_check_totals
{
	unsigned long compared, colour_different, lod_different, finish_different;
	unsigned long bytes_compared, bytes_different;
	unsigned long code_compared, code_different;
};

struct port_last_report
{
	unsigned long draws, different;
	int reported;
};

/* the differences reported so far, the ones not printed too */
static unsigned port_plan_reported;

/* Print one difference that the check found: WHAT differs, the bits of both
   values (the line calls the plain way the interpreter), whether the draw has
   a program, its stage count and its texture modes.
   Only the first 20 are printed. */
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
   that was NaN: port_pixel_plan_span_lods) */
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
static struct port_check_totals port_plan_sum_totals(void)
{
	struct port_check_totals totals = { 0 };
	DWORD band;
	for (band = 0; band < PORT_PLAN_BANDS; band++)
	{
		struct port_plan_band const *b = &port_plan_bands[band];
		totals.compared += __atomic_load_n(&b->compared, __ATOMIC_RELAXED);
		totals.colour_different += __atomic_load_n(&b->colour_different, __ATOMIC_RELAXED);
		totals.lod_different += __atomic_load_n(&b->lod_different, __ATOMIC_RELAXED);
		totals.finish_different += __atomic_load_n(&b->finish_different, __ATOMIC_RELAXED);
		totals.bytes_different += __atomic_load_n(&b->bytes_different, __ATOMIC_RELAXED);
		totals.bytes_compared += __atomic_load_n(&b->bytes_compared, __ATOMIC_RELAXED);
		totals.code_compared += __atomic_load_n(&b->code_compared, __ATOMIC_RELAXED);
		totals.code_different += __atomic_load_n(&b->code_different, __ATOMIC_RELAXED);
	}
	return totals;
}

/* Count differences before packing the pixel into bytes. */
static inline __attribute__((always_inline)) unsigned long port_plan_differences(struct port_check_totals const *totals)
{
	return totals->colour_different + totals->lod_different + totals->finish_different;
}

/* Print the pixel comparisons followed by the span level counts. */
static void port_plan_report_totals(struct port_check_totals const *totals, unsigned long draws, char const *when)
{
	fprintf(stderr, "graphics: pixel plan check: %s%lu draws, %lu pixels shaded both ways, %lu different "
		"(colour %lu, level of detail %lu, alpha test and blend %lu); %lu pixels' bytes compared, %lu different\n",
		when, draws, totals->compared, port_plan_differences(totals), totals->colour_different,
		totals->lod_different, totals->finish_different, totals->bytes_compared, totals->bytes_different);
	port_plan_span_lods_report(when);
}

/* Print the comparisons between generated code and the span combiners. */
static void port_code_report_totals(struct port_check_totals const *totals, unsigned long draws, char const *when)
{
	fprintf(stderr, "graphics: pixel code check: %s%lu draws with code (%lu left to the combiners), "
		"%lu spans run both ways, %lu different\n", when, draws, port_code_refused_all,
		totals->code_compared, totals->code_different);
}

/* Record the first report, a change in differences or another 500 draws. Return 1 when a report is due. */
static inline __attribute__((always_inline)) int port_plan_report_due(struct port_last_report *last, unsigned long draws,
	unsigned long different)
{
	/* Setup numbers plans on several threads. A plan that ends later can
	   have a slightly earlier number, even across the counter's wrap. */
	if (last->reported && last->different == different && (long)(draws - last->draws) < 500)
		return 0;
	last->reported = 1;
	last->draws = draws;
	last->different = different;
	return 1;
}

void port_pixel_plan_end(struct port_pixel_plan *plan)
{
	if (!plan)
		return;
	if (plan->check)
	{
		static struct port_last_report last_plan;
		struct port_check_totals totals = port_plan_sum_totals();
		unsigned long different = port_plan_differences(&totals) + totals.bytes_different;
		if (port_plan_report_due(&last_plan, plan->draws, different))
			port_plan_report_totals(&totals, plan->draws, "");
	}
	if (plan->code_check)
	{
		static struct port_last_report last_code;
		struct port_check_totals totals = port_plan_sum_totals();
		if (port_plan_report_due(&last_code, port_code_draws_all, totals.code_different))
			port_code_report_totals(&totals, port_code_draws_all, "");
	}
	__sync_lock_release(&plan->busy);
}

/* the check's last counts when the program ends normally (a run stopped
   by a signal it cannot take ends without them: the lines above every 500 draws
   and when a draw ends with new differences stand) */
void port_plan_last_report(void)
{
	/* (port_plan_draws_all below counts over every plan, the pool's too) */
	int checked = port_pixel_plan_mode() == PORT_PIXEL_PLAN_CHECK;
	struct port_check_totals totals = port_plan_sum_totals();   /* the bands' counts as they stand at the end */
	if (checked && port_plan_draws_all)
		port_plan_report_totals(&totals, port_plan_draws_all, "at the end, ");
	if (port_pixel_code_mode() == PORT_PIXEL_CODE_CHECK && port_plan_draws_all)
		port_code_report_totals(&totals, port_code_draws_all, "at the end, ");
}

void port_pixel_plan_bytes(unsigned band, int same)
{
	port_plan_bands[band].bytes_compared++;
	if (!same)
		port_plan_bands[band].bytes_different++;
}

/* ---- one pixel through the plan: port_pixel_shade's steps ---- */

void port_pixel_plan_shade(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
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
		port_pixel_textures(state, texture, (float (*)[4])r);
		/* R0 starts with stage 0's alpha */
		r[PORT_REG_R0][3] = r[PORT_REG_T0][3];
		port_plan_combine(plan, r, out);
		state->counts->shaded++;
	}
	if (plan->check)
	{
		float reference[4];
		port_plan_shade_reference(b, state, diffuse, specular, texture, fog, reference);
		b->compared++;
		if (memcmp(reference, out, sizeof(reference)) != 0)
		{
			b->colour_different++;
			port_plan_report_difference("a colour", state, out, reference);
		}
	}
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
	case PORT_BLEND_ZERO: return port_vsplat(0.0f);
	case D3DBLEND_ONE: return one;
	case PORT_BLEND_SRC_COLOR: return s;
	case PORT_BLEND_INV_SRC_COLOR: return one - s;
	case D3DBLEND_SRCALPHA: return port_vsplat(s[3]);
	case D3DBLEND_INVSRCALPHA: return port_vsplat(1.0f - s[3]);
	case PORT_BLEND_DEST_ALPHA: return port_vsplat(d[3]);
	case PORT_BLEND_INV_DEST_ALPHA: return port_vsplat(1.0f - d[3]);
	case PORT_BLEND_DEST_COLOR: return d;
	case PORT_BLEND_INV_DEST_COLOR: return one - d;
	case PORT_BLEND_SRC_ALPHA_SAT:
	{
		float rest = 1.0f - d[3], v = s[3] < rest ? s[3] : rest;
		return (port_vec){ v, v, v, 1.0f };
	}
	case D3DBLEND_CONSTANTCOLOR: return k;
	case PORT_BLEND_INV_CONSTANT_COLOR: return one - k;
	case D3DBLEND_CONSTANTALPHA: return port_vsplat(k[3]);
	case D3DBLEND_INVCONSTANTALPHA: return port_vsplat(1.0f - k[3]);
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
		port_vec c = port_vload(color), dv = port_plan_color(destination), v;
		switch (state->operation)
		{
		case PORT_BLEND_OP_MIN: v = port_vselect(c < dv, c, dv); break;
		case PORT_BLEND_OP_MAX: v = port_vselect(c > dv, c, dv); break;
		default:
		{
			port_vec s = c * port_plan_factor(state->source_factor, c, dv, plan->blend_color);
			port_vec t = dv * port_plan_factor(state->destination_factor, c, dv, plan->blend_color);
			v = state->operation == PORT_BLEND_OP_SUBTRACT ? s - t :
				state->operation == PORT_BLEND_OP_REVERSE_SUBTRACT ? t - s : s + t;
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
