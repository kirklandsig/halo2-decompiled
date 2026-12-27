/* port/graphics/graphics_shader_combine.c generates fragment shader instructions for the game's pixel
   program, alpha test and blend.

   Start at port_fragment_program. It runs the texture stages, discards pixels that fail a stage's
   alpha check and combines the register values into a color. The caller adds port_fragment_alpha_test
   and port_shader_blend when the draw needs them. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics_plan.h"   /* PORT_REG_* */
#include "graphics_shader_internal.h"

/* a byte of a part (0 to 1), as graphics_pixel.c takes it: the part kept
   within 0 to 1, times 255, plus a half, rounded down */
static uint32_t port_shader_byte_of(struct port_spirv *s, uint32_t value)
{
	return port_glsl1(s, GLSL_FLOOR, port_add(s,
		port_mul(s, port_clamp_between(s, value, 0.0f, 1.0f), port_const_f(s, 255.0f)),
		port_const_f(s, 0.5f)));
}

/* the vector a dot-product mode makes of a texel (graphics_pixel.c's
   port_dot_vector, mapping by mapping) */
static void port_shader_dot_vector(struct port_spirv *s, uint32_t const texel[4], DWORD mapping, uint32_t out[3])
{
	int c;
	if (mapping == 0)
	{
		for (c = 0; c < 3; c++)
			out[c] = texel[c];
		return;
	}
	if (mapping < 4)
	{
		for (c = 0; c < 3; c++)
		{
			uint32_t byte = port_shader_byte_of(s, texel[c]);
			if (mapping == 1)
				out[c] = port_over_constant(s, port_sub(s, byte, port_const_f(s, 128.0f)), PORT_OVER_127);
			else
			{
				uint32_t high = port_relation(s, OP_FGREATEREQUAL, byte, port_const_f(s, 128.0f));
				if (mapping == 2)
					out[c] = port_over_constant(s, port_select(s, high, port_sub(s, byte, port_const_f(s, 255.5f)),
						port_add(s, byte, port_const_f(s, 0.5f))), PORT_OVER_127_5);
				else
					out[c] = port_over_constant(s,
					port_select(s, high, port_sub(s, byte, port_const_f(s, 256.0f)), byte),
						PORT_OVER_127);
			}
		}
		return;
	}
	{
		uint32_t high = port_add(s, port_mul(s, port_shader_byte_of(s, texel[3]), port_const_f(s, 256.0f)),
			port_shader_byte_of(s, texel[0]));
		uint32_t low = port_add(s, port_mul(s, port_shader_byte_of(s, texel[1]), port_const_f(s, 256.0f)),
			port_shader_byte_of(s, texel[2]));
		if (mapping == 4)
		{
			out[0] = port_over_constant(s, high, PORT_OVER_65535);
			out[1] = port_over_constant(s, low, PORT_OVER_65535);
			out[2] = port_const_f(s, 1.0f);
			return;
		}
		out[0] = port_over_constant(s, port_select(s,
			port_relation(s, OP_FGREATEREQUAL, high, port_const_f(s, 32768.0f)),
			port_sub(s, high, port_const_f(s, 65536.0f)), high), PORT_OVER_32767);
		out[1] = port_over_constant(s, port_select(s,
			port_relation(s, OP_FGREATEREQUAL, low, port_const_f(s, 32768.0f)),
			port_sub(s, low, port_const_f(s, 65536.0f)), low), PORT_OVER_32767);
		{
			uint32_t rest = port_sub(s, port_sub(s, port_const_f(s, 1.0f), port_mul(s, out[0], out[0])),
				port_mul(s, out[1], out[1]));
			out[2] = port_select(s, port_relation(s, OP_FGREATER, rest, port_const_f(s, 0.0f)), port_root(s, rest),
				port_const_f(s, 0.0f));
		}
	}
}

