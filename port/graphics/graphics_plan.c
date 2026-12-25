/* port/graphics/graphics_plan.c: the pixel stage's shorter ways. What a draw's
   state asks of each pixel is worked out once a draw, its plan, and the draw's
   pixels go through it four or eight side by side.

   Every step takes the same numbers in the same order as the plain way does
   (graphics_pixel.c), so each pixel has the same bytes, whatever the form. The
   steps for several pixels side by side are written once, in
   graphics_pixel_lanes.h, and built at the end of this file in each form that
   graphics_lanes.h lists. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>   /* which steps the processor has */
#endif

#include "graphics.h"
#include "graphics_plan.h"

/* ---- the draw's pixel program, compiled once a draw ----

   port_pixel_shade (graphics_pixel.c) interprets the draw's program at every
   pixel: it decodes each combiner stage's input and output words, converts the
   stage's constants, the fog colour and the blend colour from their words,
   works out the stages' level-of-detail numbers from their samplers and
   copies a sampler for each texture level it reads, pixel after pixel. A
   plan does all of that once a draw (port_pixel_plan_begin):

   - each general stage's eight inputs as the register (or the stage's own
     constant, held in a slot of its own) each part reads and the input's
     mapping as three lane steps; the colour half and the alpha half side
     by side, the colour in the first three lanes of one vector and the
     alpha in the fourth, so a stage's products, sums, choices, scales and
     clamps are one step for both; its writes as lane masks, in the order
     the stage writes them;
   - the final combiner's seven inputs, decoded;
   - the stages' constants, the final combiner's, the fog colour and the
     blend colour as floats;
   - each stage's level-of-detail numbers (port_stage_lod_numbers');
   - each level of a flat texture as a sampler of its own, with its swizzle's
     masks and how its texels are read.

   A pixel then goes through the same single-precision steps on the same
   values in the same order as the interpreter's, so every value it keeps is
   the interpreter's, bit for bit. The input mappings, the one place the
   steps are written another way (a lane step for each of the eight
   mappings), are exact case by case:

     mapping       interpreter          plan: kept, sign, times, plus
     0 unsigned    c                    c, -, 1, -0
     1 inverted    1 - c                c, -, -1, 1
     2 expanded    2 * c - 1            c, -, 2, -1
     3 negated     -2 * c + 1           c, -, -2, 1
     4 half bias   c - 0.5              c, -, 1, -0.5
     5 negated     -c + 0.5             c, flipped, 1, 0.5
     6 signed      v                    v, -, 1, -0
     7 negated     -v                   v, flipped, 1, -0

   (c the value clamped to 0 to 1, v the value as it is). Multiplying by 1,
   -1, 2 or -2 is exact; x - y is x + (-y) by the rules of the arithmetic,
   zeros' signs included; adding -0 leaves any value as it is; a sign
   flipped is a sign flipped (not-a-number included, as the interpreter's
   unary minus), and a product with a not-a-number gives that not-a-number
   back as the interpreter's subtraction does.

   HALO2_PORT_PIXEL_PLAN: unset or 1, the plan (the default); 0, the
   interpreter alone (the reference); check, both at every pixel, compared
   bit for bit (the level of detail at the pixel, the colour, the alpha
   test's and the blend's result, the bytes written), the plan's kept, the
   counts on the error output ("graphics: pixel plan check: ..."). */

/* the bands' own parts, one for each band, shared by every plan: with a
   set a plan, a band's thread would work in other memory at every draw,
   and each plan in the pool would cost a million bytes more. A band is
   drawn by one thread at a time, a draw after the other
   (graphics_bands.c; a draw drawn at once only when no queued draw is
   left), and port_pixel_plan_band sets a band's part for the draw before
   any pixel of it: the constants, the palettes' flags and, under the
   check, the interpreter's state. What a draw leaves there no later draw
   reads. The checks' counts in a band's part only grow, and the totals are
   their sums, so no count is lost that a band adds for a later draw. */
static struct port_plan_band port_plan_bands[PORT_PLAN_BANDS];
static struct port_wide_register port_wide_registers[PORT_PLAN_BANDS];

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
static struct port_plan_wait port_plan_waits[PORT_PLAN_BANDS];

/* a number's low 8 bits spread to the even bits (port_spread_bits' value) */
static unsigned short port_plan_spread8[256];

__attribute__((constructor)) static void port_plan_tables(void)
{
	DWORD i;
	for (i = 0; i < 256; i++)
		port_plan_spread8[i] = (unsigned short)port_spread_bits(i);
}

/* port_spread_bits for a number below 65536 */
static inline __attribute__((always_inline)) DWORD port_plan_spread(DWORD v)
{
	return (DWORD)port_plan_spread8[v & 0xff] | ((DWORD)port_plan_spread8[(v >> 8) & 0xff] << 16);
}

/* (the last counts of the plan's check and of the machine code's) */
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
   combiners a span (PORT_SPAN pixels of a row) at a time; 0, one pixel at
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

/* port_whole_of a value from 0 to 255 or not a number: with both units
   rounding to the nearest, the value added to 2^23 and taken off again is
   the nearest whole number, ties to even */
static inline __attribute__((always_inline)) long port_plan_whole_of(struct port_pixel_plan const *plan, float x)
{
	return plan->nearest && x == x ? (long)((x + 8388608.0f) - 8388608.0f) : port_whole_of(x);
}

static inline __attribute__((always_inline)) port_vec port_vselect(port_ivec take, port_vec a, port_vec b)
{
	return (port_vec)((take & (port_ivec)a) | (~take & (port_ivec)b));
}

static unsigned port_plan_slot(unsigned reg, DWORD stage)
{
	return reg == PORT_REG_C0 ? PORT_PLAN_C0(stage) : reg == PORT_REG_C1 ? PORT_PLAN_C1(stage) : reg;
}

/* an input's mapping on one lane (the table at the head of this part) */
static void port_plan_mapping(struct port_plan_stage *st, int k, int lane, unsigned mapping)
{
	static const float factors[8] = { 1.0f, -1.0f, 2.0f, -2.0f, 1.0f, 1.0f, 1.0f, 1.0f };
	static const float addends[8] = { -0.0f, 1.0f, -1.0f, 1.0f, -0.5f, 0.5f, -0.0f, -0.0f };
	mapping &= 7;
	st->clamp[k][lane] = mapping < 6 ? -1 : 0;
	st->negate[k][lane] = mapping == 5 || mapping == 7 ? (int)0x80000000u : 0;
	st->factor[k][lane] = factors[mapping];
	st->bias[k][lane] = addends[mapping];
}

/* a general stage's words to its plan */
static void port_plan_stage_of(struct port_plan_stage *st, D3DPIXELSHADERDEF const *def, DWORD i)
{
	DWORD rgb_in = def->PSRGBInputs[i], alpha_in = def->PSAlphaInputs[i];
	DWORD rgb_out = def->PSRGBOutputs[i], alpha_out = def->PSAlphaOutputs[i];
	unsigned c_ab = (rgb_out >> 4) & 15, c_cd = rgb_out & 15, c_sum = (rgb_out >> 8) & 15;
	unsigned a_ab = (alpha_out >> 4) & 15, a_cd = alpha_out & 15, a_sum = (alpha_out >> 8) & 15;
	unsigned c_map = (rgb_out >> 15) & 7, a_map = (alpha_out >> 15) & 7, slot, source;
	signed char from[16][4];
	int k, lane;
	memset(st, 0, sizeof(*st));
	for (k = 0; k < 4; k++)
	{
		unsigned cb = (rgb_in >> (24 - 8 * k)) & 0xff, ab = (alpha_in >> (24 - 8 * k)) & 0xff;
		st->input[k].color_slot = (unsigned char)port_plan_slot(cb & 15, i);
		st->input[k].color_alpha = (unsigned char)((cb >> 4) & 1);
		st->input[k].alpha_slot = (unsigned char)port_plan_slot(ab & 15, i);
		st->input[k].alpha_lane = (unsigned char)((ab >> 4) & 1 ? 3 : 2);
		for (lane = 0; lane < 3; lane++)
			port_plan_mapping(st, k, lane, cb >> 5);
		port_plan_mapping(st, k, 3, ab >> 5);
		{
			struct port_plan_input *in = &st->input[k];
			in->whole = (unsigned char)(in->alpha_slot == in->color_slot && in->alpha_lane == 3 ?
				(in->color_alpha ? 2 : 1) : 0);
			in->clamp_all = (unsigned char)(st->clamp[k][0] && st->clamp[k][1] && st->clamp[k][2] && st->clamp[k][3]);
			in->clamp_none = (unsigned char)(!st->clamp[k][0] && !st->clamp[k][1] && !st->clamp[k][2] &&
				!st->clamp[k][3]);
			in->negate_none = (unsigned char)(!st->negate[k][0] && !st->negate[k][1] && !st->negate[k][2] &&
				!st->negate[k][3]);
			/* the same reads part by part, for the spans */
			for (lane = 0; lane < 4; lane++)
			{
				struct port_span_part *part = &st->span[k][lane];
				part->slot = lane < 3 ? in->color_slot : in->alpha_slot;
				part->part = (unsigned char)(lane < 3 ? (in->color_alpha ? 3 : lane) : in->alpha_lane);
				part->clamp = (unsigned char)(st->clamp[k][lane] != 0);
				part->negate = (unsigned char)(st->negate[k][lane] != 0);
				st->span_factor[k][lane] = port_vsplat(st->factor[k][lane]);
				st->span_bias[k][lane] = port_vsplat(st->bias[k][lane]);
			}
		}
	}
	/* each half works out a product its outputs or its sum keep; the
	   lanes of the half that keeps none are worked out and never kept */
	st->need_ab = c_ab || c_sum || a_ab || a_sum;
	st->need_cd = c_cd || c_sum || a_cd || a_sum;
	st->need_sum = c_sum || a_sum;
	st->ab_dot = (rgb_out & 0x2000) != 0;
	st->cd_dot = (rgb_out & 0x1000) != 0;
	for (lane = 0; lane < 4; lane++)
	{
		DWORD out = lane < 3 ? rgb_out : alpha_out;
		unsigned mapping = lane < 3 ? c_map : a_map;
		st->mux[lane] = (out & 0x4000) ? -1 : 0;
		st->scale_bias[lane] = port_scale_bias[mapping];
		st->scale_factor[lane] = port_scale_factor[mapping];
		st->span_scale_bias[lane] = port_vsplat(port_scale_bias[mapping]);
		st->span_scale_factor[lane] = port_vsplat(port_scale_factor[mapping]);
	}
	st->muxes = ((rgb_out & 0x4000) && c_sum) || ((alpha_out & 0x4000) && a_sum);
	/* the writes in the stage's order (port_combiner_write_rgb, then
	   port_combiner_write's alpha): the last write of each lane of each
	   register decides, then one masked write for each register and
	   result */
	memset(from, -1, sizeof(from));
	if (c_ab)
		for (lane = 0; lane < 3; lane++)
			from[c_ab][lane] = PORT_PLAN_AB;
	if (c_cd)
		for (lane = 0; lane < 3; lane++)
			from[c_cd][lane] = PORT_PLAN_CD;
	if (c_sum)
		for (lane = 0; lane < 3; lane++)
			from[c_sum][lane] = PORT_PLAN_SUM;
	if ((rgb_out & 0x80000) && c_ab)
		from[c_ab][3] = PORT_PLAN_AB_BLUE;
	if ((rgb_out & 0x40000) && c_cd)
		from[c_cd][3] = PORT_PLAN_CD_BLUE;
	if (a_ab)
		from[a_ab][3] = PORT_PLAN_AB;
	if (a_cd)
		from[a_cd][3] = PORT_PLAN_CD;
	if (a_sum)
		from[a_sum][3] = PORT_PLAN_SUM;
	for (slot = 1; slot < 16; slot++)
		for (source = PORT_PLAN_AB; source <= PORT_PLAN_CD_BLUE; source++)
		{
			struct port_plan_write w;
			int any = 0;
			for (lane = 0; lane < 4; lane++)
			{
				w.lanes[lane] = from[slot][lane] == (signed char)source ? -1 : 0;
				any |= w.lanes[lane] != 0;
			}
			if (!any || st->writes >= 8)
				continue;
			w.slot = slot;
			w.source = source;
			st->write[st->writes++] = w;
		}
	/* the scaled products a write keeps */
	st->keep_ab = st->keep_cd = 0;
	for (lane = 0; lane < st->writes; lane++)
	{
		if (st->write[lane].source == PORT_PLAN_AB || st->write[lane].source == PORT_PLAN_AB_BLUE)
			st->keep_ab = 1;
		if (st->write[lane].source == PORT_PLAN_CD || st->write[lane].source == PORT_PLAN_CD_BLUE)
			st->keep_cd = 1;
	}
}

static void port_plan_final_of(struct port_plan_final_input *in, unsigned byte)
{
	unsigned reg = byte & 15, alpha = (byte >> 4) & 1;
	in->alpha = (unsigned char)alpha;
	in->invert = (unsigned char)((byte >> 5) & 1);
	in->slot = (unsigned char)(reg == PORT_REG_C0 ? PORT_PLAN_FINAL_C0 : reg == PORT_REG_C1 ? PORT_PLAN_FINAL_C1 : reg);
	in->kind = reg == PORT_REG_V1R0 ? (alpha ? PORT_PLAN_FINAL_ZERO : PORT_PLAN_FINAL_SUM) :
		reg == PORT_REG_EF ? (alpha ? PORT_PLAN_FINAL_ZERO : PORT_PLAN_FINAL_EF) : PORT_PLAN_FINAL_SLOT;
}

static void port_plan_readers_of(struct port_plan_level *l);
static void port_plan_known_of(struct port_plan_stage *st, port_vec const *r);
static void port_plan_final_known_of(struct port_pixel_plan *plan, port_vec const *r);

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

static void port_plan_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level)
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

static void port_plan_wide_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
static void port_plan_alike_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
int port_pixel_wide_mode(void);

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

/* 1 when a stage's texture has signed parts (port_sampler_signs) */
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
   product or bound ever makes, so graphics_raster.c, which finishes the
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
	t->most = spreads ? port_sampler_most(s) : 1;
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

/* a colour word as a vector */
static port_vec port_plan_color(DWORD word)
{
	float parts[4];
	port_word_color(word, parts);
	return port_vload(parts);
}

/* the program's constants, and what is made of them alone. Each band copies them
   into its slots when it starts on the draw (port_pixel_plan_band) */
static void port_plan_constants_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	D3DPIXELSHADERDEF const *def = &state->definition;
	int unique_c0 = (def->PSCombinerCount & 0x1000) != 0, unique_c1 = (def->PSCombinerCount & 0x10000) != 0;
	port_vec known[PORT_PLAN_SLOTS], *r = plan->constants;
	DWORD i;
	for (i = 0; i < plan->count; i++)
	{
		r[PORT_PLAN_C0(i)] = port_plan_color(def->PSConstant0[unique_c0 ? i : 0]);
		r[PORT_PLAN_C1(i)] = port_plan_color(def->PSConstant1[unique_c1 ? i : 0]);
	}
	r[PORT_PLAN_FINAL_C0] = port_plan_color(state->final_constants[0]);
	r[PORT_PLAN_FINAL_C1] = port_plan_color(state->final_constants[1]);
	memcpy(known, r, sizeof(known));
	known[PORT_REG_ZERO] = port_vsplat(0.0f);
	for (i = 0; i < plan->count; i++)
		port_plan_known_of(&plan->stages[i], known);
	port_plan_final_known_of(plan, known);
}

/* the registers (the slots below 16, a bit each) that the program names as an
   input */
static unsigned port_plan_registers_of(struct port_pixel_plan const *plan)
{
	unsigned named = plan->g_slot < 16 ? 1u << plan->g_slot : 0;
	DWORD i;
	int k, part;
	for (i = 0; i < plan->count; i++)
		for (k = 0; k < 4; k++)
			for (part = 0; part < 4; part++)
				if (plan->stages[i].span[k][part].slot < 16)
					named |= 1u << plan->stages[i].span[k][part].slot;
	for (k = 0; k < 6; k++)
		if (plan->final[k].kind == PORT_PLAN_FINAL_SLOT && plan->final[k].slot < 16)
			named |= 1u << plan->final[k].slot;
	return named;
}

/* the draw's pixel program, decoded */
static void port_plan_program_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	D3DPIXELSHADERDEF const *def = &state->definition;
	unsigned const flags = def->PSFinalCombinerInputsEFG & 0xff, g = (def->PSFinalCombinerInputsEFG >> 8) & 0xff;
	DWORD i;
	plan->count = def->PSCombinerCount & 0xff;
	if (plan->count > 8)
		plan->count = 8;
	plan->mux_msb = (def->PSCombinerCount & 0x100) != 0;
	for (i = 0; i < plan->count; i++)
		port_plan_stage_of(&plan->stages[i], def, i);
	port_plan_final_of(&plan->final[0], (def->PSFinalCombinerInputsEFG >> 24) & 0xff);
	port_plan_final_of(&plan->final[1], (def->PSFinalCombinerInputsEFG >> 16) & 0xff);
	port_plan_final_of(&plan->final[2], (def->PSFinalCombinerInputsABCD >> 24) & 0xff);
	port_plan_final_of(&plan->final[3], (def->PSFinalCombinerInputsABCD >> 16) & 0xff);
	port_plan_final_of(&plan->final[4], (def->PSFinalCombinerInputsABCD >> 8) & 0xff);
	port_plan_final_of(&plan->final[5], def->PSFinalCombinerInputsABCD & 0xff);
	plan->g_slot = (g & 15) == PORT_REG_C0 ? PORT_PLAN_FINAL_C0 : (g & 15) == PORT_REG_C1 ? PORT_PLAN_FINAL_C1 : g & 15;
	plan->g_lane = (g >> 4) & 1 ? 3 : 2;
	plan->g_invert = (g >> 5) & 1;
	plan->v1_invert = (flags & 0x40) != 0;
	plan->r0_invert = (flags & 0x20) != 0;
	plan->sum_clamp = (flags & 0x80) != 0;
	/* (nothing sets the fog's colour while a draw is drawn) */
	plan->fog_color = port_plan_color(port_pixel_fog_word() | 0xff000000u);
	port_plan_constants_of(plan, state);
	plan->span_zero = (port_plan_registers_of(plan) | 1u << PORT_REG_R0) &
		~((1u << PORT_REG_V0) | (1u << PORT_REG_V1) | (1u << PORT_REG_FOG) | (0xfu << PORT_REG_T0));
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
static void port_wide_band_begin(struct port_pixel_plan const *plan, unsigned band);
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

/* ---- the plan's texture reads: port_sample_lod's for a flat texture ---- */

/* port_texel_bytes' values, as a vector */
static inline __attribute__((always_inline)) port_vec port_plan_texel_bytes(struct port_sampler const *s, int kind,
	BYTE const *p)
{
	unsigned v;
	float g;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888:
	case PORT_TEXEL_XRGB8888:
	{
		port_vec out;
		v = p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
		out[0] = port_over_255[(v >> 16) & 0xff];
		out[1] = port_over_255[(v >> 8) & 0xff];
		out[2] = port_over_255[v & 0xff];
		out[3] = kind == PORT_TEXEL_XRGB8888 ? 1.0f : port_over_255[v >> 24];
		return out;
	}
	case PORT_TEXEL_ARGB4444:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_15[(v >> 8) & 15];
		out[1] = port_over_15[(v >> 4) & 15];
		out[2] = port_over_15[v & 15];
		out[3] = port_over_15[(v >> 12) & 15];
		return out;
	}
	case PORT_TEXEL_ARGB1555:
	case PORT_TEXEL_XRGB1555:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 10) & 31];
		out[1] = port_over_31[(v >> 5) & 31];
		out[2] = port_over_31[v & 31];
		out[3] = kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 1.0f : 0.0f;
		return out;
	}
	case PORT_TEXEL_RGB565:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 11) & 31];
		out[1] = port_over_63[(v >> 5) & 63];
		out[2] = port_over_31[v & 31];
		out[3] = 1.0f;
		return out;
	}
	case PORT_TEXEL_Y8:
	{
		port_vec out;
		g = port_over_255[p[0]];
		out[0] = out[1] = out[2] = g;
		out[3] = 1.0f;
		return out;
	}
	case PORT_TEXEL_AY8:
		return port_vsplat(port_over_255[p[0]]);
	case PORT_TEXEL_A8:
	{
		port_vec out = port_vsplat(1.0f);
		out[3] = port_over_255[p[0]];
		return out;
	}
	case PORT_TEXEL_A8Y8:
	{
		port_vec out;
		g = port_over_255[p[0]];
		out[0] = out[1] = out[2] = g;
		out[3] = port_over_255[p[1]];
		return out;
	}
	default:
	{
		float out[4];
		port_texel_bytes(s, p, out);
		return port_vload(out);
	}
	}
}

/* a block's palette from its two end colours (port_block_texel's
   arithmetic for each of the four indices), each index's colour in its own
   lines: the third and fourth colours two thirds and one third of the way,
   or with DXT1's first end not above its second, halfway and black with
   alpha 0. Out of line, so the block readers stay short. */
static __attribute__((noinline)) void port_plan_palette_of(struct port_plan_palette *p, int kind, unsigned c0,
	unsigned c1)
{
	unsigned a[3], b[3];
	port_565(c0, a);
	port_565(c1, b);
	p->colors[0][0] = port_over_255[a[0] & 255];
	p->colors[0][1] = port_over_255[a[1] & 255];
	p->colors[0][2] = port_over_255[a[2] & 255];
	p->colors[0][3] = port_over_255[255];
	p->colors[1][0] = port_over_255[b[0] & 255];
	p->colors[1][1] = port_over_255[b[1] & 255];
	p->colors[1][2] = port_over_255[b[2] & 255];
	p->colors[1][3] = port_over_255[255];
	if (kind != PORT_TEXEL_DXT1 || c0 > c1)
	{
		p->colors[2][0] = port_over_255[((2 * a[0] + b[0]) / 3) & 255];
		p->colors[2][1] = port_over_255[((2 * a[1] + b[1]) / 3) & 255];
		p->colors[2][2] = port_over_255[((2 * a[2] + b[2]) / 3) & 255];
		p->colors[2][3] = port_over_255[255];
		p->colors[3][0] = port_over_255[((a[0] + 2 * b[0]) / 3) & 255];
		p->colors[3][1] = port_over_255[((a[1] + 2 * b[1]) / 3) & 255];
		p->colors[3][2] = port_over_255[((a[2] + 2 * b[2]) / 3) & 255];
		p->colors[3][3] = port_over_255[255];
	}
	else
	{
		p->colors[2][0] = port_over_255[((a[0] + b[0]) / 2) & 255];
		p->colors[2][1] = port_over_255[((a[1] + b[1]) / 2) & 255];
		p->colors[2][2] = port_over_255[((a[2] + b[2]) / 2) & 255];
		p->colors[2][3] = port_over_255[255];
		p->colors[3][0] = port_over_255[0];
		p->colors[3][1] = port_over_255[0];
		p->colors[3][2] = port_over_255[0];
		p->colors[3][3] = port_over_255[0];
	}
	p->ends = c0 | (c1 << 16);
	p->valid = 1;
}

/* an interpolated alpha's eight values from its two end bytes, each code's
   value in its own line: six values a seventh apart, or four a fifth
   apart, then 0 and 255. Out of line, as the palette. */
