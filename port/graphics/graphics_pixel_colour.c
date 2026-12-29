/* port/graphics/graphics_pixel_colour.c: the plain way for a draw's colour program
   (the console's register combiners): port_combine decodes the program's words
   again for each pixel. graphics_plan_colour.c, graphics_combiners.c and
   graphics_combiners_eight.c use a plan made once per draw. The plain way
   supplies the reference results for checking them.

   A program has up to eight general stages and a final combiner. A general
   stage reads four inputs, A, B, C and D, once for color and once for alpha.
   It makes the products AB and CD and a third result: their sum, or the one of
   the two that R0's alpha selects (the multiplexer). Each result can go to a
   register. A general stage's input byte holds the register in bits 0 to 3,
   the choice of its alpha in bit 4 and the mapping in bits 5 to 7.
   The final combiner gives A * B + (1 - A) * C + D as the color and its input
   G as the alpha. Its inputs A to D can also read V1 + R0 and E * F.
   V0 and V1 are the vertex colors, T0 to T3 the texture stages' results and
   C0 and C1 the constants. R0 starts with T0's alpha. The PORT_REG_ names in
   graphics_plan.h give the registers' numbers.

   What the game's code shows:
   - interface_quad_set_material's words for the text (two stages:
     the texture times a constant, then times the vertex colour; the final
     combiner takes the result), with its constants packed by
     pack_color4f (alpha in the top byte, then red, green, blue).
     PSTextureModes holds 5 bits a stage (interface_quad_set_material builds it), 1 for
     a stage that reads a 2D texture.

   The words' meaning (inputs, mappings, outputs, the final combiner) and the
   combiners' arithmetic follow the public, open-source descriptions of the graphics
   unit and the public register combiner specification, said here in the port's own
   words; every value above agrees with them. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"
#include "graphics_shader_internal.h"   /* combiner words */

/* an input's mapping (the input byte's bits 5 to 7) */
static inline __attribute__((always_inline)) float port_map(float value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 0: return port_clamp(value, 0.0f, 1.0f);                  /* unsigned */
	case 1: return 1.0f - port_clamp(value, 0.0f, 1.0f);           /* unsigned, inverted */
	case 2: return 2.0f * port_clamp(value, 0.0f, 1.0f) - 1.0f;    /* expanded */
	case 3: return -2.0f * port_clamp(value, 0.0f, 1.0f) + 1.0f;   /* expanded, negated */
	case 4: return port_clamp(value, 0.0f, 1.0f) - 0.5f;           /* half bias */
	case 5: return -port_clamp(value, 0.0f, 1.0f) + 0.5f;          /* half bias, negated */
	case 6: return value;                                           /* signed */
	default: return -value;                                         /* signed, negated */
	}
}

/* Map the register's alpha (bit 4 set) or blue into an alpha input. */
static inline __attribute__((always_inline)) float port_alpha_input(float const registers[16][4], unsigned byte)
{
	return port_map(registers[byte & 15][byte & PORT_INPUT_ALPHA ? 3 : 2], byte >> 5);
}

/* The RGB and alpha output words share the multiplexer and scale fields. */
enum
{
	PORT_COMBINER_CD_DOT = 0x1000,
	PORT_COMBINER_AB_DOT = 0x2000,
	PORT_COMBINER_MUX = 0x4000,
	PORT_COMBINER_SCALE_SHIFT = 15
};

/* Bits 15 to 17 of the output word select a column in both tables.
   Subtract the bias first, then multiply by the scale factor. */
float const port_scale_bias[8] = { 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f };
float const port_scale_factor[8] = { 1.0f, 1.0f, 2.0f, 2.0f, 4.0f, 1.0f, 0.5f, 1.0f };

static inline __attribute__((always_inline)) float port_scale(float value, unsigned mapping)
{
	return (value - port_scale_bias[mapping & 7]) * port_scale_factor[mapping & 7];
}

/* The multiplexer takes CD when the selected bit of R0's alpha byte is set. */
static inline __attribute__((always_inline)) int port_r0_selects_cd(float alpha, int mux_msb)
{
	unsigned byte = (unsigned)port_whole_of(port_clamp(alpha, 0.0f, 1.0f) * 255.0f);
	return mux_msb ? (byte & 0x80) != 0 : (byte & 1) != 0;
}

/* A stage's alpha results and the registers they go to (0 for none).
   The color half and the alpha half read the same registers. So the results
   are kept until both calculations finish, then color is written before
   alpha. */