static uint32_t port_shader_dot3(struct port_spirv *s, uint32_t const a[3], uint32_t const b[3])
{
	return port_add(s, port_add(s, port_mul(s, a[0], b[0]), port_mul(s, a[1], b[1])), port_mul(s, a[2], b[2]));
}

/* an input's mapping (graphics_pixel_colour.c's port_map) */
static uint32_t port_shader_map_input(struct port_spirv *s, uint32_t value, unsigned mapping)
{
	uint32_t c;
	switch (mapping & 7)
	{
	case 0: return port_clamp_between(s, value, 0.0f, 1.0f);
	case 1: return port_sub(s, port_const_f(s, 1.0f), port_clamp_between(s, value, 0.0f, 1.0f));
	case 2: return port_sub(s, port_mul(s, port_const_f(s, 2.0f), port_clamp_between(s, value, 0.0f, 1.0f)),
		port_const_f(s, 1.0f));
	case 3: return port_add(s, port_mul(s, port_const_f(s, -2.0f), port_clamp_between(s, value, 0.0f, 1.0f)),
		port_const_f(s, 1.0f));
	case 4: return port_sub(s, port_clamp_between(s, value, 0.0f, 1.0f), port_const_f(s, 0.5f));
	case 5:
		c = port_clamp_between(s, value, 0.0f, 1.0f);
		return port_add(s, port_negate(s, c), port_const_f(s, 0.5f));
	case 6: return value;
	default: return port_negate(s, value);
	}
}

/* an output's scale and bias (port_scale), then kept within -1 to 1 */
static uint32_t port_shader_scale_output(struct port_spirv *s, uint32_t value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 1: value = port_sub(s, value, port_const_f(s, 0.5f)); break;
	case 2: value = port_mul(s, value, port_const_f(s, 2.0f)); break;
	case 3: value = port_mul(s, port_sub(s, value, port_const_f(s, 0.5f)), port_const_f(s, 2.0f)); break;
	case 4: value = port_mul(s, value, port_const_f(s, 4.0f)); break;
	case 6: value = port_mul(s, value, port_const_f(s, 0.5f)); break;
	default: break;
	}
	return port_clamp_between(s, value, -1.0f, 1.0f);
}

/* Decode one combiner input byte into three color values or one alpha value.
   The software path uses port_vinput and port_alpha_input in graphics_pixel_colour.c. */
static void port_shader_combiner_input(struct port_fragment *f, unsigned byte, int alpha_portion, uint32_t out[3])
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, mapping = (byte >> 5) & 7;
	int i;
	if (alpha_portion)
	{
		out[0] = port_shader_map_input(&f->s, f->regs[reg][use_alpha ? 3 : 2], mapping);
		return;
	}
	for (i = 0; i < 3; i++)
		out[i] = port_shader_map_input(&f->s, f->regs[reg][use_alpha ? 3 : i], mapping);
}

/* Emit the alpha byte shared by the combiner selector and the alpha test.
   Ties round to even here. port_shader_byte_of rounds them up. */
static inline __attribute__((always_inline)) uint32_t port_shader_alpha_byte(struct port_spirv *s, uint32_t alpha)
{
	return port_glsl1(s, GLSL_ROUND_EVEN,
		port_mul(s, port_clamp_between(s, alpha, 0.0f, 1.0f), port_const_f(s, 255.0f)));
}

#define PORT_AB_BLUE_TO_ALPHA 0x80000u
#define PORT_CD_BLUE_TO_ALPHA 0x40000u

/* Emit one combiner product, replicating a dot product across all three color channels. */
static inline void port_shader_product(struct port_spirv *s, uint32_t const a[3], uint32_t const b[3],
	int n, int dot, uint32_t out[3])
{
	int i;
	if (dot)
		out[0] = out[1] = out[2] = port_shader_dot3(s, a, b);
	else
		for (i = 0; i < n; i++)
			out[i] = port_mul(s, a[i], b[i]);
}

