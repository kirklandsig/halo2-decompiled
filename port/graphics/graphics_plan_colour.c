/* port/graphics/graphics_plan_colour.c: a draw's colour program (the console's
   register combiners) from its plan: decoded once a draw (start with
   port_plan_program_of), then run for one pixel (port_plan_combine) or for a
   span of four (port_pixel_plan_span_shade). The same
   program as machine code is in graphics_combiners.c and graphics_combiners_eight.c.
   The latter also builds instruction lists for graphics_pixel_lanes.h.
   What neither form covers runs here.

   A stage pairs its four colour inputs with its four alpha inputs (A to D).
   Each pair fills one vector, with red, green and blue in the first three
   lanes and alpha in the fourth. The plan records which register each lane
   reads and how to map its value. Each stage's constants have their own slots.
   A mask says which lanes of a register each result replaces.

   The arithmetic follows the plain way (graphics_pixel_colour.c) in the
   same order and gives the same bits with the game's usual rounding.
   The input mappings use equivalent operations, shown below.

     mapping       the plain way        plan: kept, sign, times, plus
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
   zeros' signs included. Adding -0 preserves the sign of zero except
   when rounding downward, when +0 becomes -0. A sign
   flipped is a sign flipped (a NaN's too, as by the plain way's unary
   minus), and a product with a NaN gives that NaN back as the plain way's
   subtraction does. */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"
#include "graphics_shader_internal.h"   /* combiner words */

/* ---- the program decoded, once a draw ---- */

static unsigned port_plan_slot(unsigned reg, DWORD stage)
{
	return reg == PORT_REG_C0 ? PORT_PLAN_C0(stage) : reg == PORT_REG_C1 ? PORT_PLAN_C1(stage) : reg;
}

/* an input's mapping on one lane (the table at the head of this file) */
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

/* Prepare the input for both single pixels and spans.
   For one pixel, whole selects how to read the input. Use 1 to read
   a register as it is, 2 to repeat its alpha in all four lanes and
   0 to assemble the parts separately. Record which clamp and sign
   operations the reader can skip. For spans, record the source and
   mapping of each part. */
static void port_plan_input_steps(struct port_plan_stage *st, int k)
{
	struct port_plan_input *in = &st->input[k];
	int lane;
	in->whole = (unsigned char)(in->alpha_slot == in->color_slot && in->alpha_lane == 3 ? (in->color_alpha ? 2 : 1) : 0);
	in->clamp_all = (unsigned char)(st->clamp[k][0] && st->clamp[k][1] && st->clamp[k][2] && st->clamp[k][3]);
	in->clamp_none = (unsigned char)(!st->clamp[k][0] && !st->clamp[k][1] && !st->clamp[k][2] && !st->clamp[k][3]);
	in->negate_none = (unsigned char)(!st->negate[k][0] && !st->negate[k][1] && !st->negate[k][2] && !st->negate[k][3]);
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

/* a general stage's eight inputs, from the words of its colour and its alpha */
static void port_plan_inputs_of(struct port_plan_stage *st, DWORD stage, DWORD rgb_in, DWORD alpha_in)
{
	int k, lane;
	for (k = 0; k < 4; k++)
	{
		unsigned color = (rgb_in >> (24 - 8 * k)) & 0xff, alpha = (alpha_in >> (24 - 8 * k)) & 0xff;
		st->input[k].color_slot = (unsigned char)port_plan_slot(color & PORT_INPUT_REGISTER, stage);
		st->input[k].color_alpha = (unsigned char)((color >> PORT_INPUT_ALPHA_SHIFT) & 1);
		st->input[k].alpha_slot = (unsigned char)port_plan_slot(alpha & PORT_INPUT_REGISTER, stage);
		st->input[k].alpha_lane = (unsigned char)((alpha & PORT_INPUT_ALPHA) ? 3 : 2);
		for (lane = 0; lane < 3; lane++)
			port_plan_mapping(st, k, lane, color >> PORT_INPUT_MAPPING_SHIFT);
		port_plan_mapping(st, k, 3, alpha >> PORT_INPUT_MAPPING_SHIFT);
		port_plan_input_steps(st, k);
	}
}

/* Finds which result each register lane holds after a stage. It follows the
   plain way's write order, colour before alpha, keeps only the last result
   written to each lane, and groups the surviving writes by register and
   result. There are eight groups at most, the room in st->write: three
   results of the color half, two blues copied to alpha and three results of
   the alpha half. */
static void port_plan_writes_of(struct port_plan_stage *st, DWORD rgb_out, struct port_plan_outputs color,
	struct port_plan_outputs alpha)
{
	signed char from[16][4];     /* which result each register's lane is given (-1: none) */
	unsigned slot, source;
	int lane;
	memset(from, -1, sizeof(from));
	if (color.ab)
		for (lane = 0; lane < 3; lane++)
			from[color.ab][lane] = PORT_PLAN_AB;
	if (color.cd)
		for (lane = 0; lane < 3; lane++)
			from[color.cd][lane] = PORT_PLAN_CD;
	if (color.sum)
		for (lane = 0; lane < 3; lane++)
			from[color.sum][lane] = PORT_PLAN_SUM;
	if ((rgb_out & PORT_AB_BLUE_TO_ALPHA) && color.ab)
		from[color.ab][3] = PORT_PLAN_AB_BLUE;
	if ((rgb_out & PORT_CD_BLUE_TO_ALPHA) && color.cd)
		from[color.cd][3] = PORT_PLAN_CD_BLUE;
	if (alpha.ab)
		from[alpha.ab][3] = PORT_PLAN_AB;
	if (alpha.cd)
		from[alpha.cd][3] = PORT_PLAN_CD;
	if (alpha.sum)
		from[alpha.sum][3] = PORT_PLAN_SUM;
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
			/* the scaled products a write keeps */
			st->keep_ab |= source == PORT_PLAN_AB || source == PORT_PLAN_AB_BLUE;
			st->keep_cd |= source == PORT_PLAN_CD || source == PORT_PLAN_CD_BLUE;
		}
}