struct port_alpha_out
{
	float ab, cd, sum;
	struct port_plan_outputs dest;
};

/* Compute the alpha products and their sum or choice before scaling any of them. */
static inline __attribute__((always_inline)) void port_combiner_alpha(float const registers[16][4],
	DWORD inputs, DWORD outputs, int mux_msb, struct port_alpha_out *out)
{
	unsigned mapping = (outputs >> PORT_COMBINER_SCALE_SHIFT) & 7;
	struct port_plan_outputs const dest = port_plan_outputs_of(outputs);
	/* Separate stores let 32-bit Clang keep the alpha destinations in registers. */
	out->dest.ab = dest.ab;
	out->dest.cd = dest.cd;
	out->dest.sum = dest.sum;
	if (out->dest.ab || out->dest.sum)
		out->ab = port_alpha_input(registers, inputs >> 24) * port_alpha_input(registers, (inputs >> 16) & 0xff);
	if (out->dest.cd || out->dest.sum)
		out->cd = port_alpha_input(registers, (inputs >> 8) & 0xff) * port_alpha_input(registers, inputs & 0xff);
	if (out->dest.sum)
	{
		float sum;
		if (outputs & PORT_COMBINER_MUX)
			sum = port_r0_selects_cd(registers[PORT_REG_R0][3], mux_msb) ? out->cd : out->ab;
		else
			sum = out->ab + out->cd;
		out->sum = port_clamp(port_scale(sum, mapping), -1.0f, 1.0f);
	}
	if (out->dest.ab)
		out->ab = port_clamp(port_scale(out->ab, mapping), -1.0f, 1.0f);
	if (out->dest.cd)
		out->cd = port_clamp(port_scale(out->cd, mapping), -1.0f, 1.0f);
}

static inline __attribute__((always_inline)) port_vec port_vmap(port_vec value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 0: return port_vclamp(value, 0.0f, 1.0f);
	case 1: return port_vsplat(1.0f) - port_vclamp(value, 0.0f, 1.0f);
	case 2: return port_vsplat(2.0f) * port_vclamp(value, 0.0f, 1.0f) - port_vsplat(1.0f);
	case 3: return port_vsplat(-2.0f) * port_vclamp(value, 0.0f, 1.0f) + port_vsplat(1.0f);
	case 4: return port_vclamp(value, 0.0f, 1.0f) - port_vsplat(0.5f);
	case 5: return -port_vclamp(value, 0.0f, 1.0f) + port_vsplat(0.5f);
	case 6: return value;
	default: return -value;
	}
}

/* Map the register's color, or its alpha in every part when bit 4 is set,
   into a color input. */
static inline __attribute__((always_inline)) port_vec port_vinput(float const registers[16][4], unsigned byte)
{
	unsigned reg = byte & 15;
	port_vec v;
	if (byte & PORT_INPUT_ALPHA)
		v = port_vsplat(registers[reg][3]);
	else
		v = port_vload(registers[reg]);
	return port_vmap(v, (byte >> 5) & 7);
}

/* Multiply two mapped inputs by channel, or repeat their RGB dot product in every lane. */
static inline __attribute__((always_inline)) port_vec port_combiner_product(float const registers[16][4],
	unsigned first, unsigned second, int dot)
{
	port_vec product = port_vinput(registers, first) * port_vinput(registers, second);
	return dot ? port_vsplat(product[0] + product[1] + product[2]) : product;
}

struct port_rgb_out
{
	port_vec ab, cd, sum;
	struct port_plan_outputs dest;
	DWORD outputs;
};

/* Compute the RGB results that this stage needs and save them for
   port_combiner_write_rgb. AB and CD can each be a product by channel
   or a dot product repeated in all three channels. The third result
   is their sum or the one that R0's alpha selects.
   Compute that result before scaling and clamping the products.
   The first three lanes of each vector hold red, green and blue.
   The fourth is calculated and discarded. Each channel follows the
   same separate single-precision steps as alpha, in the same order.
   No two steps are combined. */