/* Emit the color or alpha half of a general combiner stage.
   The software path uses port_combiner_rgb and port_combiner_alpha in graphics_pixel_colour.c.
   Form the products AB and CD. Each color product can be a dot product.
   The third result is their sum or one product chosen by a bit of R0's alpha.
   Apply the output mapping to all three results and write the selected registers
   in next. A destination of zero discards that result. */
static void port_shader_combiner_half(struct port_fragment *f, uint32_t next[16][4], DWORD inputs, DWORD outputs,
	int alpha_portion, int mux_msb)
{
	struct port_spirv *s = &f->s;
	int n = alpha_portion ? 1 : 3, i;
	uint32_t a[3], b[3], c[3], d[3], ab[3], cd[3], sum[3], choose = 0;
	unsigned ab_out = (outputs >> 4) & 15, cd_out = outputs & 15, sum_out = (outputs >> 8) & 15;
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = !alpha_portion && (outputs & 0x2000), cd_dot = !alpha_portion && (outputs & 0x1000);
	int mux = (outputs & 0x4000) != 0;
	port_shader_combiner_input(f, (inputs >> 24) & 0xff, alpha_portion, a);
	port_shader_combiner_input(f, (inputs >> 16) & 0xff, alpha_portion, b);
	port_shader_combiner_input(f, (inputs >> 8) & 0xff, alpha_portion, c);
	port_shader_combiner_input(f, inputs & 0xff, alpha_portion, d);
	port_shader_product(s, a, b, n, ab_dot, ab);
	port_shader_product(s, c, d, n, cd_dot, cd);
	if (mux)
	{
		/* R0's alpha as a byte (rounded to the nearest, as lrintf): its top
		   bit or its low bit */
		uint32_t byte = port_shader_alpha_byte(s, f->regs[PORT_REG_R0][3]);
		if (mux_msb)
			choose = port_relation(s, OP_FGREATEREQUAL, byte, port_const_f(s, 128.0f));
		else
		{
			uint32_t half = port_glsl1(s, GLSL_FLOOR, port_mul(s, byte, port_const_f(s, 0.5f)));
			choose = port_relation(s, OP_FNOTEQUAL, port_sub(s, byte, port_mul(s, half, port_const_f(s, 2.0f))),
				port_const_f(s, 0.0f));
		}
	}
	for (i = 0; i < n; i++)
	{
		sum[i] = mux ? port_select(s, choose, cd[i], ab[i]) : port_add(s, ab[i], cd[i]);
		ab[i] = port_shader_scale_output(s, ab[i], mapping);
		cd[i] = port_shader_scale_output(s, cd[i], mapping);
		sum[i] = port_shader_scale_output(s, sum[i], mapping);
	}
	if (alpha_portion)
	{
		if (ab_out)
			next[ab_out][3] = ab[0];
		if (cd_out)
			next[cd_out][3] = cd[0];
		if (sum_out)
			next[sum_out][3] = sum[0];
		return;
	}
	for (i = 0; i < 3; i++)
	{
		if (ab_out)
			next[ab_out][i] = ab[i];
		if (cd_out)
			next[cd_out][i] = cd[i];
		if (sum_out)
			next[sum_out][i] = sum[i];
	}
	if ((outputs & PORT_AB_BLUE_TO_ALPHA) && ab_out)
		next[ab_out][3] = ab[2];
	if ((outputs & PORT_CD_BLUE_TO_ALPHA) && cd_out)
		next[cd_out][3] = cd[2];
}

/* the most the final combiner's V1 + R0 comes to where the program does not hold it at 1 (flag
   0x80): 2, as in the software path (graphics_pixel_colour.c) */
#define PORT_FINAL_SUM_MOST 2.0f

/* Decode one final combiner input, as port_vfinal_input and port_final_alpha
   do in graphics_pixel_colour.c. Only color inputs can use the computed
   values of V1 + R0 and E * F. The alpha input reads the register itself. */
