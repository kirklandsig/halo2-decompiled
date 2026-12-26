/* port/graphics/graphics_pixel_colour.c: a pixel's colour program one pixel at a
   time: the console's register combiners, whose words are decoded again at every
   pixel (port_combine): the plain way, *the interpreter*. graphics_plan_colour.c,
   graphics_combiners.c and graphics_combiners_eight.c do the same from a plan made
   once a draw, and are held against it.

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

/* one input byte, for the colour part (three values: the register's
   colour, or its alpha three times when bit 4 is set) or the alpha part
   (one value: the alpha, or the blue when bit 4 is clear) */
static inline __attribute__((always_inline)) void port_input(float const registers[16][4], unsigned byte,
	int alpha_portion, float out[3])
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, mapping = (byte >> 5) & 7;
	int i;
	if (alpha_portion)
	{
		out[0] = port_map(registers[reg][use_alpha ? 3 : 2], mapping);
		return;
	}
	for (i = 0; i < 3; i++)
		out[i] = port_map(registers[reg][use_alpha ? 3 : i], mapping);
}

/* an output's scale and bias (the output word's bits 15 to 17): 1 bias,
   2 shift left 1, 3 bias and shift left 1, 4 shift left 2, 6 shift right
   1, the others none. As a bias taken off and a factor, with no branch
   (taking off 0 and multiplying by 1 leave a value as it is) */
float const port_scale_bias[8] = { 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f };
float const port_scale_factor[8] = { 1.0f, 1.0f, 2.0f, 2.0f, 4.0f, 1.0f, 0.5f, 1.0f };

static inline __attribute__((always_inline)) float port_scale(float value, unsigned mapping)
{
	return (value - port_scale_bias[mapping & 7]) * port_scale_factor[mapping & 7];
}

/* one general combiner stage's half (colour or alpha): the inputs word,
   the outputs word; the results kept in OUT for port_combiner_write (the
   stage reads every register as it was before the stage: both halves are
   worked out first, then written in the order the stage writes them) */
struct port_half_out
{
	float ab[3], cd[3], sum[3];
	unsigned ab_out, cd_out, sum_out;
	DWORD outputs;
	int alpha_portion;
};

