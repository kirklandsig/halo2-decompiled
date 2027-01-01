/* port/graphics/graphics_shader_texture.c emits fragment shader instructions to address,
   fetch and filter texels at the level of detail calculated by graphics_shader_lod.c.

   Start with port_shader_sample_flat, port_shader_sample_shadow or port_shader_sample_cube.
   port_shader_sample_lod selects the levels for flat textures, cube faces and volumes.
   port_shader_level and port_shader_volume_level read one level each. */

#define _GNU_SOURCE

#include "graphics_shader_internal.h"
#include "graphics_plan.h"

/* Fields in each stage's three uniform vectors, in port_vk_pixel_uniforms order.
   The border color fills the last vector. */
enum
{
	PORT_TEXEL_WIDTH, PORT_TEXEL_HEIGHT, PORT_TEXEL_ADDRESS_U, PORT_TEXEL_ADDRESS_V,
	PORT_TEXEL_MAG_LINEAR, PORT_TEXEL_MIN_LINEAR, PORT_TEXEL_IN_TEXELS, PORT_TEXEL_BYTE_IMAGE,
	PORT_TEXEL_BORDER
};
#define PORT_TEXEL_VECTORS 3

/* Return the index of the uniform vector containing this field of the stage. */
static inline __attribute__((always_inline)) int port_shader_texel_vector_index(DWORD stage, int field)
{
	return PORT_U_TEXEL + PORT_TEXEL_VECTORS * (int)stage + field / 4;
}

/* Load one field of the stage, using the draw's key when it fixes the value. */
static inline __attribute__((always_inline)) uint32_t port_shader_load_texel_field(struct port_fragment *f, DWORD stage,
	int field)
{
	return port_uniform(f, port_shader_texel_vector_index(stage, field), field % 4);
}

/* ---- the texel reads: graphics_texel_reads.c's port_sample_lod and
   port_sample, and graphics_plan.h's port_address, step for step, each
   step kept apart (NoContraction).
   The exact shader fetches texels whole from images of four floats,
   bytes or fours and recovers the software path's values. The host
   device filters none of them: both paths weigh the same texels by
   the same numbers in the same steps, and an alpha the alpha test reads
   falls on the same side of its reference in both. ---- */

/* Emit the addressed coordinates of texel low and its neighbor on one axis.
   low is a whole number stored as a float. size and size_f give the level's length
   as an integer and a float. port_shader_quick_address checks the draw's key to see
   whether both axes can use these shortcuts. Each axis can wrap or clamp.
   Both shortcuts give the same coordinates as the general calculation in port_shader_level_places.

   Wrap requires a power of two below 65536. Only the low 16 bits of low matter.
   Adding 128 to the fractional part of low / 65536 puts those bits in the low
   bits of the float. A magnitude of 2^31 or more, or a NaN, gives zero there,
   just as port_to_whole's 0x80000000 does.

   Clamp keeps both coordinates within the level before converting them to integers.
   A value at least 2^31 or a NaN counts as -1, so both coordinates clamp to zero.
   This matches the negative result 0x80000000 from port_to_whole. The clamp itself
   also maps a NaN to zero, so the read stays inside the level even if the driver
   handles the preceding comparison differently. */
static void port_shader_quick_places(struct port_spirv *s, uint32_t low, uint32_t size, uint32_t size_f, int wraps,
	uint32_t out[2])
{
	uint32_t zero = port_const_f(s, 0.0f), one = port_const_f(s, 1.0f), far = port_const_f(s, 2147483648.0f);
	if (wraps)
	{
		uint32_t part = port_mul(s, low, port_const_f(s, 1.0f / 65536.0f)), first,
			mask = port_binary_int(s, OP_ISUB, size, port_const_int(s, 1));
		part = port_sub(s, part, port_glsl1(s, GLSL_FLOOR, part));
		part = port_select(s, port_relation(s, OP_FLESS, port_glsl1(s, GLSL_FABS, low), far), part, zero);
		first = port_unary(s, OP_BITCAST, s->t_int, port_add(s, part, port_const_f(s, 128.0f)));
		out[0] = port_binary_int(s, OP_BITWISE_AND, first, mask);
		out[1] = port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_IADD, first, port_const_int(s, 1)), mask);
	}
	else
	{
		uint32_t last = port_sub(s, size_f, one),
			x = port_select(s, port_relation(s, OP_FLESS, low, far), low, port_const_f(s, -1.0f));
		uint32_t next = port_add(s, x, one);
		out[0] = port_to_whole_small(s, port_glsl3(s, GLSL_NCLAMP, x, zero, last));
		out[1] = port_to_whole_small(s, port_glsl3(s, GLSL_NCLAMP, next, zero, last));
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
	uint32_t below = port_binary_int(s, OP_SHIFT_RIGHT_ARITHMETIC, i, port_const_int(s, 31));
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
		out[k] = powers ? port_binary_int(s, OP_BITWISE_AND, i, port_binary_int(s, OP_ISUB, by[k], port_const_int(s, 1))) :
			port_shader_remainder(s, i, by[k]);
}

/* a whole texel coordinate i held within a level n texels long */
static uint32_t port_shader_held(struct port_spirv *s, uint32_t i, uint32_t n)
{
	uint32_t zero = port_const_int(s, 0), one = port_const_int(s, 1);
	uint32_t below = port_relation(s, OP_SLESS, i, zero);
	uint32_t above = port_relation(s, OP_SGREATEREQUAL, i, n);
	return port_select_int(s, below, zero, port_select_int(s, above, port_binary_int(s, OP_ISUB, n, one), i));
}

enum { PORT_SHADER_ADDRESS_MIRROR = 2 };

/* port_address: a whole texel coordinate i through the address mode (1 wrap, 2 mirror, 4 border, any
   other clamp) on a level n texels long, from its remainders (port_shader_place_remainders). *inside:
   false where it lands on the border */
