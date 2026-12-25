/* port/graphics/graphics_shader_texture.c: a fragment shader's texture reads: each stage's level of
   detail, the texels fetched, addressed and filtered. */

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
	static float const less[6] = { PORT_LOG2_P5, PORT_LOG2_P4, PORT_LOG2_P3, PORT_LOG2_P2, PORT_LOG2_P1, PORT_LOG2_P0 };
	uint32_t p = port_const_f(s, PORT_LOG2_P6);
	int k;
	for (k = 0; k < 6; k++)
		p = port_add(s, port_mul(s, p, x1), port_const_f(s, less[k]));
	return port_add(s, exponent, port_mul(s, x1, p));
}

/* port_stage_lod, with the stage's eight numbers from the uniform buffer */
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

/* the stage's level of detail at the pixel from the triangle's planes
   (inputs 7 and 8: the plane of 1/w; inputs 10 to 21: the planes of each
   coordinate over w, of which a flat read takes the first two), where
   the triangle's own number is -1; else that number */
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
	lod = port_shader_stage_lod(f, stage, rho, port_mul(s, port_const_f(s, 0.5f), port_shader_log2(s, rho)));
	return port_select(s, port_relation(s, OP_FLESS, loaded[6][stage], port_const_f(s, 0.0f)), lod, loaded[6][stage]);
}

/* ---- a cube map's faces, and the level of detail of the reads whose
   place is worked out at the pixel: graphics_lod.h's steps as SPIR-V
   instructions, each marked NoContraction (graphics_pixel.c compiles the
   same steps as C arithmetic) ---- */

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

/* each stage's level of detail. A flat texture read at the stage's own coordinates:
   the triangle's number, or where that is -1 (the corners' w differ) the one at the
   pixel (its column and row: the place less a half), worked out behind a branch that
   a triangle with one w never takes. A cube map or a dot-product read: at the pixel
   always, where the stage reads (below); here the coordinates it needs there and
   their changes, from the planes. ENTRY: the block the code is in. */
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

/* ---- the texel reads: graphics_pixel.c's port_sample_lod, port_sample
   and port_address step for step, each step kept apart (NoContraction).
   The texels are fetched whole from the image, which holds the values
   the software path's texel reader gives (four floats a texel), so the
   host device filters none of them: both paths weigh the same texels by
   the same numbers in the same steps, and an alpha the alpha test reads
   falls on the same side of its reference in both. ---- */

/* a texel's place along one axis (low, whole already) and the one after it,
   through the address mode the draw's key settles: wrap on a size that is a
   power of two below 65536, or clamp (port_shader_level's two quick ways, the
   same places). size: the level's as an integer, size_f as a float.
   Wrapped: the place's low 16 bits alone, as the fraction of the place over
   65536, which 128 plus it holds in its own low bits; a place of 2 to the
   31 or more either way, or no number, counts as 0, whose low bits
   port_to_whole's 0x80000000 has. Clamped: held within the level while still a
   float; a place of 2 to the 31 or more, or no number, counts as -1, as
   port_to_whole's 0x80000000 is below 0 */
static void port_shader_settled_places(struct port_spirv *s, uint32_t low, uint32_t size, uint32_t size_f, int wraps,
	uint32_t out[2])
{
	uint32_t zero = port_const_f(s, 0.0f), one = port_const_f(s, 1.0f), far = port_const_f(s, 2147483648.0f);
	if (wraps)
	{
		uint32_t part = port_mul(s, low, port_const_f(s, 1.0f / 65536.0f)), first,
			mask = port_binary_int(s, OP_ISUB, size, port_const_index(s, 1));
		part = port_sub(s, part, port_glsl1(s, GLSL_FLOOR, part));
		part = port_select(s, port_relation(s, OP_FLESS, port_glsl1(s, GLSL_FABS, low), far), part, zero);
		first = port_unary(s, OP_BITCAST, s->t_int, port_add(s, part, port_const_f(s, 128.0f)));
		out[0] = port_binary_int(s, OP_BITWISE_AND, first, mask);
		out[1] = port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_IADD, first, port_const_index(s, 1)), mask);
	}
	else
	{
		uint32_t last = port_sub(s, size_f, one),
			x = port_select(s, port_relation(s, OP_FLESS, low, far), low, port_const_f(s, -1.0f));
		uint32_t next = port_add(s, x, one);
		x = port_select(s, port_relation(s, OP_FGREATER, x, zero), x, zero);
		next = port_select(s, port_relation(s, OP_FGREATER, next, zero), next, zero);
		out[0] = port_to_whole_small(s, port_select(s, port_relation(s, OP_FLESS, x, last), x, last));
		out[1] = port_to_whole_small(s, port_select(s, port_relation(s, OP_FLESS, next, last), next, last));
	}
}

/* a whole number's remainder by n (1 or more), never below 0: i % n, then n added where that is below 0,
   as port_address has it. Vulkan's rules leave the answer of a signed remainder open where either number
   is below 0: a PC's driver gives the expected one, a phone's need not. So the number divided is never
   below 0: one that is has its bits turned round (-1 is then 0, -2 is 1), and its remainder counts back
   from the last texel */
static uint32_t port_shader_remainder(struct port_spirv *s, uint32_t i, uint32_t n)
{
	/* every bit set below 0, else none */
	uint32_t below = port_binary_int(s, OP_SHIFT_RIGHT_ARITHMETIC, i, port_const_index(s, 31));
	uint32_t from_nought = port_binary_int(s, OP_BITWISE_XOR, i, below), rest;
	if (!s->t_uint)
	{
		s->t_uint = port_new_id(s);
		PORT_OP(s, &s->globals, OP_INT, s->t_uint, 32, 0);
	}
	rest = port_binary(s, OP_UMOD, s->t_uint, port_unary(s, OP_BITCAST, s->t_uint, from_nought),
		port_unary(s, OP_BITCAST, s->t_uint, n));
	rest = port_binary_int(s, OP_BITWISE_XOR, port_unary(s, OP_BITCAST, s->t_int, rest), below);
	return port_binary_int(s, OP_IADD, rest, port_binary_int(s, OP_BITWISE_AND, n, below));
}