static __attribute__((noinline)) void port_plan_alphas_of(struct port_plan_alphas *p, unsigned a0, unsigned a1)
{
	p->values[0] = port_over_255[a0 & 255];
	p->values[1] = port_over_255[a1 & 255];
	if (a0 > a1)
	{
		p->values[2] = port_over_255[((6 * a0 + a1) / 7) & 255];
		p->values[3] = port_over_255[((5 * a0 + 2 * a1) / 7) & 255];
		p->values[4] = port_over_255[((4 * a0 + 3 * a1) / 7) & 255];
		p->values[5] = port_over_255[((3 * a0 + 4 * a1) / 7) & 255];
		p->values[6] = port_over_255[((2 * a0 + 5 * a1) / 7) & 255];
		p->values[7] = port_over_255[((a0 + 6 * a1) / 7) & 255];
	}
	else
	{
		p->values[2] = port_over_255[((4 * a0 + a1) / 5) & 255];
		p->values[3] = port_over_255[((3 * a0 + 2 * a1) / 5) & 255];
		p->values[4] = port_over_255[((2 * a0 + 3 * a1) / 5) & 255];
		p->values[5] = port_over_255[((a0 + 4 * a1) / 5) & 255];
		p->values[6] = port_over_255[0];
		p->values[7] = port_over_255[255];
	}
	p->ends = a0 | (a1 << 8);
	p->valid = 1;
}

/* port_block_texel's values, as a vector, with the block's palette kept
   by the drawing thread (b: the thread's, stage: the stage read) */
static inline __attribute__((always_inline)) port_vec port_plan_block_texel(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, struct port_plan_band *b, DWORD stage, unsigned slots)
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned index = (colors[4 + (y & 3)] >> (2 * (x & 3))) & 3,
		slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1));
	struct port_plan_palette *p = &b->palettes[stage][slot];
	port_vec out;
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	out = p->colors[index];
	if (kind == PORT_TEXEL_DXT3)
	{
		unsigned nibble = (block[(y & 3) * 2 + (x & 3) / 2] >> (4 * (x & 1))) & 15;
		out[3] = port_over_255[(nibble * 17) & 255];
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* the texel's three bits from its row's 32-bit word, as
		   port_plan_block_quad reads them: row r's 12 bits start at bit 12r
		   of the index bytes, byte 3r / 2 less a half byte on an odd row,
		   and the word ends by the block's tenth byte at most (what is past
		   the six index bytes is the block's own, read and masked off) */
		unsigned a0 = block[0], a1 = block[1], row = y & 3;
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[3] = alphas->values[(word >> (3 * (x & 3))) & 7];
	}
	return out;
}

/* port_plan_block_texel's values at x, y and its three neighbours across
   and down (x + 1, y + 1) where all four lie in the same block (x and y
   not the last of their four): the block's ends, its palette and its alpha
   values looked at once, each texel's index and alpha read as
   port_plan_block_texel reads them */
static inline __attribute__((always_inline)) void port_plan_block_quad(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[4])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned shift = 2 * (x & 3), row0 = colors[4 + (y & 3)], row1 = colors[5 + (y & 3)];
	unsigned slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1));
	struct port_plan_palette *p = &b->palettes[stage][slot];
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	out[0] = p->colors[(row0 >> shift) & 3];
	out[1] = p->colors[(row0 >> (shift + 2)) & 3];
	out[2] = p->colors[(row1 >> shift) & 3];
	out[3] = p->colors[(row1 >> (shift + 2)) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		unsigned k;
		for (k = 0; k < 4; k++)
		{
			DWORD tx = x + (k & 1), ty = y + (k >> 1);
			unsigned nibble = (block[(ty & 3) * 2 + (tx & 3) / 2] >> (4 * (tx & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* the two rows' 24 bits of the index bytes from one 32-bit word (row
		   r's 12 bits start at bit 12r: byte 3r / 2, less a half byte on an
		   odd row; the word ends by the block's ninth byte at most): a
		   64-bit number from the six bytes is one the 32-bit host shifts in
		   pieces */
		unsigned a0 = block[0], a1 = block[1], row = y & 3, shift = 3 * (x & 3);
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[0][3] = alphas->values[(word >> shift) & 7];
		out[1][3] = alphas->values[(word >> (shift + 3)) & 7];
		out[2][3] = alphas->values[(word >> (shift + 12)) & 7];
		out[3][3] = alphas->values[(word >> (shift + 15)) & 7];
	}
}

/* port_plan_block_texel's values at x0 and x1 on rows y0 and y1 (out: x0
   y0, x1 y0, x0 y1, x1 y1), all four in one block (a level's edge, where
   the address modes bring them together): the block's ends, palette and
   alpha values looked at once, each texel's index and alpha read as
   port_plan_block_texel reads them */
static inline __attribute__((always_inline)) void port_plan_block_four(struct port_sampler const *s, int kind,
	DWORD x0, DWORD x1, DWORD y0, DWORD y1, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[4])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y0 / 4) * s->pitch + (x0 / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	DWORD tx[4], ty[4];
	unsigned slot = slots + (((x0 >> 2) & 1) | (((y0 >> 2) & 1) << 1)), k;
	struct port_plan_palette *p = &b->palettes[stage][slot];
	tx[0] = tx[2] = x0;
	tx[1] = tx[3] = x1;
	ty[0] = ty[1] = y0;
	ty[2] = ty[3] = y1;
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	for (k = 0; k < 4; k++)
		out[k] = p->colors[(colors[4 + (ty[k] & 3)] >> (2 * (tx[k] & 3))) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		for (k = 0; k < 4; k++)
		{
			unsigned nibble = (block[(ty[k] & 3) * 2 + (tx[k] & 3) / 2] >> (4 * (tx[k] & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		unsigned a0 = block[0], a1 = block[1];
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		for (k = 0; k < 4; k++)
		{
			unsigned bitpos = 3 * ((ty[k] & 3) * 4 + (tx[k] & 3));
			unsigned pair = block[2 + (bitpos >> 3)] | ((unsigned)block[3 + (bitpos >> 3)] << 8);
			out[k][3] = alphas->values[(pair >> (bitpos & 7)) & 7];
		}
	}
}

/* port_plan_block_texel's values at x, y and at its neighbour across (down
   0: x + 1, y) or down (down 1: x, y + 1), where both lie in the same
   block: the block's ends, its palette and its alpha values looked at
   once, each texel's index and alpha read as port_plan_block_texel reads
   them */
static inline __attribute__((always_inline)) void port_plan_block_pair(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, int down, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[2])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	DWORD tx[2], ty[2];
	unsigned slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1)), k;
	struct port_plan_palette *p = &b->palettes[stage][slot];
	tx[0] = x;
	ty[0] = y;
	tx[1] = x + (down ? 0 : 1);
	ty[1] = y + (down ? 1 : 0);
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	for (k = 0; k < 2; k++)
		out[k] = p->colors[(colors[4 + (ty[k] & 3)] >> (2 * (tx[k] & 3))) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		for (k = 0; k < 2; k++)
		{
			unsigned nibble = (block[(ty[k] & 3) * 2 + (tx[k] & 3) / 2] >> (4 * (tx[k] & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* both texels' three bits from the first one's row's 32-bit word
		   (port_plan_block_texel's): the second is three bits on across, or
		   twelve on down (the next row, below the block's last: the word
		   holds bits 0 to 27 of row r's start, so rows r and r + 1 both) */
		unsigned a0 = block[0], a1 = block[1], row = y & 3, shift = 3 * (x & 3);
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[0][3] = alphas->values[(word >> shift) & 7];
		out[1][3] = alphas->values[(word >> (shift + (down ? 12 : 3))) & 7];
	}
}

/* port_texel's values for a level of the plan's, its way of reading and
   its format given (constants in each reader below: a format of -1 is
   read by port_texel_bytes' own switch) */
/* ---- the 8888 texels' four parts at once ----

   port_plan_texel_bytes reads an 8888 texel's four bytes through
   port_over_255 a part at a time (red, green, blue and alpha: the word's
   bytes 2, 1, 0 and 3). Here the bytes become four whole numbers in one
   vector in the word's order (blue, green, red, alpha), and one four-lane
   division by 255 gives each part the table's value (port_bytes_four_exact:
   the same single-precision division of the same two numbers, with the
   SSE unit rounding to the nearest, which a level's bytes_four asks of the
   draw). A bilinear read weighs its texels a part a lane, so they are
   weighed in the word's order and the result is turned to the parts' order
   once (moves only). An XRGB texel's alpha is 1, as the table's reader
   gives it. */
/* one texel's word as its four parts' values, in the word's order */
static inline __attribute__((always_inline)) port_vec port_plan_bytes_four(BYTE const *p, int kind)
{
	__m128i const zero = _mm_setzero_si128();
	uint32_t v;
	port_vec out;
	memcpy(&v, p, sizeof(v));
	out = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)v), zero),
		zero)), _mm_set1_ps(255.0f));
	if (kind == PORT_TEXEL_XRGB8888)
		out[3] = 1.0f;
	return out;
}

/* two texels side by side in memory (x and x + 1 of a row), each in the
   word's order */
static inline __attribute__((always_inline)) void port_plan_bytes_pair(BYTE const *p, int kind, port_vec *first,
	port_vec *second)
{
	__m128i const zero = _mm_setzero_si128();
	__m128i words = _mm_unpacklo_epi8(_mm_loadl_epi64((__m128i const *)p), zero);
	__m128 const scale = _mm_set1_ps(255.0f);
	*first = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpacklo_epi16(words, zero)), scale);
	*second = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpackhi_epi16(words, zero)), scale);
	if (kind == PORT_TEXEL_XRGB8888)
	{
		(*first)[3] = 1.0f;
		(*second)[3] = 1.0f;
	}
}

/* a vector in the word's order (blue, green, red, alpha) in the parts'
   order (red, green, blue, alpha) */
static inline __attribute__((always_inline)) port_vec port_plan_bytes_turn(port_vec v)
{
	return __builtin_shufflevector(v, v, 2, 1, 0, 3);
}

static inline __attribute__((always_inline)) port_vec port_plan_fetch(struct port_plan_level const *l, int read,
	int kind, DWORD x, DWORD y, struct port_plan_band *b, DWORD stage)
{
	switch (read)
	{
	case PORT_PLAN_READ_ROWS:
		return port_plan_texel_bytes(&l->s, kind < 0 ? l->s.kind : kind, l->s.bits + (y * l->s.pitch + x * l->s.bytes));
	case PORT_PLAN_READ_SWIZZLED:
	{
		DWORD offset = port_plan_spread(x & l->swizzle_mask) | (port_plan_spread(y & l->swizzle_mask) << 1);
		if (l->swizzle_extra == 1)
			offset |= (x >> l->swizzle_common) << l->swizzle_out;
		else if (l->swizzle_extra == 2)
			offset |= (y >> l->swizzle_common) << l->swizzle_out;
		return port_plan_texel_bytes(&l->s, kind < 0 ? l->s.kind : kind, l->s.bits + offset * l->s.bytes);
	}
	case PORT_PLAN_READ_BLOCKS:
		return port_plan_block_texel(&l->s, kind < 0 ? l->s.kind : kind, x, y, b, stage, l->slots);
	default:
	{
		float out[4];
		port_texel(&l->s, x, y, out);
		return port_vload(out);
	}
	}
}

/* port_texel_at's */
static inline __attribute__((always_inline)) port_vec port_plan_texel_at(struct port_plan_level const *l, int read,
	int kind, long i, long j, struct port_plan_band *b, DWORD stage)
{
	DWORD x, y;
	if (!port_address(l->s.address_u, i, l->s.width, &x) || !port_address(l->s.address_v, j, l->s.height, &y))
		return l->border;
	return port_plan_fetch(l, read, kind, x, y, b, stage);
}

/* port_sample's nearest texel */
static inline __attribute__((always_inline)) port_vec port_plan_point_of(struct port_plan_level const *l, float u,
	float v, struct port_plan_band *b, DWORD stage, int read, int kind)
{
	/* as in port_plan_bilinear_of, above 0 the truncation is the floor */
	long i = u > 0.0f && u < 8388608.0f ? (long)u : port_texel_whole(port_floorf(u));
	long j = v > 0.0f && v < 8388608.0f ? (long)v : port_texel_whole(port_floorf(v));
	return port_plan_texel_at(l, read, kind, i, j, b, stage);
}

/* port_sample's four texels weighed. Where all four lie inside the level
   (i and i + 1 below the width, j and j + 1 below the height) the address
   modes give each coordinate back as it is (port_address' first step), so
   they are read without them */
static inline __attribute__((always_inline)) port_vec port_plan_bilinear_of(struct port_plan_level const *l, float u,
	float v, struct port_plan_band *bb, DWORD stage, int read, int kind)
{
	float fu = u - 0.5f, fv = v - 0.5f, iu, iv, a, b;
	long i, j;
	port_vec t00, t10, t01, t11, top, bottom;
	/* above 0 and below 2^23 port_floorf gives the truncation, so the whole
	   number comes from the one conversion (the same number port_floorf's
	   float converts back to), and the texel's place need not wait for the
	   float */
	if (fu > 0.0f && fu < 8388608.0f)
	{
		i = (long)fu;
		iu = (float)i;
	}
	else
	{
		iu = port_floorf(fu);
		i = port_texel_whole(iu);
	}
	if (fv > 0.0f && fv < 8388608.0f)
	{
		j = (long)fv;
		iv = (float)j;
	}
	else
	{
		iv = port_floorf(fv);
		j = port_texel_whole(iv);
	}
	a = fu - iu;
	b = fv - iv;
	/* a coordinate the wrap mode brings back into a level whose size is a
	   power of two (port_address: its low bits) with its neighbour after it
	   (not the level's last texel), for weights that are numbers: the four
	   texels are side by side there, and are read as inside the level
	   (below), not each through the address modes as at the edge. They are
	   the same four texels, weighed with the same steps: the edge's sums
	   and the lines below' are one, the texel values finite and never -0,
	   and with the weights numbers every step has numbers */
	if (a == a && b == b)
	{
		if (l->s.address_u == 1 && !(l->s.width & (l->s.width - 1)))
			i = (long)((DWORD)i & (l->s.width - 1));
		if (l->s.address_v == 1 && !(l->s.height & (l->s.height - 1)))
			j = (long)((DWORD)j & (l->s.height - 1));
	}
	if ((unsigned long)i < l->s.width - 1 && (unsigned long)j < l->s.height - 1)
	{
		DWORD x = (DWORD)i, y = (DWORD)j;
		/* four texels of one block read together */
		if (read == PORT_PLAN_READ_BLOCKS && kind >= 0 && (x & 3) != 3 && (y & 3) != 3)
		{
			port_vec quad[4];
			port_plan_block_quad(&l->s, kind, x, y, bb, stage, l->slots, quad);
			t00 = quad[0];
			if (a == 0.0f || b == 0.0f)
			{
				if (a == 0.0f)
				{
					if (b == 0.0f)
						return t00;
					return t00 + (quad[2] - t00) * port_vsplat(b);
				}
				return t00 + (quad[1] - t00) * port_vsplat(a);
			}
			top = t00 + (quad[1] - t00) * port_vsplat(a);
			bottom = quad[2] + (quad[3] - quad[2]) * port_vsplat(a);
			return top + (bottom - top) * port_vsplat(b);
		}
		/* four texels across two blocks (x or y, not both, the last of its
		   four) read as two pairs, each pair in one block; the texels the
		   weights leave out are not read, and the sums are the lines below'
		   own (the same values, the same steps) */
		if (read == PORT_PLAN_READ_BLOCKS && kind >= 0 && ((x & 3) != 3 || (y & 3) != 3))
		{
			port_vec pair[2];
			if ((x & 3) != 3)
			{
				/* y the last of its four: each row's two texels in one block */
				port_plan_block_pair(&l->s, kind, x, y, 0, bb, stage, l->slots, pair);
				t00 = pair[0];
				t10 = pair[1];
				if (b == 0.0f)
					return a == 0.0f ? t00 : t00 + (t10 - t00) * port_vsplat(a);
				port_plan_block_pair(&l->s, kind, x, y + 1, 0, bb, stage, l->slots, pair);
				t01 = pair[0];
				t11 = pair[1];
				if (a == 0.0f)
					return t00 + (t01 - t00) * port_vsplat(b);
			}
			else
			{
				/* x the last of its four: each column's two texels in one block */
				port_plan_block_pair(&l->s, kind, x, y, 1, bb, stage, l->slots, pair);
				t00 = pair[0];
				t01 = pair[1];
				if (a == 0.0f)
					return b == 0.0f ? t00 : t00 + (t01 - t00) * port_vsplat(b);
				port_plan_block_pair(&l->s, kind, x + 1, y, 1, bb, stage, l->slots, pair);
				t10 = pair[0];
				t11 = pair[1];
				if (b == 0.0f)
					return t00 + (t10 - t00) * port_vsplat(a);
			}
			top = t00 + (t10 - t00) * port_vsplat(a);
			bottom = t01 + (t11 - t01) * port_vsplat(a);
			return top + (bottom - top) * port_vsplat(b);
		}
		/* an 8888 level in rows: a row's two texels in one read and each
		   texel's parts at once (above port_plan_bytes_four), weighed in
		   the word's order with the lines below' steps, then turned */
		if (read == PORT_PLAN_READ_ROWS && (kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) &&
			l->bytes_four)
		{
			BYTE const *row = l->s.bits + (y * l->s.pitch + x * l->s.bytes);
			if (a == 0.0f || b == 0.0f)
			{
				if (a == 0.0f)
				{
					t00 = port_plan_bytes_four(row, kind);
					if (b == 0.0f)
						return port_plan_bytes_turn(t00);
					t01 = port_plan_bytes_four(row + l->s.pitch, kind);
					return port_plan_bytes_turn(t00 + (t01 - t00) * port_vsplat(b));
				}
				port_plan_bytes_pair(row, kind, &t00, &t10);
				return port_plan_bytes_turn(t00 + (t10 - t00) * port_vsplat(a));
			}
			port_plan_bytes_pair(row, kind, &t00, &t10);
			port_plan_bytes_pair(row + l->s.pitch, kind, &t01, &t11);
			top = t00 + (t10 - t00) * port_vsplat(a);
			bottom = t01 + (t11 - t01) * port_vsplat(a);
			return port_plan_bytes_turn(top + (bottom - top) * port_vsplat(b));
		}
		/* a swizzled level's four offsets from each column's and each row's
		   spread bits, made once (port_plan_fetch makes both for each
		   texel); an 8888 level's texels each read with its parts at once
		   (above port_plan_bytes_four), weighed in the word's order, then
		   turned */
		if (read == PORT_PLAN_READ_SWIZZLED && kind >= 0 &&
			(kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) && l->bytes_four)
		{
			DWORD mask = l->swizzle_mask, bytes = l->s.bytes;
			DWORD sx0 = port_plan_spread(x & mask), sx1 = port_plan_spread((x + 1) & mask);
			DWORD sy0 = port_plan_spread(y & mask) << 1, sy1 = port_plan_spread((y + 1) & mask) << 1;
			BYTE const *bits = l->s.bits;
			if (l->swizzle_extra == 1)
			{
				sx0 |= (x >> l->swizzle_common) << l->swizzle_out;
				sx1 |= ((x + 1) >> l->swizzle_common) << l->swizzle_out;
			}
			else if (l->swizzle_extra == 2)
			{
				sy0 |= (y >> l->swizzle_common) << l->swizzle_out;
				sy1 |= ((y + 1) >> l->swizzle_common) << l->swizzle_out;
			}
			t00 = port_plan_bytes_four(bits + (sx0 | sy0) * bytes, kind);
			if (a == 0.0f || b == 0.0f)
			{
				if (a == 0.0f)
				{
					if (b == 0.0f)
						return port_plan_bytes_turn(t00);
					t01 = port_plan_bytes_four(bits + (sx0 | sy1) * bytes, kind);
					return port_plan_bytes_turn(t00 + (t01 - t00) * port_vsplat(b));
				}
				t10 = port_plan_bytes_four(bits + (sx1 | sy0) * bytes, kind);
				return port_plan_bytes_turn(t00 + (t10 - t00) * port_vsplat(a));
			}
			t10 = port_plan_bytes_four(bits + (sx1 | sy0) * bytes, kind);
			t01 = port_plan_bytes_four(bits + (sx0 | sy1) * bytes, kind);
			t11 = port_plan_bytes_four(bits + (sx1 | sy1) * bytes, kind);
			top = t00 + (t10 - t00) * port_vsplat(a);
			bottom = t01 + (t11 - t01) * port_vsplat(a);
			return port_plan_bytes_turn(top + (bottom - top) * port_vsplat(b));
		}
		if (read == PORT_PLAN_READ_SWIZZLED && kind >= 0)
		{
			DWORD mask = l->swizzle_mask, bytes = l->s.bytes;
			DWORD sx0 = port_plan_spread(x & mask), sx1 = port_plan_spread((x + 1) & mask);
			DWORD sy0 = port_plan_spread(y & mask) << 1, sy1 = port_plan_spread((y + 1) & mask) << 1;
			BYTE const *bits = l->s.bits;
			if (l->swizzle_extra == 1)
			{
				sx0 |= (x >> l->swizzle_common) << l->swizzle_out;
				sx1 |= ((x + 1) >> l->swizzle_common) << l->swizzle_out;
			}
			else if (l->swizzle_extra == 2)
			{
				sy0 |= (y >> l->swizzle_common) << l->swizzle_out;
				sy1 |= ((y + 1) >> l->swizzle_common) << l->swizzle_out;
			}
			t00 = port_plan_texel_bytes(&l->s, kind, bits + (sx0 | sy0) * bytes);
			if (a == 0.0f || b == 0.0f)
			{
				if (a == 0.0f)
				{
					if (b == 0.0f)
						return t00;
					t01 = port_plan_texel_bytes(&l->s, kind, bits + (sx0 | sy1) * bytes);
					return t00 + (t01 - t00) * port_vsplat(b);
				}
				t10 = port_plan_texel_bytes(&l->s, kind, bits + (sx1 | sy0) * bytes);
				return t00 + (t10 - t00) * port_vsplat(a);
			}
			t10 = port_plan_texel_bytes(&l->s, kind, bits + (sx1 | sy0) * bytes);
			t01 = port_plan_texel_bytes(&l->s, kind, bits + (sx0 | sy1) * bytes);
			t11 = port_plan_texel_bytes(&l->s, kind, bits + (sx1 | sy1) * bytes);
			top = t00 + (t10 - t00) * port_vsplat(a);
			bottom = t01 + (t11 - t01) * port_vsplat(a);
			return top + (bottom - top) * port_vsplat(b);
		}
		t00 = port_plan_fetch(l, read, kind, x, y, bb, stage);
		/* a weight of 0 on a coordinate that falls on a texel. The byte and
		   block readers give finite values, so (t10 - t00) * 0 is a zero and
		   t00 plus a zero is t00 (t00 is never -0): the texels the weight
		   leaves out change nothing */
		if (read != PORT_PLAN_READ_TEXEL && kind >= 0 && (a == 0.0f || b == 0.0f))
		{
			if (a == 0.0f)
			{
				if (b == 0.0f)
					return t00;
				t01 = port_plan_fetch(l, read, kind, x, y + 1, bb, stage);
				return t00 + (t01 - t00) * port_vsplat(b);
			}
			t10 = port_plan_fetch(l, read, kind, x + 1, y, bb, stage);
			return t00 + (t10 - t00) * port_vsplat(a);
		}
		t10 = port_plan_fetch(l, read, kind, x + 1, y, bb, stage);
		t01 = port_plan_fetch(l, read, kind, x, y + 1, bb, stage);
		t11 = port_plan_fetch(l, read, kind, x + 1, y + 1, bb, stage);
	}
	else
	{
		/* at a level's edge each column's and each row's address taken once
		   (port_plan_texel_at takes both for each texel), a texel whose
		   column or row the border mode leaves out being the border colour as
		   there; four texels the modes bring into one block read together.
		   The same texels, weighed below */
		DWORD x0 = 0, x1 = 0, y0 = 0, y1 = 0;
		int in_x0 = port_address(l->s.address_u, i, l->s.width, &x0);
		int in_x1 = port_address(l->s.address_u, i + 1, l->s.width, &x1);
		int in_y0 = port_address(l->s.address_v, j, l->s.height, &y0);
		int in_y1 = port_address(l->s.address_v, j + 1, l->s.height, &y1);
		if (read == PORT_PLAN_READ_BLOCKS && kind >= 0 && in_x0 && in_x1 && in_y0 && in_y1 &&
			(x0 >> 2) == (x1 >> 2) && (y0 >> 2) == (y1 >> 2))
		{
			port_vec four[4];
			port_plan_block_four(&l->s, kind, x0, x1, y0, y1, bb, stage, l->slots, four);
			t00 = four[0];
			t10 = four[1];
			t01 = four[2];
			t11 = four[3];
		}
		else
		{
			t00 = in_x0 && in_y0 ? port_plan_fetch(l, read, kind, x0, y0, bb, stage) : l->border;
			t10 = in_x1 && in_y0 ? port_plan_fetch(l, read, kind, x1, y0, bb, stage) : l->border;
			t01 = in_x0 && in_y1 ? port_plan_fetch(l, read, kind, x0, y1, bb, stage) : l->border;
			t11 = in_x1 && in_y1 ? port_plan_fetch(l, read, kind, x1, y1, bb, stage) : l->border;
		}
	}
	top = t00 + (t10 - t00) * port_vsplat(a);
	bottom = t01 + (t11 - t01) * port_vsplat(a);
	return top + (bottom - top) * port_vsplat(b);
}