/* The output word selects dot products and whether to choose a product in place of their sum. */
enum { PORT_PLAN_CD_DOT = 0x1000, PORT_PLAN_AB_DOT = 0x2000, PORT_PLAN_MUX = 0x4000 };

/* a general stage's words to its plan */
static void port_plan_stage_of(struct port_plan_stage *st, D3DPIXELSHADERDEF const *def, DWORD i)
{
	DWORD const rgb_out = def->PSRGBOutputs[i], alpha_out = def->PSAlphaOutputs[i];
	struct port_plan_outputs const color = port_plan_outputs_of(rgb_out), alpha = port_plan_outputs_of(alpha_out);
	int lane;
	memset(st, 0, sizeof(*st));
	port_plan_inputs_of(st, i, def->PSRGBInputs[i], def->PSAlphaInputs[i]);
	/* A product is needed when the color half or the alpha half writes it or
	   a sum of it. All four lanes are then worked out, also those of a half
	   that writes neither. */
	st->need_ab = color.ab || color.sum || alpha.ab || alpha.sum;
	st->need_cd = color.cd || color.sum || alpha.cd || alpha.sum;
	st->need_sum = color.sum || alpha.sum;
	st->ab_dot = (rgb_out & PORT_PLAN_AB_DOT) != 0;
	st->cd_dot = (rgb_out & PORT_PLAN_CD_DOT) != 0;
	for (lane = 0; lane < 4; lane++)
	{
		DWORD const out = lane < 3 ? rgb_out : alpha_out;
		unsigned const mapping = (out >> 15) & 7;
		st->mux[lane] = (out & PORT_PLAN_MUX) ? -1 : 0;
		st->scale_bias[lane] = port_scale_bias[mapping];
		st->scale_factor[lane] = port_scale_factor[mapping];
		st->span_scale_bias[lane] = port_vsplat(port_scale_bias[mapping]);
		st->span_scale_factor[lane] = port_vsplat(port_scale_factor[mapping]);
	}
	st->muxes = ((rgb_out & PORT_PLAN_MUX) && color.sum) || ((alpha_out & PORT_PLAN_MUX) && alpha.sum);
	port_plan_writes_of(st, rgb_out, color, alpha);
}

/* The final combiner has its own constants in place of the stage's C0 and C1. */
static inline __attribute__((always_inline)) unsigned port_plan_final_slot(unsigned reg)
{
	return reg == PORT_REG_C0 ? PORT_PLAN_FINAL_C0 : reg == PORT_REG_C1 ? PORT_PLAN_FINAL_C1 : reg;
}