/* a place's two remainders for the address modes: by the level's size, n (the wrap), and by twice it
   (the mirror). powers: the size is a power of two, whose remainder is the place's low bits; else each
   is a division for every pixel */
static void port_shader_place_remainders(struct port_spirv *s, int powers, uint32_t i, uint32_t n, uint32_t out[2])
{
	uint32_t const by[2] = { n, port_binary_int(s, OP_IADD, n, n) };
	int k;
	for (k = 0; k < 2; k++)
		out[k] = powers ? port_binary_int(s, OP_BITWISE_AND, i, port_binary_int(s, OP_ISUB, by[k], port_const_index(s, 1))) :
			port_shader_remainder(s, i, by[k]);
}

/* a whole texel coordinate i held within a level n texels long */
static uint32_t port_shader_held(struct port_spirv *s, uint32_t i, uint32_t n)
{
	uint32_t zero = port_const_index(s, 0), one = port_const_index(s, 1);
	uint32_t below = port_binary(s, OP_SLESS, s->t_bool, i, zero);
	uint32_t above = port_binary(s, OP_SGREATEREQUAL, s->t_bool, i, n);
	return port_select_int(s, below, zero, port_select_int(s, above, port_binary_int(s, OP_ISUB, n, one), i));
}

/* port_address: a whole texel coordinate i through the address mode (1 wrap, 2 mirror, 4 border, any
   other clamp) on a level n texels long, from its remainders (port_shader_place_remainders). *inside:
   false where it lands on the border */
static uint32_t port_shader_address(struct port_spirv *s, uint32_t mode, uint32_t i, uint32_t n,
	uint32_t const remainders[2], uint32_t *inside)
{
	uint32_t held = port_shader_held(s, i, n);
	uint32_t last = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_IADD, n, n), port_const_index(s, 1));
	uint32_t mirrored = port_select_int(s, port_binary(s, OP_SGREATEREQUAL, s->t_bool, remainders[1], n),
		port_binary_int(s, OP_ISUB, last, remainders[1]), remainders[1]);
	*inside = port_binary_bool(s, OP_OR, port_relation(s, OP_FNOTEQUAL, mode, port_const_f(s, 4.0f)),
		port_relation(s, OP_IEQUAL, held, i));
	return port_select_int(s, port_relation(s, OP_FEQUAL, mode, port_const_f(s, 1.0f)), remainders[0],
		port_select_int(s, port_relation(s, OP_FEQUAL, mode, port_const_f(s, 2.0f)), mirrored, held));
}

/* whether a depth passes the read's shadow function (graphics_pixel.c's
   port_shadow_test): the depth on the left, the reference on the right.
   Not-equal is the unordered compare, as C's != (it holds with a NaN); the
   ordered ones fail with a NaN, as C's do. 0 where the function asks for no
   compare: *always is then 1 where every depth passes and 0 where none does */
uint32_t port_shader_shadow_passes(struct port_fragment *f, uint32_t depth, int *always)
{
	static uint32_t const relations[6] = { OP_FLESS, OP_FEQUAL, OP_FLESSEQUAL, OP_FGREATER, OP_UNORDERED_NOTEQUAL,
		OP_FGREATEREQUAL };
	*always = f->shadow_function == 0x207;
	if (f->shadow_function < 0x201 || f->shadow_function > 0x206)
		return 0;
	return port_relation(&f->s, relations[f->shadow_function - 0x201], depth, f->shadow_reference);
}

/* the shadow compare of a fetched texel, whose image holds the depth whole
   (PORT_SHADOW_RAW): 1 in all four parts where it passes, else 0 */
static uint32_t port_shader_shadow_compare(struct port_fragment *f, uint32_t texel)
{
	int always;
	uint32_t passes = port_shader_shadow_passes(f, port_extract(&f->s, texel, 0), &always);
	return passes ? port_texel_select(f, passes, f->one4, f->zero4) : always ? f->one4 : f->zero4;
}

/* a texel fetched (the step for an image of bytes and the
   border colour are the caller's, port_shader_level) */
static uint32_t port_shader_fetch(struct port_fragment *f, int cube, uint32_t image, uint32_t layer, uint32_t level,
	uint32_t x, uint32_t y)
{
	struct port_spirv *s = &f->s;
	uint32_t place = port_new_id(s), texel = port_new_id(s);
	if (cube)
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec3, place, x, y, layer);
	else
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec2, place, x, y);
	PORT_OP(s, &s->code, OP_IMAGE_FETCH, s->t_vec4, texel, image, place, 2, level);     /* Lod */
	/* a depth texture's texel compared before anything weighs it
	   (the border colour is not compared: port_sample's order) */
	if (f->shadow_function)
		texel = port_shader_shadow_compare(f, texel);
	return texel;
}

/* an image of fours (port_texels_fours): each
   texel holds four words, its own four bytes (red lowest), those of the
   texel after it, those of the one below and those of the one below and
   after, so that one fetch brings the four texels a filtered read weighs,
   where the images of four floats and of bytes take four. Each byte is a
   whole number k, the channel's value k over its divisor, the single-
   precision division the software path's tables hold (port_over_255 and the
   rest): here k times the divisor's inverse in two parts, the first of 8
   bits, so that its product with k is exact, and the sum of the two
   products rounds once. That gives the division's own bits for every k from
   0 to the divisor, for each of the four divisors (host/fraction_test.c
   compares them all; test.py's runs with the backend's check compare the
   pixels). */
unsigned char const port_four_divisors[4][4] = {
	{ 255, 255, 255, 255 }, { 15, 15, 15, 15 }, { 31, 31, 31, 255 }, { 31, 63, 31, 255 } };

/* one over each of those divisors, in port_over_constant's two parts */
static struct { float divisor, part[2]; } const port_divisor_inverses[4] = {
	{ 255.0f, { PORT_OVER_255 } }, { 63.0f, { PORT_OVER_63 } }, { 31.0f, { PORT_OVER_31 } }, { 15.0f, { PORT_OVER_15 } } };

static uint32_t port_shader_fetch_fours(struct port_fragment *f, int cube, uint32_t image, uint32_t layer,
	uint32_t level,
	uint32_t x, uint32_t y)
{
	struct port_spirv *s = &f->s;
	uint32_t place = port_new_id(s), words = port_new_id(s);
	if (cube)
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec3, place, x, y, layer);
	else
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec2, place, x, y);
	PORT_OP(s, &s->code, OP_IMAGE_FETCH, f->t_ivec4, words, image, place, 2, level);     /* Lod */
	return words;
}