static uint32_t port_shader_address(struct port_spirv *s, uint32_t mode, uint32_t i, uint32_t n,
	uint32_t const remainders[2], uint32_t *inside)
{
	uint32_t held = port_shader_held(s, i, n);
	uint32_t last = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_IADD, n, n), port_const_int(s, 1));
	uint32_t mirrored = port_select_int(s, port_relation(s, OP_SGREATEREQUAL, remainders[1], n),
		port_binary_int(s, OP_ISUB, last, remainders[1]), remainders[1]);
	*inside = port_binary_bool(s, OP_OR, port_relation(s, OP_FNOTEQUAL, mode, port_const_f(s, (float)D3DTADDRESS_BORDER)),
		port_relation(s, OP_IEQUAL, held, i));
	return port_select_int(s, port_relation(s, OP_FEQUAL, mode, port_const_f(s, (float)D3DTADDRESS_WRAP)), remainders[0],
		port_select_int(s, port_relation(s, OP_FEQUAL, mode, port_const_f(s, (float)PORT_SHADER_ADDRESS_MIRROR)), mirrored, held));
}

/* Emit the shadow test and return the ID of its Boolean result.
   If the test needs no comparison, return 0 and set *always to 1 if every depth
   passes or 0 if none passes.
   As in port_shadow_test in graphics_texel_reads.c, the depth is on the left
   and the reference on the right. With a NaN, the unordered comparison for !=
   succeeds and all the ordered comparisons fail, as in C. */
uint32_t port_shader_shadow_passes(struct port_fragment *f, uint32_t depth, int *always)
{
	static uint32_t const relations[6] = { OP_FLESS, OP_FEQUAL, OP_FLESSEQUAL, OP_FGREATER, OP_UNORDERED_NOTEQUAL,
		OP_FGREATEREQUAL };
	*always = f->shadow_function == D3DCMP_ALWAYS;
	if (f->shadow_function < PORT_SHADER_COMPARE_LESS || f->shadow_function > D3DCMP_GREATEREQUAL)
		return 0;
	return port_relation(&f->s, relations[f->shadow_function - PORT_SHADER_COMPARE_LESS], depth, f->shadow_reference);
}

/* the shadow compare of a fetched texel, whose image holds the depth whole
   (PORT_SHADOW_RAW): 1 in all four parts where it passes, else 0 */
static uint32_t port_shader_shadow_compare(struct port_fragment *f, uint32_t texel)
{
	int always;
	uint32_t passes = port_shader_shadow_passes(f, port_extract(&f->s, texel, 0), &always);
	return passes ? port_texel_select(f, passes, f->one4, f->zero4) : always ? f->one4 : f->zero4;
}

/* IDs shared by all the fetches at one level. A flat image has no layer ID. */
struct port_shader_read
{
	uint32_t image, level, layer, linear;
};

/* Fetch a texel or four packed words at integer coordinates, including the face or slice for layered images. */
static uint32_t port_shader_image_fetch(struct port_fragment *f, struct port_shader_read const *read,
	uint32_t type, uint32_t x, uint32_t y)
{
	struct port_spirv *s = &f->s;
	uint32_t place = port_new_id(s), texel = port_new_id(s);
	if (read->layer)
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec3, place, x, y, read->layer);
	else
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec2, place, x, y);
	PORT_OP(s, &s->code, OP_IMAGE_FETCH, type, texel, read->image, place, 2, read->level);   /* Lod */
	return texel;
}

/* Fetch a texel and apply any shadow comparison before filtering or substituting the border color. */
static uint32_t port_shader_fetch(struct port_fragment *f, struct port_shader_read const *read, uint32_t x, uint32_t y)
{
	uint32_t texel = port_shader_image_fetch(f, read, f->s.t_vec4, x, y);
	if (f->shadow_function)
		texel = port_shader_shadow_compare(f, texel);
	return texel;
}

/* An image of fours packs four neighboring texels into one fetch.
   port_texels_fours stores four words at each position. They hold the texel
   itself, its right neighbor, its lower neighbor and its lower right neighbor.
   Each word holds four bytes, with red in the lowest byte.

   One fetch suffices when port_shader_quick_address can handle both axes.
   Clamping works at any size. Wrapping requires the power-of-two flag.
   Packed neighbors wrap, so port_shader_level gives a neighbor zero weight
   where clamping repeats the first texel. Float and byte images take four fetches.

   Each channel's value is its byte k divided by the channel's divisor.
   The software tables (port_over_255 and the others) hold this quotient
   in single precision. The shader multiplies k by the two parts of the
   reciprocal and adds the products. The first part has at most seven
   significant bits, so its product with k is exact and the sum rounds once.

   The result matches the division bit for bit for every k from zero to
   the divisor. host/fraction_test.c checks all four divisors. Runs of
   test.py with the backend's check compare the pixels. */
unsigned char const port_four_divisors[4][4] = {
	{ 255, 255, 255, 255 }, { 15, 15, 15, 15 }, { 31, 31, 31, 255 }, { 31, 63, 31, 255 } };

/* one over each of those divisors, in port_over_constant's two parts */
static struct { float divisor, part[2]; } const port_divisor_inverses[4] = {
	{ 255.0f, { PORT_OVER_255 } }, { 63.0f, { PORT_OVER_63 } }, { 31.0f, { PORT_OVER_31 } }, { 15.0f, { PORT_OVER_15 } } };

/* Return both parts of the reciprocal, falling back to the final entry for an unknown divisor. */
static inline __attribute__((always_inline)) float const *port_find_reciprocal(float divisor)
{
	size_t i;
	for (i = 0; i + 1 < sizeof(port_divisor_inverses) / sizeof(port_divisor_inverses[0]); i++)
		if (port_divisor_inverses[i].divisor == divisor)
			break;
	return port_divisor_inverses[i].part;
}

/* Unpack word number which from a fetch of four texels and return the ID of
   its four-channel float vector. Each byte is divided by its channel's divisor. */
