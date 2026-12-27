/* port/graphics/graphics_shader_lod.c generates the fragment shader instructions that choose
   each texture stage's mip level from the change in texture coordinates across a pixel. */

#define _GNU_SOURCE

#include "graphics_shader_internal.h"

/* ---- the level of detail at a pixel (graphics_pixel.c's
   port_pixel_lods_at, port_stage_lod and port_log2, step for step, each
   step kept apart) ---- */

/* port_log2: the exponent from the bits, the rest from the polynomial */
static uint32_t port_shader_log2(struct port_spirv *s, uint32_t x)
{
	uint32_t bits = port_unary(s, OP_BITCAST, s->t_int, x);
	uint32_t exponent_bits = port_binary(s, OP_BITWISE_AND, s->t_int,
		port_binary(s, OP_SHIFT_RIGHT_LOGICAL, s->t_int, bits,
		port_const_i(s, 23)), port_const_i(s, 0xff));
	uint32_t exponent = port_unary(s, OP_CONVERT_S_TO_F, s->t_float, port_binary(s, OP_ISUB, s->t_int, exponent_bits,
		port_const_i(s, 127)));
	uint32_t mantissa_bits = port_binary(s, OP_BITWISE_OR, s->t_int, port_binary(s, OP_BITWISE_AND, s->t_int, bits,
		port_const_i(s, 0x7fffff)), port_const_i(s, 0x3f800000));
	uint32_t x1 = port_sub(s, port_unary(s, OP_BITCAST, s->t_float, mantissa_bits), port_const_f(s, 1.0f));
	static float const coefficients[6] = {
		PORT_LOG2_P5, PORT_LOG2_P4, PORT_LOG2_P3, PORT_LOG2_P2, PORT_LOG2_P1, PORT_LOG2_P0 };
	uint32_t p = port_const_f(s, PORT_LOG2_P6);
	int k;
	for (k = 0; k < 6; k++)
		p = port_add(s, port_mul(s, p, x1), port_const_f(s, coefficients[k]));
	return port_add(s, exponent, port_mul(s, x1, p));
}

/* Computes the stage's level of detail from the change in texels per pixel, as port_stage_lod does.
   It applies the bias, level limits and filter settings from port_stage_lod_numbers.
   At level 0, a result of 0 selects the magnifying filter and 0.25 selects the minifying filter. */
static uint32_t port_shader_stage_lod(struct port_fragment *f, DWORD stage, uint32_t rho, uint32_t half_log)
{
	struct port_spirv *s = &f->s;
	uint32_t n[8], exact, bias_set, not_bias, minified, kept, held, nearest, mip, half = port_const_f(s, 0.5f);
	int i;
	for (i = 0; i < 8; i++)
		n[i] = port_uniform(f, PORT_U_LOD + 2 * (int)stage + i / 4, i % 4);
	exact = port_add(s, half_log, n[2]);
	bias_set = port_relation(s, OP_FNOTEQUAL, n[2], port_const_f(s, 0.0f));
	not_bias = port_new_id(s);
	PORT_OP(s, &s->code, OP_NOT, s->t_bool, not_bias, bias_set);
	minified = port_binary_bool(s, OP_OR, port_binary_bool(s, OP_AND, bias_set,
		port_relation(s, OP_FGREATER, exact, port_const_f(s, 0.0f))),
		port_binary_bool(s, OP_AND, not_bias, port_relation(s, OP_FGREATER, rho, port_const_f(s, 1.0f))));
	held = port_relation(s, OP_FGREATER, n[6], half);
	minified = port_binary_bool(s, OP_OR, held, minified);
	kept = port_select(s, port_relation(s, OP_FLESS, exact, n[3]), exact, n[3]);
	kept = port_select(s, port_relation(s, OP_FLESS, kept, n[4]), n[4], kept);
	nearest = port_glsl1(s, GLSL_FLOOR, port_add(s, kept, half));
	nearest = port_select(s, port_relation(s, OP_FGREATEREQUAL, nearest, port_const_f(s, 1.0f)), nearest,
		port_const_f(s, 0.25f));
	mip = port_select(s, port_relation(s, OP_FGREATER, n[7], half), kept, nearest);
	mip = port_select(s, port_relation(s, OP_FGREATER, n[5], half), mip, port_const_f(s, 0.25f));
	return port_select(s, minified, mip, port_const_f(s, 0.0f));
}