static void port_shader_final_input(struct port_fragment *f, unsigned byte, uint32_t const sum[3], uint32_t const ef[3],
	int alpha_portion, uint32_t out[3])
{
	struct port_spirv *s = &f->s;
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, invert = (byte >> 5) & 1;
	int i;
	for (i = 0; i < (alpha_portion ? 1 : 3); i++)
	{
		uint32_t value;
		if (reg == PORT_REG_V1R0 && !alpha_portion)
			value = use_alpha ? port_const_f(s, 0.0f) : sum[i];
		else if (reg == PORT_REG_EF && !alpha_portion)
			value = use_alpha ? port_const_f(s, 0.0f) : ef[i];
		else if (alpha_portion)
			value = f->regs[reg][use_alpha ? 3 : 2];
		else
			value = f->regs[reg][use_alpha ? 3 : i];
		value = port_clamp_between(s, value, 0.0f, reg == PORT_REG_V1R0 && !alpha_portion && !invert ?
			PORT_FINAL_SUM_MOST : 1.0f);
		out[i] = invert ? port_sub(s, port_const_f(s, 1.0f), value) : value;
	}
}

/* the alpha test's compare (port_compare): *constant is 0 for never,
   1 for always, -1 when the function returns the condition's id */
static uint32_t port_shader_alpha_compare(struct port_spirv *s, DWORD function, uint32_t value, uint32_t reference,
	int *constant)
{
	*constant = -1;
	switch (function)
	{
	case PORT_SHADER_COMPARE_NEVER: *constant = 0; return 0;
	case PORT_SHADER_COMPARE_LESS: return port_relation(s, OP_FLESS, value, reference);
	case D3DCMP_EQUAL: return port_relation(s, OP_FEQUAL, value, reference);
	case D3DCMP_LESSEQUAL: return port_relation(s, OP_FLESSEQUAL, value, reference);
	case D3DCMP_GREATER: return port_relation(s, OP_FGREATER, value, reference);
	case D3DCMP_NOTEQUAL: return port_relation(s, OP_FNOTEQUAL, value, reference);
	case D3DCMP_GREATEREQUAL: return port_relation(s, OP_FGREATEREQUAL, value, reference);
	default: *constant = 1; return 0;
	}
}

/* a coordinate's q as its divisor: one over it, 1 where it is 0 */
static uint32_t port_fragment_over_q(struct port_spirv *s, uint32_t q)
{
	return port_inverse(s, port_select(s, port_relation(s, OP_FNOTEQUAL, q, port_const_f(s, 0.0f)), q,
		port_const_f(s, 1.0f)));
}

/* the modes of a dot product (17, 9, 11 and 12): the product of the stage's coordinates and the vector an earlier stage
   read, then a texture read by the products so far: a flat one at the last two (9), a cube map along the three (11), or
   along the eye's reflection about them (12) */
static void port_fragment_dot_stage(struct port_fragment *f, DWORD stage, int reads, uint32_t dots[PORT_TEXTURE_STAGES],
	uint32_t vectors[PORT_TEXTURE_STAGES][3])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_const_f(s, 0.0f);
	uint32_t *t = f->regs[PORT_REG_T0 + stage], normal[3];
	DWORD const mode = key->modes[stage];
	int c;
	port_shader_dot_vector(s, f->regs[PORT_REG_T0 + key->input_textures[stage]], key->dot_mappings[stage], vectors[stage]);
	dots[stage] = port_shader_dot3(s, f->loaded[2 + stage], vectors[stage]);
	if (!reads || mode == 17)
		return;
	if (mode == 9)
	{
		f->lods[stage] = port_shader_lookup_lod(f, stage, mode, (uint32_t const (*)[3])vectors);
		port_shader_sample_flat(f, stage, dots[1], dots[2], t);
		return;
	}
	normal[0] = dots[1];
	normal[1] = dots[2];
	if (mode == 11)
	{
		port_shader_dot_vector(s, f->regs[PORT_REG_T0 + key->input_textures[3]], key->dot_mappings[3], vectors[3]);
		normal[2] = port_shader_dot3(s, f->loaded[5], vectors[3]);
		f->lods[stage] = port_shader_lookup_lod(f, stage, mode, (uint32_t const (*)[3])vectors);
		port_shader_sample_cube(f, stage, normal, t);
	}
	else
	{
		uint32_t eye[3], reflection[3], length_squared, along;
		normal[2] = dots[3];
		eye[0] = f->loaded[3][3];
		eye[1] = f->loaded[4][3];
		eye[2] = f->loaded[5][3];
		length_squared = port_shader_dot3(s, normal, normal);
		along = port_shader_dot3(s, normal, eye);
		along = port_select(s, port_relation(s, OP_FGREATER, length_squared, zero),
			port_mul(s, port_mul(s, port_const_f(s, 2.0f), along), port_inverse(s, length_squared)), zero);
		for (c = 0; c < 3; c++)
			reflection[c] = port_sub(s, port_mul(s, normal[c], along), eye[c]);
		f->lods[stage] = port_shader_lookup_lod(f, stage, mode, (uint32_t const (*)[3])vectors);
		port_shader_sample_cube(f, stage, reflection, t);
	}
}

