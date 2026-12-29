/* port/graphics/graphics_shader_lod.c generates the fragment shader instructions that choose
   each texture stage's mip level from the change in texture coordinates across a pixel.
   Each successive mip level halves the texture dimensions down to one texel.
   Start with port_fragment_lods for the levels and coordinates that later reads use. */

#define _GNU_SOURCE

#include "graphics_shader_internal.h"

/* ---- the level of detail at a pixel (graphics_pixel.c's
   port_pixel_lods_at, port_stage_lod and port_log2, step for step, each
   step kept apart) ---- */

/* port_log2: the exponent from the bits, the rest from the polynomial */
static uint32_t port_shader_log2(struct port_spirv *s, uint32_t x)
{
	uint32_t bits = port_unary(s, OP_BITCAST, s->t_int, x);
	uint32_t exponent_bits = port_binary_int(s, OP_BITWISE_AND,
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, bits,
		port_const_bits(s, 23)), port_const_bits(s, 0xff));
	uint32_t exponent = port_unary(s, OP_CONVERT_S_TO_F, s->t_float, port_binary_int(s, OP_ISUB, exponent_bits,
		port_const_bits(s, 127)));
	uint32_t mantissa_bits = port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, bits,
		port_const_bits(s, 0x7fffff)), port_const_bits(s, 0x3f800000));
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
	uint32_t n[PORT_LOD_FIELDS], exact, bias_set, not_bias, minified, kept, held, nearest, mip, half = port_const_f(s, 0.5f);
	int i;
	/* The changes used to compute rho are already scaled to texels. */
	for (i = PORT_LOD_BIAS; i < PORT_LOD_FIELDS; i++)
		n[i] = port_shader_lod_number(f, stage, i);
	exact = port_add(s, half_log, n[PORT_LOD_BIAS]);
	bias_set = port_relation(s, OP_FNOTEQUAL, n[PORT_LOD_BIAS], port_const_f(s, 0.0f));
	not_bias = port_not(s, bias_set);
	minified = port_binary_bool(s, OP_OR, port_binary_bool(s, OP_AND, bias_set,
		port_relation(s, OP_FGREATER, exact, port_const_f(s, 0.0f))),
		port_binary_bool(s, OP_AND, not_bias, port_relation(s, OP_FGREATER, rho, port_const_f(s, 1.0f))));
	held = port_relation(s, OP_FGREATER, n[PORT_LOD_HELD], half);
	minified = port_binary_bool(s, OP_OR, held, minified);
	kept = port_select(s, port_relation(s, OP_FLESS, exact, n[PORT_LOD_LAST]), exact, n[PORT_LOD_LAST]);
	kept = port_select(s, port_relation(s, OP_FLESS, kept, n[PORT_LOD_FIRST]), n[PORT_LOD_FIRST], kept);
	nearest = port_glsl1(s, GLSL_FLOOR, port_add(s, kept, half));
	nearest = port_select(s, port_relation(s, OP_FGREATEREQUAL, nearest, port_const_f(s, 1.0f)), nearest,
		port_const_f(s, 0.25f));
	mip = port_select(s, port_relation(s, OP_FGREATER, n[PORT_LOD_MIP_LINEAR], half), kept, nearest);
	mip = port_select(s, port_relation(s, OP_FGREATER, n[PORT_LOD_MIP_READS], half), mip, port_const_f(s, 0.25f));
	return port_select(s, minified, mip, port_const_f(s, 0.0f));
}

/* Returns the ID of the stage's level of detail for rho, the squared change in texels per pixel.
   Half the base 2 logarithm of rho is the level before the bias. */