#define PORT_PLAN_READERS(name, read, kind) \
	static port_vec port_plan_point_##name(struct port_plan_level const *l, float u, float v, struct port_plan_band *b, \
		DWORD stage) \
	{ \
		return port_plan_point_of(l, u, v, b, stage, read, kind); \
	} \
	static port_vec port_plan_bilinear_##name(struct port_plan_level const *l, float u, float v, \
		struct port_plan_band *b, DWORD stage) \
	{ \
		return port_plan_bilinear_of(l, u, v, b, stage, read, kind); \
	}

PORT_PLAN_READERS(rows_argb8888, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB8888)
PORT_PLAN_READERS(rows_xrgb8888, PORT_PLAN_READ_ROWS, PORT_TEXEL_XRGB8888)
PORT_PLAN_READERS(rows_argb4444, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB4444)
PORT_PLAN_READERS(rows_argb1555, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB1555)
PORT_PLAN_READERS(rows_xrgb1555, PORT_PLAN_READ_ROWS, PORT_TEXEL_XRGB1555)
PORT_PLAN_READERS(rows_rgb565, PORT_PLAN_READ_ROWS, PORT_TEXEL_RGB565)
PORT_PLAN_READERS(rows_y8, PORT_PLAN_READ_ROWS, PORT_TEXEL_Y8)
PORT_PLAN_READERS(rows_ay8, PORT_PLAN_READ_ROWS, PORT_TEXEL_AY8)
PORT_PLAN_READERS(rows_a8, PORT_PLAN_READ_ROWS, PORT_TEXEL_A8)
PORT_PLAN_READERS(rows_a8y8, PORT_PLAN_READ_ROWS, PORT_TEXEL_A8Y8)
PORT_PLAN_READERS(rows_other, PORT_PLAN_READ_ROWS, -1)
PORT_PLAN_READERS(swizzled_argb8888, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB8888)
PORT_PLAN_READERS(swizzled_xrgb8888, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_XRGB8888)
PORT_PLAN_READERS(swizzled_argb4444, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB4444)
PORT_PLAN_READERS(swizzled_argb1555, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB1555)
PORT_PLAN_READERS(swizzled_xrgb1555, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_XRGB1555)
PORT_PLAN_READERS(swizzled_rgb565, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_RGB565)
PORT_PLAN_READERS(swizzled_y8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_Y8)
PORT_PLAN_READERS(swizzled_ay8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_AY8)
PORT_PLAN_READERS(swizzled_a8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_A8)
PORT_PLAN_READERS(swizzled_a8y8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_A8Y8)
PORT_PLAN_READERS(swizzled_other, PORT_PLAN_READ_SWIZZLED, -1)
PORT_PLAN_READERS(blocks_dxt1, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT1)
PORT_PLAN_READERS(blocks_dxt3, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT3)
PORT_PLAN_READERS(blocks_dxt5, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT5)
PORT_PLAN_READERS(texel, PORT_PLAN_READ_TEXEL, -1)

/* the level's two readers (port_texel_kind's kinds below the blocks, in
   their order; the palette and depth kinds through port_texel_bytes'
   switch) */
static void port_plan_readers_of(struct port_plan_level *l)
{
	static port_plan_reader const rows[2][PORT_TEXEL_DXT1] = {
		{ port_plan_point_rows_other, port_plan_point_rows_argb8888, port_plan_point_rows_xrgb8888,
		  port_plan_point_rows_argb4444, port_plan_point_rows_argb1555, port_plan_point_rows_xrgb1555,
		  port_plan_point_rows_rgb565, port_plan_point_rows_y8, port_plan_point_rows_ay8, port_plan_point_rows_a8,
		  port_plan_point_rows_a8y8, port_plan_point_rows_other, port_plan_point_rows_other },
		{ port_plan_bilinear_rows_other, port_plan_bilinear_rows_argb8888, port_plan_bilinear_rows_xrgb8888,
		  port_plan_bilinear_rows_argb4444, port_plan_bilinear_rows_argb1555, port_plan_bilinear_rows_xrgb1555,
		  port_plan_bilinear_rows_rgb565, port_plan_bilinear_rows_y8, port_plan_bilinear_rows_ay8,
		  port_plan_bilinear_rows_a8, port_plan_bilinear_rows_a8y8, port_plan_bilinear_rows_other,
		  port_plan_bilinear_rows_other } };
	static port_plan_reader const swizzled[2][PORT_TEXEL_DXT1] = {
		{ port_plan_point_swizzled_other, port_plan_point_swizzled_argb8888, port_plan_point_swizzled_xrgb8888,
		  port_plan_point_swizzled_argb4444, port_plan_point_swizzled_argb1555, port_plan_point_swizzled_xrgb1555,
		  port_plan_point_swizzled_rgb565, port_plan_point_swizzled_y8, port_plan_point_swizzled_ay8,
		  port_plan_point_swizzled_a8, port_plan_point_swizzled_a8y8, port_plan_point_swizzled_other,
		  port_plan_point_swizzled_other },
		{ port_plan_bilinear_swizzled_other, port_plan_bilinear_swizzled_argb8888,
		  port_plan_bilinear_swizzled_xrgb8888, port_plan_bilinear_swizzled_argb4444,
		  port_plan_bilinear_swizzled_argb1555, port_plan_bilinear_swizzled_xrgb1555,
		  port_plan_bilinear_swizzled_rgb565, port_plan_bilinear_swizzled_y8, port_plan_bilinear_swizzled_ay8,
		  port_plan_bilinear_swizzled_a8, port_plan_bilinear_swizzled_a8y8, port_plan_bilinear_swizzled_other,
		  port_plan_bilinear_swizzled_other } };
	int kind = l->s.kind;
	/* the 8888 texels' parts at once (port_plan_bytes_four), where the
	   table's values come out of the SSE unit's division and the draw's
	   unit rounds to the nearest (its control word is the one the plan
	   begins in and the bands draw in) */
	l->bytes_four = port_bytes_four_exact && !(_mm_getcsr() & 0x6000) &&
		(kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) && l->s.bytes == 4 &&
		(l->read == PORT_PLAN_READ_ROWS || l->read == PORT_PLAN_READ_SWIZZLED);
	switch (l->read)
	{
	case PORT_PLAN_READ_ROWS:
	case PORT_PLAN_READ_SWIZZLED:
	{
		port_plan_reader const (*table)[PORT_TEXEL_DXT1] = l->read == PORT_PLAN_READ_ROWS ? rows : swizzled;
		int at = kind > 0 && kind < PORT_TEXEL_P8 ? kind : 0;
		l->point = table[0][at];
		l->bilinear = table[1][at];
		return;
	}
	case PORT_PLAN_READ_BLOCKS:
		l->point = kind == PORT_TEXEL_DXT1 ? port_plan_point_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ?
			port_plan_point_blocks_dxt3 : port_plan_point_blocks_dxt5;
		l->bilinear = kind == PORT_TEXEL_DXT1 ? port_plan_bilinear_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ?
			port_plan_bilinear_blocks_dxt3 : port_plan_bilinear_blocks_dxt5;
		return;
	default:
		l->point = port_plan_point_texel;
		l->bilinear = port_plan_bilinear_texel;
		return;
	}
}

/* port_sample's */
static inline __attribute__((always_inline)) port_vec port_plan_sample(struct port_plan_level const *l, float u,
	float v, int linear, struct port_plan_band *bb, DWORD stage)
{
	return linear ? l->bilinear(l, u, v, bb, stage) : l->point(l, u, v, bb, stage);
}

/* port_sample_lod's for a flat texture (no cube map: the first face, no
   face offset) */
static inline __attribute__((always_inline)) port_vec port_plan_sample_levels(struct port_pixel_state const *state,
	struct port_plan_level const *levels, float u, float v, float lod, struct port_plan_band *bb, DWORD stage)
{
	struct port_plan_level const *l = &levels[0];
	struct port_sampler const *s = &l->s;
	if (!(lod > 0.0f))
	{
		if (!s->linear)
		{
			u *= l->width;
			v *= l->height;
		}
		return port_plan_sample(l, u, v, s->mag_filter == D3DTEXF_LINEAR, bb, stage);
	}
	{
		int linear = s->min_filter == D3DTEXF_LINEAR;
		DWORD first = (DWORD)lod;
		float part = lod - (float)first;
		port_vec out;
		if (first >= s->mip_levels)
		{
			first = s->mip_levels - 1;
			part = 0.0f;
		}
		if (s->mip_filter != D3DTEXF_LINEAR || first + 1 >= s->mip_levels)
			part = 0.0f;
		l = &levels[first];
		if (s->linear)
			out = port_plan_sample(l, u, v, linear, bb, stage);
		else
			out = port_plan_sample(l, u * l->width, v * l->height, linear, bb, stage);
		if (part > 0.0f)
		{
			struct port_plan_level const *n = &levels[first + 1];
			port_vec next = port_plan_sample(n, u * n->width, v * n->height, linear, bb, stage);
			out = out + (next - out) * port_vsplat(part);
			state->counts->mip_weighed++;
		}
		return out;
	}
}

static inline __attribute__((always_inline)) port_vec port_plan_sample_lod(struct port_pixel_state const *state,
	struct port_plan_texture const *t, float u, float v, float lod, struct port_plan_band *bb, DWORD stage)
{
	return port_plan_sample_levels(state, t->level, u, v, lod, bb, stage);
}

/* a flat stage's read, or the mean of its reads (port_sample_flat's steps
   through the plan's levels) */
static __attribute__((noinline)) port_vec port_plan_sample_spread(struct port_pixel_state const *state,
	struct port_plan_texture const *t, float u, float v, struct port_plan_band *bb, DWORD stage)
{
	float lod, step[2];
	unsigned count = port_spread_of(state, stage, t->numbers, t->most, &lod, step), i;
	port_vec first = port_plan_sample_levels(state, t->level, u + step[0] * port_spread_at[0][count],
		v + step[1] * port_spread_at[0][count], lod, bb, stage), sum = port_vsplat(0.0f);
	if (count < 2)
		return first;
	for (i = 1; i < count; i++)
		sum = sum + (port_plan_sample_levels(state, t->level, u + step[0] * port_spread_at[i][count],
			v + step[1] * port_spread_at[i][count], lod, bb, stage) - first);
	return first + sum * port_vsplat(port_spread_over[count]);
}

/* ---- a cube map's place and level of detail in the plan: graphics_lod.h's
   cube_place and cube_rho with their products side by side, a product a
   lane: each lane takes the steps the scalar code takes, on the same
   numbers in the same order (a lane that repeats another's product gives
   the same bits) ---- */

#pragma STDC FP_CONTRACT OFF

/* port_lodc_cube_place's: the two products in one */
static inline __attribute__((always_inline)) void port_plan_cube_place(float const d[3], float *index, float *u,
	float *v, int *valid)
{
	struct port_lodc_face face;
	float parts[3];
	port_vec place;
	port_lodc_face_of(d, &face);
	port_lodc_face_parts(&face, d, parts);
	*index = face.is_x ? (face.plus_x ? 0.0f : 1.0f) : face.is_y ? (face.plus_y ? 2.0f : 3.0f) :
		(face.plus_z ? 4.0f : 5.0f);
	place = ((port_vec){ parts[0], parts[1], parts[0], parts[1] } * port_vsplat(1.0f / face.safe) + port_vsplat(1.0f)) *
		port_vsplat(0.5f);
	*u = place[0];
	*v = place[1];
	*valid = face.valid;
}

/* port_lodc_cube_rho's (point: the stage's coordinates at the pixel and
   their changes in x and in y, as port_lodc_lookup_rho's mode 3 reads
   them): the place's two products in one, the four changes in texels
   (x's across and down, then y's) in one more */
static float port_plan_cube_rho(float const point[3][4], float width, float height)
{
	struct port_lodc_face face;
	float parts[3], change[2][3];
	port_vec over, place, across, along, half, texels;
	port_lodc_face_of(point[0], &face);
	port_lodc_face_parts(&face, point[0], parts);
	port_lodc_face_parts(&face, point[1], change[0]);
	port_lodc_face_parts(&face, point[2], change[1]);
	over = port_vsplat(1.0f / face.safe);
	place = (port_vec){ parts[0], parts[1], parts[0], parts[1] } * over;
	across = (port_vec){ change[0][0], change[0][1], change[1][0], change[1][1] };
	along = (port_vec){ change[0][2], change[0][2], change[1][2], change[1][2] };
	half = (port_vec){ width * 0.5f, height * 0.5f, width * 0.5f, height * 0.5f };
	texels = ((across - place * along) * over) * half;
	return port_lodc_rho(texels[0], texels[1], texels[2], texels[3]);
}

/* port_lookup_lod_with's for mode 3 (its counts too), from the rho and
   the half logarithm port_pixel_plan_lods_at left at the pixel (it works
   them out whenever it sets the point) */
static float port_plan_cube_lod(struct port_pixel_state const *state, struct port_plan_band const *bb, DWORD stage,
	float const numbers[8])
{
	float lod;
	if (!state->point_set)
		return 0.0f;
	lod = port_stage_lod(bb->cube_rho[stage], bb->cube_half[stage], numbers);
	if (lod > 0.0f && !port_level_free(&state->samplers[stage]))
	{
		state->counts->lookups_minified++;
		if (lod > 0.25f)
			state->counts->lookups_past_level0++;
	}
	return lod;
}

#pragma STDC FP_CONTRACT DEFAULT

/* port_sample_cube's, through the face's levels (a face number past the
   sixth, which the place never gives, through port_sample_cube itself) */
static void port_plan_cube(struct port_pixel_state const *state, struct port_plan_texture const *pt, DWORD stage,
	float const direction[3], float lod, struct port_plan_band *bb, float out[4])
{
	float index, u, v;
	int valid;
	port_vec got;
	/* port_lodc_cube_place's steps, its products side by side */
	port_plan_cube_place(direction, &index, &u, &v, &valid);
	if (!valid)
	{
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		return;
	}
	if ((DWORD)index >= 6)
	{
		port_sample_cube(state, stage, direction, lod, out);
		return;
	}
	got = port_plan_sample_levels(state, pt->faces[(DWORD)index], u, v, lod, bb, stage);
	memcpy(out, &got, 4 * sizeof(float));
	state->counts->cube_lookups++;
}

/* port_plan_textures for a draw whose stages are all flat textures through
   the plan's reads (plan->flat): each stage's mode 1 path alone, the same
   steps (the coordinates over q unless q is 1, the read at the stage's
   level of detail), without the loop's switch, its tests and its frame */
static void port_plan_textures_flat(struct port_pixel_plan const *plan, struct port_plan_band *bb,
	struct port_pixel_state const *state, float const texture[4][4], port_vec *r)
{
	DWORD u;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		float q = texture[stage][3] != 0.0f ? texture[stage][3] : 1.0f;
		float tu = texture[stage][0], tv = texture[stage][1];
		if (q != 1.0f)
		{
			float over = 1.0f / q;
			tu *= over;
			tv *= over;
		}
		if (plan->textures[stage].most > 1)
			r[PORT_REG_T0 + stage] = port_plan_sample_spread(state, &plan->textures[stage], tu, tv, bb, stage);
		else
			r[PORT_REG_T0 + stage] = port_plan_sample_lod(state, &plan->textures[stage], tu, tv, state->lods[stage], bb,
				stage);
	}
}

/* the texture stages (port_pixel_shade's), into the registers */
static void port_plan_textures(struct port_pixel_plan const *plan, struct port_plan_band *bb,
	struct port_pixel_state const *state, float const texture[4][4], port_vec *r)
{
	float dots[PORT_TEXTURE_STAGES] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float vectors[PORT_TEXTURE_STAGES][3];
	DWORD stage, u;
	int c;
	if (plan->looks_up)
		memset(vectors, 0, sizeof(vectors));
	for (u = 0; u < plan->used_count; u++)
	{
		struct port_sampler const *s;
		stage = plan->used[u];
		s = &state->samplers[stage];
		struct port_plan_texture const *pt = &plan->textures[stage];
		DWORD mode = state->texture_modes[stage];
		float t[4];
		memcpy(t, &r[PORT_REG_T0 + stage], sizeof(t));
		switch (mode)
		{
		case 1:
			if (s->on)
			{
				float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else if (pt->fast)
				{
					/* a product with 1 gives back what it multiplies, whatever
					   its value, so a q of 1 skips it */
					float tu = texture[stage][0], tv = texture[stage][1];
					if (over != 1.0f)
					{
						tu *= over;
						tv *= over;
					}
					r[PORT_REG_T0 + stage] = pt->most > 1 ? port_plan_sample_spread(state, pt, tu, tv, bb, stage) :
						port_plan_sample_lod(state, pt, tu, tv, state->lods[stage], bb, stage);
					continue;
				}
				else
					port_sample_flat(state, s, stage, texture[stage][0] * over, texture[stage][1] * over, t);
			}
			break;
		case 2:
			if (s->on)
			{
				float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else
					port_sample_volume(state, s, texture[stage][0] * over, texture[stage][1] * over, texture[stage][2] * over,
						state->lods[stage], t);
			}
			break;
		case 3:
			if (s->on)
			{
				/* port_lookup_lod_with's steps for mode 3, rho and its
				   logarithm from port_pixel_plan_lods_at */
				float lod = port_plan_cube_lod(state, bb, stage, pt->numbers);
				if (pt->cube_fast)
					port_plan_cube(state, pt, stage, texture[stage], lod, bb, t);
				else
					port_sample_cube(state, stage, texture[stage], lod, t);
			}
			break;
		case 4:
			for (c = 0; c < 4; c++)
				t[c] = port_clamp(texture[stage][c], 0.0f, 1.0f);
			break;
		case 6:
			if (s->on)
			{
				float source[4], place[2];
				memcpy(source, &r[PORT_REG_T0 + state->input_textures[stage]], sizeof(source));
				port_pixel_push(stage, texture[stage], source, place);
				if (pt->fast)
				{
					r[PORT_REG_T0 + stage] = port_plan_sample_lod(state, pt, place[0], place[1], state->lods[stage], bb,
						stage);
					continue;
				}
				port_sample_lod(state, s, 0, place[0], place[1], state->lods[stage], t);
			}
			break;
		case 17: case 9: case 11: case 12:
		{
			float *vector = vectors[stage];
			float source[4];
			memcpy(source, &r[PORT_REG_T0 + state->input_textures[stage]], sizeof(source));
			port_dot_vector(source, state->dot_mappings[stage], vector);
			dots[stage] = texture[stage][0] * vector[0] + texture[stage][1] * vector[1] + texture[stage][2] * vector[2];
			if (mode == 9 && s->on)
			{
				float lod = port_lookup_lod_with(state, stage, mode, (float const (*)[3])vectors, pt->numbers);
				if (pt->fast)
				{
					r[PORT_REG_T0 + stage] = port_plan_sample_lod(state, pt, dots[1], dots[2], lod, bb, stage);
					state->counts->dot_lookups++;
					continue;
				}
				port_sample_lod(state, s, 0, dots[1], dots[2], lod, t);
			}
			else if (mode == 11 && s->on)
			{
				float normal[3];
				memcpy(source, &r[PORT_REG_T0 + state->input_textures[3]], sizeof(source));
				vector = vectors[3];
				port_dot_vector(source, state->dot_mappings[3], vector);
				normal[0] = dots[1];
				normal[1] = dots[2];
				normal[2] = texture[3][0] * vector[0] + texture[3][1] * vector[1] + texture[3][2] * vector[2];
				{
					float lod = port_lookup_lod_with(state, stage, mode, (float const (*)[3])vectors, pt->numbers);
					if (pt->cube_fast)
						port_plan_cube(state, pt, stage, normal, lod, bb, t);
					else
						port_sample_cube(state, stage, normal, lod, t);
				}
			}
			else if (mode == 12 && s->on)
			{
				float normal[3], eye[3], reflection[3], length, along;
				normal[0] = dots[1];
				normal[1] = dots[2];
				normal[2] = dots[3];
				eye[0] = texture[1][3];
				eye[1] = texture[2][3];
				eye[2] = texture[3][3];
				length = normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2];
				along = normal[0] * eye[0] + normal[1] * eye[1] + normal[2] * eye[2];
				along = length > 0.0f ? 2.0f * along * (1.0f / length) : 0.0f;
				for (c = 0; c < 3; c++)
					reflection[c] = normal[c] * along - eye[c];
				{
					float lod = port_lookup_lod_with(state, stage, mode, (float const (*)[3])vectors, pt->numbers);
					if (pt->cube_fast)
						port_plan_cube(state, pt, stage, reflection, lod, bb, t);
					else
						port_sample_cube(state, stage, reflection, lod, t);
				}
			}
			if (mode != 17)
				state->counts->dot_lookups++;
			break;
		}
		default:
			continue;
		}
		r[PORT_REG_T0 + stage] = port_vload(t);
	}
}

/* ---- the plan's combiners ---- */

static inline __attribute__((always_inline)) port_vec port_plan_read(port_vec const *r,
	struct port_plan_stage const *st, int k)
{
	struct port_plan_input in = st->input[k];
	port_vec v;
	if (in.whole == 1)
		v = r[in.color_slot];
	else if (in.whole == 2)
		v = port_vsplat(r[in.color_slot][3]);
	else
	{
		v = in.color_alpha ? port_vsplat(r[in.color_slot][3]) : r[in.color_slot];
		v[3] = r[in.alpha_slot][in.alpha_lane];
	}
	if (in.clamp_all)
		v = port_vclamp(v, 0.0f, 1.0f);
	else if (!in.clamp_none)
		v = port_vselect(st->clamp[k], port_vclamp(v, 0.0f, 1.0f), v);
	if (!in.negate_none)
		v = (port_vec)((port_ivec)v ^ st->negate[k]);
	return v * st->factor[k] + st->bias[k];
}

/* a slot no pixel writes: the zero register, a constant's */
static int port_plan_constant_slot(unsigned slot)
{
	return slot == PORT_REG_ZERO || slot >= PORT_PLAN_C0(0);
}

static inline __attribute__((always_inline)) port_vec port_plan_input_of(port_vec const *r,
	struct port_plan_stage const *st, int k)
{
	return st->known[k] ? st->known_value[k] : port_plan_read(r, st, k);
}