static uint32_t port_shader_texel_of_fours(struct port_fragment *f, DWORD stage, uint32_t words, int which)
{
	struct port_spirv *s = &f->s;
	unsigned char const *divisors = port_four_divisors[(f->key->fixed[stage] >> PORT_FIXED_DIVISORS) & 3];
	uint32_t word = port_new_id(s), part[4], texel;
	int c;
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, word, words, (uint32_t)which);
	for (c = 0; c < 4; c++)
	{
		float const *over;
		uint32_t k = c ? port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, word, port_const_int(s, 8 * c)) : word;
		if (c < 3)
			k = port_binary_int(s, OP_BITWISE_AND, k, port_const_int(s, 255));
		k = port_unary(s, OP_CONVERT_S_TO_F, s->t_float, k);
		over = port_find_reciprocal((float)divisors[c]);
		part[c] = port_over_constant(s, k, over[0], over[1]);
	}
	texel = port_new_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, texel, part[0], part[1], part[2], part[3]);
	return texel;
}

/* Recover the four bytes of a fetched texel and return the ID of the vector
   of channel values that the software path uses. Each byte is the nearest
   whole number to 255 times the fraction the device reads.

   port_shader_load_reciprocals supplies two vectors in over, one for each part
   of the four reciprocals. As for packed texels above, the two products add
   up to the same single-precision quotient as the software tables port_over_255,
   port_over_63, port_over_31 and port_over_15. This matters because one stage's
   result can determine where the next stage reads.

   The low four bits of signs select alpha, red, green and blue in that order.
   For each selected channel, interpret the byte as signed and divide twice
   its value by 255, as port_texel_signs does in graphics_texel_reads.c.
   The doubled value is even and has magnitude at most 256. Its product with
   the first part is still exact, so the sum rounds as the software division does. */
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

/* Load the two parts of each channel's reciprocal into two four-channel vectors.
   port_shader_store_reciprocals stores all four first parts but only the second parts
   for red, green and alpha. Reuse red's second part for blue because the two
   channels have the same divisor in every format. */
static void port_shader_load_reciprocals(struct port_fragment *f, DWORD stage, uint32_t over[2])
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

void port_shader_store_reciprocals(int stage, float const divisors[4], float *u)
{
	static int const rest[4] = { 0, 1, -1, 2 };
	int c;
	for (c = 0; c < 4; c++)
	{
		float const *over = port_find_reciprocal(divisors[c]);
		u[4 * (PORT_U_OVER + stage) + c] = over[0];
		if (rest[c] >= 0)
			u[4 * PORT_U_OVER_REST + 3 * stage + rest[c]] = over[1];
	}
}

/* The two sizes and two neighboring texel coordinates on each axis, before addressing. */
struct port_shader_level_coords
{
	uint32_t bases[2], sizes[2];   /* level 0 and the level being read */
	uint32_t places[2][2];
};

/* Each coordinate after addressing and whether it falls inside the texture. */
struct port_shader_places
{
	uint32_t coordinates[2][2], inside[2][2];
};

/* Emit both ways of finding each place's two remainders (port_shader_place_remainders).
   Use the low bits at every level if both base sizes are powers of two below 65536 or zero.
   Otherwise the shader divides. The labels name those branches in order and the block where they join. */
static void port_shader_remainders(struct port_spirv *s, uint32_t const labels[3], uint32_t powers,
	struct port_shader_level_coords const *coords, uint32_t remainders[2][2][2])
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
				port_shader_place_remainders(s, !way, coords->places[k][i], coords->sizes[k], ways[way][k][i]);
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

/* Test whether both axes can use low bits for wrap and mirror.
   Each base size must be a power of two below 65536 or zero (then every level has size 1).
   Each level's size and twice that size are then powers of two that fit in a 32-bit integer.
   Where the draw's key has the answer, the shader gets that and works out nothing. */
static uint32_t port_shader_test_powers(struct port_fragment *f, DWORD stage, uint32_t const bases[2], uint32_t one)
{
	struct port_spirv *s = &f->s;
	uint32_t powers = 0;
	int k;
	if (f->key->fixed[stage] & PORT_FIXED_SET)
		return (f->key->fixed[stage] & PORT_FIXED_POWERS) ? port_const_true(s) : port_not(s, port_const_true(s));
	for (k = 0; k < 2; k++)
	{
		uint32_t power = port_binary_bool(s, OP_AND,
			port_relation(s, OP_IEQUAL,
				port_binary_int(s, OP_BITWISE_AND, bases[k], port_binary_int(s, OP_ISUB, bases[k], one)),
				port_const_int(s, 0)),
			port_relation(s, OP_IEQUAL,
				port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, bases[k], port_const_int(s, 16)),
				port_const_int(s, 0)));
		powers = powers ? port_binary_bool(s, OP_AND, powers, power) : power;
	}
	return powers;
}

/* Test whether both axes wrap on powers of two or both clamp, so neither can reach the border.
   Address mode 1 wraps, 2 mirrors, 4 shows the border and any other clamps. */
static void port_shader_test_modes(struct port_fragment *f, DWORD stage, uint32_t powers, uint32_t *wraps,
	uint32_t *clamps)
{
	struct port_spirv *s = &f->s;
	int k;
	*clamps = 0;
	*wraps = powers;
	for (k = 0; k < 2; k++)
	{
		uint32_t mode = port_shader_load_texel_field(f, stage, PORT_TEXEL_ADDRESS_U + k);
		uint32_t clamp = port_binary_bool(s, OP_AND,
			port_binary_bool(s, OP_AND, port_relation(s, OP_FNOTEQUAL, mode, port_const_f(s, (float)D3DTADDRESS_WRAP)),
			port_relation(s, OP_FNOTEQUAL, mode, port_const_f(s, (float)PORT_SHADER_ADDRESS_MIRROR))),
			port_relation(s, OP_FNOTEQUAL, mode, port_const_f(s, (float)D3DTADDRESS_BORDER)));
		*wraps = port_binary_bool(s, OP_AND, *wraps, port_relation(s, OP_FEQUAL, mode, port_const_f(s, (float)D3DTADDRESS_WRAP)));
		*clamps = *clamps ? port_binary_bool(s, OP_AND, *clamps, clamp) : clamp;
	}
}