static void port_combiner_rgb(float const registers[16][4], DWORD inputs, DWORD outputs, int mux_msb,
	struct port_rgb_out *out)
{
	unsigned mapping = (outputs >> PORT_COMBINER_SCALE_SHIFT) & 7;
	int ab_dot = (outputs & PORT_COMBINER_AB_DOT) != 0;
	int cd_dot = (outputs & PORT_COMBINER_CD_DOT) != 0;
	int mux = (outputs & PORT_COMBINER_MUX) != 0;
	int need_ab, need_cd;
	port_vec bias = port_vsplat(port_scale_bias[mapping]), factor = port_vsplat(port_scale_factor[mapping]);
	out->dest = port_plan_outputs_of(outputs);
	out->outputs = outputs;
	need_ab = out->dest.ab || out->dest.sum;
	need_cd = out->dest.cd || out->dest.sum;
	if (need_ab)
		out->ab = port_combiner_product(registers, (inputs >> 24) & 0xff, (inputs >> 16) & 0xff, ab_dot);
	if (need_cd)
		out->cd = port_combiner_product(registers, (inputs >> 8) & 0xff, inputs & 0xff, cd_dot);
	if (out->dest.sum)
	{
		port_vec sum;
		if (mux)
			sum = port_r0_selects_cd(registers[PORT_REG_R0][3], mux_msb) ? out->cd : out->ab;
		else
			sum = out->ab + out->cd;
		out->sum = port_vclamp((sum - bias) * factor, -1.0f, 1.0f);
	}
	if (need_ab)
		out->ab = port_vclamp((out->ab - bias) * factor, -1.0f, 1.0f);
	if (need_cd)
		out->cd = port_vclamp((out->cd - bias) * factor, -1.0f, 1.0f);
}

/* Write RGB in AB, CD, sum order. If destinations coincide, the last
   write wins. Bits 19 and 18 also copy AB's and CD's blue into alpha,
   respectively, whether or not the products are dot products. */
static inline __attribute__((always_inline)) void port_combiner_write_rgb(float next[16][4],
	struct port_rgb_out const *out)
{
	int i;
	if (out->dest.ab)
		for (i = 0; i < 3; i++)
			next[out->dest.ab][i] = out->ab[i];
	if (out->dest.cd)
		for (i = 0; i < 3; i++)
			next[out->dest.cd][i] = out->cd[i];
	if (out->dest.sum)
		for (i = 0; i < 3; i++)
			next[out->dest.sum][i] = out->sum[i];
	if ((out->outputs & PORT_AB_BLUE_TO_ALPHA) && out->dest.ab)
		next[out->dest.ab][3] = out->ab[2];
	if ((out->outputs & PORT_CD_BLUE_TO_ALPHA) && out->dest.cd)
		next[out->dest.cd][3] = out->cd[2];
}

/* Alpha writes replace any blue copied by the colour half. The last write wins. */
static inline __attribute__((always_inline)) void port_combiner_write_alpha(float next[16][4],
	struct port_alpha_out const *out)
{
	if (out->dest.ab)
		next[out->dest.ab][3] = out->ab;
	if (out->dest.cd)
		next[out->dest.cd][3] = out->cd;
	if (out->dest.sum)
		next[out->dest.sum][3] = out->sum;
}

/* G reads the register itself, even for the two special RGB inputs.
   Bit 4 selects alpha or blue and bit 5 inverts the clamped value. */
static inline __attribute__((always_inline)) float port_final_alpha(float const registers[16][4], unsigned byte)
{
	unsigned reg = byte & 15, invert = (byte >> 5) & 1;
	float value = registers[reg][byte & PORT_INPUT_ALPHA ? 3 : 2];
	value = port_clamp(value, 0.0f, reg == PORT_REG_V1R0 && !invert ? 2.0f : 1.0f);
	return invert ? 1.0f - value : value;
}

/* Read a final combiner input as RGB. Bit 4 selects the register's
   alpha for all three components. V1 + R0 and E times F have zero alpha.
   An uninverted V1 + R0 can reach 2 unless flag 0x80 limits it to 1. */
static inline __attribute__((always_inline)) port_vec port_vfinal_input(float const registers[16][4],
	unsigned byte, port_vec sum, port_vec ef)
{
	unsigned reg = byte & 15, use_alpha = byte & PORT_INPUT_ALPHA, invert = (byte >> 5) & 1;
	port_vec value;
	if (reg == PORT_REG_V1R0)
		value = use_alpha ? port_vsplat(0.0f) : sum;
	else if (reg == PORT_REG_EF)
		value = use_alpha ? port_vsplat(0.0f) : ef;
	else
		value = use_alpha ? port_vsplat(registers[reg][3]) : port_vload(registers[reg]);
	value = port_vclamp(value, 0.0f, reg == PORT_REG_V1R0 && !invert ? 2.0f : 1.0f);
	return invert ? port_vsplat(1.0f) - value : value;
}