/* rho is the squared change in texels per pixel. Halve its logarithm to get the level before bias. */
uint32_t port_shader_lod_of(struct port_fragment *f, DWORD stage, uint32_t rho)
{
	struct port_spirv *s = &f->s;
	uint32_t const half = port_const_f(s, 0.5f);
	return port_shader_stage_lod(f, stage, rho, port_mul(s, half, port_shader_log2(s, rho)));
}

/* Computes the stage's level of detail at the pixel when the triangle supplies no fixed level.
   It derives the changes in u and v from the planes of 1/w, u/w and v/w.
   The larger change in texels across or down the screen sets the level. */
static uint32_t port_shader_pixel_lod(struct port_fragment *f, DWORD stage, uint32_t loaded[PORT_FRAGMENT_INPUTS][4],
	uint32_t across, uint32_t down, uint32_t w)
{
	struct port_spirv *s = &f->s;
	uint32_t change[2][2], n0, n1, ux, vx, uy, vy, a, b, rho, lod;
	int k;
	for (k = 0; k < 2; k++)
	{
		int at = 12 * (int)stage + 3 * k;
		uint32_t p0 = loaded[10 + at / 4][at % 4], px = loaded[10 + (at + 1) / 4][(at + 1) % 4];
		uint32_t py = loaded[10 + (at + 2) / 4][(at + 2) % 4];
		uint32_t p = port_add(s, port_add(s, p0, port_mul(s, px, across)), port_mul(s, py, down));
		uint32_t t = port_mul(s, p, w);
		change[k][0] = port_mul(s, port_sub(s, px, port_mul(s, t, loaded[7][1])), w);
		change[k][1] = port_mul(s, port_sub(s, py, port_mul(s, t, loaded[7][2])), w);
	}
	n0 = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 0);
	n1 = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 1);
	ux = port_mul(s, change[0][0], n0);
	vx = port_mul(s, change[1][0], n1);
	uy = port_mul(s, change[0][1], n0);
	vy = port_mul(s, change[1][1], n1);
	a = port_add(s, port_mul(s, ux, ux), port_mul(s, vx, vx));
	b = port_add(s, port_mul(s, uy, uy), port_mul(s, vy, vy));
	rho = port_select(s, port_relation(s, OP_FGREATER, a, b), a, b);
	lod = port_shader_lod_of(f, stage, rho);
	return port_select(s, port_relation(s, OP_FLESS, loaded[6][stage], port_const_f(s, 0.0f)), lod, loaded[6][stage]);
}

/* ---- Compile graphics_lod.h's cube mapping and level calculations into SPIR-V.
   The software path uses the same formulas in C. NoContraction keeps the floating-point
   multiplies and adds separate in the exact shader. ---- */

#define LOD_T uint32_t
#define LOD_B uint32_t
#define LOD_PARAM struct port_spirv *s,
#define LOD_ARG s,
#define LOD_FN(name) port_lods_##name
#define LOD_CONST(x) port_const_f(s, (x))
#define LOD_ADD(a, b) port_add(s, (a), (b))
#define LOD_SUB(a, b) port_sub(s, (a), (b))
#define LOD_MUL(a, b) port_mul(s, (a), (b))
#define LOD_OVER(a) port_inverse(s, (a))
#define LOD_NEG(a) port_negate(s, (a))
#define LOD_ABS(a) port_glsl1(s, GLSL_FABS, (a))
#define LOD_GT(a, b) port_relation(s, OP_FGREATER, (a), (b))
#define LOD_GE(a, b) port_relation(s, OP_FGREATEREQUAL, (a), (b))
#define LOD_AND(a, b) port_binary_bool(s, OP_AND, (a), (b))
#define LOD_SEL(condition, a, b) port_select(s, (condition), (a), (b))
#include "graphics_lod.h"

/* Initializes f->lods from the triangle and prepares coordinates for later texture reads.
   If any stage in the flat mask has a negative level (-1), the shader computes a candidate
   level for every flat stage at the pixel. Only stages with negative levels use their candidates.
   The others keep the triangle's levels. For the final OP_PHI, entry labels the block that
   skips this calculation.

   The needs mask marks the stages whose coordinates and changes later reads need in f->point.
   Cube maps, dot products and reads along a slant choose their levels at the read itself. */