/* Wrap both coordinates on each axis by keeping their low bits. */
static void port_shader_wrap_places(struct port_spirv *s, struct port_shader_level_coords const *coords,
	uint32_t one, uint32_t coordinates[2][2])
{
	int k, i;
	for (k = 0; k < 2; k++)
	{
		uint32_t low_bits = port_binary_int(s, OP_ISUB, coords->sizes[k], one);
		for (i = 0; i < 2; i++)
			coordinates[k][i] = port_binary_int(s, OP_BITWISE_AND, coords->places[k][i], low_bits);
	}
}

/* Clamp both axes to the level without dividing even when its sizes are not powers of two. */
static void port_shader_clamp_places(struct port_spirv *s, struct port_shader_level_coords const *coords,
	uint32_t coordinates[2][2])
{
	int k, i;
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
			coordinates[k][i] = port_shader_held(s, coords->places[k][i], coords->sizes[k]);
}

/* Apply each axis's address mode and mark the places that reach the border. */
static void port_shader_address_places(struct port_fragment *f, DWORD stage, struct port_shader_level_coords const *coords,
	uint32_t remainders[2][2][2], struct port_shader_places *out)
{
	struct port_spirv *s = &f->s;
	int k, i;
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
			out->coordinates[k][i] = port_shader_address(s,
				port_shader_load_texel_field(f, stage, PORT_TEXEL_ADDRESS_U + k),
				coords->places[k][i], coords->sizes[k], remainders[k][i], &out->inside[k][i]);
}

/* Join a wrap or clamp branch with the other branch, keeping each coordinate and its border test.
   The wrap or clamp branch always lands inside. The result may replace the other branch's places. */
static void port_shader_join_places(struct port_spirv *s, uint32_t const labels[2], uint32_t branch[2][2],
	struct port_shader_places const *other, struct port_shader_places *out)
{
	int k, i;
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
		{
			uint32_t value = port_new_id(s), in = port_new_id(s);
			PORT_OP(s, &s->code, OP_PHI, s->t_int, value, branch[k][i], labels[0], other->coordinates[k][i], labels[1]);
			PORT_OP(s, &s->code, OP_PHI, s->t_bool, in, port_const_true(s), labels[0], other->inside[k][i], labels[1]);
			out->coordinates[k][i] = value;
			out->inside[k][i] = in;
		}
}

/* Emit the four texel coordinates and border tests for a read that needs branches.
   Try wrap and clamp first, then handle every mode on each axis. Set *block to the label where the shader continues. */
static void port_shader_level_places(struct port_fragment *f, DWORD stage, struct port_shader_level_coords const *coords,
	struct port_shader_places *out, uint32_t *block)
{
	struct port_spirv *s = &f->s;
	uint32_t by_bits = port_new_id(s), by_division = port_new_id(s), joined = port_new_id(s),
		one = port_const_int(s, 1), powers;
	uint32_t wrap_fast = port_new_id(s), clamp_or_other = port_new_id(s), clamp_fast = port_new_id(s),
		other = port_new_id(s);
	uint32_t rest_done = port_new_id(s), done = port_new_id(s), wraps, clamps;
	uint32_t wrapped[2][2], clamped[2][2], remainders[2][2][2];
	struct port_shader_places rest;

	powers = port_shader_test_powers(f, stage, coords->bases, one);
	port_shader_test_modes(f, stage, powers, &wraps, &clamps);
	PORT_OP(s, &s->code, OP_MERGE, done, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, wraps, wrap_fast, clamp_or_other);
	PORT_OP(s, &s->code, OP_LABEL, wrap_fast);
	port_shader_wrap_places(s, coords, one, wrapped);
	PORT_OP(s, &s->code, OP_BRANCH, done);

	PORT_OP(s, &s->code, OP_LABEL, clamp_or_other);
	PORT_OP(s, &s->code, OP_MERGE, rest_done, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, clamps, clamp_fast, other);
	PORT_OP(s, &s->code, OP_LABEL, clamp_fast);
	port_shader_clamp_places(s, coords, clamped);
	PORT_OP(s, &s->code, OP_BRANCH, rest_done);

	PORT_OP(s, &s->code, OP_LABEL, other);
	port_shader_remainders(s, (uint32_t const[3]){ by_bits, by_division, joined }, powers, coords, remainders);
	port_shader_address_places(f, stage, coords, remainders, &rest);
	PORT_OP(s, &s->code, OP_BRANCH, rest_done);

	PORT_OP(s, &s->code, OP_LABEL, rest_done);
	port_shader_join_places(s, (uint32_t const[2]){ clamp_fast, joined }, clamped, &rest, &rest);
	PORT_OP(s, &s->code, OP_BRANCH, done);
	PORT_OP(s, &s->code, OP_LABEL, done);
	*block = done;
	port_shader_join_places(s, (uint32_t const[2]){ wrap_fast, rest_done }, wrapped, &rest, out);
}

/* a level's size: level 0's halved once per level, never below one texel */
static uint32_t port_shader_level_size(struct port_spirv *s, uint32_t size, uint32_t level)
{
	size = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, size, level);
	return port_select_int(s, port_relation(s, OP_SLESS, size, port_const_int(s, 1)), port_const_int(s, 1),
		size);
}