/* a product of two inputs, a dot product's sum in the colour lanes */
static inline __attribute__((always_inline)) port_vec port_plan_product(port_vec x, port_vec y, int dot)
{
	port_vec p = x * y;
	if (dot)
	{
		float sum = p[0] + p[1] + p[2];
		p[0] = p[1] = p[2] = sum;
	}
	return p;
}

static void port_plan_known_of(struct port_plan_stage *st, port_vec const *r)
{
	int k;
	for (k = 0; k < 4; k++)
	{
		st->known[k] = port_plan_constant_slot(st->input[k].color_slot) &&
			port_plan_constant_slot(st->input[k].alpha_slot);
		if (st->known[k])
			st->known_value[k] = port_plan_read(r, st, k);
	}
	st->ab_known = st->known[0] && st->known[1];
	st->cd_known = st->known[2] && st->known[3];
	if (st->ab_known)
		st->ab_value = port_plan_product(st->known_value[0], st->known_value[1], st->ab_dot);
	if (st->cd_known)
		st->cd_value = port_plan_product(st->known_value[2], st->known_value[3], st->cd_dot);
	/* the same values in every lane, for the spans */
	for (k = 0; k < 4; k++)
	{
		int part;
		for (part = 0; part < 4; part++)
			st->span_known[k][part] = port_vsplat(st->known[k] ? st->known_value[k][part] : 0.0f);
		st->span_ab[k] = port_vsplat(st->ab_known ? st->ab_value[k] : 0.0f);
		st->span_cd[k] = port_vsplat(st->cd_known ? st->cd_value[k] : 0.0f);
	}
}

static inline __attribute__((always_inline)) void port_plan_stage_run(struct port_pixel_plan const *plan,
	struct port_plan_stage const *st, port_vec *r)
{
	port_vec ab = port_vsplat(0.0f), cd = port_vsplat(0.0f), sum = port_vsplat(0.0f), value;
	int w;
	if (st->need_ab)
		ab = st->ab_known ? st->ab_value :
			port_plan_product(port_plan_input_of(r, st, 0), port_plan_input_of(r, st, 1), st->ab_dot);
	if (st->need_cd)
		cd = st->cd_known ? st->cd_value :
			port_plan_product(port_plan_input_of(r, st, 2), port_plan_input_of(r, st, 3), st->cd_dot);
	if (st->need_sum)
	{
		sum = ab + cd;
		if (st->muxes)
		{
			/* R0's alpha chooses (as the stage found it): its top bit or
			   its low bit */
			unsigned r0a = (unsigned)port_plan_whole_of(plan, port_clamp(r[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
			int choose_cd = plan->mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
			sum = port_vselect(st->mux, choose_cd ? cd : ab, sum);
		}
		sum = port_vclamp((sum - st->scale_bias) * st->scale_factor, -1.0f, 1.0f);
	}
	/* AB and CD scaled when a write keeps them (the values no write reads
	   are not worked out) */
	if (st->need_ab && st->keep_ab)
		ab = port_vclamp((ab - st->scale_bias) * st->scale_factor, -1.0f, 1.0f);
	if (st->need_cd && st->keep_cd)
		cd = port_vclamp((cd - st->scale_bias) * st->scale_factor, -1.0f, 1.0f);
	for (w = 0; w < st->writes; w++)
	{
		struct port_plan_write const *write = &st->write[w];
		switch (write->source)
		{
		case PORT_PLAN_AB: value = ab; break;
		case PORT_PLAN_CD: value = cd; break;
		case PORT_PLAN_SUM: value = sum; break;
		case PORT_PLAN_AB_BLUE: value = port_vsplat(ab[2]); break;
		default: value = port_vsplat(cd[2]); break;
		}
		r[write->slot] = port_vselect(write->lanes, value, r[write->slot]);
	}
}

/* port_vfinal_input's */
static inline __attribute__((always_inline)) port_vec port_plan_final_read(port_vec const *r,
	struct port_plan_final_input in, port_vec sum, port_vec ef)
{
	port_vec value;
	switch (in.kind)
	{
	case PORT_PLAN_FINAL_SUM: value = sum; break;
	case PORT_PLAN_FINAL_EF: value = ef; break;
	case PORT_PLAN_FINAL_ZERO: value = port_vsplat(0.0f); break;
	default: value = in.alpha ? port_vsplat(r[in.slot][3]) : r[in.slot]; break;
	}
	value = port_vclamp(value, 0.0f, 1.0f);
	return in.invert ? port_vsplat(1.0f) - value : value;
}

/* a final input that reads a constant alone (the zero register, a final
   constant) or nothing (zero) */
static int port_plan_final_constant(struct port_plan_final_input in)
{
	return in.kind == PORT_PLAN_FINAL_ZERO || (in.kind == PORT_PLAN_FINAL_SLOT && port_plan_constant_slot(in.slot));
}

static void port_plan_final_known_of(struct port_pixel_plan *plan, port_vec const *r)
{
	port_vec zero = port_vsplat(0.0f);
	int k;
	plan->needs_sum = plan->needs_ef = 0;
	for (k = 0; k < 6; k++)
	{
		plan->final_known[k] = port_plan_final_constant(plan->final[k]);
		if (plan->final_known[k])
			plan->final_value[k] = port_plan_final_read(r, plan->final[k], zero, zero);
		if (k >= 2 && plan->final[k].kind == PORT_PLAN_FINAL_SUM)
			plan->needs_sum = 1;
		if (k >= 2 && plan->final[k].kind == PORT_PLAN_FINAL_EF)
			plan->needs_ef = 1;
	}
	plan->abc_known = plan->final_known[2] && plan->final_known[3] && plan->final_known[4];
	if (plan->abc_known)
	{
		port_vec a = plan->final_value[2], b = plan->final_value[3], c = plan->final_value[4];
		plan->abc_value = a * b + (port_vsplat(1.0f) - a) * c;
	}
	/* the same values in every lane, for the spans */
	for (k = 0; k < 6; k++)
	{
		int part;
		for (part = 0; part < 4; part++)
			plan->span_final[k][part] = port_vsplat(plan->final_known[k] ? plan->final_value[k][part] : 0.0f);
	}
	for (k = 0; k < 4; k++)
		plan->span_abc[k] = port_vsplat(plan->abc_known ? plan->abc_value[k] : 0.0f);
}

static inline __attribute__((always_inline)) port_vec port_plan_final_input(struct port_pixel_plan const *plan,
	port_vec const *r, int k, port_vec sum, port_vec ef)
{
	return plan->final_known[k] ? plan->final_value[k] : port_plan_final_read(r, plan->final[k], sum, ef);
}

static void port_plan_combine(struct port_pixel_plan const *plan, port_vec *r, float out[4])
{
	port_vec zero = port_vsplat(0.0f), e, f, v1, r0, sum = zero, ef = zero, a, b, c, d, rgb;
	float g;
	DWORD i;
	for (i = 0; i < plan->count; i++)
		port_plan_stage_run(plan, &plan->stages[i], r);
	/* V1 + R0 and E times F where an input reads them (an input reads
	   either or neither) */
	if (plan->needs_ef)
	{
		e = port_plan_final_input(plan, r, 0, zero, zero);
		f = port_plan_final_input(plan, r, 1, zero, zero);
		ef = e * f;
	}
	if (plan->needs_sum)
	{
		v1 = port_vclamp(r[PORT_REG_V1], 0.0f, 1.0f);
		r0 = port_vclamp(r[PORT_REG_R0], 0.0f, 1.0f);
		if (plan->v1_invert)
			v1 = port_vsplat(1.0f) - v1;
		if (plan->r0_invert)
			r0 = port_vsplat(1.0f) - r0;
		sum = v1 + r0;
		if (plan->sum_clamp)
			sum = port_vclamp(sum, 0.0f, 1.0f);
	}
	d = port_plan_final_input(plan, r, 5, sum, ef);
	g = port_clamp(r[plan->g_slot][plan->g_lane], 0.0f, 1.0f);
	if (plan->g_invert)
		g = 1.0f - g;
	if (plan->abc_known)
		rgb = port_vclamp(plan->abc_value + d, 0.0f, 1.0f);
	else
	{
		a = port_plan_final_input(plan, r, 2, sum, ef);
		b = port_plan_final_input(plan, r, 3, sum, ef);
		c = port_plan_final_input(plan, r, 4, sum, ef);
		rgb = port_vclamp(a * b + (port_vsplat(1.0f) - a) * c + d, 0.0f, 1.0f);
	}
	out[0] = rgb[0];
	out[1] = rgb[1];
	out[2] = rgb[2];
	out[3] = port_clamp(g, 0.0f, 1.0f);
}

/* ---- the check's reports ---- */

static unsigned long port_code_totals[2];   /* spans run both ways, different */
static unsigned long port_plan_totals[6];   /* compared, colour, level of detail, alpha test and blend, bytes, bytes compared */
static unsigned port_plan_reported;

static void port_plan_report_difference(char const *what, struct port_pixel_state const *state, float const plan_value[4],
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
   and at each difference stand) */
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

void port_pixel_plan_bytes(struct port_pixel_plan *plan, unsigned band, int same)
{
	(void)plan;   /* (the band's part is not the plan's) */
	port_plan_bands[band].bytes_compared++;
	if (!same)
		port_plan_bands[band].bytes_different++;
}

/* ---- the plan's pixel: port_pixel_shade's steps ---- */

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

/* ---- spans: PORT_SPAN pixels through the combiners together ----

   port_pixel_plan_shade takes a pixel through the combiners with the four
   parts of a register (red, green, blue, alpha) in the four lanes of a
   vector, and decides each of the plan's choices (which slot and part an
   input reads, a clamp, a sign, a write's lanes) again at every pixel. A
   span turns that round: the four lanes are four pixels of a row, a
   register is four vectors (its parts), and each choice is made once for
   the span's pixels. Each pixel's value in each lane goes through exactly
   the steps port_plan_stage_run and port_plan_combine give it, on the
   same values, in the same order (a lane step of the plan is the same
   step on the part's vector of pixels; a dot product's sum is the red
   plus the green, plus the blue, as there), so every pixel's colour is
   the plan's, bit for bit, which the check compares with the
   interpreter's at every pixel.

   graphics_raster.c gives each pixel of a span to
   port_pixel_plan_span_pixel right after the pixel's level of detail, in
   the pixel's turn: its textures are read and its inputs kept (the
   textures read the level of detail and the places the raster stage set
   for that pixel). After the span's last pixel, or at the end of a row,
   port_pixel_plan_span_shade runs the combiners on the span and gives
   each pixel's colour back; the raster stage then finishes the pixels in
   their order (the alpha test, the blend, the tests and writes after:
   the span's pixels are different pixels of one triangle, so none of
   these reads what another of them writes). A span of fewer pixels fills
   its other lanes with its first pixel's inputs, worked out and never
   kept. */

int port_pixel_plan_spans(struct port_pixel_plan const *plan)
{
	return plan->spans;
}

void port_pixel_plan_span_pixel(struct port_pixel_plan *plan, unsigned band, unsigned lane,
	struct port_pixel_state const *state, float const diffuse[4], float const specular[4], float const texture[4][4],
	float fog)
{
	struct port_plan_band *b = &port_plan_bands[band];
	port_vec t[16], fog_register;
	DWORD stage;
	/* port_pixel_shade's registers before the combiners: the texture
	   stages read and set only T0 to T3, which start at 0 */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		t[PORT_REG_T0 + stage] = port_vsplat(0.0f);
	b->span_in[0][lane] = port_vclamp(port_vload(diffuse), 0.0f, 1.0f);
	b->span_in[1][lane] = port_vclamp(port_vload(specular), 0.0f, 1.0f);
	fog_register = plan->fog_color;
	if (plan->fog)
		fog_register[3] = port_clamp(fog, 0.0f, 1.0f);
	b->span_in[2][lane] = fog_register;
	if (plan->flat)
		port_plan_textures_flat(plan, b, state, texture, t);
	else
		port_plan_textures(plan, b, state, texture, t);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		b->span_in[3 + stage][lane] = t[PORT_REG_T0 + stage];
	state->counts->shaded++;
	if (plan->check)
	{
		/* the interpreter at the pixel's own level of detail and places */
		memcpy(b->shadow.lods, state->lods, sizeof(b->shadow.lods));
		memcpy(b->shadow.point, state->point, sizeof(b->shadow.point));
		b->shadow.point_set = state->point_set;
		port_pixel_shade(&b->shadow, diffuse, specular, texture, fog, b->span_reference[lane]);
	}
}

/* four pixels' four parts (a vector a pixel) as four parts' pixels (a
   vector a part), and back: moves only */
static inline __attribute__((always_inline)) void port_span_turn(port_vec const in[4], port_vec out[4])
{
	port_vec t0 = __builtin_shufflevector(in[0], in[1], 0, 4, 1, 5);
	port_vec t1 = __builtin_shufflevector(in[2], in[3], 0, 4, 1, 5);
	port_vec t2 = __builtin_shufflevector(in[0], in[1], 2, 6, 3, 7);
	port_vec t3 = __builtin_shufflevector(in[2], in[3], 2, 6, 3, 7);
	out[0] = __builtin_shufflevector(t0, t1, 0, 1, 4, 5);
	out[1] = __builtin_shufflevector(t0, t1, 2, 3, 6, 7);
	out[2] = __builtin_shufflevector(t2, t3, 0, 1, 4, 5);
	out[3] = __builtin_shufflevector(t2, t3, 2, 3, 6, 7);
}

/* port_plan_read's steps on one part (its lane) for the span's pixels */
static inline __attribute__((always_inline)) port_vec port_span_read(port_vec (*s)[4], struct port_plan_stage const *st,
	int k, int lane)
{
	struct port_span_part part = st->span[k][lane];
	port_vec v = s[part.slot][part.part];
	if (part.clamp)
		v = port_vclamp(v, 0.0f, 1.0f);
	if (part.negate)
		v = (port_vec)((port_ivec)v ^ (port_ivec){ (int)0x80000000u, (int)0x80000000u, (int)0x80000000u,
			(int)0x80000000u });
	return v * st->span_factor[k][lane] + st->span_bias[k][lane];
}

/* port_plan_input_of's: an input's four parts */
static inline __attribute__((always_inline)) void port_span_input(port_vec (*s)[4], struct port_plan_stage const *st,
	int k, port_vec out[4])
{
	int part;
	if (st->known[k])
		for (part = 0; part < 4; part++)
			out[part] = st->span_known[k][part];
	else
		for (part = 0; part < 4; part++)
			out[part] = port_span_read(s, st, k, part);
}

/* port_plan_product's: the parts' products, a dot product's sum (red
   plus green, plus blue) in the colour parts */
static inline __attribute__((always_inline)) void port_span_product(port_vec const x[4], port_vec const y[4], int dot,
	port_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		out[part] = x[part] * y[part];
	if (dot)
	{
		port_vec sum = out[0] + out[1] + out[2];
		out[0] = out[1] = out[2] = sum;
	}
}

/* port_plan_stage_run's steps, part by part */
static inline __attribute__((always_inline)) void port_span_stage_run(struct port_pixel_plan const *plan,
	struct port_plan_stage const *st, port_vec (*s)[4])
{
	port_vec ab[4], cd[4], sum[4], x[4], y[4];
	int part, w;
	if (st->need_ab)
	{
		if (st->ab_known)
			for (part = 0; part < 4; part++)
				ab[part] = st->span_ab[part];
		else
		{
			port_span_input(s, st, 0, x);
			port_span_input(s, st, 1, y);
			port_span_product(x, y, st->ab_dot, ab);
		}
	}
	if (st->need_cd)
	{
		if (st->cd_known)
			for (part = 0; part < 4; part++)
				cd[part] = st->span_cd[part];
		else
		{
			port_span_input(s, st, 2, x);
			port_span_input(s, st, 3, y);
			port_span_product(x, y, st->cd_dot, cd);
		}
	}
	if (st->need_sum)
	{
		for (part = 0; part < 4; part++)
			sum[part] = ab[part] + cd[part];
		if (st->muxes)
		{
			/* each pixel's R0 alpha chooses, as the stage found it */
			port_ivec choose;
			int pixel;
			for (pixel = 0; pixel < PORT_SPAN; pixel++)
			{
				unsigned r0a = (unsigned)port_plan_whole_of(plan, port_clamp(s[PORT_REG_R0][3][pixel], 0.0f, 1.0f) * 255.0f);
				int choose_cd = plan->mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
				choose[pixel] = choose_cd ? -1 : 0;
			}
			for (part = 0; part < 4; part++)
				if (st->mux[part])
					sum[part] = port_vselect(choose, cd[part], ab[part]);
		}
		for (part = 0; part < 4; part++)
			sum[part] = port_vclamp((sum[part] - st->span_scale_bias[part]) * st->span_scale_factor[part], -1.0f, 1.0f);
	}
	/* as port_plan_stage_run, AB and CD scaled when a write keeps them */
	if (st->need_ab && st->keep_ab)
		for (part = 0; part < 4; part++)
			ab[part] = port_vclamp((ab[part] - st->span_scale_bias[part]) * st->span_scale_factor[part], -1.0f, 1.0f);
	if (st->need_cd && st->keep_cd)
		for (part = 0; part < 4; part++)
			cd[part] = port_vclamp((cd[part] - st->span_scale_bias[part]) * st->span_scale_factor[part], -1.0f, 1.0f);
	for (w = 0; w < st->writes; w++)
	{
		struct port_plan_write const *write = &st->write[w];
		for (part = 0; part < 4; part++)
		{
			port_vec value;
			if (!write->lanes[part])
				continue;
			switch (write->source)
			{
			case PORT_PLAN_AB: value = ab[part]; break;
			case PORT_PLAN_CD: value = cd[part]; break;
			case PORT_PLAN_SUM: value = sum[part]; break;
			case PORT_PLAN_AB_BLUE: value = ab[2]; break;
			default: value = cd[2]; break;
			}
			s[write->slot][part] = value;
		}
	}
}

/* port_plan_final_read's and port_plan_final_input's, on one part */
static inline __attribute__((always_inline)) port_vec port_span_final_input(struct port_pixel_plan const *plan,
	port_vec (*s)[4], int k, int part, port_vec sum, port_vec ef)
{
	struct port_plan_final_input in = plan->final[k];
	port_vec value;
	if (plan->final_known[k])
		return plan->span_final[k][part];
	switch (in.kind)
	{
	case PORT_PLAN_FINAL_SUM: value = sum; break;
	case PORT_PLAN_FINAL_EF: value = ef; break;
	case PORT_PLAN_FINAL_ZERO: value = port_vsplat(0.0f); break;
	default: value = s[in.slot][in.alpha ? 3 : part]; break;
	}
	value = port_vclamp(value, 0.0f, 1.0f);
	return in.invert ? port_vsplat(1.0f) - value : value;
}

/* port_plan_combine's steps, part by part: the colour's three parts and
   the alpha */
static void port_span_combine(struct port_pixel_plan const *plan, port_vec (*s)[4], port_vec out[4])
{
	port_vec zero = port_vsplat(0.0f), g;
	DWORD i;
	int part;
	for (i = 0; i < plan->count; i++)
		port_span_stage_run(plan, &plan->stages[i], s);
	for (part = 0; part < 3; part++)
	{
		port_vec sum = zero, ef = zero, d;
		if (plan->needs_ef)
		{
			port_vec e = port_span_final_input(plan, s, 0, part, zero, zero);
			port_vec f = port_span_final_input(plan, s, 1, part, zero, zero);
			ef = e * f;
		}
		if (plan->needs_sum)
		{
			port_vec v1 = port_vclamp(s[PORT_REG_V1][part], 0.0f, 1.0f);
			port_vec r0 = port_vclamp(s[PORT_REG_R0][part], 0.0f, 1.0f);
			if (plan->v1_invert)
				v1 = port_vsplat(1.0f) - v1;
			if (plan->r0_invert)
				r0 = port_vsplat(1.0f) - r0;
			sum = v1 + r0;
			if (plan->sum_clamp)
				sum = port_vclamp(sum, 0.0f, 1.0f);
		}
		d = port_span_final_input(plan, s, 5, part, sum, ef);
		if (plan->abc_known)
			out[part] = port_vclamp(plan->span_abc[part] + d, 0.0f, 1.0f);
		else
		{
			port_vec a = port_span_final_input(plan, s, 2, part, sum, ef);
			port_vec b = port_span_final_input(plan, s, 3, part, sum, ef);
			port_vec c = port_span_final_input(plan, s, 4, part, sum, ef);
			out[part] = port_vclamp(a * b + (port_vsplat(1.0f) - a) * c + d, 0.0f, 1.0f);
		}
	}
	g = port_vclamp(s[plan->g_slot][plan->g_lane], 0.0f, 1.0f);
	if (plan->g_invert)
		g = port_vsplat(1.0f) - g;
	out[3] = port_vclamp(g, 0.0f, 1.0f);
}

void port_pixel_plan_span_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state const *state, float out[][4])
{
	struct port_plan_band *b = &port_plan_bands[band];
	port_vec (*s)[4] = b->s, parts[4], pixels[4];
	unsigned k, lane;
	int part;
	(void)state;
	/* the lanes past the span's pixels take its first pixel's inputs */
	for (lane = lanes; lane < PORT_SPAN; lane++)
		for (k = 0; k < PORT_SPAN_INPUTS; k++)
			b->span_in[k][lane] = b->span_in[k][0];
	/* port_pixel_plan_shade's registers: 0 (those the program reads
	   before the inputs set them: the plan's span_zero), then the inputs */
	for (k = 0; k < 16; k++)
		if (plan->span_zero & (1u << k))
			for (part = 0; part < 4; part++)
				s[k][part] = port_vsplat(0.0f);
	port_span_turn(b->span_in[0], s[PORT_REG_V0]);
	port_span_turn(b->span_in[1], s[PORT_REG_V1]);
	port_span_turn(b->span_in[2], s[PORT_REG_FOG]);
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		port_span_turn(b->span_in[3 + k], s[PORT_REG_T0 + k]);
	/* R0 starts with stage 0's alpha */
	s[PORT_REG_R0][3] = s[PORT_REG_T0][3];
	/* the draw's machine code, when it has one; under its check both, from
	   the same registers, port_span_combine's parts kept */
	if (!plan->code)
		port_span_combine(plan, s, parts);
	else if (!plan->code_check)
	{
		plan->code(s);
		memcpy(parts, &b->span_work[12], sizeof(parts));
	}
	else
	{
		memcpy(b->span_saved, s, sizeof(b->span_saved));
		plan->code(s);
		memcpy(pixels, &b->span_work[12], sizeof(pixels));
		memcpy(s, b->span_saved, sizeof(b->span_saved));
		port_span_combine(plan, s, parts);
		b->code_compared++;
		if (memcmp(pixels, parts, sizeof(parts)) != 0)
			b->code_different++;
	}
	port_span_turn(parts, pixels);
	/* all four rows (the caller's array has four and reads LANES of
	   them): a copy of a known size, made in line */
	memcpy(out, pixels, sizeof(pixels));
	if (plan->check)
		for (lane = 0; lane < lanes; lane++)
		{
			b->compared++;
			if (memcmp(b->span_reference[lane], out[lane], 4 * sizeof(float)) != 0)
			{
				b->colour_different++;
				port_plan_report_difference("a colour (span)", state, out[lane], b->span_reference[lane]);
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

/* ---- the plan's level of detail at a pixel: port_pixel_lods_at's steps,
   each stage's numbers worked out once a draw ---- */

#pragma STDC FP_CONTRACT OFF

/* port_log2 on each lane (the same steps: the exponent's bits as a whole
   number converted exactly, the mantissa's polynomial) */
static inline __attribute__((always_inline)) port_vec port_vlog2(port_vec x)
{
	port_ivec bits = (port_ivec)x, mantissa_bits;
	port_vec exponent, x1, p;
	exponent = __builtin_convertvector(((bits >> 23) & 0xff) - 127, port_vec);
	mantissa_bits = (bits & 0x7fffff) | 0x3f800000;
	x1 = (port_vec)mantissa_bits - port_vsplat(1.0f);
	p = port_vsplat(PORT_LOG2_P6);
	p = p * x1 + port_vsplat(PORT_LOG2_P5);
	p = p * x1 + port_vsplat(PORT_LOG2_P4);
	p = p * x1 + port_vsplat(PORT_LOG2_P3);
	p = p * x1 + port_vsplat(PORT_LOG2_P2);
	p = p * x1 + port_vsplat(PORT_LOG2_P1);
	p = p * x1 + port_vsplat(PORT_LOG2_P0);
	return exponent + x1 * p;
}

/* the plan's check of a pixel's levels of detail and places for a span's
   pixels (port_pixel_plan_lods_at has its own written out): the
   interpreter's steps (port_pixel_lods_at) on its own copy of the state,
   compared bit for bit with what the plan left */
static void port_plan_lods_check(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float column, float row, float const lods[PORT_TEXTURE_STAGES])
{
	struct port_plan_band *bb = &port_plan_bands[band];
	DWORD stage;
	int differs = 0;
	(void)plan;   /* (the band's part is not the plan's) */
	port_pixel_lods_at(&bb->shadow, planes, column, row, bb->shadow.lods);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((planes->stages & (1u << stage)) && memcmp(&bb->shadow.lods[stage], &lods[stage], sizeof(float)) != 0)
			differs = 1;
	if (bb->shadow.point_set != state->point_set)
		differs = 1;
	if (planes->needs)
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((planes->needs & (1u << stage)) &&
				memcmp(bb->shadow.point[stage], state->point[stage], sizeof(state->point[stage])) != 0)
				differs = 1;
	if (differs)
	{
		bb->lod_different++;
		port_plan_report_difference("a level of detail", state, lods, bb->shadow.lods);
	}
}

/* the triangle's planes set out for port_pixel_plan_lods_at once a
   triangle (graphics_raster.c calls it where it takes the triangle's
   planes), so no pixel gathers them into the vectors again */
void port_pixel_plan_lods_triangle(struct port_pixel_plan *plan, unsigned band, struct port_lod_planes const *planes)
{
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage;
	int k, c;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		int on = (planes->stages >> stage) & 1;
		for (k = 0; k < 2; k++)
		{
			b->lod_p0[k][stage] = on ? planes->p[stage][k][0] : 0.0f;
			b->lod_p1[k][stage] = on ? planes->p[stage][k][1] : 0.0f;
			b->lod_p2[k][stage] = on ? planes->p[stage][k][2] : 0.0f;
		}
		b->lod_n0[stage] = plan->textures[stage].numbers[0];
		b->lod_n1[stage] = plan->textures[stage].numbers[1];
		if (planes->needs & (1u << stage))
			for (k = 0; k < 3; k++)
				for (c = 0; c < 4; c++)
					b->need_p[stage][k][c] = planes->p[stage][c][k];
	}
}

void port_pixel_plan_lods_at(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state,
	struct port_lod_planes const *planes, float column, float row, float lods[PORT_TEXTURE_STAGES])
{
	float across = column - planes->q[3], down = row - planes->q[4];
	float w = 1.0f / ((planes->q[0] + planes->q[1] * across) + planes->q[2] * down);
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage, cubes = plan->cube_lods & planes->needs;
	state->point_set = 0;
	/* port_lodc_value's steps on a stage's four coordinates at once, a
	   coordinate a lane (each lane the same steps on the same numbers in
	   the same order: the value, then its changes in x and in y) */
	if (planes->needs)
	{
		port_vec va = port_vsplat(across), vd = port_vsplat(down), vw = port_vsplat(w);
		port_vec vqx = port_vsplat(planes->q[1]), vqy = port_vsplat(planes->q[2]);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			port_vec p, v0, v1, v2;
			if (!(planes->needs & (1u << stage)))
				continue;
			p = (b->need_p[stage][0] + b->need_p[stage][1] * va) + b->need_p[stage][2] * vd;
			v0 = p * vw;
			v1 = (b->need_p[stage][1] - v0 * vqx) * vw;
			v2 = (b->need_p[stage][2] - v0 * vqy) * vw;
			memcpy(state->point[stage][0], &v0, sizeof(v0));
			memcpy(state->point[stage][1], &v1, sizeof(v1));
			memcpy(state->point[stage][2], &v2, sizeof(v2));
		}
		state->point_set = 1;
		/* each cube map stage's rho from those coordinates (port_plan_cube_rho:
	   port_lookup_lod_with's for mode 3), worked out here so that its
	   logarithm takes the stage's own lane below, which no flat stage
	   uses */
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				b->cube_rho[stage] = port_plan_cube_rho((float const (*)[4])state->point[stage],
					plan->textures[stage].numbers[0], plan->textures[stage].numbers[1]);
	}
	/* the stages side by side, a stage a lane: each lane takes the steps
	   port_pixel_lods_at takes for the stage alone, on the same values in
	   the same order; a stage the triangle has no planes for reads planes
	   of 0 and is not kept */
	if (planes->stages)
	{
		port_vec change[2][2], ux, vx, uy, vy, a, b2, rho, half;
		port_vec vw = port_vsplat(w), vq1 = port_vsplat(planes->q[1]), vq2 = port_vsplat(planes->q[2]);
		port_vec va = port_vsplat(across), vd = port_vsplat(down);
		int k;
		/* the planes as the triangle's setting out left them
		   (port_pixel_plan_lods_triangle) */
		for (k = 0; k < 2; k++)
		{
			port_vec p = (b->lod_p0[k] + b->lod_p1[k] * va) + b->lod_p2[k] * vd;
			port_vec t = p * vw;
			change[k][0] = (b->lod_p1[k] - t * vq1) * vw;
			change[k][1] = (b->lod_p2[k] - t * vq2) * vw;
		}
		ux = change[0][0] * b->lod_n0;
		vx = change[1][0] * b->lod_n1;
		uy = change[0][1] * b->lod_n0;
		vy = change[1][1] * b->lod_n1;
		a = ux * ux + vx * vx;
		b2 = uy * uy + vy * vy;
		rho = port_vselect(a > b2, a, b2);
		/* a cube map stage's rho in its own lane (a stage that looks up has no
		   flat planes: planes->stages leaves it out), so one logarithm
		   serves both; each lane's steps are port_log2's */
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				rho[stage] = b->cube_rho[stage];
		half = port_vsplat(0.5f) * port_vlog2(rho);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (planes->stages & (1u << stage))
				lods[stage] = port_stage_lod(rho[stage], half[stage], plan->textures[stage].numbers);
			else if (cubes & (1u << stage))
				b->cube_half[stage] = half[stage];
	}
	else
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				b->cube_half[stage] = 0.5f * port_log2(b->cube_rho[stage]);
	if (plan->check)
	{
		struct port_plan_band *bb = &port_plan_bands[band];
		int differs = 0;
		/* the interpreter's steps on its own copy of the state */
		port_pixel_lods_at(&bb->shadow, planes, column, row, bb->shadow.lods);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((planes->stages & (1u << stage)) && memcmp(&bb->shadow.lods[stage], &lods[stage], sizeof(float)) != 0)
				differs = 1;
		if (bb->shadow.point_set != state->point_set)
			differs = 1;
		if (planes->needs)
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				if ((planes->needs & (1u << stage)) &&
					memcmp(bb->shadow.point[stage], state->point[stage], sizeof(state->point[stage])) != 0)
					differs = 1;
		if (differs)
		{
			bb->lod_different++;
			port_plan_report_difference("a level of detail", state, lods, bb->shadow.lods);
		}
	}
}

#pragma STDC FP_CONTRACT DEFAULT

/* ---- a span's levels of detail at once, a pixel a lane ----

   port_pixel_plan_lods_at works out one pixel's levels with its stages
   side by side (a stage a lane), and the pixel's textures are read right
   after. Here graphics_raster.c gives each pixel of a span to
   port_pixel_plan_span_wait, which keeps its inputs and reads nothing;
   when the span's last pixel has come, or its row ends,
   port_pixel_plan_span_lods works out the levels of all its pixels at
   once, a pixel a lane:
     - each flat stage: its planes over w, rho, the logarithm and the
       stage's rule (port_stage_lod's steps on each lane);
     - each cube map stage that reads at its own coordinates (mode 3): its
       rho (graphics_lod.h's cube_rho, compiled once more with each step
       on four pixels) and the logarithm;
     - the coordinates the dot-product and cube map reads need, pixel by
       pixel as port_pixel_plan_lods_at works them out.
   Each lane takes the steps its pixel took alone, on the same numbers in
   the same order, so each level is the same number. Then each pixel's
   textures are read in the pixel's turn (port_pixel_plan_span_pixel),
   with its own levels and places, and the span goes on to its
   combiners. A span of fewer pixels fills its other lanes with its first
   pixel's, worked out and never kept. A draw with only one stage pays a
   quarter of the steps a pixel; one with four, the
   same, without the per-pixel rule's branches. */

#pragma STDC FP_CONTRACT OFF

/* graphics_lod.h's steps with each value a vector of four pixels and
   each condition a vector of lane masks (all bits set where it holds);
   port_lodv_cube_rho is the one taken here */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#undef LOD_T
#undef LOD_B
#undef LOD_PARAM
#undef LOD_ARG
#undef LOD_FN
#undef LOD_CONST
#undef LOD_ADD
#undef LOD_SUB
#undef LOD_MUL
#undef LOD_OVER
#undef LOD_NEG
#undef LOD_ABS
#undef LOD_GT
#undef LOD_GE
#undef LOD_AND
#undef LOD_SEL
#define LOD_T port_vec
#define LOD_B port_ivec
#define LOD_PARAM
#define LOD_ARG
#define LOD_FN(name) port_lodv_##name
#define LOD_CONST(x) port_vsplat(x)
#define LOD_ADD(a, b) ((a) + (b))
#define LOD_SUB(a, b) ((a) - (b))
#define LOD_MUL(a, b) ((a) * (b))
#define LOD_OVER(a) (port_vsplat(1.0f) / (a))
#define LOD_NEG(a) (-(a))
#define LOD_ABS(a) ((port_vec)((port_ivec)(a) & 0x7fffffff))
#define LOD_GT(a, b) ((a) > (b))
#define LOD_GE(a, b) ((a) >= (b))
#define LOD_AND(a, b) ((a) & (b))
#define LOD_SEL(condition, a, b) port_vselect((condition), (a), (b))
#include "graphics_lod.h"
#pragma GCC diagnostic pop

/* port_stage_lod's steps on four pixels of one stage: the stage's numbers
   choose the same branch for every lane, and each pixel's own values
   choose among the outcomes lane by lane */
static inline __attribute__((always_inline)) port_vec port_stage_vlod(port_vec rho, port_vec half,
	float const numbers[8])
{
	port_vec zero = port_vsplat(0.0f), quarter = port_vsplat(0.25f), exact = half + port_vsplat(numbers[2]);
	port_vec last, largest, x, whole, nearest;
	port_ivec minified, small;
	if (numbers[6] > 0.5f)
		minified = (port_ivec){ -1, -1, -1, -1 };
	else if (numbers[2] != 0.0f)
		minified = exact > zero;
	else
		minified = rho > port_vsplat(1.0f);
	if (!(numbers[5] > 0.5f))
		return port_vselect(minified, quarter, zero);
	last = port_vsplat(numbers[3]);
	largest = port_vsplat(numbers[4]);
	exact = port_vselect(exact < last, exact, last);
	exact = port_vselect(exact < largest, largest, exact);
	if (numbers[7] > 0.5f)
		return port_vselect(minified, exact, zero);
	/* port_floorf's value wherever it can be 1 or more: within 2^23 of 0
	   the truncation (the same whole number for 1 or more, and below 1
	   for anything below 1), the number itself elsewhere (whole already,
	   or not a number, which is not 1 or more either way); the lanes
	   outside are converted as 0, never as themselves */
	x = exact + port_vsplat(0.5f);
	small = (x < port_vsplat(8388608.0f)) & (x > port_vsplat(-8388608.0f));
	whole = __builtin_convertvector(__builtin_convertvector(port_vselect(small, x, zero), port_ivec), port_vec);
	nearest = port_vselect(small, whole, x);
	return port_vselect(minified, port_vselect(nearest >= port_vsplat(1.0f), nearest, quarter), zero);
}

void port_pixel_plan_span_wait(struct port_pixel_plan *plan, unsigned band, unsigned lane, float const diffuse[4],
	float const specular[4], float const texture[4][4], float fog)
{
	struct port_plan_wait *w = &port_plan_waits[band];
	(void)plan;
	memcpy(w->diffuse[lane], diffuse, sizeof(w->diffuse[lane]));
	memcpy(w->specular[lane], specular, sizeof(w->specular[lane]));
	memcpy(w->texture[lane], texture, sizeof(w->texture[lane]));
	w->fog[lane] = fog;
}

/* the span's levels: lods[stage] for each flat stage, cube_rho[stage]
   and cube_half[stage] for each cube map stage, a pixel a lane; and
   each pixel's coordinates for the reads that need them, into the band's
   waiting span. 1 when every rho and every coordinate of the span's
   pixels is a number; 0 when one is not.

   Why that test makes the span exact: a sum or a product of two numbers
   is the same number whichever operand comes first, and each lane takes
   its pixel's steps on its pixel's numbers. Only where both operands are
   not numbers does the order count (the first one's is kept), and the
   port's C build orders each function's operands its own way. A value
   that is not a number in any step reaches the rho or the coordinate it
   goes into (a select between the two directions' sizes keeps the larger
   by a test, and the test is the same in both), so when none of them is
   not a number, none of the steps had one either way, and every kept
   value is the same bits as port_pixel_plan_lods_at's. When one is not,
   port_pixel_plan_span_lods does the span pixel by pixel with
   port_pixel_plan_lods_at itself. */
static int port_plan_span_levels(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_lod_planes const *planes, long const columns[], long row, float lods[][PORT_SPAN],
	float cube_rho[][PORT_SPAN], float cube_half[][PORT_SPAN])
{
	struct port_plan_band *b = &port_plan_bands[band];
	struct port_plan_wait *w = &port_plan_waits[band];
	DWORD stage, cubes = plan->cube_lods & planes->needs;
	float down = (float)row - planes->q[4];
	port_ivec column_bits, odd = { 0, 0, 0, 0 }, live;
	port_vec across, vd = port_vsplat(down), vw, vq1 = port_vsplat(planes->q[1]), vq2 = port_vsplat(planes->q[2]);
	unsigned lane;
	/* each lane's column (the first pixel's in a lane past the span's
	   end), as the raster stage hands a column over: a float of it */
	for (lane = 0; lane < PORT_SPAN; lane++)
		column_bits[lane] = (int)columns[lane < lanes ? lane : 0];
	across = __builtin_convertvector(column_bits, port_vec) - port_vsplat(planes->q[3]);
	live = (port_ivec){ 0, lanes > 1 ? -1 : 0, lanes > 2 ? -1 : 0, lanes > 3 ? -1 : 0 };
	live[0] = -1;
	vw = port_vsplat(1.0f) / ((port_vsplat(planes->q[0]) + vq1 * across) + vq2 * vd);
	/* the coordinates the dot-product and cube map reads need, pixel by
	   pixel: port_pixel_plan_lods_at's steps, a coordinate a lane */
	if (planes->needs)
		for (lane = 0; lane < lanes; lane++)
		{
			port_vec va = port_vsplat(across[lane]), w1 = port_vsplat(vw[lane]);
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				port_vec p, v0;
				if (!(planes->needs & (1u << stage)))
					continue;
				port_vec v1, v2;
				p = (b->need_p[stage][0] + b->need_p[stage][1] * va) + b->need_p[stage][2] * vd;
				v0 = p * w1;
				v1 = (b->need_p[stage][1] - v0 * vq1) * w1;
				v2 = (b->need_p[stage][2] - v0 * vq2) * w1;
				w->point[lane][stage][0] = v0;
				w->point[lane][stage][1] = v1;
				w->point[lane][stage][2] = v2;
				odd |= (v0 != v0) | (v1 != v1) | (v2 != v2);
			}
		}
	/* each cube map stage's rho and its logarithm at the four pixels:
	   the coordinates turned to a coordinate a vector (the lanes past the
	   span's end as its first pixel's) */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_vec in[4], d[3][4], rho, half;
		int k;
		if (!(cubes & (1u << stage)))
			continue;
		for (k = 0; k < 3; k++)
		{
			for (lane = 0; lane < PORT_SPAN; lane++)
				in[lane] = w->point[lane < lanes ? lane : 0][stage][k];
			port_span_turn(in, d[k]);
		}
		{
			port_vec dd[3][3];
			int c;
			for (k = 0; k < 3; k++)
				for (c = 0; c < 3; c++)
					dd[k][c] = d[k][c];
			rho = port_lodv_cube_rho((port_vec const (*)[3])dd, port_vsplat(plan->textures[stage].numbers[0]),
				port_vsplat(plan->textures[stage].numbers[1]));
		}
		odd |= (rho != rho) & live;
		half = port_vsplat(0.5f) * port_vlog2(rho);
		memcpy(cube_rho[stage], &rho, sizeof(rho));
		memcpy(cube_half[stage], &half, sizeof(half));
	}
	/* each flat stage's level at the four pixels: port_pixel_plan_lods_at's
	   steps for its lane, in each of the four */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_vec change[2][2], ux, vx, uy, vy, a, b2, rho, half, lod;
		int k;
		if (!(planes->stages & (1u << stage)))
			continue;
		for (k = 0; k < 2; k++)
		{
			port_vec p0 = port_vsplat(planes->p[stage][k][0]), p1 = port_vsplat(planes->p[stage][k][1]);
			port_vec p2 = port_vsplat(planes->p[stage][k][2]);
			port_vec p = (p0 + p1 * across) + p2 * vd;
			port_vec t = p * vw;
			change[k][0] = (p1 - t * vq1) * vw;
			change[k][1] = (p2 - t * vq2) * vw;
		}
		ux = change[0][0] * port_vsplat(plan->textures[stage].numbers[0]);
		vx = change[1][0] * port_vsplat(plan->textures[stage].numbers[1]);
		uy = change[0][1] * port_vsplat(plan->textures[stage].numbers[0]);
		vy = change[1][1] * port_vsplat(plan->textures[stage].numbers[1]);
		a = ux * ux + vx * vx;
		b2 = uy * uy + vy * vy;
		rho = port_vselect(a > b2, a, b2);
		odd |= (rho != rho) & live;
		/* the logarithm only where the stage's rule reads it: a stage
		   that reads its levels, or one that has a bias and is not
		   minified always (otherwise port_stage_lod's value comes from
		   rho alone, and the half it is given goes unread) */
		{
			float const *n = plan->textures[stage].numbers;
			if (n[5] > 0.5f || (!(n[6] > 0.5f) && n[2] != 0.0f))
				half = port_vsplat(0.5f) * port_vlog2(rho);
			else
				half = port_vsplat(0.0f);
		}
		lod = port_stage_vlod(rho, half, plan->textures[stage].numbers);
		memcpy(lods[stage], &lod, sizeof(lod));
	}
	return !(odd[0] | odd[1] | odd[2] | odd[3]);
}