uint32_t port_shader_lod_of(struct port_fragment *f, DWORD stage, uint32_t rho)
{
	struct port_spirv *s = &f->s;
	uint32_t const half = port_const_f(s, 0.5f);
	return port_shader_stage_lod(f, stage, rho, port_mul(s, half, port_shader_log2(s, rho)));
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

/* Emit the dot product of two vectors of three parts and return its ID. The combiners get it by the same three products and
   two additions as the choice of a level. */
uint32_t port_shader_dot3(struct port_spirv *s, uint32_t const a[3], uint32_t const b[3])
{
	return port_lods_dot3(s, a, b);
}

enum
{
	PORT_SHADER_PLANE_FLOATS = 3,
	PORT_SHADER_STAGE_FLOATS = 4 * PORT_SHADER_PLANE_FLOATS
};

/* Unpack one coordinate plane and emit its value and changes in x and y at the pixel.
   Each stage has four planes of three floats each. The floats run across four-component
   input vectors without padding. */
static void port_shader_coordinate_at_pixel(struct port_fragment *f, DWORD stage, int component,
	uint32_t across, uint32_t down, uint32_t w, uint32_t value[3])
{
	int at = PORT_SHADER_STAGE_FLOATS * (int)stage + PORT_SHADER_PLANE_FLOATS * component, k;
	uint32_t plane[PORT_SHADER_PLANE_FLOATS];
	for (k = 0; k < PORT_SHADER_PLANE_FLOATS; k++)
		plane[k] = f->loaded[PORT_SHADER_LOD_PLANES_INPUT + (at + k) / 4][(at + k) % 4];
	port_lods_value(&f->s, plane, across, down, w,
		f->loaded[PORT_SHADER_W_INPUT][1], f->loaded[PORT_SHADER_W_INPUT][2], value);
}

/* Computes the stage's level of detail at the pixel when the triangle supplies no fixed level.
   It derives the changes in u and v from the planes of 1/w, u/w and v/w.
   The larger change in texels across or down the screen sets the level. */
static uint32_t port_shader_pixel_lod(struct port_fragment *f, DWORD stage,
	uint32_t across, uint32_t down, uint32_t w)
{
	struct port_spirv *s = &f->s;
	uint32_t u[3], v[3], width, height, ux, vx, uy, vy, rho, lod;
	uint32_t level = f->loaded[PORT_SHADER_LODS_INPUT][stage];
	port_shader_coordinate_at_pixel(f, stage, 0, across, down, w, u);
	port_shader_coordinate_at_pixel(f, stage, 1, across, down, w, v);
	width = port_shader_lod_number(f, stage, PORT_LOD_U_SCALE);
	height = port_shader_lod_number(f, stage, PORT_LOD_V_SCALE);
	ux = port_mul(s, u[1], width);
	vx = port_mul(s, v[1], height);
	uy = port_mul(s, u[2], width);
	vy = port_mul(s, v[2], height);
	rho = port_lods_rho(s, ux, vx, uy, vy);
	lod = port_shader_lod_of(f, stage, rho);
	return port_select(s, port_relation(s, OP_FLESS, level, port_const_f(s, 0.0f)), lod, level);
}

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
		f->lods[stage] = f->loaded[PORT_SHADER_LODS_INPUT][stage];
		if (f->samplers[stage] && PORT_FIXED_SPREAD_OF(key->fixed[stage]) > 1)
			needs |= 1u << stage;    /* (its level goes with its reads: port_shader_sample_spread) */
		else if (f->samplers[stage] && !port_pixel_mode_uses_lookup_lod(key->modes[stage]))
			flat |= 1u << stage;
	}
	if (flat || needs)
	{
		/* 1/w at the first corner, its changes in x and y, then that corner's x. The corner's y starts the next input. */
		uint32_t const *plane = f->loaded[PORT_SHADER_W_INPUT];
		uint32_t place = port_load(s, s->t_vec4, f->frag_coord);
		across = port_sub(s, port_sub(s, port_extract(s, place, 0), port_const_f(s, 0.5f)), plane[3]);
		down = port_sub(s, port_sub(s, port_extract(s, place, 1), port_const_f(s, 0.5f)),
			f->loaded[PORT_SHADER_ORIGIN_Y_INPUT][0]);
		/* Reuse w when the depth calculation has already evaluated this plane. */
		w = f->w ? f->w : port_inverse(s, port_add(s,
			port_add(s, plane[0], port_mul(s, plane[1], across)), port_mul(s, plane[2], down)));
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!(needs & (1u << stage)))
			continue;
		for (c = 0; c < 4; c++)
		{
			int k;
			uint32_t value[3];
			port_shader_coordinate_at_pixel(f, stage, c, across, down, w, value);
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
				uint32_t marked = port_relation(s, OP_FLESS, f->loaded[PORT_SHADER_LODS_INPUT][stage], zero);
				any = any ? port_binary_bool(s, OP_OR, any, marked) : marked;
			}
		PORT_OP(s, &s->code, OP_MERGE, joined, 0);
		PORT_OP(s, &s->code, OP_BRANCH_IF, any, worked, joined);
		PORT_OP(s, &s->code, OP_LABEL, worked);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (flat & (1u << stage))
				at_pixel[stage] = port_shader_pixel_lod(f, stage, across, down, w);
		PORT_OP(s, &s->code, OP_BRANCH, joined);
		PORT_OP(s, &s->code, OP_LABEL, joined);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (flat & (1u << stage))
			{
				f->lods[stage] = port_new_id(s);
				PORT_OP(s, &s->code, OP_PHI, s->t_float, f->lods[stage], at_pixel[stage], worked, f->loaded[PORT_SHADER_LODS_INPUT][stage],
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

/* Return the ID of the level of detail for a cube map or a read at dot products,
   as port_lookup_lod does in graphics_pixel.c. Use the coordinate changes in
   f->point and the vectors used in the dot products to measure the change
   in the lookup position. The light shader keeps the stage's existing level. */
uint32_t port_shader_lookup_lod(struct port_fragment *f, DWORD stage, DWORD mode,
	uint32_t const vectors[PORT_TEXTURE_STAGES][3])
{
	struct port_spirv *s = &f->s;
	uint32_t width, height, rho;
	if (f->key->light)
		return f->lods[stage];   /* Level 0 for manual reads. The card chooses its own level for filtered reads. */
	width = port_shader_lod_number(f, stage, PORT_LOD_U_SCALE);
	height = port_shader_lod_number(f, stage, PORT_LOD_V_SCALE);
	rho = port_lods_lookup_rho(s, stage, mode, (uint32_t const (*)[3][4])f->point, vectors, width, height);
	return port_shader_lod_of(f, stage, rho);
}