/* The border color always occupies a full vector supplied by the draw. */
static uint32_t port_shader_border(struct port_fragment *f, DWORD stage)
{
	return port_uniform_vector(f, port_shader_texel_vector_index(stage, PORT_TEXEL_BORDER));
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

/* Emit the four texels for one read and store their result IDs in texel.
   *block gives the current block's label on entry and the continuation's label on return.

   For float and byte images, fetch all four texels and apply any shadow comparison.
   When bytes is true, recover the bytes and divide each channel by its divisor.
   Float images skip this conversion.

   An image of fours packs four neighboring texels into one fetch. When quick is true,
   use all four words from that fetch. Otherwise fetch each texel at its own coordinates
   and use the first word.

   Finally, use the border color wherever an axis falls outside the texture in border mode.
   Cube coordinates stay on their face. Cube and quick reads need no inside tests
   and take zero for border. */
static void port_shader_level_texels(struct port_fragment *f, DWORD stage, struct port_shader_read const *read,
	int quick, struct port_shader_places const *places, uint32_t texel[2][2], uint32_t *block)
{
	struct port_spirv *s = &f->s;
	int const cube = read->layer != 0;
	uint32_t const (*coordinates)[2] = places->coordinates, (*inside)[2] = places->inside;
	uint32_t bytes = port_relation(s, OP_FGREATER, port_shader_load_texel_field(f, stage, PORT_TEXEL_BYTE_IMAGE),
		port_const_f(s, 0.5f));
	uint32_t border = cube || quick ? 0 : port_shader_border(f, stage);
	int const fours = (f->key->fixed[stage] & PORT_FIXED_FOURS) != 0;
	int i, j;
	if (fours)
	{
		uint32_t words = quick ? port_shader_image_fetch(f, read, f->t_ivec4, coordinates[0][0], coordinates[1][0]) : 0;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				texel[j][i] = quick ? port_shader_texel_of_fours(f, stage, words, 2 * j + i) :
					port_shader_texel_of_fours(f, stage,
						port_shader_image_fetch(f, read, f->t_ivec4, coordinates[0][i], coordinates[1][j]), 0);
	}
	else
	{
		uint32_t raw[2][2], converted[2][2], over[2], convert = port_new_id(s), converted_done = port_new_id(s),
			entered = *block;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				raw[j][i] = port_shader_fetch(f, read, coordinates[0][i], coordinates[1][j]);
		PORT_OP(s, &s->code, OP_MERGE, converted_done, 0);
		PORT_OP(s, &s->code, OP_BRANCH_IF, bytes, convert, converted_done);
		PORT_OP(s, &s->code, OP_LABEL, convert);
		port_shader_load_reciprocals(f, stage, over);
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
				texel[j][i] = value;
			}
	}
	if (!cube && !quick)
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				texel[j][i] = port_texel_select(f, port_binary_bool(s, OP_AND, inside[0][i], inside[1][j]),
					texel[j][i], border);
}

/* Return 1 if the shader can address both axes without branches.
   The draw's key must fix the sampling settings. Cube faces clamp on both axes.
   Other axes may clamp at any size or wrap when PORT_FIXED_POWERS is set.
   On success, wraps[k] is 1 for an axis that wraps and 0 for one that clamps. */
static int port_shader_quick_address(DWORD fixed, int cube, int wraps[2])
{
	int k;
	wraps[0] = wraps[1] = 0;
	if (!(fixed & PORT_FIXED_SET))
		return 0;
	for (k = 0; k < 2 && !cube; k++)
	{
		DWORD mode = (fixed >> (k ? PORT_FIXED_ADDRESS_V : PORT_FIXED_ADDRESS_U)) & 15;
		wraps[k] = mode == D3DTADDRESS_WRAP;
		if (mode != D3DTADDRESS_CLAMP && !(wraps[k] && (fixed & PORT_FIXED_POWERS)))
			return 0;
	}
	return 1;
}

/* Return the lower texel on one axis and write the weight of its neighbor.
   in_texels is the ID of a condition. It is true where coord is already in texels and false where
   coord is a fraction of the size. A zero ID means the coordinate is always a fraction,
   as on cube faces and along a volume's depth. */
static uint32_t port_shader_filter_axis(struct port_spirv *s, uint32_t coord, uint32_t size, uint32_t in_texels,
	uint32_t offset, uint32_t linear, uint32_t *weight)
{
	uint32_t place = port_mul(s, coord, size), low;
	if (in_texels)
		place = port_select(s, in_texels, coord, place);
	place = port_sub(s, place, offset);
	low = port_glsl1(s, GLSL_FLOOR, place);
	*weight = port_select(s, linear, port_sub(s, place, low), port_const_f(s, 0.0f));
	return low;
}

/* Emit a read from one image level, as in port_sample, and return the ID
   of the four-channel result.

   A texture with a linear layout has one level and takes u and v in texels.
   Otherwise u and v are fractions of the level's width and height. Multiply
   by those dimensions to get texel coordinates.

   read->linear selects the filter. Linear filtering weighs the four surrounding
   texels, whose centers lie at half steps. Nearest filtering uses the first
   of the four with both weights zero, since t + (t' - t) * 0 gives t.

   *block holds the current block's label on entry and the label of the
   block where the shader continues on return. */
static uint32_t port_shader_level(struct port_fragment *f, DWORD stage, struct port_shader_read const *read,
	uint32_t u, uint32_t v, uint32_t *block)
{
	struct port_spirv *s = &f->s;
	DWORD fixed = f->key->fixed[stage];
	int cube = read->layer != 0, wraps[2], quick = port_shader_quick_address(fixed, cube, wraps);
	int k, i;
	uint32_t coord[2] = { u, v }, size, weight[2], texel[2][2];
	struct port_shader_level_coords coords;
	struct port_shader_places addressed;
	uint32_t zero = port_const_f(s, 0.0f), half = port_const_f(s, 0.5f), offset = port_select(s, read->linear, half, zero);
	uint32_t in_texels = cube ? 0 : port_relation(s, OP_FGREATER,
		port_shader_load_texel_field(f, stage, PORT_TEXEL_IN_TEXELS), half);
	for (k = 0; k < 2; k++)
	{
		uint32_t base = port_shader_load_texel_field(f, stage, PORT_TEXEL_WIDTH + k);
		uint32_t low, first, size_f;
		coords.bases[k] = fixed & PORT_FIXED_SET ? port_to_whole_small(s, base) : port_to_whole(s, base);
		size = port_shader_level_size(s, coords.bases[k], read->level);
		coords.sizes[k] = size;
		size_f = port_unary(s, OP_CONVERT_S_TO_F, s->t_float, size);
		low = port_shader_filter_axis(s, coord[k], size_f, in_texels, offset, read->linear, &weight[k]);
		if (quick)
		{
			port_shader_quick_places(s, low, size, size_f, wraps[k], addressed.coordinates[k]);
			/* A packed neighbor wraps. Where clamping would repeat the first texel,
			   give its neighbor zero weight. Multiplying by zero preserves a NaN weight. */
			if ((fixed & PORT_FIXED_FOURS) && !wraps[k])
				weight[k] = port_select(s, port_binary_bool(s, OP_OR, port_relation(s, OP_FLESS, low, zero),
					port_relation(s, OP_FGREATEREQUAL, low, port_sub(s, size_f, port_const_f(s, 1.0f)))),
					port_mul(s, weight[k], zero), weight[k]);
			continue;
		}
		first = port_to_whole(s, low);
		for (i = 0; i < 2; i++)
		{
			coords.places[k][i] = i ? port_binary_int(s, OP_IADD, first, port_const_int(s, 1)) : first;
			if (cube)
				addressed.coordinates[k][i] = port_shader_held(s, coords.places[k][i], size);
		}
	}
	if (!cube && !quick)
		port_shader_level_places(f, stage, &coords, &addressed, block);
	port_shader_level_texels(f, stage, read, quick, &addressed, texel, block);
	return port_shader_weigh_four(s, texel, weight);
}