/* one of the final combiner's inputs, from its byte */
static void port_plan_final_of(struct port_plan_final_input *in, unsigned byte)
{
	unsigned reg = byte & PORT_INPUT_REGISTER, alpha = (byte >> PORT_INPUT_ALPHA_SHIFT) & 1;
	in->alpha = (unsigned char)alpha;
	in->invert = (unsigned char)((byte & PORT_INPUT_INVERT) != 0);
	in->slot = (unsigned char)port_plan_final_slot(reg);
	in->kind = reg == PORT_REG_V1R0 ? (alpha ? PORT_PLAN_FINAL_ZERO : PORT_PLAN_FINAL_SUM) :
		reg == PORT_REG_EF ? (alpha ? PORT_PLAN_FINAL_ZERO : PORT_PLAN_FINAL_EF) : PORT_PLAN_FINAL_SLOT;
}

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

/* Compute once per draw the mapped inputs that read only constants or
   zero, and the products whose two inputs are both known. */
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

/* Read a final combiner input from a register, V1 + R0, E times F or
   zero. Clamp it to [0, 1] before applying any inversion. port_final_sum_open
   leaves programs that need sums above 1 to the plain path. */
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

/* Mix B and C with the final combiner's weight A, before adding D. */
static inline __attribute__((always_inline)) port_vec port_plan_mix_abc(port_vec a, port_vec b, port_vec c)
{
	return a * b + (port_vsplat(1.0f) - a) * c;
}

/* Precompute the final combiner's constant inputs and, when possible,
   A * B + (1 - A) * C. Record whether each pixel needs V1 + R0 or
   E times F.
   E and F read both special results as zero. Only A through D can
   require them. */
static void port_plan_final_known_of(struct port_pixel_plan *plan, port_vec const *r)
{
	port_vec zero = port_vsplat(0.0f);
	int k;
	plan->needs_sum = plan->needs_ef = 0;
	for (k = 0; k < PORT_FINAL_INPUTS; k++)
	{
		plan->final_known[k] = port_plan_final_constant(plan->final[k]);
		if (plan->final_known[k])
			plan->final_value[k] = port_plan_final_read(r, plan->final[k], zero, zero);
		if (k >= PORT_FINAL_A && plan->final[k].kind == PORT_PLAN_FINAL_SUM)
			plan->needs_sum = 1;
		if (k >= PORT_FINAL_A && plan->final[k].kind == PORT_PLAN_FINAL_EF)
			plan->needs_ef = 1;
	}
	plan->abc_known = plan->final_known[PORT_FINAL_A] && plan->final_known[PORT_FINAL_B] && plan->final_known[PORT_FINAL_C];
	if (plan->abc_known)
		plan->abc_value = port_plan_mix_abc(plan->final_value[PORT_FINAL_A], plan->final_value[PORT_FINAL_B],
			plan->final_value[PORT_FINAL_C]);
	/* the same values in every lane, for the spans */
	for (k = 0; k < PORT_FINAL_INPUTS; k++)
	{
		int part;
		for (part = 0; part < 4; part++)
			plan->span_final[k][part] = port_vsplat(plan->final_known[k] ? plan->final_value[k][part] : 0.0f);
	}
	for (k = 0; k < 4; k++)
		plan->span_abc[k] = port_vsplat(plan->abc_known ? plan->abc_value[k] : 0.0f);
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

/* Return a mask of the registers the program names directly as inputs.
   Each slot below 16 has one bit. A reference to the special sum
   does not set the bits for V1 and R0. Check needs_sum separately. */
unsigned port_plan_registers_of(struct port_pixel_plan const *plan)
{
	unsigned named = plan->g_slot < 16 ? 1u << plan->g_slot : 0;
	DWORD i;
	int k, part;
	for (i = 0; i < plan->count; i++)
		for (k = 0; k < 4; k++)
			for (part = 0; part < 4; part++)
				if (plan->stages[i].span[k][part].slot < 16)
					named |= 1u << plan->stages[i].span[k][part].slot;
	for (k = 0; k < PORT_FINAL_INPUTS; k++)
		if (plan->final[k].kind == PORT_PLAN_FINAL_SLOT && plan->final[k].slot < 16)
			named |= 1u << plan->final[k].slot;
	return named;
}

/* the draw's pixel program, decoded */
void port_plan_program_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	D3DPIXELSHADERDEF const *def = &state->definition;
	unsigned const flags = def->PSFinalCombinerInputsEFG & 0xff;
	unsigned const g = (def->PSFinalCombinerInputsEFG >> PORT_FINAL_G_SHIFT) & 0xff;
	DWORD i;
	plan->count = def->PSCombinerCount & 0xff;
	if (plan->count > 8)
		plan->count = 8;
	plan->mux_msb = (def->PSCombinerCount & 0x100) != 0;
	for (i = 0; i < plan->count; i++)
		port_plan_stage_of(&plan->stages[i], def, i);
	port_plan_final_of(&plan->final[PORT_FINAL_E], (def->PSFinalCombinerInputsEFG >> 24) & 0xff);
	port_plan_final_of(&plan->final[PORT_FINAL_F], (def->PSFinalCombinerInputsEFG >> 16) & 0xff);
	port_plan_final_of(&plan->final[PORT_FINAL_A], (def->PSFinalCombinerInputsABCD >> 24) & 0xff);
	port_plan_final_of(&plan->final[PORT_FINAL_B], (def->PSFinalCombinerInputsABCD >> 16) & 0xff);
	port_plan_final_of(&plan->final[PORT_FINAL_C], (def->PSFinalCombinerInputsABCD >> 8) & 0xff);
	port_plan_final_of(&plan->final[PORT_FINAL_D], def->PSFinalCombinerInputsABCD & 0xff);
	plan->g_slot = port_plan_final_slot(g & PORT_INPUT_REGISTER);
	plan->g_lane = (g & PORT_INPUT_ALPHA) ? 3 : 2;
	plan->g_invert = (g & PORT_INPUT_INVERT) != 0;
	plan->v1_invert = (flags & PORT_FINAL_INVERT_V1) != 0;
	plan->r0_invert = (flags & PORT_FINAL_INVERT_R0) != 0;
	plan->sum_clamp = (flags & PORT_FINAL_CLAMP_SUM) != 0;
	/* (nothing sets the fog's colour while a draw is drawn) */
	plan->fog_color = port_plan_color(port_pixel_fog_word() | 0xff000000u);
	port_plan_constants_of(plan, state);
	plan->span_zero = (port_plan_registers_of(plan) | 1u << PORT_REG_R0) &
		~((1u << PORT_REG_V0) | (1u << PORT_REG_V1) | (1u << PORT_REG_FOG) | (0xfu << PORT_REG_T0));
}