/* word number which of an image of fours' texel as the texel's four parts */
static uint32_t port_shader_texel_of_fours(struct port_fragment *f, DWORD stage, uint32_t words, int which)
{
	struct port_spirv *s = &f->s;
	unsigned char const *divisors = port_four_divisors[(f->key->fixed[stage] >> PORT_FIXED_DIVISORS) & 3];
	uint32_t word = port_new_id(s), part[4], texel;
	int c, n;
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, word, words, (uint32_t)which);
	for (c = 0; c < 4; c++)
	{
		uint32_t k = c ? port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, word, port_const_index(s, 8 * c)) : word;
		if (c < 3)
			k = port_binary_int(s, OP_BITWISE_AND, k, port_const_index(s, 255));
		k = port_unary(s, OP_CONVERT_S_TO_F, s->t_float, k);
		for (n = 0; n < 3 && port_divisor_inverses[n].divisor != (float)divisors[c]; n++)
			;
		part[c] = port_over_constant(s, k, port_divisor_inverses[n].part[0], port_divisor_inverses[n].part[1]);
	}
	texel = port_new_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, texel, part[0], part[1], part[2], part[3]);
	return texel;
}

/* an image of bytes' texel: the byte the host device read as a fraction of
   255 taken back (the nearest whole number to 255 times it), then over its
   channel's divisor as the software path has it (its tables port_over_255,
   port_over_63, port_over_31 and port_over_15 hold those single-precision
   quotients): times the divisor's inverse in two parts, as an image of
   fours' bytes are (above), since what one stage reads may place the next
   one's read. over: the two parts for the four channels (port_shader_divisor_parts).
   signs: the parts under the stage's colour sign (graphics_pixel.c's
   port_texel_signs), the alpha's bit the lowest, then the red's, the
   green's and the blue's: the byte as a signed number, twice it over 255.
   Twice a signed byte is an even whole number of 256 at most, whose product
   with the first part is exact too, so the sum rounds as the software
   path's division does */
static uint32_t port_shader_texel_of_bytes(struct port_fragment *f, uint32_t texel, uint32_t const over[2],
	unsigned signs)
{
	struct port_spirv *s = &f->s;
	uint32_t whole = port_new_id(s);
	PORT_OP(s, &s->code, OP_EXT, s->t_vec4, whole, s->glsl, GLSL_FLOOR,
		port_texel_binary(s, OP_FADD, port_texel_scale(s, texel, port_const_f(s, 255.0f)), f->half4));
	if (signs)
	{
		uint32_t part[4];
		int c;
		for (c = 0; c < 4; c++)
		{
			part[c] = port_extract(s, whole, c);
			if (signs & (c == 3 ? 1u : 2u << c))
			{
				part[c] = port_select(s, port_relation(s, OP_FGREATEREQUAL, part[c], port_const_f(s, 128.0f)),
					port_sub(s, part[c], port_const_f(s, 256.0f)), part[c]);
				part[c] = port_add(s, part[c], part[c]);
			}
		}
		whole = port_new_id(s);
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, whole, part[0], part[1], part[2], part[3]);
	}
	return port_texel_binary(s, OP_FADD, port_texel_binary(s, OP_FMUL, whole, over[0]),
		port_texel_binary(s, OP_FMUL, whole, over[1]));
}

/* the two parts of one over each channel's divisor, the draw's numbers
   (port_shader_over_parts): the first whole, of the second the red's, the
   green's and the alpha's, as the blue's divisor is the red's in every format */
static void port_shader_divisor_parts(struct port_fragment *f, DWORD stage, uint32_t over[2])
{
	struct port_spirv *s = &f->s;
	int const at = 3 * (int)stage;
	uint32_t rest[3];
	int k;
	over[0] = port_uniform_vector(f, PORT_U_OVER + (int)stage);
	for (k = 0; k < 3; k++)
		rest[k] = port_uniform(f, PORT_U_OVER_REST + (at + k) / 4, (at + k) % 4);
	over[1] = port_new_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, over[1], rest[0], rest[1], rest[0], rest[2]);
}

void port_shader_over_parts(int stage, float const divisors[4], float *u)
{
	static int const rest[4] = { 0, 1, -1, 2 };
	int c, n;
	for (c = 0; c < 4; c++)
	{
		for (n = 0; n < 3 && port_divisor_inverses[n].divisor != divisors[c]; n++)
			;
		u[4 * (PORT_U_OVER + stage) + c] = port_divisor_inverses[n].part[0];
		if (rest[c] >= 0)
			u[4 * PORT_U_OVER_REST + 3 * stage + rest[c]] = port_divisor_inverses[n].part[1];
	}
}

/* Each place's two remainders (port_shader_place_remainders), behind a branch: by the low bits where both
   of level 0's sizes are powers of two (powers), so every level's is, else by the division. labels: the
   blocks of the two ways and the one after them, which the code goes on in */
static void port_shader_remainders(struct port_spirv *s, uint32_t const labels[3], uint32_t powers,
	uint32_t const sizes[2], uint32_t places[2][2], uint32_t remainders[2][2][2])
{
	uint32_t const joined = labels[2];
	uint32_t ways[2][2][2][2];           /* by the low bits and by the division: each axis, each place, its two */
	int way, k, i, j;
	PORT_OP(s, &s->code, OP_MERGE, joined, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, powers, labels[0], labels[1]);
	for (way = 0; way < 2; way++)
	{
		PORT_OP(s, &s->code, OP_LABEL, labels[way]);
		for (k = 0; k < 2; k++)
			for (i = 0; i < 2; i++)
				port_shader_place_remainders(s, !way, places[k][i], sizes[k], ways[way][k][i]);
		PORT_OP(s, &s->code, OP_BRANCH, joined);
	}
	PORT_OP(s, &s->code, OP_LABEL, joined);
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
			for (j = 0; j < 2; j++)
			{
				remainders[k][i][j] = port_new_id(s);
				PORT_OP(s, &s->code, OP_PHI, s->t_int, remainders[k][i][j], ways[0][k][i][j], labels[0],
					ways[1][k][i][j], labels[1]);
			}
}