/* Emit a read from one level of a volume, as in port_sample3, and return the ID
   of the four-channel result.

   u and v are as port_shader_level takes them. w is a fraction of the level's
   depth, which is level 0's halved once per level and at least one slice.
   The layers past that depth are not read.

   Linear filtering weighs the eight surrounding texels in the software path's
   order: the four of each slice, then the two slices. Nearest filtering uses
   the first texel. Use the border color where any of the three coordinates
   lands on the border. The exact path uses float images for volumes,
   so there are no bytes to convert. */
static uint32_t port_shader_volume_level(struct port_fragment *f, DWORD stage, struct port_shader_read read,
	uint32_t u, uint32_t v, uint32_t w)
{
	struct port_spirv *s = &f->s;
	int powers = (f->key->fixed[stage] & PORT_FIXED_POWERS) != 0, k, i, j, n;
	uint32_t coord[3] = { u, v, w }, size, weight[3], coordinates[3][2], inside[3][2], slices[2], border;
	uint32_t zero = port_const_f(s, 0.0f), half = port_const_f(s, 0.5f), offset = port_select(s, read.linear, half, zero);
	uint32_t in_texels = port_relation(s, OP_FGREATER,
		port_shader_load_texel_field(f, stage, PORT_TEXEL_IN_TEXELS), half);
	for (k = 0; k < 3; k++)
	{
		uint32_t base = k < 2 ? port_shader_load_texel_field(f, stage, PORT_TEXEL_WIDTH + k) :
			port_uniform(f, PORT_U_DEPTH, (int)stage);
		uint32_t whole = port_to_whole(s, base), size_f, low, first, mode;
		size = port_shader_level_size(s, whole, read.level);
		size_f = port_unary(s, OP_CONVERT_S_TO_F, s->t_float, size);
		low = port_shader_filter_axis(s, coord[k], size_f, k < 2 ? in_texels : 0, offset, read.linear, &weight[k]);
		first = port_to_whole(s, low);
		mode = k < 2 ? port_shader_load_texel_field(f, stage, PORT_TEXEL_ADDRESS_U + k) :
			port_uniform(f, PORT_U_ADDRESS_W, (int)stage);
		for (i = 0; i < 2; i++)
		{
			uint32_t texel = i ? port_binary_int(s, OP_IADD, first, port_const_int(s, 1)) : first, remainders[2];
			port_shader_place_remainders(s, powers, texel, size, remainders);
			coordinates[k][i] = port_shader_address(s, mode, texel, size, remainders, &inside[k][i]);
		}
	}
	border = port_shader_border(f, stage);
	for (n = 0; n < 2; n++)
	{
		uint32_t texel[2][2];
		read.layer = coordinates[2][n];
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
			{
				uint32_t fetched = port_shader_image_fetch(f, &read, s->t_vec4, coordinates[0][i], coordinates[1][j]);
				texel[j][i] = port_texel_select(f,
					port_binary_bool(s, OP_AND, port_binary_bool(s, OP_AND, inside[0][i], inside[1][j]),
					inside[2][n]), fetched, border);
			}
		slices[n] = port_shader_weigh_four(s, texel, weight);
	}
	return port_shader_mix(s, slices[0], slices[1], weight[2]);
}

/* Read one mip level. Only a flat or cube read can end in a new block. */
static inline uint32_t port_shader_read_level(struct port_fragment *f, DWORD stage, struct port_shader_read const *read,
	int volume, uint32_t const coord[3], uint32_t *block)
{
	if (volume)
		return port_shader_volume_level(f, stage, *read, coord[0], coord[1], coord[2]);
	return port_shader_level(f, stage, read, coord[0], coord[1], block);
}

/* Emit a texture read at the stage's level of detail and put the four component
   IDs in out, following port_sample_lod. texture_kind selects a flat texture (0),
   a cube face (1) or a volume (2). All use u and v. face_or_w gives the cube's
   layer number or the volume's third coordinate.

   At a level of detail of zero or below, use the magnifying filter on level 0.
   Above zero, use the minifying filter on the integer part of the level of detail,
   limited to the last level. With linear mip filtering, use the fractional part
   to blend in the next level if one exists. A branch skips the second read
   when its weight is zero. */