/* ---- one pixel ---- */

/* Choose CD by the high or low bit of R0's alpha byte as the stage found it.
   The plan can use the faster rounding in port_plan_whole_of. */
static inline __attribute__((always_inline)) int port_plan_selects_cd(struct port_pixel_plan const *plan, float alpha)
{
	unsigned byte = (unsigned)port_plan_whole_of(plan, port_clamp(alpha, 0.0f, 1.0f) * 255.0f);
	return plan->mux_msb ? (byte & 0x80) != 0 : (byte & 1) != 0;
}

/* Bias, scale and clamp a combiner result in that order, for one pixel or a span. */
static inline __attribute__((always_inline)) port_vec port_plan_scaled(port_vec value, port_vec bias, port_vec factor)
{
	return port_vclamp((value - bias) * factor, -1.0f, 1.0f);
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
			int choose_cd = port_plan_selects_cd(plan, r[PORT_REG_R0][3]);
			sum = port_vselect(st->mux, choose_cd ? cd : ab, sum);
		}
		sum = port_plan_scaled(sum, st->scale_bias, st->scale_factor);
	}
	/* AB and CD scaled when a write keeps them (the values no write reads
	   are not worked out) */
	if (st->need_ab && st->keep_ab)
		ab = port_plan_scaled(ab, st->scale_bias, st->scale_factor);
	if (st->need_cd && st->keep_cd)
		cd = port_plan_scaled(cd, st->scale_bias, st->scale_factor);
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

static inline __attribute__((always_inline)) port_vec port_plan_final_input(struct port_pixel_plan const *plan,
	port_vec const *r, int k, port_vec sum, port_vec ef)
{
	return plan->final_known[k] ? plan->final_value[k] : port_plan_final_read(r, plan->final[k], sum, ef);
}