/* The four places of a read that the draw's key does not settle: each within
   the level by its axis's address mode, and whether it is inside (else on the
   border). bases: level 0's sizes; sizes: this level's. BLOCK as for
   port_shader_level */
static void port_shader_level_places(struct port_fragment *f, DWORD stage, uint32_t const bases[2],
	uint32_t const sizes[2],
	uint32_t places[2][2], uint32_t x[2][2], uint32_t inside[2][2], uint32_t *block)
{
	struct port_spirv *s = &f->s;
	int const at = PORT_U_TEXEL + 3 * (int)stage;
	int k, i;
	uint32_t by_bits = port_new_id(s), by_division = port_new_id(s), joined = port_new_id(s),
		one = port_const_index(s, 1), powers;
	uint32_t remainders[2][2][2];
	/* two quick ways first, each behind a branch on the draw's
	   uniforms. Both address modes wrap on sizes that are powers of
	   two: each place's low bits (the wrap's remainder as below),
	   never on the border. Both clamp (neither wrap, mirror nor
	   border): each place held within the level (the clamp's steps
	   below), never on the border. Every other read goes the way
	   below, which works out every mode's place and chooses. The same
	   texel for every place, with no remainder by division where the
	   sizes are not powers of two and both modes clamp */
	uint32_t wrap_fast = port_new_id(s), clamp_or_other = port_new_id(s), clamp_fast = port_new_id(s),
		other = port_new_id(s);
	uint32_t rest_done = port_new_id(s), done = port_new_id(s), wraps, clamps = 0, xw[2][2], xc[2][2], xo[2][2],
		io[2][2];
	/* each of level 0's sizes a power of two below 65536 (or 0: every
	   level's size is then 1), so that every level's size and twice it
	   are powers of two a 32-bit integer holds */
	powers = 0;
	for (k = 0; k < 2; k++)
	{
		uint32_t power = port_binary_bool(s, OP_AND,
			port_binary(s, OP_IEQUAL, s->t_bool,
			port_binary_int(s, OP_BITWISE_AND, bases[k], port_binary_int(s, OP_ISUB, bases[k], one)),
				port_const_index(s, 0)),
			port_binary(s, OP_IEQUAL, s->t_bool,
			port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, bases[k], port_const_index(s, 16)),
				port_const_index(s, 0)));
		powers = powers ? port_binary_bool(s, OP_AND, powers, power) : power;
	}
	/* known already, where the draw's key settles it */
	if (f->key->fixed[stage] & PORT_FIXED_SET)
		powers = (f->key->fixed[stage] & PORT_FIXED_POWERS) ? port_const_true(s) : port_not(s, port_const_true(s));
	wraps = powers;
	for (k = 0; k < 2; k++)
	{
		uint32_t mode = port_uniform(f, at, 2 + k);
		uint32_t clamp = port_binary_bool(s, OP_AND,
			port_binary_bool(s, OP_AND, port_relation(s, OP_FNOTEQUAL, mode, port_const_f(s, 1.0f)),
			port_relation(s, OP_FNOTEQUAL, mode, port_const_f(s, 2.0f))),
			port_relation(s, OP_FNOTEQUAL, mode, port_const_f(s, 4.0f)));
		wraps = port_binary_bool(s, OP_AND, wraps, port_relation(s, OP_FEQUAL, mode, port_const_f(s, 1.0f)));
		clamps = clamps ? port_binary_bool(s, OP_AND, clamps, clamp) : clamp;
	}
	PORT_OP(s, &s->code, OP_MERGE, done, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, wraps, wrap_fast, clamp_or_other);
	PORT_OP(s, &s->code, OP_LABEL, wrap_fast);
	for (k = 0; k < 2; k++)
	{
		uint32_t low_bits = port_binary_int(s, OP_ISUB, sizes[k], one);
		for (i = 0; i < 2; i++)
			xw[k][i] = port_binary_int(s, OP_BITWISE_AND, places[k][i], low_bits);
	}
	PORT_OP(s, &s->code, OP_BRANCH, done);
	PORT_OP(s, &s->code, OP_LABEL, clamp_or_other);
	PORT_OP(s, &s->code, OP_MERGE, rest_done, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, clamps, clamp_fast, other);
	PORT_OP(s, &s->code, OP_LABEL, clamp_fast);
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
			xc[k][i] = port_shader_held(s, places[k][i], sizes[k]);
	PORT_OP(s, &s->code, OP_BRANCH, rest_done);
	PORT_OP(s, &s->code, OP_LABEL, other);
	port_shader_remainders(s, (uint32_t const[3]){ by_bits, by_division, joined }, powers, sizes, places, remainders);
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
			xo[k][i] = port_shader_address(s, port_uniform(f, at, 2 + k), places[k][i], sizes[k], remainders[k][i],
				&io[k][i]);
	PORT_OP(s, &s->code, OP_BRANCH, rest_done);
	/* the three ways joined: each place and whether it is inside */
	PORT_OP(s, &s->code, OP_LABEL, rest_done);
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
		{
			uint32_t value = port_new_id(s), in = port_new_id(s);
			PORT_OP(s, &s->code, OP_PHI, s->t_int, value, xc[k][i], clamp_fast, xo[k][i], joined);
			PORT_OP(s, &s->code, OP_PHI, s->t_bool, in, port_const_true(s), clamp_fast, io[k][i], joined);
			xo[k][i] = value;
			io[k][i] = in;
		}
	PORT_OP(s, &s->code, OP_BRANCH, done);
	PORT_OP(s, &s->code, OP_LABEL, done);
	*block = done;
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
		{
			uint32_t value = port_new_id(s), in = port_new_id(s);
			PORT_OP(s, &s->code, OP_PHI, s->t_int, value, xw[k][i], wrap_fast, xo[k][i], rest_done);
			PORT_OP(s, &s->code, OP_PHI, s->t_bool, in, port_const_true(s), wrap_fast, io[k][i], rest_done);
			x[k][i] = value;
			inside[k][i] = in;
		}
}