void port_pixel_plan_span_lods(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, long const columns[], long row)
{
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage, cubes = plan->cube_lods & planes->needs;
	float lods[PORT_TEXTURE_STAGES][PORT_SPAN], cube_rho[PORT_TEXTURE_STAGES][PORT_SPAN];
	float cube_half[PORT_TEXTURE_STAGES][PORT_SPAN];
	struct port_plan_wait *w = &port_plan_waits[band];
	unsigned lane;
	w->spans++;
	if (!port_plan_span_levels(plan, band, lanes, planes, columns, row, lods, cube_rho, cube_half))
	{
		/* a value that is not a number: pixel by pixel */
		w->redone++;
		for (lane = 0; lane < lanes; lane++)
		{
			port_pixel_plan_lods_at(plan, band, state, planes, (float)columns[lane], (float)row, state->lods);
			port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
				(float const (*)[4])w->texture[lane], w->fog[lane]);
		}
		return;
	}
	/* each pixel in its turn: its levels and places where
	   port_pixel_plan_lods_at leaves them, then its textures */
	for (lane = 0; lane < lanes; lane++)
	{
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			if (planes->stages & (1u << stage))
				state->lods[stage] = lods[stage][lane];
			if (cubes & (1u << stage))
			{
				b->cube_rho[stage] = cube_rho[stage][lane];
				b->cube_half[stage] = cube_half[stage][lane];
			}
		}
		state->point_set = 0;
		if (planes->needs)
		{
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				if (planes->needs & (1u << stage))
					memcpy(state->point[stage], w->point[lane][stage], sizeof(state->point[stage]));
			state->point_set = 1;
		}
		if (plan->check)
			port_plan_lods_check(plan, band, state, planes, (float)columns[lane], (float)row, state->lods);
		port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
			(float const (*)[4])w->texture[lane], w->fog[lane]);
	}
}

#pragma STDC FP_CONTRACT DEFAULT

/* ---- a span's pixels side by side from end to end ----

   The steps above work a span's levels of detail and its combiners four
   pixels at once, but between them each pixel goes alone: its inputs are
   copied into a waiting span, each stage's read is a call with one
   pixel's place, and the four texels it weighs are turned to floats a
   texel at a time. Here graphics_raster.c hands over the span's inputs a
   part a vector (a pixel a lane: port_wide4_span, port_wide8_span), and
   every step until the colour keeps that shape, four pixels at once or,
   on a processor with AVX2 and FMA, eight (port_form; the
   part of this file after its last #else, compiled once for each):

   - each stage's level, place and weights for the span's pixels at once,
     the clamp, the border and the wrap on a power of two among them (the
     other address modes: port_wide_edges);
   - each texel as one 32-bit word (alpha, red, green, blue from the top
     byte), whatever the format: every format read here has parts of whole
     255ths (four-bit parts are n * 17 255ths, the same fraction as n
     15ths; a compressed block's colours and alphas are made as bytes by
     the public rules), so a compressed block is sixteen words, kept in a
     small tile of blocks a stage (struct port_wide_tile);
   - the parts of the pixels' texels side by side: a part's byte to its
     value (port_wide_part), then the same two weighings along the row and
     one between the rows as port_plan_bilinear_of's (two slices of them
     for a volume), for the parts the combiners read;
   - the combiners for eight pixels from their values, not register by
     register (graphics_combiners.c).

   Each lane takes its pixel's own steps on its own numbers in the same
   order, so each part is the same bits. Three steps are written another
   way:

   - a byte's value, the division by 255: n times (1/256 + 1/65536), which
     a float holds whole, plus n times the rest of 1/255, whose own
     rounding is far below the sum's; port_wide_exact checks all 256
     against port_over_255 at the start, in the rounding the draws need
     (plan->nearest), and without it nothing here is used. Eight at a time
     the first product and the sum are one fused step: the product has at
     most 16 bits, so it had no rounding of its own to lose. No other step
     is fused;
   - a weight of 0 is weighed like any other (the lines above leave the
     other texels unread): t + (other - t) * 0 is t, for finite texels
     never -0;
   - a level of detail is not worked out where every level gives the same
     texels (any_level).

   A stage the words do not cover (the dot-product modes, depth textures,
   5-5-5 and 5-6-5 texels) or a level of detail that is not a number sends
   the span through the steps above, pixel by pixel, from the same inputs;
   the checks of those steps turn this part off.
   HALO2_PORT_PIXEL_WIDE: unset or 1 this; 0, never; 4, four pixels at
   once on any processor; check: graphics_raster.c draws every band both
   ways, the steps above and these, and compares the bytes and the
   counts; check4, the same with four. */