/* whether any of an inputs word's four bytes names the register */
static inline __attribute__((always_inline)) int port_inputs_name(DWORD inputs, unsigned reg)
{
	return (inputs & 15) == reg || ((inputs >> 8) & 15) == reg || ((inputs >> 16) & 15) == reg ||
		((inputs >> 24) & 15) == reg;
}

/* Run up to eight general stages and the final combiner for one pixel.
   The caller supplies the initial registers. Stages update them in place.
   OUT receives the final red, green, blue and alpha. */
void port_combine(struct port_pixel_state const *state, float registers[16][4], float out[4])
{
	D3DPIXELSHADERDEF const *def = &state->definition;
	DWORD count = def->PSCombinerCount & 0xff, i;
	int mux_msb = (def->PSCombinerCount & 0x100) != 0;
	int unique_c0 = (def->PSCombinerCount & 0x1000) != 0, unique_c1 = (def->PSCombinerCount & 0x10000) != 0;
	float g;
	port_vec e, f, ef = port_vsplat(0.0f), sum = port_vsplat(0.0f), v1, r0, a, b, c, d, rgb_out;
	unsigned flags = def->PSFinalCombinerInputsEFG & 0xff;
	if (count > 8)
		count = 8;
	for (i = 0; i < count; i++)
	{
		struct port_rgb_out rgb;
		struct port_alpha_out alpha;
		/* Load the constants this stage's input words name. Each uses either
		   the stage's own entry or the entry for stage 0. */
		DWORD rgb_in = def->PSRGBInputs[i], alpha_in = def->PSAlphaInputs[i];
		if (port_inputs_name(rgb_in, PORT_REG_C0) || port_inputs_name(alpha_in, PORT_REG_C0))
			port_word_color(def->PSConstant0[unique_c0 ? i : 0], registers[PORT_REG_C0]);
		if (port_inputs_name(rgb_in, PORT_REG_C1) || port_inputs_name(alpha_in, PORT_REG_C1))
			port_word_color(def->PSConstant1[unique_c1 ? i : 0], registers[PORT_REG_C1]);
		port_combiner_rgb((float const (*)[4])registers, rgb_in, def->PSRGBOutputs[i], mux_msb, &rgb);
		port_combiner_alpha((float const (*)[4])registers, alpha_in, def->PSAlphaOutputs[i], mux_msb, &alpha);
		port_combiner_write_rgb(registers, &rgb);
		port_combiner_write_alpha(registers, &alpha);
	}
	/* the final combiner: its own two constants */
	port_word_color(state->final_constants[0], registers[PORT_REG_C0]);
	port_word_color(state->final_constants[1], registers[PORT_REG_C1]);

	/* E and F read zero from the two special registers. Compute V1 + R0
	   and E times F afterwards so A through D can use them. */
	e = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsEFG >> 24) & 0xff, sum, ef);
	f = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsEFG >> 16) & 0xff, sum, ef);
	v1 = port_vclamp(port_vload(registers[PORT_REG_V1]), 0.0f, 1.0f);
	r0 = port_vclamp(port_vload(registers[PORT_REG_R0]), 0.0f, 1.0f);
	if (flags & PORT_FINAL_INVERT_V1)
		v1 = port_vsplat(1.0f) - v1;
	if (flags & PORT_FINAL_INVERT_R0)
		r0 = port_vsplat(1.0f) - r0;
	sum = v1 + r0;
	if (flags & PORT_FINAL_CLAMP_SUM)
		sum = port_vclamp(sum, 0.0f, 1.0f);
	ef = e * f;
	a = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 24) & 0xff, sum, ef);
	b = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 16) & 0xff, sum, ef);
	c = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 8) & 0xff, sum, ef);
	d = port_vfinal_input((float const (*)[4])registers, def->PSFinalCombinerInputsABCD & 0xff, sum, ef);
	g = port_final_alpha(registers, (def->PSFinalCombinerInputsEFG >> PORT_FINAL_G_SHIFT) & 0xff);
	rgb_out = port_vclamp(a * b + (port_vsplat(1.0f) - a) * c + d, 0.0f, 1.0f);
	for (i = 0; i < 3; i++)
		out[i] = rgb_out[i];
	out[3] = port_clamp(g, 0.0f, 1.0f);
}