/* a level's size: level 0's halved, never below one texel */
static uint32_t port_shader_level_size(struct port_spirv *s, uint32_t size, uint32_t level)
{
	size = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, size, level);
	return port_select_int(s, port_binary(s, OP_SLESS, s->t_bool, size, port_const_index(s, 1)), port_const_index(s, 1),
		size);
}

static uint32_t port_shader_border(struct port_fragment *f, DWORD stage)
{
	struct port_spirv *s = &f->s;
	int const at = PORT_U_TEXEL + 3 * (int)stage + 2;
	uint32_t border = port_new_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, border, port_uniform(f, at, 0), port_uniform(f, at, 1),
		port_uniform(f, at, 2), port_uniform(f, at, 3));
	return border;
}

/* a texel and part of the way to the next one */
static uint32_t port_shader_mix(struct port_spirv *s, uint32_t texel, uint32_t next, uint32_t part)
{
	return port_texel_binary(s, OP_FADD, texel, port_texel_scale(s, port_texel_binary(s, OP_FSUB, next, texel), part));
}

/* the four texels round a place: along each row, then from the upper row to the lower */
static uint32_t port_shader_weigh_four(struct port_spirv *s, uint32_t texel[2][2], uint32_t const weight[2])
{
	uint32_t top = port_shader_mix(s, texel[0][0], texel[0][1], weight[0]);
	uint32_t bottom = port_shader_mix(s, texel[1][0], texel[1][1], weight[0]);
	return port_shader_mix(s, top, bottom, weight[1]);
}

/* A read's four texels. A flat texture's are fetched (and through the shadow
   compare) first; then, behind a branch on the draw's flag for an image of
   bytes (bytes), the bytes taken back for all four, each channel divided by its
   divisor; then the border colour where each lands on the border (inside, border:
   0 for a read with none). A draw that reads no image of bytes does none of the
   divisions. A cube map's four the same way: its places are always on its face.
   An image of fours: one fetch for the four where the places are settled (quick),
   else each from its own place, its first word */
static void port_shader_level_texels(struct port_fragment *f, DWORD stage, int cube, int quick, uint32_t image,
	uint32_t layer, uint32_t level, uint32_t bytes, uint32_t border, uint32_t x[2][2],
	uint32_t inside[2][2], uint32_t texel[2][2], uint32_t *block)
{
	struct port_spirv *s = &f->s;
	int const fours = (f->key->fixed[stage] & PORT_FIXED_FOURS) != 0;
	int i, j;
	if (fours)
	{
		uint32_t words = quick ? port_shader_fetch_fours(f, cube, image, layer, level, x[0][0], x[1][0]) : 0;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
			{
				texel[j][i] = quick ? port_shader_texel_of_fours(f, stage, words, 2 * j + i) :
					port_shader_texel_of_fours(f, stage,
						port_shader_fetch_fours(f, cube, image, layer, level, x[0][i], x[1][j]), 0);
				if (!cube && !quick)
					texel[j][i] = port_texel_select(f, port_binary_bool(s, OP_AND, inside[0][i], inside[1][j]),
						texel[j][i], border);
			}
	}
	else
	{
		uint32_t raw[2][2], converted[2][2], over[2], convert = port_new_id(s), converted_done = port_new_id(s),
			entered = *block;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				raw[j][i] = port_shader_fetch(f, cube, image, layer, level, x[0][i], x[1][j]);
		PORT_OP(s, &s->code, OP_MERGE, converted_done, 0);
		PORT_OP(s, &s->code, OP_BRANCH_IF, bytes, convert, converted_done);
		PORT_OP(s, &s->code, OP_LABEL, convert);
		port_shader_divisor_parts(f, stage, over);
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				converted[j][i] = port_shader_texel_of_bytes(f, raw[j][i], over, f->key->signs >> 4 * stage & 15);
		PORT_OP(s, &s->code, OP_BRANCH, converted_done);
		PORT_OP(s, &s->code, OP_LABEL, converted_done);
		*block = converted_done;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
			{
				uint32_t value = port_new_id(s);
				PORT_OP(s, &s->code, OP_PHI, s->t_vec4, value, converted[j][i], convert, raw[j][i], entered);
				raw[j][i] = value;
			}
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				texel[j][i] = cube || quick ? raw[j][i] :
					port_texel_select(f, port_binary_bool(s, OP_AND, inside[0][i], inside[1][j]), raw[j][i], border);
	}
}

/* port_sample on one level of the image: u and v in texels for a linear
   texture (which has one level), else in fractions of the size, which
   the level's size makes texels; linear: the four texels around the
   place weighed (texel centres at the half), else the nearest one, which
   is the first of the four with both weights 0 (the same texel and the
   same parts: t + (t' - t) * 0 is t). The texel, four parts. BLOCK holds
   the label of the block the code is in on entry, and that of the block it
   goes on in on return */