#pragma STDC FP_CONTRACT OFF

typedef unsigned port_uvec __attribute__((vector_size(16)));

static int port_wide_exact;
#define PORT_WIDE_MOST (1.0f / 256.0f + 1.0f / 65536.0f)
static float const port_wide_rest = (float)(1.0 / 255.0 - (1.0 / 256.0 + 1.0 / 65536.0));

int port_pixel_wide_mode(void)
{
	static int mode = -1;
	int got = __atomic_load_n(&mode, __ATOMIC_RELAXED);
	if (got < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_WIDE");
		got = asked && strcmp(asked, "0") == 0 ? 0 : asked && strncmp(asked, "check", 5) == 0 ? 2 : 1;
		__atomic_store_n(&mode, got, __ATOMIC_RELAXED);
	}
	return got;
}

/* the best form this processor can take, or, WITHOUT_AVX2, the best it could
   take if it had none */
static enum port_form port_form_best(int without_avx2)
{
#if PORT_WIDE_AVX2
	unsigned a, b, c, d, low, high;
	unsigned const wide = 1u << 12 | 1u << 23 | 1u << 27 | 1u << 28;   /* FMA, POPCNT, XGETBV, AVX */
	int steps;
	if (!__get_cpuid(1, &a, &b, &c, &d))
		return PORT_FORM_FOUR;
	steps = (c & (1u << 19)) != 0;   /* SSE4.1 */
	if (!without_avx2 && (c & wide) == wide)
	{
		/* (and the system keeps the wide registers) */
		__asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
		if ((low & 6) == 6 && __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & (1u << 5)))
			return PORT_FORM_EIGHT;
	}
	return steps ? PORT_FORM_HALVES : PORT_FORM_FOUR;
#elif PORT_WIDE_EIGHT
	(void)without_avx2;
	return PORT_FORM_HALVES;
#else
	(void)without_avx2;
	return PORT_FORM_FOUR;
#endif
}

/* the form in use. HALO2_PORT_PIXEL_WIDE=4 holds it at four pixels and halves
   at the halves; check4 and checkhalves are the checks of those */
enum port_form port_form(void)
{
	static int kept = -1;
	int form = __atomic_load_n(&kept, __ATOMIC_RELAXED);
	if (form < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_WIDE");
		if (asked && strncmp(asked, "check", 5) == 0)
			asked += 5;
		form = asked && strcmp(asked, "4") == 0 ? PORT_FORM_FOUR : port_form_best(asked && strcmp(asked, "halves") == 0);
		__atomic_store_n(&kept, form, __ATOMIC_RELAXED);
	}
	return form;
}

/* 2^-24, and each part's byte of a word three times over, in the low 24
   bits (port_wide8_weigh_large) */
#define PORT_WIDE_SMALL (1.0f / 16777216.0f)
#define PORT_WIDE_THRICE(b) { (b) * 0x010101 | (int)0x80000000, ((b) + 4) * 0x010101 | (int)0x80000000, \
	((b) + 8) * 0x010101 | (int)0x80000000, ((b) + 12) * 0x010101 | (int)0x80000000 }
static port_ivec const port_wide_thrice_of[4] = { PORT_WIDE_THRICE(2), PORT_WIDE_THRICE(1), PORT_WIDE_THRICE(0),
	PORT_WIDE_THRICE(3) };
#define port_wide_thrice ((__m128i const *)(void const *)port_wide_thrice_of)

/* four bytes (a lane each, 0 to 255) as their parts' values */
static inline __attribute__((always_inline)) port_vec port_wide_part(port_ivec bytes)
{
	port_vec n = (port_vec)_mm_cvtepi32_ps((__m128i)bytes);
	return n * port_vsplat(PORT_WIDE_MOST) + n * port_vsplat(port_wide_rest);
}

/* a swizzled coordinate's low bits (12 at most) spread to the even ones */
static uint32_t port_wide_spread[4096];

__attribute__((constructor)) static void port_wide_begin(void)
{
	int i, ok = !(_mm_getcsr() & 0x6000);
	for (i = 0; i < 4096; i++)
		port_wide_spread[i] = (uint32_t)port_spread_bits((DWORD)i);
	for (i = 0; i < 256; i += 4)
	{
		port_vec v = port_wide_part((port_ivec){ i, i + 1, i + 2, i + 3 });
		int k;
		for (k = 0; k < 4; k++)
		{
			float a = v[k], b = (float)(i + k) / 255.0f;
			if (memcmp(&a, &b, sizeof(a)) != 0)
				ok = 0;
			/* the same, 2^24 times over, from the byte three times over (the
			   sum has at most 48 bits: a double's) */
			a = (float)((double)((i + k) * 0x010101) * (1.0 + 1.0 / 16777216.0));
			b *= 16777216.0f;
			if (memcmp(&a, &b, sizeof(a)) != 0)
				ok = 0;
		}
	}
	port_wide_exact = ok;
}

/* a band's compressed blocks as words, for a stage's even levels or its
   odd ones: 32 blocks across and four down, each in its place by the low
   bits of its column and row, the texels in rows as the level has them, so
   two side by side are side by side here too: the first column again after
   the last. With each block its own bytes (eight for DXT1, the rest 0;
   sixteen for the others) and its kind (0: a place never filled): what a
   place holds depends on those alone, and a read compares them all, so it
   needs no clearing between draws, and a block the game writes over is
   worked out again. The eight-pixel reads compare a block's bytes once a
   draw and band. The tile's window says which: the level it is on (none at
   a band's start), the 32 columns and four rows of the level's blocks from
   LEFT and TOP, and a bit (a word a row of places) for each place that
   holds its block of the window, compared or worked out since. A place
   given another block loses its bit. */
#define PORT_WIDE_TILE_COLUMNS 32
#define PORT_WIDE_TILE_ROWS 4
#define PORT_WIDE_TILE_ROW (4 * PORT_WIDE_TILE_COLUMNS + 4)
#define PORT_WIDE_TILE_PLACES (PORT_WIDE_TILE_COLUMNS * PORT_WIDE_TILE_ROWS)
struct port_plan_level;
struct __attribute__((aligned(64))) port_wide_tile
{
	uint32_t valid[PORT_WIDE_TILE_ROWS];
	struct port_plan_level const *level;
	int left, top;
	/* (a load that starts two texels before a row's first stays inside) */
	uint32_t before[9];
	uint32_t texels[4 * PORT_WIDE_TILE_ROWS][PORT_WIDE_TILE_ROW];
	uint32_t bytes[PORT_WIDE_TILE_PLACES][4];
	unsigned char kinds[PORT_WIDE_TILE_PLACES];
};

static struct port_wide_tile port_wide_tiles[PORT_PLAN_BANDS][PORT_TEXTURE_STAGES][2];

/* a block's sixteen texels put in their place of the tile */
static inline __attribute__((always_inline)) void port_wide_tile_put(struct port_wide_tile *p, unsigned place,
	uint32_t const texels[16])
{
	unsigned column = place % PORT_WIDE_TILE_COLUMNS, k;
	uint32_t *to = &p->texels[place / PORT_WIDE_TILE_COLUMNS * 4][column * 4];
	p->valid[place / PORT_WIDE_TILE_COLUMNS] &= ~(1u << column);
	for (k = 0; k < 4; k++, to += PORT_WIDE_TILE_ROW)
	{
		__m128i row = _mm_load_si128((__m128i const *)(void const *)(texels + 4 * k));
		_mm_store_si128((__m128i *)(void *)to, row);
		if (!column)
			_mm_store_si128((__m128i *)(void *)(to + 4 * PORT_WIDE_TILE_COLUMNS), row);
	}
}

/* a place filled from the block at BLOCK */
static __attribute__((noinline)) void port_wide_block_fill(struct port_wide_tile *p, unsigned place, BYTE const *block,
	int kind)
{
	uint32_t __attribute__((aligned(16))) texels[16];
	uint32_t *bytes = p->bytes[place];
	memcpy(bytes, block, kind == PORT_TEXEL_DXT1 ? 8 : 16);
	if (kind == PORT_TEXEL_DXT1)
		bytes[2] = bytes[3] = 0;
	p->kinds[place] = (unsigned char)kind;
	port_wide_block_texels(texels, block, kind, 0);
	port_wide_tile_put(p, place, texels);
}

#if PORT_WIDE_AVX2
/* the same eight texels at a time */
__attribute__((noinline, target("avx2"))) static void port_wide_block_fill_eight(struct port_wide_tile *p,
	unsigned place, BYTE const *block, int kind)
{
	struct port_wide_parts parts;
	uint32_t __attribute__((aligned(32))) texels[16];
	uint32_t *bytes = p->bytes[place];
	__m256i two = _mm256_setr_epi32(0, 2, 4, 6, 8, 10, 12, 14), first, second;
	__m256 colors;
	uint32_t bits;
	if (kind == PORT_TEXEL_DXT3)
	{
		port_wide_block_fill(p, place, block, kind);
		return;
	}
	memcpy(bytes, block, kind == PORT_TEXEL_DXT1 ? 8 : 16);
	if (kind == PORT_TEXEL_DXT1)
		bytes[2] = bytes[3] = 0;
	p->kinds[place] = (unsigned char)kind;
	port_wide_colors_of(&parts, bytes[kind == PORT_TEXEL_DXT1 ? 0 : 2], kind == PORT_TEXEL_DXT1 ? 1 : 2);
	bits = bytes[kind == PORT_TEXEL_DXT1 ? 1 : 3];
	colors = _mm256_broadcast_ps((__m128 const *)(void const *)parts.colors);
	first = _mm256_castps_si256(_mm256_permutevar_ps(colors, _mm256_srlv_epi32(_mm256_set1_epi32((int)bits), two)));
	second = _mm256_castps_si256(_mm256_permutevar_ps(colors, _mm256_srlv_epi32(_mm256_set1_epi32((int)(bits >> 16)), two)));
	if (kind == PORT_TEXEL_DXT5)
	{
		__m256i three = _mm256_setr_epi32(0, 3, 6, 9, 12, 15, 18, 21), alphas;
		port_wide_alphas_of(&parts, bytes[0] & 0xffff);
		alphas = _mm256_load_si256((__m256i const *)(void const *)parts.alphas);
		first = _mm256_or_si256(first, _mm256_permutevar8x32_epi32(alphas, _mm256_srlv_epi32(
			_mm256_set1_epi32((int)((bytes[0] >> 16) | (bytes[1] << 16))), three)));
		second = _mm256_or_si256(second, _mm256_permutevar8x32_epi32(alphas, _mm256_srlv_epi32(
			_mm256_set1_epi32((int)(bytes[1] >> 8)), three)));
	}
	_mm256_store_si256((__m256i *)(void *)texels, first);
	_mm256_store_si256((__m256i *)(void *)(texels + 8), second);
	port_wide_tile_put(p, place, texels);
}
#endif

/* the block at BLOCK in its PLACE of the tile, worked out again where the
   place holds another's */
static inline __attribute__((always_inline)) void port_wide_block_at(BYTE const *block, int kind, unsigned place,
	struct port_wide_tile *p)
{
	__m128i own = kind == PORT_TEXEL_DXT1 ? _mm_loadl_epi64((__m128i const *)(void const *)block) :
		_mm_loadu_si128((__m128i const *)(void const *)block);
	if (__builtin_expect(_mm_movemask_epi8(_mm_cmpeq_epi32(own, _mm_load_si128((__m128i const *)(void const *)
			p->bytes[place]))) != 0xffff || p->kinds[place] != kind, 0))
	{
#if PORT_WIDE_AVX2
		if (port_form() == PORT_FORM_EIGHT)
			port_wide_block_fill_eight(p, place, block, kind);
		else
#endif
			port_wide_block_fill(p, place, block, kind);
	}
}

/* the same, by the block's column and row (X and Y over 4): its first
   texel, a row PORT_WIDE_TILE_ROW words after the last */
static inline __attribute__((always_inline)) uint32_t const *port_wide_block_of(BYTE const *block, int kind, DWORD x,
	DWORD y, struct port_wide_tile *p)
{
	port_wide_block_at(block, kind, ((x >> 2) % PORT_WIDE_TILE_COLUMNS) | ((y >> 2) % PORT_WIDE_TILE_ROWS) *
		PORT_WIDE_TILE_COLUMNS, p);
	return &p->texels[y & (4 * PORT_WIDE_TILE_ROWS - 4)][x & (4 * PORT_WIDE_TILE_COLUMNS - 4)];
}

/* the places a span's lanes read of their levels: columns x0 and x1, rows
   y0 and y1 and (a volume's) slices z0 and z1, inside the level (before
   port_wide_edges they may lie past it, on either side) */
struct __attribute__((aligned(32))) port_wide_places
{
	DWORD x0[PORT_WIDE_MOST_LANES], x1[PORT_WIDE_MOST_LANES], y0[PORT_WIDE_MOST_LANES], y1[PORT_WIDE_MOST_LANES];
	DWORD z0[PORT_WIDE_MOST_LANES], z1[PORT_WIDE_MOST_LANES];
};

/* the lanes of OUT_OF, whose texels are not all inside their levels, each
   coordinate through the address mode; the lanes of ODD (read by
   themselves later) are given place 0. The answer: a bit for each texel
   the border mode leaves out, eight a lane */
static __attribute__((noinline)) unsigned long long port_wide_edges(struct port_plan_level const *const levels[],
	struct port_wide_places *at, unsigned out_of, unsigned odd, int volume)
{
	unsigned long long border = 0;
	for (; out_of; out_of &= out_of - 1)
	{
		unsigned lane = (unsigned)__builtin_ctz(out_of), k;
		struct port_sampler const *s = &levels[lane]->s;
		/* (a place before the first texel is below 0, whatever a long's size) */
		long x = (int32_t)at->x0[lane], y = (int32_t)at->y0[lane], z = volume ? (int32_t)at->z0[lane] : 0;
		int in_x[2], in_y[2], in_z[2] = { 1, 1 };
		at->x0[lane] = at->x1[lane] = at->y0[lane] = at->y1[lane] = at->z0[lane] = at->z1[lane] = 0;
		if (odd & (1u << lane))
			continue;
		in_x[0] = port_address(s->address_u, x, s->width, &at->x0[lane]);
		in_x[1] = port_address(s->address_u, x + 1, s->width, &at->x1[lane]);
		in_y[0] = port_address(s->address_v, y, s->height, &at->y0[lane]);
		in_y[1] = port_address(s->address_v, y + 1, s->height, &at->y1[lane]);
		if (volume)
		{
			in_z[0] = port_address(s->address_w, z, s->depth, &at->z0[lane]);
			in_z[1] = port_address(s->address_w, z + 1, s->depth, &at->z1[lane]);
		}
		if (!(in_x[0] & in_x[1] & in_y[0] & in_y[1] & in_z[0] & in_z[1]))
			for (k = 0; k < 8; k++)
				if (!(in_x[k & 1] & in_y[(k >> 1) & 1] & in_z[k >> 2]))
					border |= 1ull << (8 * lane + k);
	}
	return border;
}

/* a pixel's four texels (x0 y0, x1 y0, x0 y1, x1 y1) in its place of T */
static inline __attribute__((always_inline)) void port_wide_quad(uint32_t *t, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	_mm_store_si128((__m128i *)(void *)t, _mm_setr_epi32((int)a, (int)b, (int)c, (int)d));
}

/* a lane's texels from a kept level */
static inline __attribute__((always_inline)) void port_wide_quad_kept(struct port_kept_level const *kept,
	struct port_wide_places const *at, int point, uint32_t *t, unsigned lane)
{
	uint32_t const *above = kept->texels + (size_t)at->y0[lane] * kept->row, *below;
	if (point)
	{
		t[0] = above[at->x0[lane]];
		return;
	}
	below = kept->texels + (size_t)at->y1[lane] * kept->row;
	port_wide_quad(t, above[at->x0[lane]], above[at->x1[lane]], below[at->x0[lane]], below[at->x1[lane]]);
}

static inline __attribute__((always_inline)) void port_wide_fetch_blocks(struct port_plan_level const *const levels[],
	struct port_wide_places const *at, int point, struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_kept_level const *kept = port_kept_at(l);
		DWORD x0 = at->x0[lane], x1 = at->x1[lane], y0 = at->y0[lane], y1 = at->y1[lane];
		struct port_wide_tile *own = tiles + (l->slots >> 2);
		BYTE const *row = l->s.bits + (y0 >> 2) * l->s.pitch, *block = row + (x0 >> 2) * block_bytes;
		uint32_t const *p;
		unsigned k = PORT_WIDE_TILE_ROW * (y0 & 3) + (x0 & 3);
		if (kept)
		{
			port_wide_quad_kept(kept, at, point, t[lane], lane);
			continue;
		}
		p = port_wide_block_of(block, kind, x0, y0, own);
		if (point)
		{
			t[lane][0] = p[k];
			continue;
		}
		if (x1 == x0 + 1 && y1 == y0 + 1 && (x0 & 3) != 3 && (y0 & 3) != 3)
		{
			/* the four in one block */
			_mm_store_si128((__m128i *)(void *)t[lane], _mm_castps_si128(_mm_loadh_pi(_mm_castsi128_ps(
				_mm_loadl_epi64((__m128i const *)(void const *)(p + k))), (__m64 const *)(void const *)(p + k + PORT_WIDE_TILE_ROW))));
			continue;
		}
		/* across blocks: each texel's word taken before the next block is
		   looked up (two blocks may share a place) */
		{
			unsigned k1 = PORT_WIDE_TILE_ROW * (y0 & 3) + (x1 & 3);
			BYTE const *across = row + (x1 >> 2) * block_bytes;
			uint32_t a = p[k], b, c;
			if (across != block)
				p = port_wide_block_of(across, kind, x1, y0, own);
			b = p[k1];
			row = l->s.bits + (y1 >> 2) * l->s.pitch;
			block = row + (x0 >> 2) * block_bytes;
			across = row + (x1 >> 2) * block_bytes;
			p = port_wide_block_of(block, kind, x0, y1, own);
			k = PORT_WIDE_TILE_ROW * (y1 & 3) + (x0 & 3);
			k1 = PORT_WIDE_TILE_ROW * (y1 & 3) + (x1 & 3);
			c = p[k];
			if (across != block)
				p = port_wide_block_of(across, kind, x1, y1, own);
			port_wide_quad(t[lane], a, b, c, p[k1]);
		}
	}
}

static inline __attribute__((always_inline)) void port_wide_fetch_rows(struct port_plan_level const *const levels[],
	struct port_wide_places const *at, int point, uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_sampler const *s = &levels[lane]->s;
		BYTE const *row = s->bits + at->y0[lane] * s->pitch;
		DWORD x0 = at->x0[lane] * bytes, x1 = at->x1[lane] * bytes;
		BYTE const *below;
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, row + x0);
			continue;
		}
		below = s->bits + at->y1[lane] * s->pitch;
		if (bytes == 4 && x1 == x0 + 4)
		{
			/* two words side by side, twice */
			__m128i four = _mm_castps_si128(_mm_loadh_pi(_mm_castsi128_ps(
				_mm_loadl_epi64((__m128i const *)(void const *)(row + x0))), (__m64 const *)(void const *)(below + x0)));
			if (kind == PORT_TEXEL_XRGB8888)
				four = _mm_or_si128(four, _mm_set1_epi32((int)0xff000000u));
			_mm_store_si128((__m128i *)(void *)t[lane], four);
			continue;
		}
		port_wide_quad(t[lane], port_wide_word(s, kind, row + x0), port_wide_word(s, kind, row + x1),
			port_wide_word(s, kind, below + x0), port_wide_word(s, kind, below + x1));
	}
}

static inline __attribute__((always_inline)) void port_wide_fetch_swizzled(
	struct port_plan_level const *const levels[], struct port_wide_places const *at, int point,
	uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_sampler const *s = &l->s;
		struct port_kept_level const *kept = port_kept_at(l);
		DWORD mask = l->swizzle_mask, common = l->swizzle_common;
		DWORD x0 = at->x0[lane], y0 = at->y0[lane], x1, y1;
		/* port_plan_fetch's offsets: the common bits spread, a longer
		   side's other bits (the shorter side has none) above them: from
		   bit common to bit 2 * common */
		DWORD sx0 = port_wide_spread[x0 & mask] | ((x0 & ~mask) << common);
		DWORD sy0 = (port_wide_spread[y0 & mask] << 1) | ((y0 & ~mask) << common);
		DWORD sx1, sy1;
		if (kept)
		{
			port_wide_quad_kept(kept, at, point, t[lane], lane);
			continue;
		}
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, s->bits + (sx0 | sy0) * bytes);
			continue;
		}
		x1 = at->x1[lane];
		y1 = at->y1[lane];
		sx1 = port_wide_spread[x1 & mask] | ((x1 & ~mask) << common);
		sy1 = (port_wide_spread[y1 & mask] << 1) | ((y1 & ~mask) << common);
		port_wide_quad(t[lane], port_wide_word(s, kind, s->bits + (sx0 | sy0) * bytes),
			port_wide_word(s, kind, s->bits + (sx1 | sy0) * bytes), port_wide_word(s, kind, s->bits + (sx0 | sy1) * bytes),
			port_wide_word(s, kind, s->bits + (sx1 | sy1) * bytes));
	}
}

/* the stages whose texture is one colour (the game binds a texture of a
   few white, black or grey texels where a program asks for one more than
   the material has): every level the stage can read is kept and each of
   its texels is the same word. Whatever the place, the filter and the
   level of detail, a read then weighs that word with itself, which gives
   its parts back exactly, as long as the place is a number
   (graphics_raster.c asks that of each triangle:
   port_raster_alike_holds). So the stage is a constant of the draw: its
   coordinates are not weighed, no level of detail is worked out for it
   and no texel is read, and the program's code is written with its value.
   HALO2_PORT_PIXEL_ALIKE=0: every stage is read */
static int port_pixel_alike_value = -1;

static void port_plan_alike_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u, level;
	if (port_pixel_alike_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_ALIKE");
		port_pixel_alike_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (!port_pixel_alike_value || plan->wide != 1)
		return;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], levels = state->samplers[stage].mip_levels;
		struct port_plan_texture const *t = &plan->textures[stage];
		uint32_t word = 0;
		if (state->texture_modes[stage] != 1 || !state->samplers[stage].on || (t->flat != 1 && t->flat != 2) || !levels)
			continue;
		if (levels > PORT_SAMPLER_LEVELS)
			levels = PORT_SAMPLER_LEVELS;
		for (level = 0; level < levels; level++)
		{
			struct port_kept_level const *kept = __atomic_load_n(&t->level[level].kept, __ATOMIC_ACQUIRE);
			/* (the levels past one of one colour are asked for here: the
			   bands may never read them) */
			if (!kept && level)
				kept = port_kept_ask(&t->level[level], 0);
			if (!kept || kept == port_kept_none || !kept->alike || (level && kept->texels[0] != word))
				break;
			word = kept->texels[0];
			/* (no band reads it now: it is in use all the same) */
			__atomic_store_n(&((struct port_kept_level *)kept)->seen, __atomic_load_n(&port_kept_beats, __ATOMIC_RELAXED),
				__ATOMIC_RELAXED);
		}
		if (level < levels)
			continue;
		plan->alike |= 1u << stage;
		plan->alike_value[stage][0] = (float)((word >> 16) & 0xff) / 255.0f;
		plan->alike_value[stage][1] = (float)((word >> 8) & 0xff) / 255.0f;
		plan->alike_value[stage][2] = (float)(word & 0xff) / 255.0f;
		plan->alike_value[stage][3] = t->alpha_one ? 1.0f : (float)(word >> 24) / 255.0f;
	}
}