static void port_combiner_half(float const registers[16][4], DWORD inputs, DWORD outputs, int alpha_portion,
	int mux_msb, struct port_half_out *out)
{
	int n = alpha_portion ? 1 : 3, i;
	float a[3], b[3], c[3], d[3];
	float *ab = out->ab, *cd = out->cd, *sum = out->sum;
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = !alpha_portion && (outputs & 0x2000), cd_dot = !alpha_portion && (outputs & 0x1000);
	int mux = (outputs & 0x4000) != 0;
	out->ab_out = (outputs >> 4) & 15;
	out->cd_out = outputs & 15;
	out->sum_out = (outputs >> 8) & 15;
	out->outputs = outputs;
	out->alpha_portion = alpha_portion;
	/* only what an output keeps is worked out: a product no output and no
	   sum takes, a sum no output takes and a half with every output
	   discarded are left out */
	int need_ab = out->ab_out || out->sum_out, need_cd = out->cd_out || out->sum_out;
	if (need_ab)
	{
		port_input(registers, (inputs >> 24) & 0xff, alpha_portion, a);
		port_input(registers, (inputs >> 16) & 0xff, alpha_portion, b);
		if (ab_dot)
			ab[0] = ab[1] = ab[2] = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		else
			for (i = 0; i < n; i++)
				ab[i] = a[i] * b[i];
	}
	if (need_cd)
	{
		port_input(registers, (inputs >> 8) & 0xff, alpha_portion, c);
		port_input(registers, inputs & 0xff, alpha_portion, d);
		if (cd_dot)
			cd[0] = cd[1] = cd[2] = c[0] * d[0] + c[1] * d[1] + c[2] * d[2];
		else
			for (i = 0; i < n; i++)
				cd[i] = c[i] * d[i];
	}
	for (i = 0; i < n; i++)
	{
		if (out->sum_out)
		{
			if (mux)
			{
				/* R0's alpha chooses: its top bit (mux_msb) or its low bit */
				unsigned r0a = (unsigned)port_whole_of(port_clamp(registers[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
				int choose_cd = mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
				sum[i] = choose_cd ? cd[i] : ab[i];
			}
			else
				sum[i] = ab[i] + cd[i];
			sum[i] = port_clamp(port_scale(sum[i], mapping), -1.0f, 1.0f);
		}
		if (need_ab)
			ab[i] = port_clamp(port_scale(ab[i], mapping), -1.0f, 1.0f);
		if (need_cd)
			cd[i] = port_clamp(port_scale(cd[i], mapping), -1.0f, 1.0f);
	}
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

/* port_input's colour part: the register's colour, or its alpha in every
   part when bit 4 is set */
static inline __attribute__((always_inline)) port_vec port_vinput(float const registers[16][4], unsigned byte)
{
	unsigned reg = byte & 15;
	port_vec v;
	if ((byte >> 4) & 1)
		v = port_vsplat(registers[reg][3]);
	else
		memcpy(&v, registers[reg], sizeof(v));
	return port_vmap(v, (byte >> 5) & 7);
}

struct port_rgb_out
{
	port_vec ab, cd, sum;
	unsigned ab_out, cd_out, sum_out;
	DWORD outputs;
};

/* the colour half on four-wide vectors (the colour's three parts in the
   first three; the fourth is worked out and never kept). Each part goes
   through the same single-precision steps in the same order as
   port_combiner_half's (no step joins two, none is reordered), so the
   values are the same */
static void port_combiner_rgb(float const registers[16][4], DWORD inputs, DWORD outputs, int mux_msb,
	struct port_rgb_out *out)
{
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = (outputs & 0x2000) != 0, cd_dot = (outputs & 0x1000) != 0, mux = (outputs & 0x4000) != 0;
	int need_ab, need_cd;
	port_vec bias = port_vsplat(port_scale_bias[mapping]), factor = port_vsplat(port_scale_factor[mapping]);
	out->ab_out = (outputs >> 4) & 15;
	out->cd_out = outputs & 15;
	out->sum_out = (outputs >> 8) & 15;
	out->outputs = outputs;
	need_ab = out->ab_out || out->sum_out;
	need_cd = out->cd_out || out->sum_out;
	if (need_ab)
	{
		port_vec p = port_vinput(registers, (inputs >> 24) & 0xff) * port_vinput(registers, (inputs >> 16) & 0xff);
		out->ab = ab_dot ? port_vsplat(p[0] + p[1] + p[2]) : p;
	}
	if (need_cd)
	{
		port_vec p = port_vinput(registers, (inputs >> 8) & 0xff) * port_vinput(registers, inputs & 0xff);
		out->cd = cd_dot ? port_vsplat(p[0] + p[1] + p[2]) : p;
	}
	if (out->sum_out)
	{
		port_vec sum;
		if (mux)
		{
			/* R0's alpha chooses: its top bit (mux_msb) or its low bit */
			unsigned r0a = (unsigned)port_whole_of(port_clamp(registers[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
			int choose_cd = mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
			sum = choose_cd ? out->cd : out->ab;
		}
		else
			sum = out->ab + out->cd;
		out->sum = port_vclamp((sum - bias) * factor, -1.0f, 1.0f);
	}
	if (need_ab)
		out->ab = port_vclamp((out->ab - bias) * factor, -1.0f, 1.0f);
	if (need_cd)
		out->cd = port_vclamp((out->cd - bias) * factor, -1.0f, 1.0f);
}

/* the colour half's results into the registers: each output's three
   parts (for each part the same write is the last as in
   port_combiner_write's order), then a dot product's blue into the alpha */
static inline __attribute__((always_inline)) void port_combiner_write_rgb(float next[16][4],
	struct port_rgb_out const *out)
{
	int i;
	if (out->ab_out)
		for (i = 0; i < 3; i++)
			next[out->ab_out][i] = out->ab[i];
	if (out->cd_out)
		for (i = 0; i < 3; i++)
			next[out->cd_out][i] = out->cd[i];
	if (out->sum_out)
		for (i = 0; i < 3; i++)
			next[out->sum_out][i] = out->sum[i];
	if ((out->outputs & 0x80000) && out->ab_out)
		next[out->ab_out][3] = out->ab[2];
	if ((out->outputs & 0x40000) && out->cd_out)
		next[out->cd_out][3] = out->cd[2];
}

/* a half's results into the registers, in the order the stage writes
   them */
static void port_combiner_write(float next[16][4], struct port_half_out const *out)
{
	int i;
	if (out->alpha_portion)
	{
		if (out->ab_out)
			next[out->ab_out][3] = out->ab[0];
		if (out->cd_out)
			next[out->cd_out][3] = out->cd[0];
		if (out->sum_out)
			next[out->sum_out][3] = out->sum[0];
		return;
	}
	for (i = 0; i < 3; i++)
	{
		if (out->ab_out)
			next[out->ab_out][i] = out->ab[i];
		if (out->cd_out)
			next[out->cd_out][i] = out->cd[i];
		if (out->sum_out)
			next[out->sum_out][i] = out->sum[i];
	}
	/* the blue of a dot product into the alpha as well (bits 18 and 19) */
	if ((out->outputs & 0x80000) && out->ab_out)
		next[out->ab_out][3] = out->ab[2];
	if ((out->outputs & 0x40000) && out->cd_out)
		next[out->cd_out][3] = out->cd[2];
}

/* the final combiner's input: a register's colour (or alpha) mapped as
   unsigned or unsigned inverted (bit 5), with its two registers of its own
   (14: V1 + R0, 15: E times F) */
static inline __attribute__((always_inline)) void port_final_input(float const registers[16][4],
	unsigned byte, float const sum[3], float const ef[3],
	int alpha_portion, float out[3])
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, invert = (byte >> 5) & 1;
	int i;
	for (i = 0; i < (alpha_portion ? 1 : 3); i++)
	{
		float value;
		if (reg == PORT_REG_V1R0 && !alpha_portion)
			value = use_alpha ? 0.0f : sum[i];
		else if (reg == PORT_REG_EF && !alpha_portion)
			value = use_alpha ? 0.0f : ef[i];
		else if (alpha_portion)
			value = registers[reg][use_alpha ? 3 : 2];
		else
			value = registers[reg][use_alpha ? 3 : i];
		/* V1 + R0 runs to 2 where the program does not ask for it held at 1
		   (flag 0x80, port_combine) */
		value = port_clamp(value, 0.0f, reg == PORT_REG_V1R0 && !invert ? 2.0f : 1.0f);
		out[i] = invert ? 1.0f - value : value;
	}
}

/* port_final_input's colour part on a vector: the same value in each of
   the three parts */
static inline __attribute__((always_inline)) port_vec port_vfinal_input(float const registers[16][4],
	unsigned byte, port_vec sum, port_vec ef)
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, invert = (byte >> 5) & 1;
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

void port_combine(struct port_pixel_state const *state, float registers[16][4], float out[4])
{
	D3DPIXELSHADERDEF const *def = &state->definition;
	DWORD count = def->PSCombinerCount & 0xff, i;
	int mux_msb = (def->PSCombinerCount & 0x100) != 0;
	int unique_c0 = (def->PSCombinerCount & 0x1000) != 0, unique_c1 = (def->PSCombinerCount & 0x10000) != 0;
	float g[3];
	port_vec e, f, ef = port_vsplat(0.0f), sum = port_vsplat(0.0f), v1, r0, a, b, c, d, rgb_out;
	unsigned flags = def->PSFinalCombinerInputsEFG & 0xff;
	if (count > 8)
		count = 8;
	for (i = 0; i < count; i++)
	{
		struct port_rgb_out rgb;
		struct port_half_out alpha;
		/* a stage's two constants only where one of its eight inputs names
		   them (only a stage's inputs read them, and each stage and the final
		   combiner set their own first) */
		DWORD rgb_in = def->PSRGBInputs[i], alpha_in = def->PSAlphaInputs[i];
		if (port_inputs_name(rgb_in, PORT_REG_C0) || port_inputs_name(alpha_in, PORT_REG_C0))
			port_word_color(def->PSConstant0[unique_c0 ? i : 0], registers[PORT_REG_C0]);
		if (port_inputs_name(rgb_in, PORT_REG_C1) || port_inputs_name(alpha_in, PORT_REG_C1))
			port_word_color(def->PSConstant1[unique_c1 ? i : 0], registers[PORT_REG_C1]);
		port_combiner_rgb((float const (*)[4])registers, rgb_in, def->PSRGBOutputs[i], mux_msb, &rgb);
		port_combiner_half((float const (*)[4])registers, alpha_in, def->PSAlphaOutputs[i], 1, mux_msb, &alpha);
		port_combiner_write_rgb(registers, &rgb);
		port_combiner_write(registers, &alpha);
	}
	/* the final combiner: its own two constants */
	port_word_color(state->final_constants[0], registers[PORT_REG_C0]);
	port_word_color(state->final_constants[1], registers[PORT_REG_C1]);
	/* the colour's three parts on vectors, each part through one float's
	   steps (E and F read V1 + R0 and E times F as zero: they are worked
	   out after) */
	e = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsEFG >> 24) & 0xff, sum, ef);
	f = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsEFG >> 16) & 0xff, sum, ef);
	v1 = port_vclamp(port_vload(registers[PORT_REG_V1]), 0.0f, 1.0f);
	r0 = port_vclamp(port_vload(registers[PORT_REG_R0]), 0.0f, 1.0f);
	if (flags & 0x40)
		v1 = port_vsplat(1.0f) - v1;
	if (flags & 0x20)
		r0 = port_vsplat(1.0f) - r0;
	sum = v1 + r0;
	if (flags & 0x80)
		sum = port_vclamp(sum, 0.0f, 1.0f);
	ef = e * f;
	a = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 24) & 0xff, sum, ef);
	b = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 16) & 0xff, sum, ef);
	c = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 8) & 0xff, sum, ef);
	d = port_vfinal_input((float const (*)[4])registers, def->PSFinalCombinerInputsABCD & 0xff, sum, ef);
	port_final_input(registers, (def->PSFinalCombinerInputsEFG >> 8) & 0xff, NULL, NULL, 1, g);
	rgb_out = port_vclamp(a * b + (port_vsplat(1.0f) - a) * c + d, 0.0f, 1.0f);
	for (i = 0; i < 3; i++)
		out[i] = rgb_out[i];
	out[3] = port_clamp(g[0], 0.0f, 1.0f);
}