static uint32_t port_shader_level(struct port_fragment *f, DWORD stage, int cube, uint32_t image, uint32_t layer,
	uint32_t level, uint32_t u, uint32_t v, uint32_t linear, uint32_t *block)
{
	struct port_spirv *s = &f->s;
	int at = PORT_U_TEXEL + 3 * (int)stage, k, i;
	uint32_t coord[2], size, weight[2], x[2][2], inside[2][2], texel[2][2];
	uint32_t sizes[2], bases[2], places[2][2];
	uint32_t zero = port_const_f(s, 0.0f), half = port_const_f(s, 0.5f), offset = port_select(s, linear, half, zero);
	uint32_t texels = cube ? 0 : port_relation(s, OP_FGREATER, port_uniform(f, at + 1, 2), half);
	uint32_t bytes, border = 0;
	/* where the draw's key settles the texel reads and each axis
	   wraps on a power of two or clamps, the places come from
	   port_shader_settled_places with no branch, never on the border */
	DWORD fixed = f->key->fixed[stage];
	int settled = (fixed & PORT_FIXED_SET) != 0, quick = settled;
	int wraps[2] = { 0, 0 }, fours = (fixed & PORT_FIXED_FOURS) != 0;
	for (k = 0; k < 2 && !cube; k++)
	{
		DWORD mode = (fixed >> (k ? PORT_FIXED_ADDRESS_V : PORT_FIXED_ADDRESS_U)) & 15;
		wraps[k] = mode == 1;
		quick = quick && (mode == 3 || (mode == 1 && (fixed & PORT_FIXED_POWERS)));
	}
	coord[0] = u;
	coord[1] = v;
	for (k = 0; k < 2; k++)
	{
		uint32_t whole = settled ? port_to_whole_small(s, port_uniform(f, at, k)) : port_to_whole(s,
			port_uniform(f, at, k));
		uint32_t place, low, first, size_f;
		bases[k] = whole;
		size = port_shader_level_size(s, whole, level);
		sizes[k] = size;
		size_f = port_unary(s, OP_CONVERT_S_TO_F, s->t_float, size);
		place = port_mul(s, coord[k], size_f);
		if (texels)
			place = port_select(s, texels, coord[k], place);
		place = port_sub(s, place, offset);
		low = port_glsl1(s, GLSL_FLOOR, place);
		weight[k] = port_select(s, linear, port_sub(s, place, low), zero);
		if (quick)
		{
			port_shader_settled_places(s, low, size, size_f, wraps[k], x[k]);
			/* an image of fours holds the texel after the first place,
			   which on a wrapped axis is the second place's always. On a
			   clamped one the two places are the same texel where the
			   first is below 0 or at the last: the weight goes to 0 there,
			   so that the texel after is not weighed in (the texel plus 0
			   times a difference is the texel, as it is plus the weight
			   times no difference). Times 0, not 0: a weight that is no
			   number stays one, as it was */
			if (fours && !wraps[k])
				weight[k] = port_select(s, port_binary_bool(s, OP_OR, port_relation(s, OP_FLESS, low, zero),
					port_relation(s, OP_FGREATEREQUAL, low, port_sub(s, size_f, port_const_f(s, 1.0f)))),
					port_mul(s, weight[k], zero), weight[k]);
			continue;
		}
		first = port_to_whole(s, low);
		for (i = 0; i < 2; i++)
		{
			places[k][i] = i ? port_binary_int(s, OP_IADD, first, port_const_index(s, 1)) : first;
			if (cube)
				x[k][i] = port_shader_held(s, places[k][i], size);
		}
	}
	if (!cube && !quick)
		port_shader_level_places(f, stage, bases, sizes, places, x, inside, block);
	/* the flag for a cube map's image too (a texture's image of bytes may
	   be one) */
	bytes = port_relation(s, OP_FGREATER, port_uniform(f, at + 1, 3), half);
	if (!cube && !quick)
		border = port_shader_border(f, stage);
	port_shader_level_texels(f, stage, cube, quick, image, layer, level, bytes, border, x, inside, texel, block);
	return port_shader_weigh_four(s, texel, weight);
}

/* port_sample3 on one level of a volume: u and v as
   port_shader_level takes them, w in fractions of the level's depth (level
   0's halved, one slice at least: the layers past it are not read); the
   eight texels around the place weighed in the software path's order
   (each slice's four, then the two slices), or the nearest one; the
   border colour where any of the three lands on the border. A volume is
   never a render target's own image (no image of bytes). */
static uint32_t port_shader_volume_level(struct port_fragment *f, DWORD stage, uint32_t image, uint32_t level,
	uint32_t u, uint32_t v, uint32_t w, uint32_t linear)
{
	struct port_spirv *s = &f->s;
	int at = PORT_U_TEXEL + 3 * (int)stage, powers = (f->key->fixed[stage] & PORT_FIXED_POWERS) != 0, k, i, j, n;
	uint32_t coord[3], size, weight[3], x[3][2], inside[3][2], slices[2], border;
	uint32_t zero = port_const_f(s, 0.0f), half = port_const_f(s, 0.5f), offset = port_select(s, linear, half, zero);
	uint32_t texels = port_relation(s, OP_FGREATER, port_uniform(f, at + 1, 2), half);
	coord[0] = u;
	coord[1] = v;
	coord[2] = w;
	for (k = 0; k < 3; k++)
	{
		uint32_t whole = port_to_whole(s,
			k < 2 ? port_uniform(f, at, k) : port_uniform(f, PORT_U_DEPTH, (int)stage)), place, low, first, mode;
		size = port_shader_level_size(s, whole, level);
		place = port_mul(s, coord[k], port_unary(s, OP_CONVERT_S_TO_F, s->t_float, size));
		if (k < 2)
			place = port_select(s, texels, coord[k], place);
		place = port_sub(s, place, offset);
		low = port_glsl1(s, GLSL_FLOOR, place);
		weight[k] = port_select(s, linear, port_sub(s, place, low), zero);
		first = port_to_whole(s, low);
		mode = k < 2 ? port_uniform(f, at, 2 + k) : port_uniform(f, PORT_U_ADDRESS_W, (int)stage);
		for (i = 0; i < 2; i++)
		{
			uint32_t texel = i ? port_binary_int(s, OP_IADD, first, port_const_index(s, 1)) : first, remainders[2];
			port_shader_place_remainders(s, powers, texel, size, remainders);
			x[k][i] = port_shader_address(s, mode, texel, size, remainders, &inside[k][i]);
		}
	}
	border = port_shader_border(f, stage);
	for (n = 0; n < 2; n++)
	{
		uint32_t texel[2][2];
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
			{
				uint32_t place = port_new_id(s), fetched = port_new_id(s);
				PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec3, place, x[0][i], x[1][j], x[2][n]);
				PORT_OP(s, &s->code, OP_IMAGE_FETCH, s->t_vec4, fetched, image, place, 2, level);     /* Lod */
				texel[j][i] = port_texel_select(f,
					port_binary_bool(s, OP_AND, port_binary_bool(s, OP_AND, inside[0][i], inside[1][j]),
					inside[2][n]), fetched, border);
			}
		slices[n] = port_shader_weigh_four(s, texel, weight);
	}
	return port_shader_mix(s, slices[0], slices[1], weight[2]);
}

/* port_sample_lod: a flat texture, or a cube map's face (its number a
   layer), at u, v through the stage's level of detail: 0 or below, the
   magnifying filter on level 0; above, the minifying filter on the level
   the whole part names (the last at most) and, with the linear mip
   filter, a part left over and a level after it, on that level too, the
   two weighed by the part. The second level is behind a branch, so a
   read of one level does none of it. The four parts. cube: 1 a cube map's
   face, 2 a volume at u, v and face, its third coordinate. */