unsigned port_pixel_plan_alike(struct port_pixel_plan const *plan)
{
	return plan->alike;
}

/* whether a span of the draw side by side asks a triangle's planes for a
   cube map's or a dot-product read's level (port_lod_planes' NEEDS) */
int port_pixel_plan_points(struct port_pixel_plan const *plan)
{
	return plan->points || plan->cube_lods || plan->wide == 2;
}

/* a swizzled volume: each coordinate's bits from the texture's tables
   (port_wide_volume_of) */
static inline __attribute__((always_inline)) void port_wide_fetch_slices(struct port_plan_texture const *texture,
	struct port_plan_level const *const levels[], struct port_wide_places const *at, int point,
	uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_sampler const *s = &l->s;
		uint32_t const *x = texture->volume[0] + l->volume_at[0], *y = texture->volume[1] + l->volume_at[1];
		uint32_t const *z = texture->volume[2] + l->volume_at[2];
		DWORD x0 = x[at->x0[lane]], y0 = y[at->y0[lane]], z0 = z[at->z0[lane]], x1, y1, z1;
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, s->bits + (x0 | y0 | z0) * bytes);
			continue;
		}
		x1 = x[at->x1[lane]];
		y1 = y[at->y1[lane]];
		z1 = z[at->z1[lane]];
		port_wide_quad(t[lane], port_wide_word(s, kind, s->bits + (x0 | y0 | z0) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y0 | z0) * bytes), port_wide_word(s, kind, s->bits + (x0 | y1 | z0) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y1 | z0) * bytes));
		port_wide_quad(t[PORT_WIDE_MOST_LANES + lane], port_wide_word(s, kind, s->bits + (x0 | y0 | z1) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y0 | z1) * bytes), port_wide_word(s, kind, s->bits + (x0 | y1 | z1) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y1 | z1) * bytes));
	}
}

/* HOW: 1, each lane reads one texel; 2, every lane reads the same level */
#define PORT_WIDE_TAKES struct port_plan_level const *const levels[], struct port_wide_places const *at, int how, \
	struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes
#define PORT_WIDE_BLOCKS(name, kind) \
	static void port_wide_blocks_##name(PORT_WIDE_TAKES) \
	{ \
		if (how & 1) \
			port_wide_fetch_blocks(levels, at, 1, tiles, t, lanes, kind); \
		else \
			port_wide_fetch_blocks(levels, at, 0, tiles, t, lanes, kind); \
	}
#define PORT_WIDE_TEXELS(name, kind) \
	static void port_wide_rows_##name(PORT_WIDE_TAKES) \
	{ \
		(void)tiles; \
		if (how & 1) \
			port_wide_fetch_rows(levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_rows(levels, at, 0, t, lanes, kind); \
	} \
	static void port_wide_swizzled_##name(PORT_WIDE_TAKES) \
	{ \
		(void)tiles; \
		if (how & 1) \
			port_wide_fetch_swizzled(levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_swizzled(levels, at, 0, t, lanes, kind); \
	} \
	static void port_wide_slices_##name(struct port_plan_texture const *texture, \
		struct port_plan_level const *const levels[], struct port_wide_places const *at, int point, \
		uint32_t t[][4], unsigned lanes) \
	{ \
		if (point) \
			port_wide_fetch_slices(texture, levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_slices(texture, levels, at, 0, t, lanes, kind); \
	}
PORT_WIDE_BLOCKS(dxt1, PORT_TEXEL_DXT1)
PORT_WIDE_BLOCKS(dxt3, PORT_TEXEL_DXT3)
PORT_WIDE_BLOCKS(dxt5, PORT_TEXEL_DXT5)
PORT_WIDE_TEXELS(argb8888, PORT_TEXEL_ARGB8888)
PORT_WIDE_TEXELS(xrgb8888, PORT_TEXEL_XRGB8888)
PORT_WIDE_TEXELS(argb4444, PORT_TEXEL_ARGB4444)
PORT_WIDE_TEXELS(y8, PORT_TEXEL_Y8)
PORT_WIDE_TEXELS(ay8, PORT_TEXEL_AY8)
PORT_WIDE_TEXELS(a8, PORT_TEXEL_A8)
PORT_WIDE_TEXELS(a8y8, PORT_TEXEL_A8Y8)
PORT_WIDE_TEXELS(p8, PORT_TEXEL_P8)

/* the readers for eight pixels, or none */
#define PORT_WIDE_FETCH(form) static port_wide_fetch port_wide##form##_fetch_of(int read, int kind);
PORT_EACH_FORM_OF_EIGHT(PORT_WIDE_FETCH)
#undef PORT_WIDE_FETCH

/* a level's reader of words, or none */
static port_wide_fetch port_wide_fetch_of(int read, int kind)
{
#if PORT_WIDE_EIGHT
	if (port_form() != PORT_FORM_FOUR)
	{
		port_wide_fetch eight = PORT_FORM_OF_EIGHT(fetch_of)(read, kind);
		if (eight)
			return eight;
	}
#endif
	if (read == PORT_PLAN_READ_BLOCKS)
		return kind == PORT_TEXEL_DXT1 ? port_wide_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ? port_wide_blocks_dxt3 :
			port_wide_blocks_dxt5;
	if (read != PORT_PLAN_READ_ROWS && read != PORT_PLAN_READ_SWIZZLED)
		return NULL;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_argb8888 : port_wide_swizzled_argb8888;
	case PORT_TEXEL_XRGB8888: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_xrgb8888 : port_wide_swizzled_xrgb8888;
	case PORT_TEXEL_ARGB4444: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_argb4444 : port_wide_swizzled_argb4444;
	case PORT_TEXEL_Y8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_y8 : port_wide_swizzled_y8;
	case PORT_TEXEL_AY8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_ay8 : port_wide_swizzled_ay8;
	case PORT_TEXEL_A8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_a8 : port_wide_swizzled_a8;
	case PORT_TEXEL_A8Y8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_a8y8 : port_wide_swizzled_a8y8;
	case PORT_TEXEL_P8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_p8 : port_wide_swizzled_p8;
	default: return NULL;
	}
}

/* a volume's levels, its tables of places and its reader (t->fetch_volume;
   none: it goes pixel by pixel): port_swizzle3 deals the bits of x, y and
   z in turn from the lowest, each dropping out when its bits run out, so
   a texel's place is three parts or'ed together, each coordinate's bits
   moved to its own places; the next whole number moved so is the last
   one plus 1 with every other place set, so that the carry crosses them */
static void port_wide_volume_of(struct port_plan_texture *t, struct port_sampler const *s, DWORD levels)
{
	unsigned used[3] = { 0, 0, 0 };
	DWORD level;
	t->fetch_volume = NULL;
	if (!s->on || !s->swizzled || !s->volume || !levels)
		return;
	for (level = 0; level < levels; level++)
	{
		struct port_plan_level *l = &t->level[level];
		uint32_t places[3] = { 0, 0, 0 };
		DWORD sizes[3], bits[3], bit, i;
		unsigned out = 0, k;
		port_plan_level_of(l, s, level);
		sizes[0] = l->s.width;
		sizes[1] = l->s.height;
		sizes[2] = l->s.depth;
		for (k = 0; k < 3; k++)
		{
			if (!sizes[k] || used[k] + sizes[k] > PORT_WIDE_VOLUME)
				return;
			bits[k] = port_size_bits(sizes[k]);
		}
		if (bits[0] + bits[1] + bits[2] > 30 || l->s.kind != s->kind)
			return;
		for (bit = 0; bit < bits[0] || bit < bits[1] || bit < bits[2]; bit++)
			for (k = 0; k < 3; k++)
				if (bit < bits[k])
					places[k] |= 1u << out++;
		for (k = 0; k < 3; k++)
		{
			uint32_t *table = t->volume[k] + used[k], next = 0;
			for (i = 0; i < sizes[k]; i++)
			{
				table[i] = next;
				next = ((next | ~places[k]) + 1) & places[k];
			}
			l->volume_at[k] = (unsigned short)used[k];
			used[k] += sizes[k];
		}
	}
	switch (s->kind)
	{
	case PORT_TEXEL_ARGB8888: t->fetch_volume = port_wide_slices_argb8888; break;
	case PORT_TEXEL_XRGB8888: t->fetch_volume = port_wide_slices_xrgb8888; break;
	case PORT_TEXEL_ARGB4444: t->fetch_volume = port_wide_slices_argb4444; break;
	case PORT_TEXEL_Y8: t->fetch_volume = port_wide_slices_y8; break;
	case PORT_TEXEL_AY8: t->fetch_volume = port_wide_slices_ay8; break;
	case PORT_TEXEL_A8: t->fetch_volume = port_wide_slices_a8; break;
	case PORT_TEXEL_A8Y8: t->fetch_volume = port_wide_slices_a8y8; break;
	case PORT_TEXEL_P8: t->fetch_volume = port_wide_slices_p8; break;
	default: break;
	}
}

static int port_wide_edges_of(struct port_plan_level const *l, int volume)
{
	DWORD all = ~(DWORD)0;
	if (l->s.address_u == 2 || (l->s.address_u == 1 && l->wrap_u == all) ||
		l->s.address_v == 2 || (l->s.address_v == 1 && l->wrap_v == all) ||
		(volume && (l->s.address_w == 2 || (l->s.address_w == 1 && l->wide_b[3] == -1))))
		return 4;
	return (l->s.address_u == 4 ? 1 : 0) | (l->s.address_v == 4 ? 2 : 0) | (volume && l->s.address_w == 4 ? 8 : 0);
}

/* how many of a texel's parts, from the red on, are the red (GREY, by its
   format) once a border with the word WORD may stand for a texel */
static int port_wide_grey_of(int grey, int borders, DWORD word)
{
	DWORD red = (word >> 16) & 0xff;
	if (borders && grey == 4 && word >> 24 != red)
		grey = 3;
	return borders && (word & 0xffffff) != red * 0x010101u ? 0 : grey;
}

/* the largest squared change a pixel at which port_stage_lod's test of a
   stage's NUMBERS surely finds it not minified (with a bias B, half the
   logarithm of the square plus B above 0), with room for the logarithm's
   own error; 0 when no change is sure */
static float port_plan_near_most(float const numbers[8])
{
	if (numbers[6] > 0.5f || !(numbers[2] > -16.0f && numbers[2] < 16.0f))
		return 0.0f;
	return numbers[2] == 0.0f ? 0.998f : 0.99f * powf(2.0f, -2.0f * numbers[2]);
}

/* a band's next draw compares each block it reads again */
static void port_wide_band_begin(struct port_pixel_plan const *plan, unsigned band)
{
	DWORD u;
	if (plan->wide)
		for (u = 0; u < plan->used_count; u++)
			port_wide_tiles[band][plan->used[u]][0].level = port_wide_tiles[band][plan->used[u]][1].level = NULL;
}

int port_wide_own(struct port_plan_texture const *t)
{
	return t->parts & ~(t->alpha_one ? 8 : 0) & ~(t->grey == 4 ? 14 : t->grey == 3 ? 6 : 0);
}

/* whether the lanes may read the stage's depth map side by side, and the
   masks of its places */
static int port_wide_shadow_of(struct port_plan_texture *t, struct port_sampler const *s)
{
	int side;
	/* a map in rows, its coordinates in texels, as the game makes them */
	if (!s->linear || s->cube || s->bytes != 4 || s->width < 2 || s->height < 2 || s->width > 0x10000 ||
		s->height > 0x10000 || s->shadow_function == PORT_SHADOW_RAW)
		return 0;
	for (side = 0; side < 2; side++)
	{
		DWORD mode = side ? s->address_v : s->address_u, size = side ? s->height : s->width;
		if (mode == 2 || (mode == 1 && (size & (size - 1))))
			return 0;
		t->shadow_wrap[side] = mode == 1 ? (int)size - 1 : -1;
	}
	return 1;
}

/* the parts of an earlier stage's texel that a dot product of STAGE takes */
static void port_wide_feeds(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD stage)
{
	plan->textures[state->input_textures[stage]].fed |= state->dot_mappings[stage] < 4 ? 7 : 15;
}

/* a stage's reads as words: each level's way of reading must be the first's.
   FETCH, or FETCH_VOLUME or SHADOW, is set where there is such a way, and the
   EDGES its levels ask for */
static void port_wide_fetches_of(struct port_plan_texture *t, struct port_sampler const *s, DWORD mode, int borders)
{
	DWORD const levels = s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
	DWORD level, face;
	if ((mode == 1 || mode == 9) && t->fast)
	{
		t->fetch = port_wide_fetch_of(t->level[0].read, t->level[0].s.kind);
		for (level = 0; level < levels; level++)
		{
			t->edges |= port_wide_edges_of(&t->level[level], 0);
			if (t->level[level].read != t->level[0].read)
				t->fetch = NULL;
		}
	}
	else if ((mode == 3 || mode == 11 || mode == 12) && t->cube_fast)
	{
		t->fetch = port_wide_fetch_of(t->faces[0][0].read, t->faces[0][0].s.kind);
		for (face = 0; face < 6; face++)
			for (level = 0; level < levels; level++)
			{
				t->edges |= port_wide_edges_of(&t->faces[face][level], 0);
				if (t->faces[face][level].read != t->faces[0][0].read)
					t->fetch = NULL;
			}
	}
	else if ((mode == 1 || mode == 2) && s->kind == PORT_TEXEL_DEPTH24)
	{
		t->shadow = port_wide_shadow_of(t, s);
		/* (the answer is one number, but past an edge with a border it is the
		   border's: often black with an alpha of 1) */
		if (t->shadow)
			t->grey = port_wide_grey_of(4, borders, s->border);
	}
	else if (mode == 2)
	{
		port_wide_volume_of(t, s, levels);
		for (level = 0; level < levels; level++)
			t->edges |= port_wide_edges_of(&t->level[level], 1);
	}
}

/* which of port_wide8_flat's reads a stage takes (FLAT) */
static int port_wide_flat_of(struct port_plan_texture const *t, struct port_sampler const *s, DWORD mode)
{
	int read;
	if (!t->fetch || t->edges)
		return 0;
	read = mode == 1 || mode == 9 ? t->level[0].read : t->faces[0][0].read;
	if (read == PORT_PLAN_READ_BLOCKS)
		return 1;
	if (read == PORT_PLAN_READ_SWIZZLED && (s->kind == PORT_TEXEL_ARGB8888 || s->kind == PORT_TEXEL_XRGB8888 ||
		s->kind == PORT_TEXEL_Y8 || (s->kind == PORT_TEXEL_P8 && s->palette)))
		return 2;
	return t->rows_words ? 3 : 0;
}

/* a stage that sets its register: how its texels are read side by side; 0 when
   it has to go pixel by pixel */
static int port_wide_texture_of(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD stage)
{
	struct port_plan_texture *t = &plan->textures[stage];
	struct port_sampler const *s = &state->samplers[stage];
	DWORD const mode = state->texture_modes[stage];
	int const borders = s->address_u == 4 || s->address_v == 4 || (mode == 2 && s->address_w == 4);
	t->fetch = NULL;
	t->fetch_volume = NULL;
	t->shadow = 0;
	t->flat = 0;
	t->together = t->most > 1 && port_pixel_spread_together();
	t->parts = t->held = 15;
	t->edges = 0;
	t->any_level = port_level_free(s) && t->most < 2;
	if (mode > 4 && s->on && !t->any_level)
		plan->points = 1;
	if (!s->on)
	{
		/* a stage that is off: its register stays 0 */
		plan->wide_zero |= 1u << (PORT_REG_T0 + stage);
		return 1;
	}
	t->alpha_one = (s->kind == PORT_TEXEL_XRGB8888 || s->kind == PORT_TEXEL_Y8) && !borders;
	t->grey = port_wide_grey_of(s->kind == PORT_TEXEL_Y8 || s->kind == PORT_TEXEL_A8Y8 || s->kind == PORT_TEXEL_A8 ? 3 :
		s->kind == PORT_TEXEL_AY8 ? 4 : 0, borders, s->border);
	/* (its alpha, or the part that is its alpha, is looked at whatever the
	   program reads) */
	if (plan->kill >> stage & 1)
		t->fed |= t->grey == 4 ? 1 : 8;
	port_wide_fetches_of(t, s, mode, borders);
	t->rows_words = (mode != 1 && mode != 9) || t->level[0].read != PORT_PLAN_READ_ROWS || (t->edges & 4) ? 0 :
		s->kind == PORT_TEXEL_ARGB8888 ? 1 : s->kind == PORT_TEXEL_XRGB8888 ? 2 : 0;
	t->own = port_wide_own(t);
	t->flat = port_wide_flat_of(t, s, mode);
	return t->fetch || t->fetch_volume || t->shadow;
}

/* the flat stages whose level of detail an earlier one's numbers give too
   (LIKE) */
static void port_wide_like_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD stage, i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture *t = &plan->textures[stage];
		t->like = 0;
		if (state->texture_modes[stage] == 1 && !t->any_level)
			for (i = 0; i < stage && !t->like; i++)
				if (state->texture_modes[i] == 1 && !plan->textures[i].any_level && plan->textures[i].most == t->most &&
					memcmp(plan->textures[i].numbers, t->numbers, sizeof(t->numbers)) == 0)
					t->like = (int)i + 1;
	}
}

/* whether a draw's spans may go this way, and what they read, once a draw
   (port_plan_begin_in's last step): plan->wide 1 when its texture stages
   all go through the words, 3 when they do and some are dot products
   (their levels of detail come after the texels they read), 2 when the
   stages go pixel by pixel and the rest side by side, 0 never;
   plan->wide_reads the inputs they need */
static void port_plan_wide_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u;
	int dots = 0;
	unsigned reads = 0, registers;
	plan->wide = 0;
	if (!port_pixel_wide_mode() || !port_wide_exact || !plan->spans || !plan->nearest ||
		(_mm_getcsr() & 0x6000) || plan->check || plan->code_check)
		return;
	plan->wide = 1;
	plan->points = 0;
	plan->wide_zero = 0xfu << PORT_REG_T0;
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
		plan->textures[u].fed = 0;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture *t = &plan->textures[stage];
		if (mode != 1 || state->samplers[stage].kind == PORT_TEXEL_DEPTH24)
			reads |= PORT_WIDE_READS_R << stage;
		/* a dot-product stage reads the texel of a stage before it (two for
		   mode 11, which takes stage 3's vector too). (Mode 6 likewise, and its
		   reads go pixel by pixel: a draw of the water's has a stage no word
		   reader takes anyway, the pairs) */
		if (mode == 6)
			plan->wide = 2;
		else if (mode > 4)
		{
			dots = 1;
			port_wide_feeds(plan, state, stage);
			if (mode == 11)
			{
				port_wide_feeds(plan, state, 3);
				reads |= PORT_WIDE_READS_R << 3;
			}
		}
		t->near_most = port_plan_near_most(t->numbers);
		/* (several reads from a texel a pixel on, whatever the bias) */
		if (t->most > 1 && t->near_most > 0.998f)
			t->near_most = 0.998f;
		/* (a dot product alone reads no texel, so it needs no level, and
		   sets no register: it stays 0) */
		if (mode == 17)
		{
			t->any_level = 1;
			continue;
		}
		plan->wide_zero &= ~(1u << (PORT_REG_T0 + stage));
		if (mode != 4 && !port_wide_texture_of(plan, state, stage))
			plan->wide = 2;
	}
	port_wide_like_of(plan, state);
	if (plan->wide == 2)
		reads |= 0xfu * PORT_WIDE_READS_R;
	else if (dots)
		plan->wide = 3;
	registers = port_plan_registers_of(plan);
	if (registers & (1u << PORT_REG_V0))
		reads |= PORT_WIDE_READS_V0;
	if (plan->needs_sum || (registers & (1u << PORT_REG_V1)))
		reads |= PORT_WIDE_READS_V1;
	plan->wide_reads = reads;
}

/* what graphics_raster.c asks a draw's plan: 0 when its spans go the way
   above, else the inputs they read (PORT_WIDE_READS_...; the first bit
   always) */
unsigned port_pixel_plan_wide(struct port_pixel_plan const *plan)
{
	return plan->wide ? 1u | plan->wide_reads : 0;
}

/* ---- the pixels a draw leaves as they were ----

   Much of what a scene is laid over with adds nothing where it is laid: a
   light's draw covers a whole wall and the light ends long before it, a
   mark's texture is empty around the mark. Such a pixel still read every
   texture and ran the program, to add 0. Here a draw's program is looked at
   once: which of its texels (or corners' colours), being 0, makes every
   part of the colour 0 that the blend would add. A span reads those stages
   first; where each of its lanes has such a 0, the others are not read, the
   program is not run, and the span's colour is 0. The blend, the depth and
   the stencil go on as ever, so the bytes are the same: 0 times any factor
   is 0, and the target's part comes back times 1.

   What is known to be 0 is followed by the exact rules alone: 0 times any
   number is 0, 0 plus 0 is 0, and a mapping or an output's step that adds
   something ends it. Constants are always numbers; the corners' values, and
   so a texel at a place made of them, may not be, and a lane where one is
   none is worked out (PORT_W(numbers)).
   HALO2_PORT_PIXEL_DARK: unset or 1, so; 0, every span is worked out */
static int port_pixel_dark_value = -1;