/* a texture stage (port_pixel_shade): its texel into its register. dots and
   vectors: the dot products and the vectors of the stages so far */
static void port_fragment_stage(struct port_fragment *f, DWORD stage, uint32_t dots[PORT_TEXTURE_STAGES],
	uint32_t vectors[PORT_TEXTURE_STAGES][3])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t *t = f->regs[PORT_REG_T0 + stage], *coord = f->loaded[2 + stage];
	DWORD const mode = key->modes[stage];
	int const reads = (key->reads & (1u << stage)) != 0;
	int c;
	switch (mode)
	{
	case 1:
		if (reads)
		{
			/* a depth texture: the shadow compare */
			uint32_t over = port_fragment_over_q(s, coord[3]);
			if (key->shadow_functions[stage])
				port_shader_sample_shadow(f, stage, coord, over, t);
			else
				port_shader_sample_flat(f, stage, port_mul(s, coord[0], over), port_mul(s, coord[1], over), t);
		}
		break;
	case 2:
		if (reads)
		{
			/* a volume: the three coordinates over q; a depth texture: the
			   shadow compare, as the game's light passes read their maps */
			uint32_t over = port_fragment_over_q(s, coord[3]);
			if (key->shadow_functions[stage])
				port_shader_sample_shadow(f, stage, coord, over, t);
			else if (port_light_filters(f, stage))
			{
				uint32_t const place[3] = { port_mul(s, coord[0], over), port_mul(s, coord[1], over),
					port_mul(s, coord[2], over) };
				port_light_sample(f, stage, place, PORT_LIGHT_VOLUME, t);
			}
			else
				port_shader_sample_lod(f, stage, 2, port_mul(s, coord[0], over), port_mul(s, coord[1], over),
					port_mul(s, coord[2], over), t);
		}
		break;
	case 3:
		if (reads)
		{
			f->lods[stage] = port_shader_lookup_lod(f, stage, mode, (uint32_t const (*)[3])vectors);
			port_shader_sample_cube(f, stage, coord, t);
		}
		break;
	case 4:
		for (c = 0; c < 4; c++)
			t[c] = port_clamp_between(s, coord[c], 0.0f, 1.0f);
		break;
	case 6:
		/* the water (graphics_pixel.c's port_pixel_push): a flat texture at the stage's own
		   place over q, moved by the pair an earlier stage read (its blue the first, its
		   green the second) turned by the stage's four numbers */
		if (reads && stage)
		{
			uint32_t over = port_fragment_over_q(s, coord[3]);
			uint32_t const *pair = f->regs[PORT_REG_T0 + key->input_textures[stage]];
			uint32_t place[2];
			for (c = 0; c < 2; c++)
				place[c] = port_add(s, port_mul(s, coord[c], over), port_add(s,
					port_mul(s, port_uniform(f, PORT_U_PUSH + (int)stage, c), pair[2]),
					port_mul(s, port_uniform(f, PORT_U_PUSH + (int)stage, 2 + c), pair[1])));
			/* (its level is that of the place before the push, as the
			   triangle's planes have it for the exact way) */
			for (c = 0; c < 2 && key->light; c++)
				f->level_place[c] = port_mul(s, coord[c], over);
			port_shader_sample_flat(f, stage, place[0], place[1], t);
			f->level_place[0] = f->level_place[1] = 0;
		}
		break;
	case 17: case 9: case 11: case 12:
		port_fragment_dot_stage(f, stage, reads, dots, vectors);
		break;
	default:
		break;
	}
}