void port_shader_sample_lod(struct port_fragment *f, DWORD stage, int texture_kind, uint32_t u, uint32_t v,
	uint32_t face_or_w, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	int c;
	uint32_t zero = port_const_f(s, 0.0f), half = port_const_f(s, 0.5f);
	/* When the key fixes one level and the same filter either way, the level of
	   detail chooses nothing. Its calculation has no reader, so the host
	   device's compiler can drop it. */
	DWORD level_flags = f->key->fixed[stage] & (PORT_FIXED_SET | PORT_FIXED_ONE_LEVEL);
	DWORD filters = f->key->fixed[stage] & (PORT_FIXED_MAG_LINEAR | PORT_FIXED_MIN_LINEAR);
	int const same_filter = !filters || filters == (PORT_FIXED_MAG_LINEAR | PORT_FIXED_MIN_LINEAR);
	uint32_t lod = level_flags == (PORT_FIXED_SET | PORT_FIXED_ONE_LEVEL) && same_filter ? zero : f->lods[stage];
	int fours = (f->key->fixed[stage] & PORT_FIXED_FOURS) != 0;
	int layered = texture_kind != PORT_IMAGE_FLAT;
	uint32_t image = port_unary(s, OP_IMAGE_OF, (fours ? f->four_image_types : f->image_types)[layered],
		port_load(s, (fours ? f->four_sampled_types : f->sampled_types)[layered], f->samplers[stage]));
	uint32_t last = port_shader_lod_number(f, stage, PORT_LOD_LAST);
	uint32_t mip_linear = port_relation(s, OP_FGREATER, port_shader_lod_number(f, stage, PORT_LOD_MIP_LINEAR), half);
	uint32_t minified = port_relation(s, OP_FGREATER, lod, zero);
	uint32_t linear = port_relation(s, OP_FGREATER,
		port_select(s, minified, port_shader_load_texel_field(f, stage, PORT_TEXEL_MIN_LINEAR),
			port_shader_load_texel_field(f, stage, PORT_TEXEL_MAG_LINEAR)), half);
	uint32_t whole = port_glsl1(s, GLSL_FLOOR, lod), part = port_sub(s, lod, whole);
	uint32_t number = port_select(s, minified, port_select(s, port_relation(s, OP_FGREATER, whole, last), last, whole),
		zero);
	/* (the number is 0 or a whole one up to the last level) */
	uint32_t level = f->key->fixed[stage] & PORT_FIXED_SET ? port_to_whole_small(s, number) : port_to_whole(s, number);
	uint32_t const coord[3] = { u, v, face_or_w };
	int const volume = texture_kind == PORT_IMAGE_VOLUME;
	struct port_shader_read read = { image, level, 0, linear };
	uint32_t here = port_new_id(s), blend = port_new_id(s), joined = port_new_id(s),
		texel, next, blended_texel, blend_needed, result;
	uint32_t first_block, second_block;   /* where each level's read ends (port_shader_level) */
	part = port_select(s, port_binary_bool(s, OP_AND, port_binary_bool(s, OP_AND, minified, mip_linear),
		port_relation(s, OP_FLESS, number, last)), part, zero);
	if (texture_kind == PORT_IMAGE_CUBE)
		read.layer = port_to_whole(s, face_or_w);
	PORT_OP(s, &s->code, OP_BRANCH, here);
	PORT_OP(s, &s->code, OP_LABEL, here);
	first_block = here;
	texel = port_shader_read_level(f, stage, &read, volume, coord, &first_block);
	blend_needed = port_relation(s, OP_FGREATER, part, zero);
	PORT_OP(s, &s->code, OP_MERGE, joined, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, blend_needed, blend, joined);
	PORT_OP(s, &s->code, OP_LABEL, blend);
	second_block = blend;
	read.level = port_binary_int(s, OP_IADD, level, port_const_int(s, 1));
	next = port_shader_read_level(f, stage, &read, volume, coord, &second_block);
	blended_texel = port_shader_mix(s, texel, next, part);
	PORT_OP(s, &s->code, OP_BRANCH, joined);
	PORT_OP(s, &s->code, OP_LABEL, joined);
	result = port_new_id(s);
	PORT_OP(s, &s->code, OP_PHI, s->t_vec4, result, blended_texel, second_block, texel, first_block);
	for (c = 0; c < 4; c++)
		out[c] = port_extract(s, result, c);
}

/* What the steps of a read along the slant share. most is the largest number of reads.
   The shader tests more[k] to decide whether to take at least k reads.
   step is the longer step in u and v, or zero for a single read. over is one over the count.
   first holds the first read's channels. sum[i] adds up the differences of reads 1 to i from it.
   ends[i] labels the block that branches to read i or past it. joined[i] labels the block
   where the two ways meet. */
struct port_shader_spread
{
	DWORD most;
	uint32_t more[PORT_SPREAD_READS + 1], step[2], over;
	uint32_t joined[PORT_SPREAD_READS], ends[PORT_SPREAD_READS];
	uint32_t first[4], sum[PORT_SPREAD_READS][4];
};

/* Choose the read count, spacing and mip level from the longer and shorter steps in texels. */
static void port_shader_plan_spread(struct port_fragment *f, DWORD stage, struct port_shader_spread *spread)
{
	struct port_spirv *s = &f->s;
	DWORD most = PORT_FIXED_SPREAD_OF(f->key->fixed[stage]), k;
	uint32_t const (*point)[4] = (uint32_t const (*)[4])f->point[stage];
	uint32_t zero = port_const_f(s, 0.0f), one = port_const_f(s, 1.0f);
	uint32_t u_scale = port_shader_lod_number(f, stage, PORT_LOD_U_SCALE);
	uint32_t v_scale = port_shader_lod_number(f, stage, PORT_LOD_V_SCALE);
	uint32_t ux = port_mul(s, point[1][0], u_scale), vx = port_mul(s, point[1][1], v_scale);
	uint32_t uy = port_mul(s, point[2][0], u_scale), vy = port_mul(s, point[2][1], v_scale);
	uint32_t across_squared = port_add(s, port_mul(s, ux, ux), port_mul(s, vx, vx));
	uint32_t down_squared = port_add(s, port_mul(s, uy, uy), port_mul(s, vy, vy));
	uint32_t across = port_relation(s, OP_FGREATER, across_squared, down_squared);
	/* rho is the squared length of the longer step in texels. */
	uint32_t rho = port_select(s, across, across_squared, down_squared);
	uint32_t shorter = port_select(s, across, down_squared, across_squared);
	uint32_t least, over = one;
	uint32_t several = port_relation(s, OP_FGREATER, rho, one);
	int c;
	spread->most = most;
	for (k = 2; k <= most; k++)
		spread->more[k] = port_binary_bool(s, OP_AND, several, port_relation(s, OP_FGREATER, rho, port_mul(s, port_const_f(s,
			(float)((k - 1) * (k - 1))), shorter)));
	least = port_mul(s, rho, port_const_f(s, 1.0f / (float)(most * most)));
	least = port_select(s, port_relation(s, OP_FGREATER, shorter, least), shorter, least);
	f->lods[stage] = port_shader_lod_of(f, stage, least);
	for (c = 0; c < 2; c++)
		spread->step[c] = port_select(s, spread->more[2], port_select(s, across, point[1][c], point[2][c]), zero);
	for (k = 2; k <= most; k++)
		over = port_select(s, spread->more[k], port_const_f(s, port_spread_over[k]), over);
	spread->over = over;
}