/* Add the clamped inputs after any inversions. A lane holds a channel or a pixel. */
static inline __attribute__((always_inline)) port_vec port_plan_v1_r0(struct port_pixel_plan const *plan,
	port_vec v1, port_vec r0)
{
	port_vec sum;
	v1 = port_vclamp(v1, 0.0f, 1.0f);
	r0 = port_vclamp(r0, 0.0f, 1.0f);
	if (plan->v1_invert)
		v1 = port_vsplat(1.0f) - v1;
	if (plan->r0_invert)
		r0 = port_vsplat(1.0f) - r0;
	sum = v1 + r0;
	return plan->sum_clamp ? port_vclamp(sum, 0.0f, 1.0f) : sum;
}

/* Run the stages on one pixel's registers in r. The final combiner
   computes A * B + (1 - A) * C + D for RGB and uses G for alpha.
   It clamps each result to [0, 1] and writes it to out. */
void port_plan_combine(struct port_pixel_plan const *plan, port_vec *r, float out[4])
{
	port_vec zero = port_vsplat(0.0f), e, f, sum = zero, ef = zero, a, b, c, d, rgb;
	float g;
	DWORD i;
	for (i = 0; i < plan->count; i++)
		port_plan_stage_run(plan, &plan->stages[i], r);
	/* V1 + R0 and E times F where an input reads them (an input reads
	   either or neither) */
	if (plan->needs_ef)
	{
		e = port_plan_final_input(plan, r, PORT_FINAL_E, zero, zero);
		f = port_plan_final_input(plan, r, PORT_FINAL_F, zero, zero);
		ef = e * f;
	}
	if (plan->needs_sum)
		sum = port_plan_v1_r0(plan, r[PORT_REG_V1], r[PORT_REG_R0]);
	d = port_plan_final_input(plan, r, PORT_FINAL_D, sum, ef);
	g = port_clamp(r[plan->g_slot][plan->g_lane], 0.0f, 1.0f);
	if (plan->g_invert)
		g = 1.0f - g;
	if (plan->abc_known)
		rgb = port_vclamp(plan->abc_value + d, 0.0f, 1.0f);
	else
	{
		a = port_plan_final_input(plan, r, PORT_FINAL_A, sum, ef);
		b = port_plan_final_input(plan, r, PORT_FINAL_B, sum, ef);
		c = port_plan_final_input(plan, r, PORT_FINAL_C, sum, ef);
		rgb = port_vclamp(port_plan_mix_abc(a, b, c) + d, 0.0f, 1.0f);
	}
	out[0] = rgb[0];
	out[1] = rgb[1];
	out[2] = rgb[2];
	out[3] = port_clamp(g, 0.0f, 1.0f);
}

/* ---- spans: PORT_SPAN pixels through the combiners together ----

   For one pixel, a register is one vector of four parts (RGBA). For a
   span, it is four vectors, each holding one part of four pixels. This
   lets all four pixels share the decisions about inputs, mappings and
   writes. The arithmetic stays in the same order for each pixel, down
   to adding a dot product's red and green before its blue.

   port_pixel_plan_span_pixel reads a pixel's textures and saves its
   inputs. The rasteriser calls it directly or waits for
   port_pixel_plan_span_lods to work out the span's levels first.

   port_pixel_plan_span_shade runs the combiners and returns all four
   colours in pixel order. Unused lanes repeat the first pixel. In check mode
   each pixel's colour is compared bit for bit with the plain way's.
   The plain rasterizer calls it at four pixels or the end of a row and
   finishes the pixels in order. If a texture level calculation fails,
   the wide rasterizer also calls it for groups of up to four pixels
   on one row, then finishes the wide span together. The live lanes cover
   distinct pixels of one triangle, so no pixel's blend, depth or stencil
   test reads a value another lane writes. */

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
	port_pixel_textures(state, texture, (float (*)[4])t);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		b->span_in[3 + stage][lane] = t[PORT_REG_T0 + stage];
	state->counts->shaded++;
	if (plan->check)
		port_plan_shade_reference(b, state, diffuse, specular, texture, fog, b->span_reference[lane]);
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

/* Give an input's four parts for the span: the values known for the whole
   draw, or the registers read. port_plan_input_of does this for one pixel. */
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

/* Multiply two inputs part by part for the span. For a dot product, put the
   sum (red plus green, plus blue) in the three color parts.
   port_plan_product does this for one pixel. */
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