/* Generate the instructions that combine register values into the pixel's color and alpha (port_combine).
   Both halves of each general stage read the old registers and write to next. Their results become
   visible together at the next stage.

   The final stage makes V1 + R0 and E * F available as inputs. It computes each color channel as
   A * B + (1 - A) * C + D and takes alpha from G. It clamps all four results to [0, 1]. */
static void port_fragment_combine(struct port_fragment *f, uint32_t out[4])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_const_f(s, 0.0f);
	int c;
	DWORD const stages = port_shader_stage_count(key);
	DWORD k;
	int mux_msb = (key->combiners & 0x100) != 0;
	int unique_c0 = (key->combiners & 0x1000) != 0, unique_c1 = (key->combiners & 0x10000) != 0;
	uint32_t next[16][4], e[3], ff[3], ef[3], sum[3], a[3], b[3], cc[3], d[3], g[3];
	unsigned flags = key->final_efg & 0xff;
	s->relaxed = f->colours_relaxed;
	for (k = 0; k < stages; k++)
	{
		for (c = 0; c < 4; c++)
		{
			f->regs[PORT_REG_C0][c] = port_uniform(f, PORT_U_C0 + (unique_c0 ? (int)k : 0), c);
			f->regs[PORT_REG_C1][c] = port_uniform(f, PORT_U_C1 + (unique_c1 ? (int)k : 0), c);
		}
		memcpy(next, f->regs, sizeof(next));
		port_shader_combiner_half(f, next, key->stage_rgb_in[k], key->stage_rgb_out[k], 0, mux_msb);
		port_shader_combiner_half(f, next, key->stage_alpha_in[k], key->stage_alpha_out[k], 1, mux_msb);
		memcpy(f->regs, next, sizeof(next));
	}
	for (c = 0; c < 4; c++)
	{
		f->regs[PORT_REG_C0][c] = port_uniform(f, PORT_U_FINAL, c);
		f->regs[PORT_REG_C1][c] = port_uniform(f, PORT_U_FINAL + 1, c);
	}
	for (c = 0; c < 3; c++)
		sum[c] = ef[c] = zero;
	port_shader_final_input(f, (key->final_efg >> 24) & 0xff, sum, ef, 0, e);
	port_shader_final_input(f, (key->final_efg >> 16) & 0xff, sum, ef, 0, ff);
	for (c = 0; c < 3; c++)
	{
		uint32_t v1 = port_clamp_between(s, f->regs[PORT_REG_V1][c], 0.0f, 1.0f),
			r0 = port_clamp_between(s, f->regs[PORT_REG_R0][c], 0.0f, 1.0f);
		if (flags & 0x40)
			v1 = port_sub(s, port_const_f(s, 1.0f), v1);
		if (flags & 0x20)
			r0 = port_sub(s, port_const_f(s, 1.0f), r0);
		sum[c] = port_add(s, v1, r0);
		if (flags & 0x80)
			sum[c] = port_clamp_between(s, sum[c], 0.0f, 1.0f);
		ef[c] = port_mul(s, e[c], ff[c]);
	}
	port_shader_final_input(f, (key->final_abcd >> 24) & 0xff, sum, ef, 0, a);
	port_shader_final_input(f, (key->final_abcd >> 16) & 0xff, sum, ef, 0, b);
	port_shader_final_input(f, (key->final_abcd >> 8) & 0xff, sum, ef, 0, cc);
	port_shader_final_input(f, key->final_abcd & 0xff, sum, ef, 0, d);
	port_shader_final_input(f, (key->final_efg >> 8) & 0xff, sum, ef, 1, g);
	for (c = 0; c < 3; c++)
		out[c] = port_clamp_between(s, port_add(s, port_add(s, port_mul(s, a[c], b[c]),
			port_mul(s, port_sub(s, port_const_f(s, 1.0f), a[c]), cc[c])), d[c]), 0.0f, 1.0f);
	out[3] = port_clamp_between(s, g[0], 0.0f, 1.0f);
	s->relaxed = 0;
}