/* Emit one unconditional read and nest each additional read inside the preceding one. */
static void port_shader_read_spread(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v,
	struct port_shader_spread *spread)
{
	struct port_spirv *s = &f->s;
	uint32_t zero = port_const_f(s, 0.0f);
	DWORD i, k;
	int c;
	for (i = 0; i < spread->most; i++)
	{
		/* Start with the smallest count that includes read i. For one read the offset is zero. */
		uint32_t at = port_const_f(s, port_spread_at[i][i + 1]), texel[4];
		for (k = i + 2; k <= spread->most; k++)
			at = port_select(s, spread->more[k], port_const_f(s, port_spread_at[i][k]), at);
		if (i)
		{
			uint32_t sample_block = port_new_id(s);
			/* (the block this branch ends, for the joining below) */
			uint32_t from = port_new_id(s);
			PORT_OP(s, &s->code, OP_BRANCH, from);
			PORT_OP(s, &s->code, OP_LABEL, from);
			spread->ends[i] = from;
			spread->joined[i] = port_new_id(s);
			PORT_OP(s, &s->code, OP_MERGE, spread->joined[i], 0);
			PORT_OP(s, &s->code, OP_BRANCH_IF, spread->more[i + 1], sample_block, spread->joined[i]);
			PORT_OP(s, &s->code, OP_LABEL, sample_block);
		}
		port_shader_sample_lod(f, stage, PORT_IMAGE_FLAT, port_add(s, u, port_mul(s, spread->step[0], at)),
			port_add(s, v, port_mul(s, spread->step[1], at)), 0, texel);
		for (c = 0; c < 4; c++)
			if (!i)
			{
				spread->first[c] = texel[c];
				spread->sum[0][c] = zero;
			}
			else
				spread->sum[i][c] = port_add(s, spread->sum[i - 1][c], port_sub(s, texel[c], spread->first[c]));
	}
}

/* Join the innermost branch first, retaining the previous sum for each skipped read. */
static void port_shader_join_spread(struct port_spirv *s, struct port_shader_spread *spread, uint32_t out[4])
{
	DWORD i;
	int c;
	for (i = spread->most - 1; i > 0; i--)
	{
		uint32_t from = port_new_id(s);
		PORT_OP(s, &s->code, OP_BRANCH, from);
		PORT_OP(s, &s->code, OP_LABEL, from);
		PORT_OP(s, &s->code, OP_BRANCH, spread->joined[i]);
		PORT_OP(s, &s->code, OP_LABEL, spread->joined[i]);
		for (c = 0; c < 4; c++)
		{
			uint32_t value = port_new_id(s);
			PORT_OP(s, &s->code, OP_PHI, s->t_float, value, spread->sum[i][c], from,
				spread->sum[i - 1][c], spread->ends[i]);
			spread->sum[i - 1][c] = value;
		}
	}
	for (c = 0; c < 4; c++)
		out[c] = port_add(s, spread->first[c], port_mul(s, spread->sum[0][c], spread->over));
}

/* Emit the anisotropic filter and put the average of the reads along the
   longer texture coordinate step in out. Follow port_spread_of in graphics_pixel.c
   and port_sample_flat in graphics_texel_reads.c step for step.

   The triangle's planes give the coordinate changes across and down one pixel
   in f->point. These changes determine the number of reads, their mip level
   and the direction and spacing of the reads.

   Subtract the first read from each later read. Multiply the sum of those
   differences by the stored reciprocal of the read count and add the first read back.
   Each extra read sits inside the preceding read's branch, so a pixel
   that needs one read makes only one.

   Keep the reads unrolled. A shader loop halves compile time but with two such stages
   Mesa 25.2 and LLVM 20 sample only the middle of the strip for 3 to 6 pixels in half
   the frames of spread_test.cpp, even with a valid shader and correct count and step. */
static void port_shader_sample_spread(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	struct port_shader_spread spread;
	port_shader_plan_spread(f, stage, &spread);
	port_shader_read_spread(f, stage, u, v, &spread);
	port_shader_join_spread(&f->s, &spread, out);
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
		port_shader_sample_lod(f, stage, PORT_IMAGE_FLAT, u, v, 0, out);
}

/* a depth texture through the shadow compare (graphics_texel_reads.c's
   port_sample_shadow): at the first two coordinates over q (in texels for
   a linear map) through the stage's filters and address modes, as a flat
   texture of one level, each texel compared with the third coordinate
   over q before the filter weighs them. When q is zero, all three coordinates
   stay unchanged. The lighter way always weighs four comparisons. */
void port_shader_sample_shadow(struct port_fragment *f, DWORD stage, uint32_t const coord[4], uint32_t over,
	uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	f->shadow_function = f->key->shadow_functions[stage];
	f->shadow_reference = port_mul(s, coord[2], over);
	port_shader_sample_flat(f, stage, port_mul(s, coord[0], over), port_mul(s, coord[1], over), out);
	f->shadow_function = 0;
}

/* a cube map at a direction (graphics_texel_reads.c's port_sample_cube): the
   face and the place on it, that layer read with its edges clamped; zero
   for a direction with no size unless the card filters the read itself */
void port_shader_sample_cube(struct port_fragment *f, DWORD stage, uint32_t const direction[3], uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t coords[3], texel[4], valid;
	int c;
	if (port_light_filters(f, stage))
	{
		port_light_sample(f, stage, direction, PORT_IMAGE_CUBE, out);
		return;
	}
	port_shader_cube_place(s, direction, coords, &valid);
	port_shader_sample_lod(f, stage, PORT_IMAGE_CUBE, coords[0], coords[1], coords[2], texel);
	for (c = 0; c < 4; c++)
		out[c] = port_select(s, valid, texel[c], port_const_f(s, 0.0f));
}