static int port_pixel_dark_mode(void)
{
	if (port_pixel_dark_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_DARK");
		port_pixel_dark_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_pixel_dark_value;
}

/* the parts (a bit each) of the draw's colour that are 0 where the parts
   PARTS of the register SLOT are, and the parts MORE of OTHER */
static unsigned port_plan_dark_of(struct port_pixel_plan const *plan, unsigned slot, unsigned parts, unsigned other,
	unsigned more)
{
	unsigned char zero[PORT_PLAN_SLOTS] = { 0 };
	unsigned begins = plan->span_zero | plan->wide_zero, final[6] = { 0 }, one = 0, sum, ef, out = 0;
	DWORD i;
	int k, p, w;
	for (i = 0; i < 16; i++)
		if (begins >> i & 1)
			zero[i] = 15;
	zero[slot] |= (unsigned char)parts;
	zero[other] |= (unsigned char)more;
	zero[PORT_REG_R0] = (unsigned char)((zero[PORT_REG_R0] & 7) | (zero[PORT_REG_T0] & 8));
	for (i = 0; i < plan->count; i++)
	{
		struct port_plan_stage const *st = &plan->stages[i];
		unsigned in[4] = { 0 }, value[3], kept = 0;
		for (k = 0; k < 4; k++)
			for (p = 0; p < 4; p++)
				if (st->known[k] ? st->span_known[k][p][0] == 0.0f : (zero[st->span[k][p].slot] >> st->span[k][p].part & 1) &&
						st->span_bias[k][p][0] == 0.0f)
					in[k] |= 1u << p;
		value[0] = in[0] | in[1];
		value[1] = in[2] | in[3];
		/* (a dot product is the sum of three, in the colour's parts) */
		if (st->ab_dot)
			value[0] = (value[0] & 8) | ((value[0] & 7) == 7 ? 7 : 0);
		if (st->cd_dot)
			value[1] = (value[1] & 8) | ((value[1] & 7) == 7 ? 7 : 0);
		/* (both, so also whichever of the two a multiplexer takes) */
		value[2] = value[0] & value[1];
		for (p = 0; p < 4; p++)
			if (st->span_scale_bias[p][0] == 0.0f)
				kept |= 1u << p;
		for (k = 0; k < 3; k++)
			value[k] &= kept;
		for (w = 0; w < st->writes; w++)
		{
			struct port_plan_write const *write = &st->write[w];
			unsigned lanes = 0, got;
			for (p = 0; p < 4; p++)
				lanes |= write->lanes[p] ? 1u << p : 0;
			got = write->source == PORT_PLAN_AB ? value[0] : write->source == PORT_PLAN_CD ? value[1] :
				write->source == PORT_PLAN_SUM ? value[2] : value[write->source == PORT_PLAN_AB_BLUE ? 0 : 1] & 4 ? 15 : 0;
			zero[write->slot] = (unsigned char)((zero[write->slot] & ~lanes) | (got & lanes));
		}
	}
	/* the final combiner: E, F, A, B, C, D */
	sum = plan->v1_invert || plan->r0_invert ? 0 : zero[PORT_REG_V1] & zero[PORT_REG_R0] & 7;
	for (ef = 0, k = 0; k < 6; k++)
	{
		struct port_plan_final_input const *in = &plan->final[k];
		if (plan->final_known[k])
			for (p = 0; p < 3; p++)
			{
				final[k] |= plan->final_value[k][p] == 0.0f ? 1u << p : 0;
				one |= k == 2 && plan->final_value[k][p] == 1.0f ? 1u << p : 0;
			}
		else if (!in->invert)
			final[k] = in->kind == PORT_PLAN_FINAL_SUM ? sum : in->kind == PORT_PLAN_FINAL_EF ? ef :
				in->alpha ? (zero[in->slot] & 8 ? 7 : 0) : zero[in->slot] & 7;
		if (k == 1)
			ef = final[0] | final[1];
	}
	for (p = 0; p < 3; p++)
		if ((final[5] >> p & 1) && (plan->abc_known ? plan->span_abc[p][0] == 0.0f :
				((final[2] | final[3]) >> p & 1) && ((final[4] | one) >> p & 1)))
			out |= 1u << p;
	if (!plan->g_invert && (zero[plan->g_slot] >> plan->g_lane & 1))
		out |= 8;
	return out;
}

/* whether a draw of STATE leaves the channels MASK as they were where the
   parts ZERO of its colour are 0 */
static int port_plan_dark_blend(struct port_pixel_state const *state, DWORD mask, unsigned zero)
{
	DWORD from = state->source_factor, to = state->destination_factor;
	int c;
	for (c = 0; c < 4; c++)
	{
		if (!(mask & (c == 3 ? 0xff000000u : 0xff0000u >> (8 * c))))
			continue;
		/* nothing is added, and the target's part stays whole */
		if (!((zero >> c & 1) || (from == 0x302 && (zero & 8))) ||
			!(to == 1 || (to == 0x303 && (zero & 8)) || (to == 0x301 && (zero >> c & 1))))
			return 0;
	}
	return 1;
}

/* (graphics_raster.c, once a draw, right after the plan is begun: MASK the
   channels the draw writes) */
void port_pixel_plan_dark(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD mask)
{
	static unsigned char const tries[3] = { 8, 7, 15 };
	unsigned skipped = 0;
	DWORD u, count = 0, pass;
	int any = 0, k;
	if (!plan)
		return;
	plan->dark = 0;
	if (plan->wide != 1 || plan->check || plan->kill || !state->blend || state->alpha_test || !mask ||
		(state->operation != 0x8006 && state->operation != 0x800b) || !port_pixel_dark_mode())
		return;
	memset(plan->dark_parts, 0, sizeof(plan->dark_parts));
	memset(plan->dark_twos, 0, sizeof(plan->dark_twos));
	for (u = 0; u < plan->used_count + 2; u++)
	{
		DWORD stage = u < plan->used_count ? plan->used[u] : PORT_TEXTURE_STAGES + u - plan->used_count;
		unsigned slot = stage < PORT_TEXTURE_STAGES ? PORT_REG_T0 + stage : stage == PORT_TEXTURE_STAGES ? PORT_REG_V0 : PORT_REG_V1;
		/* (the parts of the register that are there to be looked at) */
		unsigned held = stage < PORT_TEXTURE_STAGES ? (unsigned)plan->textures[stage].held :
			plan->wide_reads & (stage == PORT_TEXTURE_STAGES ? PORT_WIDE_READS_V0 : PORT_WIDE_READS_V1) ? 15 : 0;
		if (stage < PORT_TEXTURE_STAGES && (plan->alike >> stage & 1))
			continue;
		for (k = 0; k < 3; k++)
			if ((tries[k] & held) && port_plan_dark_blend(state, mask, port_plan_dark_of(plan, slot, tries[k] & held, slot, 0)))
			{
				plan->dark_parts[stage] = (unsigned char)(tries[k] & held);
				any = 1;
				break;
			}
	}
	/* two texels that do together what neither does alone: a light's colour
	   and its shine, each added for itself */
	for (u = 0; u < plan->used_count; u++)
		for (pass = u + 1; pass < plan->used_count; pass++)
		{
			DWORD a = plan->used[u], b = plan->used[pass];
			unsigned held_a = (unsigned)plan->textures[a].held & 7, held_b = (unsigned)plan->textures[b].held & 7;
			if (((plan->alike >> a | plan->alike >> b) & 1) || plan->dark_parts[a] || plan->dark_parts[b] || !held_a || !held_b ||
				!port_plan_dark_blend(state, mask, port_plan_dark_of(plan, PORT_REG_T0 + a, held_a, PORT_REG_T0 + b, held_b)))
				continue;
			plan->dark_twos[a] |= (unsigned char)(1u << b);
			plan->dark_twos[b] |= (unsigned char)(1u << a);
			any = 1;
		}
	if (!any)
		return;
	/* the stages that are always read (those whose reads are counted by
	   more than their levels: a cube map, a volume, a depth map), then the
	   ones that may answer, a texture of one read before one of several,
	   then those that answer in twos, the one with the most others first,
	   and the rest last */
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		if (state->texture_modes[stage] == 1 && !plan->textures[stage].shadow)
			skipped |= 1u << stage;
		else
			plan->dark_order[count++] = stage;
	}
	plan->dark_read = count;
	for (pass = 0; pass < 7; pass++)
		for (u = 0; u < plan->used_count; u++)
		{
			DWORD stage = plan->used[u], several = plan->textures[stage].most > 1;
			DWORD others = (DWORD)__builtin_popcount(plan->dark_twos[stage]);
			if ((skipped >> stage & 1) && pass == (plan->dark_parts[stage] ? several : others ? 5 - others : 5 + several))
				plan->dark_order[count++] = stage;
		}
	plan->dark = 1;
}

static inline __attribute__((always_inline)) float port_most(float a, float b)
{
	return a > b ? a : b;
}

static inline __attribute__((always_inline)) float port_size(float a)
{
	return __builtin_fabsf(a);
}

/* the stages of PLANES (a bit each) whose level of detail is 0 at every
   pixel of columns LEFT to RIGHT and rows TOP to BOTTOM: no pixel there is
   minified, by a bound on the changes PORT_W(lods) would work out at each.
   With P and Q a coordinate's plane and the plane of 1/w, a coordinate's
   change across is (p1 Q - q1 P) / Q^2; its numerator does not depend on
   the column, so its largest is at the top or the bottom row, and Q's
   least is at a corner (the change down the same way, by columns). K
   bounds what the steps' rounding, whichever way the unit rounds, can add
   to either; a number that is not one fails the tests, and its stage
   stays. The cube map stages of PLANES->needs likewise (most of their
   levels come to 0), their bits PORT_LOD_NEAR_CUBES further up */

/* a cube map stage's: with d the direction, its place on a face is u / a
   (a the largest part's size, so the place is 1 at most), and the place's
   change (u' - place a') / a, at most (|u'| + |a'|) / a. Of the three
   parts' changes the sum of the two squares is largest with the largest
   change as a'. The least a is the largest of the parts' least sizes; a
   part that changes its sign in the box has none */
static int port_cube_near(float const p[4][3], float const q[3], float const x[2], float const y[2], float far_x,
	float far_y, float over, float k, float half, float most)
{
	__m128 const sizes = _mm_castsi128_ps(_mm_setr_epi32(0x7fffffff, 0x7fffffff, 0x7fffffff, 0));
	__m128 p0 = _mm_setr_ps(p[0][0], p[1][0], p[2][0], 0.0f), p1 = _mm_setr_ps(p[0][1], p[1][1], p[2][1], 0.0f);
	__m128 p2 = _mm_setr_ps(p[0][2], p[1][2], p[2][2], 0.0f), overs = _mm_set1_ps(over), ks = _mm_set1_ps(k);
	__m128 q1 = _mm_set1_ps(q[1]), q2 = _mm_set1_ps(q[2]), sq1 = _mm_and_ps(q1, sizes), sq2 = _mm_and_ps(q2, sizes);
	__m128 x0 = _mm_mul_ps(p1, _mm_set1_ps(x[0])), x1 = _mm_mul_ps(p1, _mm_set1_ps(x[1]));
	__m128 at_y0 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[0]))), at_y1 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[1])));
	__m128 at_x0 = _mm_add_ps(p0, x0), at_x1 = _mm_add_ps(p0, x1);
	__m128 a = _mm_add_ps(at_y0, x0), b = _mm_add_ps(at_y0, x1), c = _mm_add_ps(at_y1, x0), d = _mm_add_ps(at_y1, x1);
	__m128 low = _mm_min_ps(_mm_min_ps(a, b), _mm_min_ps(c, d)), high = _mm_max_ps(_mm_max_ps(a, b), _mm_max_ps(c, d));
	__m128 size1 = _mm_and_ps(p1, sizes), size2 = _mm_and_ps(p2, sizes), far, part, across, down;
	float __attribute__((aligned(16))) l[4], s[2][4];
	float least, bound;
	int i;
	far = _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, sizes), _mm_mul_ps(size1, _mm_set1_ps(far_x))), _mm_mul_ps(size2, _mm_set1_ps(far_y)));
	/* each part's least size over w, less what rounding can take */
	part = _mm_sub_ps(_mm_max_ps(low, _mm_sub_ps(_mm_setzero_ps(), high)), _mm_mul_ps(far, _mm_set1_ps(2e-6f)));
	_mm_store_ps(l, part);
	least = port_most(port_most(l[0], l[1]), l[2]);
	if (!(least > 0.0f))
		return 0;
	/* the parts' changes, by the flat stages' steps above */
	across = _mm_max_ps(
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p1, _mm_set1_ps(q[0] + q[2] * y[0])), _mm_mul_ps(q1, at_y0)), sizes),
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p1, _mm_set1_ps(q[0] + q[2] * y[1])), _mm_mul_ps(q1, at_y1)), sizes));
	down = _mm_max_ps(
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p2, _mm_set1_ps(q[0] + q[1] * x[0])), _mm_mul_ps(q2, at_x0)), sizes),
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p2, _mm_set1_ps(q[0] + q[1] * x[1])), _mm_mul_ps(q2, at_x1)), sizes));
	far = _mm_mul_ps(far, overs);
	across = _mm_add_ps(_mm_mul_ps(across, overs), _mm_mul_ps(ks, _mm_add_ps(size1, _mm_mul_ps(far, sq1))));
	down = _mm_add_ps(_mm_mul_ps(down, overs), _mm_mul_ps(ks, _mm_add_ps(size2, _mm_mul_ps(far, sq2))));
	_mm_store_ps(s[0], across);
	_mm_store_ps(s[1], down);
	/* (one over w at the pixel divides both, and so leaves the quotient) */
	bound = half * 1.00001f / least;
	bound *= bound;
	for (i = 0; i < 2; i++)
	{
		float largest = port_most(port_most(s[i][0], s[i][1]), s[i][2]), sum = s[i][0] + s[i][1] + s[i][2];
		float squares = s[i][0] * s[i][0] + s[i][1] * s[i][1] + s[i][2] * s[i][2];
		if (!((squares + largest * (2.0f * sum - largest)) * bound <= most))
			return 0;
	}
	return 1;
}

DWORD port_pixel_plan_near(struct port_pixel_plan const *plan, struct port_lod_planes const *planes, long left, long right,
	long top, long bottom)
{
	float const *q = planes->q, rounds = 1e-6f;
	float x0 = (float)left - q[3], x1 = (float)right - q[3], y0 = (float)top - q[4], y1 = (float)bottom - q[4];
	float far_x = port_most(port_size(x0), port_size(x1)), far_y = port_most(port_size(y0), port_size(y1));
	float at_y0 = q[0] + q[2] * y0, at_y1 = q[0] + q[2] * y1, at_x0 = q[0] + q[1] * x0, at_x1 = q[0] + q[1] * x1;
	float whole = port_size(q[0]) + port_size(q[1]) * far_x + port_size(q[2]) * far_y;
	float least = -port_most(port_most(-(at_y0 + q[1] * x0), -(at_y0 + q[1] * x1)),
		port_most(-(at_y1 + q[1] * x0), -(at_y1 + q[1] * x1))) - rounds * whole;
	float over;
	/* a lane: u's change across, v's, u's change down, v's */
	__m128 const sizes = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff));
	__m128 along, at0, at1, d0, d1, far1, far2, overs, k;
	DWORD stage, near = 0, cubes = plan->cube_lods & planes->needs;
	if (plan->wide == 2 || !(planes->stages | cubes) || !(least > 0.0f))
		return 0;
	over = 1.0f / least;
	overs = _mm_set1_ps(over);
	k = _mm_set1_ps(4.0f * rounds * whole * over);
	along = _mm_setr_ps(q[1], q[1], q[2], q[2]);
	at0 = _mm_setr_ps(at_y0, at_y0, at_x0, at_x0);
	at1 = _mm_setr_ps(at_y1, at_y1, at_x1, at_x1);
	d0 = _mm_setr_ps(y0, y0, x0, x0);
	d1 = _mm_setr_ps(y1, y1, x1, x1);
	far1 = _mm_setr_ps(far_x, far_x, far_y, far_y);
	far2 = _mm_setr_ps(far_y, far_y, far_x, far_x);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture const *t = &plan->textures[stage];
		if (cubes & (1u << stage))
		{
			float const x[2] = { x0, x1 }, y[2] = { y0, y1 };
			if (t->any_level || (t->near_most > 0.0f && port_cube_near(planes->p[stage], q, x, y, far_x, far_y, over,
				4.0f * rounds * whole * over, 0.5f * port_most(t->numbers[0], t->numbers[1]), t->near_most)))
				near |= 1u << (stage + PORT_LOD_NEAR_CUBES);
			continue;
		}
		if (!(planes->stages & (1u << stage)))
			continue;
		if (!t->any_level)
		{
			/* u's three numbers and v's: at the corner, along the lane's
			   way (P1) and the other way (P2) */
			__m128 u = _mm_loadu_ps(planes->p[stage][0]), v = _mm_loadu_ps(planes->p[stage][1]);
			__m128 low = _mm_unpacklo_ps(u, v), high = _mm_unpackhi_ps(u, v);
			__m128 p0 = _mm_movelh_ps(low, low), p1 = _mm_shuffle_ps(low, high, _MM_SHUFFLE(1, 0, 3, 2));
			__m128 p2 = _mm_shuffle_ps(high, low, _MM_SHUFFLE(3, 2, 1, 0)), far_t, change0, change1, change;
			if (!(t->near_most > 0.0f))
				continue;
			far_t = _mm_mul_ps(overs, _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, sizes), _mm_mul_ps(_mm_and_ps(p1, sizes), far1)),
				_mm_mul_ps(_mm_and_ps(p2, sizes), far2)));
			change0 = _mm_sub_ps(_mm_mul_ps(p1, at0), _mm_mul_ps(along, _mm_add_ps(p0, _mm_mul_ps(p2, d0))));
			change1 = _mm_sub_ps(_mm_mul_ps(p1, at1), _mm_mul_ps(along, _mm_add_ps(p0, _mm_mul_ps(p2, d1))));
			change = _mm_mul_ps(_mm_max_ps(_mm_and_ps(change0, sizes), _mm_and_ps(change1, sizes)), overs);
			change = _mm_add_ps(change, _mm_mul_ps(k, _mm_add_ps(_mm_and_ps(p1, sizes),
				_mm_mul_ps(far_t, _mm_and_ps(along, sizes)))));
			change = _mm_mul_ps(_mm_mul_ps(change, overs),
				_mm_setr_ps(t->numbers[0], t->numbers[1], t->numbers[0], t->numbers[1]));
			change = _mm_mul_ps(change, change);
			/* across and down, each u's square plus v's */
			change = _mm_add_ps(change, _mm_shuffle_ps(change, change, _MM_SHUFFLE(2, 3, 0, 1)));
			if (_mm_movemask_ps(_mm_cmple_ps(change, _mm_set1_ps(t->near_most))) != 15)
				continue;
		}
		near |= 1u << stage;
	}
	return near;
}

/* a draw that must go through the walk of a pixel at a time
   (graphics_raster.c's port_raster_plan_own), and one whose spans hold one row's pixels only
   (its stages go pixel by pixel, four of a row at once) */
void port_pixel_plan_walk_alone(struct port_pixel_plan *plan)
{
	plan->wide = 0;
	if (!plan->code)
		port_plan_code_of(plan);
}

int port_pixel_plan_rows_apart(struct port_pixel_plan const *plan)
{
	return plan->wide == 2;
}

/* the span pixel by pixel until the combiners, by the steps of the parts
   above, from the same inputs */
static __attribute__((noinline)) void port_wide_alone(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, int const columns[PORT_SPAN], long row,
	port_vec const *in, port_vec out[4])
{
	struct port_plan_wait *w = &port_plan_waits[band];
	float __attribute__((aligned(16))) shaded[PORT_SPAN][4];
	port_vec turned[4];
	long places[PORT_SPAN];
	unsigned lane;
	DWORD stage;
	int part;
	port_span_turn(&in[0], turned);
	memcpy(w->diffuse, turned, sizeof(turned));
	port_span_turn(&in[4], turned);
	memcpy(w->specular, turned, sizeof(turned));
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_span_turn(&in[8 + 4 * stage], turned);
		for (lane = 0; lane < PORT_SPAN; lane++)
			memcpy(w->texture[lane][stage], &turned[lane], sizeof(turned[lane]));
	}
	memcpy(w->fog, &in[24], sizeof(w->fog));
	for (lane = 0; lane < PORT_SPAN; lane++)
		places[lane] = columns[lane];
	if (planes)
	{
		/* (a draw whose stages go side by side has not set the triangle's
		   planes out: graphics_raster.c) */
		if (plan->wide != 2)
			port_pixel_plan_lods_triangle(plan, band, planes);
		port_pixel_plan_span_lods(plan, band, lanes, state, planes, places, row);
	}
	else
		for (lane = 0; lane < lanes; lane++)
			port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
				(float const (*)[4])w->texture[lane], w->fog[lane]);
	port_pixel_plan_span_shade(plan, band, lanes, state, shaded);
	for (stage = 0; plan->kill >> stage; stage++)
		for (lane = 0; lane < lanes && (plan->kill >> stage & 1); lane++)
			if (port_plan_bands[band].span_in[3 + stage][lane][3] < PORT_ALPHA_KILLED &&
				port_plan_bands[band].span_in[3 + stage][lane][3] >= -PORT_ALPHA_KILLED)
			{
				uint32_t const mark = PORT_PIXEL_LEFT_OUT;
				uint32_t was;
				memcpy(&was, &shaded[lane][3], sizeof(was));
				state->counts->shaded -= was != mark;
				memcpy(&shaded[lane][3], &mark, sizeof(mark));
			}
	for (part = 0; part < 4; part++)
		turned[part] = port_vload(shaded[part]);
	port_span_turn(turned, out);
}

#if PORT_WIDE_EIGHT
/* ---- a pass over the screen, for both forms of eight ----

   What graphics_pixel_lanes.h ("the stages of a pass over the screen as one
   step") keeps of a pass from one group of pixels to the next. */

#define PORT_EVEN_TEXELS 16      /* texels a pass's stages read at a pixel, four a stage */
#define PORT_EVEN_FAR 4096.0f    /* how far out a place in texels may lie */
#define PORT_EVEN_COLUMNS 640
static int port_pixel_even_value = -1;

/* the inputs (PORT_W(span)'s 25) of the eight pixels from COLUMN of ROW on, of the
   triangle OF is about, as the longer way works them out */
typedef void (*port_even_places)(void const *of, long column, long row, void *inputs);

static struct __attribute__((aligned(64))) port_wide_even
{
	int texels, stages;
	int scaled;                      /* some stage steps another power of two: ROWS, below */
	int plain;                       /* every stage reads its four parts, none a grey */
	int moved;                       /* stage 2's place comes from a texel: modes 17 and 9 */
	int given;                       /* some stage's places are off the grid: from PLACES */
	port_even_places places;
	void const *of;
	long row;                                  /* the row AT is for */
	struct
	{
		uint32_t const *at;                    /* column 0's texel on that row */
		BYTE const *bits;
		size_t pitch;
		int x, y, last;                        /* its place from the pixel's; the last row */
		int hold;                              /* held at the first and last row, else come round */
		unsigned parts;                        /* those a stage weighs */
	} texel[PORT_EVEN_TEXELS];
	struct
	{
		int slot, weighed, own, grey;
		int from[4];                           /* its four texels (the first alone when it weighs none) */
		float a, b;
	} stage[PORT_TEXTURE_STAGES];
	/* the rows weighed along themselves, of the thread that walks the band */
	struct port_even_rows *rows;
	struct
	{
		int top, bottom;                       /* which of its two rows (bottom -1: it weighs one) */
		float b;
	} between[PORT_TEXTURE_STAGES];
} port_wide_evens[PORT_PLAN_BANDS];

/* a stage's rows: the pass's columns and what they read (all of it equal:
   the columns are still right), where the rows come from (that too: the
   rows are), the texels of each column and the weight between them, and
   two of the texture's rows, a part after another, 2^24 times as large as
   the parts are (PORT_W(weigh_large)) */
#define PORT_EVEN_UNITS (PORT_EVEN_COLUMNS / 8 + 1)
struct port_even_rows
{
	struct port_even_stage
	{
		struct port_even_across
		{
			long from, to;                     /* the columns, FROM a multiple of eight */
			float x, step;                     /* column 0's place in texels, and the step */
			float corner, scale;               /* GIVEN: the first corner's coordinate at X, a STEP a column, */
			int last, wrap, linear, given;     /* and the texels a unit */
		} across;
		struct port_even_down
		{
			unsigned long draw;                /* the plan's number, new for each draw */
			BYTE const *bits;
			size_t pitch;
			float y, step, corner, scale;
			int last, wrap, own, given;
		} down;
		long of[2];                            /* the texture's rows held (-1: none) */
		unsigned char have[2][PORT_EVEN_UNITS];   /* which eight columns of each are worked out */
		unsigned char how[PORT_EVEN_UNITS];    /* how eight columns' texels are read (PORT_W(even_fill)) */
		int __attribute__((aligned(32))) at[2][8 * PORT_EVEN_UNITS];
		float __attribute__((aligned(32))) a[8 * PORT_EVEN_UNITS];
		float __attribute__((aligned(32))) number[2][4][8 * PORT_EVEN_UNITS];
	} stage[PORT_TEXTURE_STAGES];
};
static __thread struct port_even_rows *port_even_rows_own;
#endif

#define PORT_WIDE_LANES 4
#include "graphics_pixel_lanes.h"
#undef PORT_WIDE_LANES
#define PORT_WIDE_LANES 8
#if PORT_WIDE_AVX2
PORT_BUILT_FOR("avx2,fma,popcnt")
#include "graphics_pixel_lanes.h"
PORT_BUILT_END
#endif
#if PORT_WIDE_EIGHT
#define PORT_WIDE_HALVES
PORT_BUILT_FOR("sse4.1")
#include "graphics_pixel_lanes.h"
PORT_BUILT_END
#undef PORT_WIDE_HALVES
#endif
#undef PORT_WIDE_LANES

#pragma STDC FP_CONTRACT DEFAULT