/* the pixel program: the four texture stages, their alpha kill, then the
   combiners (port_fragment_combine) */
void port_fragment_program(struct port_fragment *f, uint32_t out[4])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_const_f(s, 0.0f);
	uint32_t dots[PORT_TEXTURE_STAGES], vectors[PORT_TEXTURE_STAGES][3];
	DWORD stage;
	int i, c;
	for (i = 0; i < 16; i++)
		for (c = 0; c < 4; c++)
			f->regs[i][c] = zero;
	for (c = 0; c < 4; c++)
	{
		f->regs[PORT_REG_V0][c] = port_clamp_between(s, f->loaded[0][c], 0.0f, 1.0f);
		f->regs[PORT_REG_V1][c] = port_clamp_between(s, f->loaded[1][c], 0.0f, 1.0f);
		f->regs[PORT_REG_FOG][c] = port_uniform(f, PORT_U_FOG, c);
	}
	/* with fog, the fog register's alpha is the fog factor weighed
	   across the triangle, within 0 to 1 (port_pixel_shade) */
	if (key->fog)
		f->regs[PORT_REG_FOG][3] = port_clamp_between(s, f->loaded[PORT_SHADER_FOG_INPUT][0], 0.0f, 1.0f);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		dots[stage] = zero;
		for (c = 0; c < 3; c++)
			vectors[stage][c] = zero;
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		port_fragment_stage(f, stage, dots, vectors);
	/* the stages' alpha kill, once all four have read
	   (port_pixel_shade's order) */
	for (c = 0; c < PORT_TEXTURE_STAGES; c++)
		if (key->kill & (1u << c))
			port_discard_if(s, port_binary_bool(s, OP_AND,
				port_relation(s, OP_FLESS, f->regs[PORT_REG_T0 + c][3], port_const_f(s, PORT_ALPHA_KILLED)),
				port_relation(s, OP_FGREATEREQUAL, f->regs[PORT_REG_T0 + c][3], port_const_f(s, -PORT_ALPHA_KILLED))));
	/* R0 starts with stage 0's alpha */
	f->regs[PORT_REG_R0][3] = f->regs[PORT_REG_T0][3];
	port_fragment_combine(f, out);
}

/* the alpha test: the alpha as a byte (to the nearest, as lrintf)
   against the reference */
void port_fragment_alpha_test(struct port_fragment *f, uint32_t alpha)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	int constant;
	uint32_t byte = port_shader_alpha_byte(s, alpha);
	uint32_t passes = port_shader_alpha_compare(s, key->alpha_function, byte, port_uniform(f, PORT_U_TESTS, 0),
		&constant);
	if (constant == 0)
	{
		PORT_OP(s, &s->code, OP_KILL);
		PORT_OP(s, &s->code, OP_LABEL, port_new_id(s));
	}
	else if (constant < 0)
		port_discard_if(s, port_not(s, passes));
}

/* ---- the blend (graphics_pixel.c's port_factor and port_pixel_finish,
   step for step, each step kept apart) ---- */

/* a blend factor's part c, from the source colour, the destination's and
   the blend colour */