void port_shader_sample_lod(struct port_fragment *f, DWORD stage, int cube, uint32_t u, uint32_t v, uint32_t face,
	uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	int at = PORT_U_TEXEL + 3 * (int)stage, c;
	uint32_t zero = port_const_f(s, 0.0f), half = port_const_f(s, 0.5f);
	/* with one level and the same filter either way the level of
	   detail chooses nothing, so it is not worked out (what works it out is
	   left with no reader, and the host device's compiler drops it) */
	DWORD same = f->key->fixed[stage] & (PORT_FIXED_SET | PORT_FIXED_ONE_LEVEL);
	DWORD filters = f->key->fixed[stage] & (PORT_FIXED_MAG_LINEAR | PORT_FIXED_MIN_LINEAR);
	uint32_t lod = same == (PORT_FIXED_SET | PORT_FIXED_ONE_LEVEL) &&
		(!filters || filters == (PORT_FIXED_MAG_LINEAR | PORT_FIXED_MIN_LINEAR)) ? zero : f->lods[stage];
	int fours = (f->key->fixed[stage] & PORT_FIXED_FOURS) != 0;
	uint32_t image = port_unary(s, OP_IMAGE_OF, (fours ? f->four_image_types : f->image_types)[cube != 0],
		port_load(s, (fours ? f->four_sampled_types : f->sampled_types)[cube != 0], f->samplers[stage]));
	uint32_t last = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 3);
	uint32_t mip_linear = port_relation(s, OP_FGREATER, port_uniform(f, PORT_U_LOD + 2 * (int)stage + 1, 3), half);
	uint32_t minified = port_relation(s, OP_FGREATER, lod, zero);
	uint32_t linear = port_relation(s, OP_FGREATER,
		port_select(s, minified, port_uniform(f, at + 1, 1), port_uniform(f, at + 1, 0)), half);
	uint32_t whole = port_glsl1(s, GLSL_FLOOR, lod), part = port_sub(s, lod, whole);
	uint32_t number = port_select(s, minified, port_select(s, port_relation(s, OP_FGREATER, whole, last), last, whole),
		zero);
	/* (the number is 0 or a whole one up to the last level) */
	uint32_t level = f->key->fixed[stage] & PORT_FIXED_SET ? port_to_whole_small(s, number) : port_to_whole(s, number),
		layer = 0;
	uint32_t here = port_new_id(s), blend = port_new_id(s), joined = port_new_id(s), texel, next, weighed, weighs,
		result;
	uint32_t first_block, second_block;   /* where each level's read ends (port_shader_level) */
	part = port_select(s, port_binary_bool(s, OP_AND, port_binary_bool(s, OP_AND, minified, mip_linear),
		port_relation(s, OP_FLESS, number, last)), part, zero);
	if (cube == 1)
		layer = port_to_whole(s, face);
	PORT_OP(s, &s->code, OP_BRANCH, here);
	PORT_OP(s, &s->code, OP_LABEL, here);
	first_block = here;
	texel = cube == 2 ? port_shader_volume_level(f, stage, image, level, u, v, face, linear) :
		port_shader_level(f, stage, cube, image, layer, level, u, v, linear, &first_block);
	weighs = port_relation(s, OP_FGREATER, part, zero);
	PORT_OP(s, &s->code, OP_MERGE, joined, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, weighs, blend, joined);
	PORT_OP(s, &s->code, OP_LABEL, blend);
	second_block = blend;
	next = cube == 2 ? port_shader_volume_level(f, stage, image,
		port_binary_int(s, OP_IADD, level, port_const_index(s, 1)), u, v, face, linear) :
		port_shader_level(f, stage, cube, image, layer, port_binary_int(s, OP_IADD, level, port_const_index(s, 1)), u,
			v, linear,
			&second_block);
	weighed = port_shader_mix(s, texel, next, part);
	PORT_OP(s, &s->code, OP_BRANCH, joined);
	PORT_OP(s, &s->code, OP_LABEL, joined);
	result = port_new_id(s);
	PORT_OP(s, &s->code, OP_PHI, s->t_vec4, result, weighed, second_block, texel, first_block);
	for (c = 0; c < 4; c++)
		out[c] = port_extract(s, result, c);
}

/* the anisotropic filter (graphics_pixel.c's port_spread_of and
   port_sample_flat, step for step): how many reads, their level and the
   step they lie along come from the coordinates' changes at the pixel
   (point, from the triangle's planes), and the mean is the first read plus
   the others' differences from it over the count. Each read after the first
   is behind a branch in the one before it, so a pixel that needs one read
   makes one.

   Not a loop round one piece of code, though that is half as long to
   compile: with two such stages in one shader the driver that draws on the
   processor (Mesa 25.2, LLVM 20) read a few blocks of pixels at the middle
   of the strip alone, 3 to 6 pixels in half of the test's frames
   (spread_test.cpp), while the count and the step it had for them were
   right and the shader was a valid one. */