/* Run one combiner stage for four pixels, one color component at a time.
   Compute the products AB and CD that the stage needs. Each component
   can take their sum or use a bit of each pixel's R0 alpha to choose
   between them. Scale the results and write only the register components
   selected by the plan. port_plan_stage_run does this for one pixel. */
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
				choose[pixel] = port_plan_selects_cd(plan, s[PORT_REG_R0][3][pixel]) ? -1 : 0;
			for (part = 0; part < 4; part++)
				if (st->mux[part])
					sum[part] = port_vselect(choose, cd[part], ab[part]);
		}
		for (part = 0; part < 4; part++)
			sum[part] = port_plan_scaled(sum[part], st->span_scale_bias[part], st->span_scale_factor[part]);
	}
	/* as port_plan_stage_run, AB and CD scaled when a write keeps them */
	if (st->need_ab && st->keep_ab)
		for (part = 0; part < 4; part++)
			ab[part] = port_plan_scaled(ab[part], st->span_scale_bias[part], st->span_scale_factor[part]);
	if (st->need_cd && st->keep_cd)
		for (part = 0; part < 4; part++)
			cd[part] = port_plan_scaled(cd[part], st->span_scale_bias[part], st->span_scale_factor[part]);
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

/* Read one component for the span. All PORT_PLAN_FINAL_ZERO inputs were
   evaluated by port_plan_final_known_of, including any inversion. */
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
	default: value = s[in.slot][in.alpha ? 3 : part]; break;
	}
	value = port_vclamp(value, 0.0f, 1.0f);
	return in.invert ? port_vsplat(1.0f) - value : value;
}

/* Run the stages and the final combiner for the span's four pixels. The stages
   write their results into the registers s. OUT receives red, green, blue and
   alpha, a vector of four pixels each. The steps are port_plan_combine's, part
   by part. */
void port_span_combine(struct port_pixel_plan const *plan, port_vec (*s)[4], port_vec out[4])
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
			port_vec e = port_span_final_input(plan, s, PORT_FINAL_E, part, zero, zero);
			port_vec f = port_span_final_input(plan, s, PORT_FINAL_F, part, zero, zero);
			ef = e * f;
		}
		if (plan->needs_sum)
			sum = port_plan_v1_r0(plan, s[PORT_REG_V1][part], s[PORT_REG_R0][part]);
		d = port_span_final_input(plan, s, PORT_FINAL_D, part, sum, ef);
		if (plan->abc_known)
			out[part] = port_vclamp(plan->span_abc[part] + d, 0.0f, 1.0f);
		else
		{
			port_vec a = port_span_final_input(plan, s, PORT_FINAL_A, part, sum, ef);
			port_vec b = port_span_final_input(plan, s, PORT_FINAL_B, part, sum, ef);
			port_vec c = port_span_final_input(plan, s, PORT_FINAL_C, part, sum, ef);
			out[part] = port_vclamp(port_plan_mix_abc(a, b, c) + d, 0.0f, 1.0f);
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
	/* the lanes past the span's pixels take its first pixel's inputs */
	for (lane = lanes; lane < PORT_SPAN; lane++)
		for (k = 0; k < PORT_SPAN_INPUTS; k++)
			b->span_in[k][lane] = b->span_in[k][0];
	/* Clear the registers the program reads that the inputs do not
	   fill completely. This includes R0, whose alpha alone is set below. */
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
	/* The machine code leaves RGBA in span_work[12] through [15].
	   In check mode run both versions from the same registers, compare
	   their results and keep port_span_combine's. */
	if (!plan->code)
		port_span_combine(plan, s, parts);
	else if (!plan->code_check)
	{
		plan->code(s);
		memcpy(parts, &b->span_work[12], sizeof(parts));
	}
	else
	{
		port_vec code_parts[4];
		memcpy(b->span_saved, s, sizeof(b->span_saved));
		plan->code(s);
		memcpy(code_parts, &b->span_work[12], sizeof(code_parts));
		memcpy(s, b->span_saved, sizeof(b->span_saved));
		port_span_combine(plan, s, parts);
		b->code_compared++;
		if (memcmp(code_parts, parts, sizeof(parts)) != 0)
			b->code_different++;
	}
	port_span_turn(parts, pixels);
	/* all four rows, even for a short span: a copy of a known size,
	   made in line */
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