static uint32_t port_shader_blend_factor(struct port_spirv *s, DWORD factor, uint32_t const source[4],
	uint32_t const d[4], uint32_t const k[4], int c)
{
	uint32_t one = port_const_f(s, 1.0f), rest;
	switch (factor)
	{
	case PORT_BLEND_ZERO: return port_const_f(s, 0.0f);
	case D3DBLEND_ONE: return one;
	case PORT_BLEND_SRC_COLOR: return source[c];
	case PORT_BLEND_INV_SRC_COLOR: return port_sub(s, one, source[c]);
	case D3DBLEND_SRCALPHA: return source[3];
	case D3DBLEND_INVSRCALPHA: return port_sub(s, one, source[3]);
	case PORT_BLEND_DEST_ALPHA: return d[3];
	case PORT_BLEND_INV_DEST_ALPHA: return port_sub(s, one, d[3]);
	case PORT_BLEND_DEST_COLOR: return d[c];
	case PORT_BLEND_INV_DEST_COLOR: return port_sub(s, one, d[c]);
	case PORT_BLEND_SRC_ALPHA_SAT:
		if (c == 3)
			return one;
		rest = port_sub(s, one, d[3]);
		return port_select(s, port_relation(s, OP_FLESS, source[3], rest), source[3], rest);
	case D3DBLEND_CONSTANTCOLOR: return k[c];
	case PORT_BLEND_INV_CONSTANT_COLOR: return port_sub(s, one, k[c]);
	case D3DBLEND_CONSTANTALPHA: return k[3];
	case D3DBLEND_INVCONSTANTALPHA: return port_sub(s, one, k[3]);
	default: return one;
	}
}

/* the pixel blended with the target's: the target's pixel read where this
   one lies (the input attachment), each part taken back to its byte and
   made the destination's part as port_word_color makes it (the byte over
   255), the two factors, then the operation, kept within 0 and 1. An image of
   stencil bytes has the one part alone that is drawn there, the blue */
void port_shader_blend(struct port_fragment *f, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	struct port_shader_key const *key = f->key;
	uint32_t image = port_load(s, f->t_subpass, f->target), pixel = port_new_id(s), origin = port_new_id(s);
	uint32_t source[4], d[4], k[4];
	int c;
	PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, f->t_ivec2, origin, port_const_index(s, 0), port_const_index(s, 0));
	PORT_OP(s, &s->code, OP_IMAGE_READ, s->t_vec4, pixel, image, origin);
	for (c = 0; c < 4; c++)
	{
		uint32_t byte = port_glsl1(s, GLSL_FLOOR,
			port_add(s, port_mul(s, port_extract(s, pixel, key->stencils ? 0 : c), port_const_f(s, 255.0f)),
				port_const_f(s, 0.5f)));
		d[c] = port_over_constant(s, byte, PORT_OVER_255);
		k[c] = port_uniform(f, PORT_U_BLEND, c);
		source[c] = out[c];
	}
	for (c = 0; c < 4; c++)
	{
		uint32_t sf = port_shader_blend_factor(s, key->blend_source, source, d, k, c);
		uint32_t df = port_shader_blend_factor(s, key->blend_destination, source, d, k, c);
		uint32_t a = port_mul(s, source[c], sf), b = port_mul(s, d[c], df), v;
		switch (key->blend_operation)
		{
		case PORT_BLEND_OP_MIN: v = port_select(s, port_relation(s, OP_FLESS, source[c], d[c]), source[c], d[c]); break;
		case PORT_BLEND_OP_MAX: v = port_select(s, port_relation(s, OP_FGREATER, source[c], d[c]), source[c], d[c]); break;
		case PORT_BLEND_OP_SUBTRACT: v = port_sub(s, a, b); break;
		case PORT_BLEND_OP_REVERSE_SUBTRACT: v = port_sub(s, b, a); break;
		default: v = port_add(s, a, b); break;
		}
		out[c] = port_clamp_between(s, v, 0.0f, 1.0f);
	}
}