static void port_shader_sample_spread(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	/* a read's place along the step by the count of reads and its number:
	   its number from 1 over the count and one, less a half */
	static float const places[PORT_SPREAD_READS + 1][PORT_SPREAD_READS] = {
		{ 0.0f }, { 0.0f }, { -1.0f / 6.0f, 1.0f / 6.0f }, { -0.25f, 0.0f, 0.25f }, { -0.3f, -0.1f, 0.1f, 0.3f }
	};
	struct port_spirv *s = &f->s;
	DWORD most = PORT_FIXED_SPREAD_OF(f->key->fixed[stage]), k, i;
	uint32_t const (*point)[4] = (uint32_t const (*)[4])f->point[stage];
	uint32_t zero = port_const_f(s, 0.0f), one = port_const_f(s, 1.0f), half = port_const_f(s, 0.5f);
	uint32_t n0 = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 0), n1 = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 1);
	uint32_t ux = port_mul(s, point[1][0], n0), vx = port_mul(s, point[1][1], n1);
	uint32_t uy = port_mul(s, point[2][0], n0), vy = port_mul(s, point[2][1], n1);
	uint32_t a = port_add(s, port_mul(s, ux, ux), port_mul(s, vx, vx));
	uint32_t b = port_add(s, port_mul(s, uy, uy), port_mul(s, vy, vy));
	uint32_t across = port_relation(s, OP_FGREATER, a, b);
	uint32_t rho = port_select(s, across, a, b), shorter = port_select(s, across, b, a), least, over = one, step[2];
	uint32_t several = port_relation(s, OP_FGREATER, rho, one);
	uint32_t more[PORT_SPREAD_READS + 1];    /* whether the pixel takes so many reads at least */
	uint32_t joined[PORT_SPREAD_READS + 1], first[4], sum[PORT_SPREAD_READS + 1][4], ends[PORT_SPREAD_READS + 1], from;
	int c;
	for (k = 2; k <= most; k++)
		more[k] = port_binary_bool(s, OP_AND, several, port_relation(s, OP_FGREATER, rho, port_mul(s, port_const_f(s,
			(float)((k - 1) * (k - 1))), shorter)));
	least = port_mul(s, rho, port_const_f(s, 1.0f / (float)(most * most)));
	least = port_select(s, port_relation(s, OP_FGREATER, shorter, least), shorter, least);
	f->lods[stage] = port_shader_stage_lod(f, stage, least, port_mul(s, half, port_shader_log2(s, least)));
	for (c = 0; c < 2; c++)
		step[c] = port_select(s, more[2], port_select(s, across, point[1][c], point[2][c]), zero);
	for (k = 2; k <= most; k++)
		over = port_select(s, more[k], port_const_f(s, 1.0f / (float)k), over);
	for (i = 0; i < most; i++)
	{
		uint32_t at = zero, texel[4];
		for (k = i ? i + 1 : 2; k <= most; k++)
			at = k == i + 1 ? port_const_f(s, places[k][i]) : port_select(s, more[k], port_const_f(s, places[k][i]),
				at);
		if (i)
		{
			uint32_t behind = port_new_id(s);
			/* (the block this branch ends, for the joining below) */
			from = port_new_id(s);
			PORT_OP(s, &s->code, OP_BRANCH, from);
			PORT_OP(s, &s->code, OP_LABEL, from);
			ends[i] = from;
			joined[i] = port_new_id(s);
			PORT_OP(s, &s->code, OP_MERGE, joined[i], 0);
			PORT_OP(s, &s->code, OP_BRANCH_IF, more[i + 1], behind, joined[i]);
			PORT_OP(s, &s->code, OP_LABEL, behind);
		}
		port_shader_sample_lod(f, stage, 0, port_add(s, u, port_mul(s, step[0], at)),
			port_add(s, v, port_mul(s, step[1], at)), 0, texel);
		for (c = 0; c < 4; c++)
			if (!i)
			{
				first[c] = texel[c];
				sum[0][c] = zero;
			}
			else
				sum[i][c] = port_add(s, sum[i - 1][c], port_sub(s, texel[c], first[c]));
	}
	/* out again, the last read's branch first */
	for (i = most - 1; i > 0; i--)
	{
		from = port_new_id(s);
		PORT_OP(s, &s->code, OP_BRANCH, from);
		PORT_OP(s, &s->code, OP_LABEL, from);
		PORT_OP(s, &s->code, OP_BRANCH, joined[i]);
		PORT_OP(s, &s->code, OP_LABEL, joined[i]);
		for (c = 0; c < 4; c++)
		{
			uint32_t value = port_new_id(s);
			PORT_OP(s, &s->code, OP_PHI, s->t_float, value, sum[i][c], from, sum[i - 1][c], ends[i]);
			sum[i - 1][c] = value;
		}
	}
	for (c = 0; c < 4; c++)
		out[c] = port_add(s, first[c], port_mul(s, sum[0][c], over));
}

/* a flat texture at u, v (in texels for a linear texture, else in
   fractions of its size) */
void port_shader_sample_flat(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	if (port_light_filters(f, stage))
		(f->shadow_function ? port_light_shadow : port_light_flat)(f, stage, u, v, out);
	else if (PORT_FIXED_SPREAD_OF(f->key->fixed[stage]) > 1)
		port_shader_sample_spread(f, stage, u, v, out);
	else
		port_shader_sample_lod(f, stage, 0, u, v, 0, out);
}

/* a depth texture through the shadow compare (graphics_pixel.c's
   port_sample_shadow): at the first two coordinates over q (in texels for
   a linear map) through the stage's filters and address modes, as a flat
   texture of one level, each texel compared with the third coordinate
   over q before the filter weighs them */
void port_shader_sample_shadow(struct port_fragment *f, DWORD stage, uint32_t const coord[4], uint32_t over,
	uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	f->shadow_function = f->key->shadow_functions[stage];
	f->shadow_reference = port_mul(s, coord[2], over);
	port_shader_sample_flat(f, stage, port_mul(s, coord[0], over), port_mul(s, coord[1], over), out);
	f->shadow_function = 0;
}

/* the face of a cube map a direction meets and the place on it (graphics_lod.h);
   *valid: false for a direction with no size */
void port_shader_cube_place(struct port_spirv *s, uint32_t const direction[3], uint32_t place[3], uint32_t *valid)
{
	port_lods_cube_place(s, direction, &place[2], &place[0], &place[1], valid);
}

/* a cube map at a direction (graphics_pixel.c's port_sample_cube): the
   face and the place on it, that layer read with its edges clamped; zero
   for a direction with no size */
void port_shader_sample_cube(struct port_fragment *f, DWORD stage, uint32_t const direction[3], uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t coords[3], texel[4], valid;
	int c;
	if (port_light_filters(f, stage))
	{
		port_light_sample(f, stage, direction, PORT_LIGHT_CUBE, out);
		return;
	}
	port_shader_cube_place(s, direction, coords, &valid);
	port_shader_sample_lod(f, stage, 1, coords[0], coords[1], coords[2], texel);
	for (c = 0; c < 4; c++)
		out[c] = port_select(s, valid, texel[c], port_const_f(s, 0.0f));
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
		return f->lods[stage];   /* (the card's own) */
	rho = port_lods_lookup_rho(s, stage, mode, (uint32_t const (*)[3][4])f->point, vectors, width, height);
	return port_shader_stage_lod(f, stage, rho, port_mul(s, port_const_f(s, 0.5f), port_shader_log2(s, rho)));
}