void port_fragment_lods(struct port_fragment *f, uint32_t entry)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_const_f(s, 0.0f);
	int c;
	DWORD flat = 0, needs = key->program ? port_pixel_lookup_needs(key->modes, key->reads) : 0;
	uint32_t across = 0, down = 0, w = 0;
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		f->lods[stage] = f->loaded[6][stage];
		if (f->samplers[stage] && PORT_FIXED_SPREAD_OF(key->fixed[stage]) > 1)
			needs |= 1u << stage;    /* (its level goes with its reads: port_shader_sample_spread) */
		else if (f->samplers[stage] && !port_pixel_mode_looks_up(key->modes[stage]))
			flat |= 1u << stage;
	}
	if (flat || needs)
	{
		uint32_t place = port_load(s, s->t_vec4, f->frag_coord);
		across = port_sub(s, port_sub(s, port_extract(s, place, 0), port_const_f(s, 0.5f)), f->loaded[7][3]);
		down = port_sub(s, port_sub(s, port_extract(s, place, 1), port_const_f(s, 0.5f)), f->loaded[8][0]);
		/* (with the depth on w the depth word began with the same steps) */
		w = f->w ? f->w : port_inverse(s, port_add(s,
			port_add(s, f->loaded[7][0], port_mul(s, f->loaded[7][1], across)),
			port_mul(s, f->loaded[7][2], down)));
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!(needs & (1u << stage)))
			continue;
		for (c = 0; c < 4; c++)
		{
			int at = 12 * (int)stage + 3 * c, k;
			uint32_t plane[3], value[3];
			for (k = 0; k < 3; k++)
				plane[k] = f->loaded[10 + (at + k) / 4][(at + k) % 4];
			port_lods_value(s, plane, across, down, w, f->loaded[7][1], f->loaded[7][2], value);
			for (k = 0; k < 3; k++)
				f->point[stage][k][c] = value[k];
		}
	}
	if (flat)
	{
		uint32_t worked = port_new_id(s), joined = port_new_id(s), any = 0, at_pixel[PORT_TEXTURE_STAGES];
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (flat & (1u << stage))
			{
				uint32_t marked = port_relation(s, OP_FLESS, f->loaded[6][stage], zero);
				any = any ? port_binary_bool(s, OP_OR, any, marked) : marked;
			}
		PORT_OP(s, &s->code, OP_MERGE, joined, 0);
		PORT_OP(s, &s->code, OP_BRANCH_IF, any, worked, joined);
		PORT_OP(s, &s->code, OP_LABEL, worked);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (flat & (1u << stage))
				at_pixel[stage] = port_shader_pixel_lod(f, stage, f->loaded, across, down, w);
		PORT_OP(s, &s->code, OP_BRANCH, joined);
		PORT_OP(s, &s->code, OP_LABEL, joined);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (flat & (1u << stage))
			{
				f->lods[stage] = port_new_id(s);
				PORT_OP(s, &s->code, OP_PHI, s->t_float, f->lods[stage], at_pixel[stage], worked, f->loaded[6][stage],
					entry);
			}
	}
}

/* Finds the cube face a direction meets and the coordinates on that face.
   It writes u, v and the face index to place. *valid is the id of the test for a nonzero direction. */
void port_shader_cube_place(struct port_spirv *s, uint32_t const direction[3], uint32_t place[3], uint32_t *valid)
{
	port_lods_cube_place(s, direction, &place[2], &place[0], &place[1], valid);
}

/* the level of detail of a read whose place is worked out at the pixel
   (graphics_pixel.c's port_lookup_lod) */
uint32_t port_shader_lookup_lod(struct port_fragment *f, DWORD stage, DWORD mode,
	uint32_t const vectors[PORT_TEXTURE_STAGES][3])
{
	struct port_spirv *s = &f->s;
	uint32_t width = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 0);
	uint32_t height = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 1);
	uint32_t rho;
	if (f->key->light)
		return f->lods[stage];   /* Level 0 for manual reads. The card chooses its own level for filtered reads. */
	rho = port_lods_lookup_rho(s, stage, mode, (uint32_t const (*)[3][4])f->point, vectors, width, height);
	return port_shader_lod_of(f, stage, rho);
}
