/* port/graphics/graphics_shader_spirv.c builds SPIR-V modules and emits the arithmetic that lets
   the exact shaders match the software path.

   Start with port_spirv_start and port_spirv_finish to see how a module is built.
   For the arithmetic, start with port_inverse and port_root for rounding, or port_to_whole
   for conversion to integers.

   Each instruction starts with its word count and opcode, followed by its operands. The writer
   allocates ids as needed and collects declarations separately so they precede the function code.
   port_spirv_finish returns NULL if memory or space for constants runs out. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics_shader_internal.h"

/* ---- a module ---- */

/* room for n words more; 0 with no memory */
int port_words_more(struct port_spirv *s, struct port_words *w, size_t n)
{
	size_t room = w->room ? 2 * w->room : 1024;
	uint32_t *more;
	while (room < w->count + n)
		room *= 2;
	more = realloc(w->words, room * sizeof(uint32_t));
	if (!more)
	{
		s->failed = 1;
		return 0;
	}
	w->words = more;
	w->room = room;
	return 1;
}

void port_spirv_start(struct port_spirv *s)
{
	memset(s, 0, sizeof(*s));
	s->next = 1;
	s->glsl = port_new_id(s);
	s->t_void = port_new_id(s);
	s->t_function = port_new_id(s);
	s->t_float = port_new_id(s);
	s->t_vec2 = port_new_id(s);
	s->t_vec3 = port_new_id(s);
	s->t_vec4 = port_new_id(s);
	s->t_bool = port_new_id(s);
	s->t_int = port_new_id(s);
	s->p_in_vec4 = port_new_id(s);
	s->p_out_vec4 = port_new_id(s);
	s->p_out_float = port_new_id(s);
	s->p_uniform_vec4 = port_new_id(s);
	PORT_OP(s, &s->globals, OP_VOID, s->t_void);
	PORT_OP(s, &s->globals, OP_FUNCTION_TYPE, s->t_function, s->t_void);
	PORT_OP(s, &s->globals, OP_FLOAT, s->t_float, 32);
	PORT_OP(s, &s->globals, OP_VECTOR, s->t_vec2, s->t_float, 2);
	PORT_OP(s, &s->globals, OP_VECTOR, s->t_vec3, s->t_float, 3);
	PORT_OP(s, &s->globals, OP_VECTOR, s->t_vec4, s->t_float, 4);
	PORT_OP(s, &s->globals, OP_BOOL, s->t_bool);
	PORT_OP(s, &s->globals, OP_INT, s->t_int, 32, 1);
	PORT_OP(s, &s->globals, OP_POINTER, s->p_in_vec4, STORAGE_INPUT, s->t_vec4);
	PORT_OP(s, &s->globals, OP_POINTER, s->p_out_vec4, STORAGE_OUTPUT, s->t_vec4);
	PORT_OP(s, &s->globals, OP_POINTER, s->p_out_float, STORAGE_OUTPUT, s->t_float);
	PORT_OP(s, &s->globals, OP_POINTER, s->p_uniform_vec4, STORAGE_UNIFORM, s->t_vec4);
}

/* Reuse a constant with identical bits or declare it once. A full table still permits hits. */
static inline __attribute__((always_inline)) uint32_t port_shader_constant(struct port_spirv *s, uint32_t type,
	uint32_t bits, uint32_t values[], uint32_t ids[], int *count, int capacity)
{
	int i;
	for (i = 0; i < *count; i++)
		if (values[i] == bits)
			return ids[i];
	if (i == capacity)
	{
		s->failed = 1;
		return 0;
	}
	values[i] = bits;
	ids[i] = port_new_id(s);
	PORT_OP(s, &s->globals, OP_CONSTANT, type, ids[i], bits);
	(*count)++;
	return ids[i];
}

/* Return the ID of a float constant, which is made once. The bits are compared, so that 0 and -0 are two constants. A new one
   that the full table has no room for gives 0. Where only the instructions run out of room, the module fails too, but the ID
   is given all the same. */
uint32_t port_const_f(struct port_spirv *s, float value)
{
	uint32_t bits;
	memcpy(&bits, &value, sizeof(bits));
	return port_shader_constant(s, s->t_float, bits, s->constant_bits, s->constant_ids,
		&s->constants, PORT_SHADER_FLOATS);
}

/* Return the ID of a 32-bit signed integer constant, which is made once. Use this for small numbers.
   Each from 0 to PORT_U_VECTORS_ROOM - 1, the uniform block's vectors among them, has a place of its own
   and takes no room in port_const_bits's table. Any other value goes to port_const_bits. */
uint32_t port_const_int(struct port_spirv *s, int value)
{
	if (value < 0 || value >= PORT_U_VECTORS_ROOM)
		return port_const_bits(s, (uint32_t)value);
	if (!s->int_ids[value])
	{
		s->int_ids[value] = port_new_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT, s->t_int, s->int_ids[value], (uint32_t)value);
	}
	return s->int_ids[value];
}

/* Return the ID of a 32-bit integer constant, which is made once in a table of PORT_SHADER_INTS values.
   Use this for large numbers and bit patterns. A small number asked for here is a second constant, apart from
   port_const_int's. A new value that the full table has no room for gives 0 and fails the module. */
uint32_t port_const_bits(struct port_spirv *s, uint32_t value)
{
	return port_shader_constant(s, s->t_int, value, s->int_values, s->int_value_ids, &s->ints, PORT_SHADER_INTS);
}

/* Assemble the module and free the four temporary buffers, even on failure.
   On success set *count to the number of words and return the caller's buffer to free. Return NULL on failure. */
uint32_t *port_spirv_finish(struct port_spirv *s, size_t *count)
{
	size_t total = 5 + s->head.count + s->notes.count + s->globals.count + s->code.count, at = 0;
	uint32_t *words = s->failed ? NULL : malloc(total * sizeof(uint32_t));
	if (words)
	{
		words[0] = 0x07230203u;   /* the magic number */
		words[1] = s->first_lane ? 0x00010300u : 0x00010000u;   /* version 1.0 (1.3 with the first lane) */
		words[2] = 0;             /* no generator number */
		words[3] = s->next;       /* the bound: every id is below it */
		words[4] = 0;
		at = 5;
		memcpy(words + at, s->head.words, s->head.count * sizeof(uint32_t));
		at += s->head.count;
		memcpy(words + at, s->notes.words, s->notes.count * sizeof(uint32_t));
		at += s->notes.count;
		memcpy(words + at, s->globals.words, s->globals.count * sizeof(uint32_t));
		at += s->globals.count;
		memcpy(words + at, s->code.words, s->code.count * sizeof(uint32_t));
		*count = total;
	}
	free(s->head.words);
	free(s->notes.words);
	free(s->globals.words);
	free(s->code.words);
	return words;
}

/* the entry point's head: the capability, the extended instructions, the
   memory model and the entry point with its interface */
void port_spirv_head(struct port_spirv *s, uint32_t model, uint32_t function, uint32_t const *interface, int n)
{
	int i;
	PORT_OP(s, &s->head, OP_CAPABILITY, 1);                              /* Shader */
	if (s->input_attachment)
		PORT_OP(s, &s->head, OP_CAPABILITY, 40);                         /* InputAttachment */
	if (s->first_lane)
	{
		PORT_OP(s, &s->head, OP_CAPABILITY, 61);                         /* GroupNonUniform */
		PORT_OP(s, &s->head, OP_CAPABILITY, 64);                         /* GroupNonUniformBallot */
	}
	/* "GLSL.std.450", then zero bytes to the word's end */
	PORT_OP(s, &s->head, OP_EXT_IMPORT, s->glsl, 0x4c534c47u, 0x6474732eu, 0x3035342eu, 0);
	PORT_OP(s, &s->head, OP_MEMORY_MODEL, 0, 1);                         /* logical, GLSL450 */
	port_words_put(s, &s->head, ((uint32_t)(5 + n) << 16) | OP_ENTRY);
	port_words_put(s, &s->head, model);
	port_words_put(s, &s->head, function);
	port_words_put(s, &s->head, 0x6e69616du);                                  /* "main" */
	port_words_put(s, &s->head, 0);
	for (i = 0; i < n; i++)
		port_words_put(s, &s->head, interface[i]);
}

/* the pixel is left out where the condition holds. Returns the label of the block the code goes on in */
uint32_t port_discard_if(struct port_spirv *s, uint32_t condition)
{
	uint32_t kill = port_new_id(s), go_on = port_new_id(s);
	PORT_OP(s, &s->code, OP_MERGE, go_on, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, condition, kill, go_on);
	PORT_OP(s, &s->code, OP_LABEL, kill);
	PORT_OP(s, &s->code, OP_KILL);
	PORT_OP(s, &s->code, OP_LABEL, go_on);
	return go_on;
}

/* ---- quotients and square roots, the same on every card ----

   A card's division may be off by 2.5 units in the last place, and its square root by more.
   Even one step can change a depth equality test or select the next texel.
   The exact shaders and the lighter shader's depth conversion correct the card's result with integers.
   By default they skip correction on devices known to divide exactly. */

/* whether the host device's own quotients are the nearest ones (graphics_shader.h) */
static int port_shader_divides;

void port_shader_divider(int exact)
{
	port_shader_divides = exact != 0;
}

/* HALO2_PORT_VULKAN_DIVISION controls rounding tests where a fragment shader needs exact division.
   All three named settings force correction of reciprocals and square roots,
   even on a device that needs no correction. The simulated error adds one step
   to the card's result when the input's low bit is set. */
enum
{
	PORT_DIVISION_NEEDED,           /* Unset or any other value uses the device's usual setting. */
	PORT_DIVISION_RECIPROCAL,       /* reciprocal simulates the error in every shape. */
	PORT_DIVISION_RECIPROCAL_SOME,  /* reciprocal-some simulates it only in shapes with an alpha test.
	                                   Two programs on the same card may divide differently. */
	PORT_DIVISION_CARD              /* card uses the device's result without a simulated error. */
};
static int port_division = -1;      /* not read yet */

/* Set whether this shader corrects the card's reciprocals and square roots.
   Tests can also request a simulated rounding error. */
void port_shader_set_division(struct port_shader_key const *key, struct port_spirv *s)
{
	/* Several workers can build the first shapes together. They all read the
	   same setting and publish only this number. */
	int mode = __atomic_load_n(&port_division, __ATOMIC_RELAXED);
	if (mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_DIVISION");
		mode = !v ? PORT_DIVISION_NEEDED : !strcmp(v, "reciprocal") ? PORT_DIVISION_RECIPROCAL :
			!strcmp(v, "reciprocal-some") ? PORT_DIVISION_RECIPROCAL_SOME : !strcmp(v, "card") ? PORT_DIVISION_CARD :
			PORT_DIVISION_NEEDED;
		__atomic_store_n(&port_division, mode, __ATOMIC_RELAXED);
	}
	s->simulate_rounding_error = mode == PORT_DIVISION_RECIPROCAL ||
		(mode == PORT_DIVISION_RECIPROCAL_SOME && key->alpha_function != 0);
	s->corrects_rounding = mode != PORT_DIVISION_NEEDED || !port_shader_divides;
}

/* Simulate a card's rounding error for tests by adding the input's low bit to the result's bits. */
static uint32_t port_shader_test_error(struct port_spirv *s, uint32_t input, uint32_t result)
{
	uint32_t bits, low;
	if (!s->simulate_rounding_error)
		return result;
	bits = port_unary(s, OP_BITCAST, s->t_int, result);
	low = port_binary_int(s, OP_BITWISE_AND, port_unary(s, OP_BITCAST, s->t_int, input), port_const_int(s, 1));
	return port_unary(s, OP_BITCAST, s->t_float, port_binary_int(s, OP_IADD, bits, low));
}

/* Emit the card's division for 1/b. The software driver divides exactly, so tests can request a one-step error. */
static uint32_t port_card_inverse(struct port_spirv *s, uint32_t b)
{
	uint32_t over = port_uncontracted(s, port_binary(s, OP_FDIV, s->t_float, port_const_f(s, 1.0f), b));
	return port_shader_test_error(s, b, over);
}

/* Round 1/b to the nearest float, starting from the card's quotient.

   Let m be the 24-bit significand of |b| and e its biased exponent. The reciprocal has significand
   2^47 / m and biased exponent 253 - e. For a power of two these are 2^46 / m and 254 - e.
   Clamp the estimate to that exponent and call its significand steps.

   The correction is the nearest integer to (2^47 - steps * m) / m, from -4 to +3.
   For a power of two use 2^46 instead.
   A tie is impossible because a reciprocal exactly halfway between floats requires more than 24 bits in m.
   The numerator fits in 32 bits. Both 2^47 and 2^46 have zero low words, so subtracting
   the product from zero gives the same low word in either case. Try increments of 4, 2 and 1
   from four steps below the estimate to avoid integer division.

   Keep the card's result outside the exponent and error limits below.
   host/fraction_test.c checks the correction against the processor's division for every fraction. */
static uint32_t port_nearest_inverse(struct port_spirv *s, uint32_t b)
{
	uint32_t near = port_card_inverse(s, b);
	uint32_t bits = port_unary(s, OP_BITCAST, s->t_int, b), low = port_const_bits(s, 0x7fffff),
		hidden = port_const_bits(s, 0x800000);
	/* the number and the first quotient without their signs */
	uint32_t size = port_binary_int(s, OP_BITWISE_AND, bits, port_const_bits(s, 0x7fffffff));
	uint32_t first = port_binary_int(s, OP_BITWISE_AND, port_unary(s, OP_BITCAST, s->t_int, near),
		port_const_bits(s, 0x7fffffff));
	/* the inverse's exponent in its place, from the bits of 2 to the 127 less the number's */
	uint32_t start = port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_ISUB, port_const_bits(s, 0x7f000000), size),
		port_const_bits(s, 0x7f800000));
	uint32_t from = port_new_id(s), m = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_BITWISE_AND, size, low), hidden);
	uint32_t steps, rest, made, can_correct;
	int k;
	/* the first quotient held within that exponent, and its 24 bits */
	PORT_OP(s, &s->code, OP_EXT, s->t_int, from, s->glsl, GLSL_SCLAMP, first, start,
		port_binary_int(s, OP_BITWISE_OR, start, low));
	steps = port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, from, low), hidden);
	/* Double the remainder. Add m for rounding and 8*m to start the search four steps below the estimate. */
	rest = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_IMUL, m, port_const_int(s, 9)),
		port_binary_int(s, OP_IMUL, steps, port_binary_int(s, OP_IADD, m, m)));
	/* Each step costs 2*m of the doubled remainder. A carry out of the significand increments the exponent. */
	made = port_binary_int(s, OP_ISUB, from, port_const_int(s, 4));
	for (k = 2; k >= 0; k--)
	{
		uint32_t less = port_binary_int(s, OP_ISUB, rest,
			port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, m, port_const_int(s, k + 1)));
		uint32_t fits = port_relation(s, OP_SGREATEREQUAL, less, port_const_int(s, 0));
		if (k)
			rest = port_select_int(s, fits, less, rest);
		made = port_select_int(s, fits, port_binary_int(s, OP_IADD, made, port_const_int(s, 1 << k)), made);
	}
	/* the number's sign */
	made = port_binary_int(s, OP_BITWISE_OR, made,
		port_binary_int(s, OP_BITWISE_AND, bits, port_const_bits(s, 0x80000000u)));
	/* only where the number's exponent is 1 to 252 (one compare without a sign), and the first quotient at most 8 steps
	   outside its range */
	can_correct = port_relation(s, OP_ULESS, port_binary_int(s, OP_ISUB, size, hidden), port_const_bits(s, 0x7e000000));
	can_correct = port_binary_bool(s, OP_AND, can_correct,
		port_relation(s, OP_ULESS, port_binary_int(s, OP_IADD, port_binary_int(s, OP_ISUB, first, from),
		port_const_int(s, 8)), port_const_int(s, 17)));
	return port_select(s, can_correct, port_unary(s, OP_BITCAST, s->t_float, made), near);
}

/* Emit 1/b, correcting the card's quotient when requested. As in the software path,
   several values with the same divisor can share this reciprocal. */
uint32_t port_inverse(struct port_spirv *s, uint32_t b)
{
	return s->corrects_rounding ? port_nearest_inverse(s, b) : port_card_inverse(s, b);
}

/* Emit the card's square root. Vulkan lets a card take one over its inverse square root instead,
   so the result can be further off than a quotient.
   As in port_card_inverse, tests can add a step when the input's lowest bit is set. */
static uint32_t port_card_root(struct port_spirv *s, uint32_t x)
{
	uint32_t root = port_glsl1(s, GLSL_SQRT, x);
	return port_shader_test_error(s, x, root);
}

/* Round the square root of a positive normal float to the nearest float.

   Let m be its 24-bit significand and e its biased exponent. The root's significand is sqrt(X),
   where X is m * 2^23 for odd e and m * 2^24 for even e.
   The nearest integer to sqrt(X) is the largest t for which t * (t - 1) < X.
   Start 16 steps below the clamped estimate and try adding 16, 8, 4, 2 and 1 in turn.
   Near the root, X - t * (t - 1) fits in 32 bits, so only the low words matter.

   host/fraction_test.c checks every fraction with both odd and even exponents. */
static uint32_t port_nearest_root(struct port_spirv *s, uint32_t x)
{
	uint32_t near = port_unary(s, OP_BITCAST, s->t_int, port_card_root(s, x));
	uint32_t bits = port_unary(s, OP_BITCAST, s->t_int, x), low = port_const_bits(s, 0x7fffff),
		hidden = port_const_bits(s, 0x800000);
	uint32_t e = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, bits, port_const_int(s, 23));
	/* the root's exponent in its place */
	uint32_t start = port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL,
		port_binary_int(s, OP_IADD, e, port_const_bits(s, 127)), port_const_int(s, 1)), port_const_int(s, 23));
	/* X's low 32 bits */
	uint32_t radicand_low = port_binary_int(s, OP_SHIFT_LEFT_LOGICAL,
		port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, bits, low), hidden),
		port_binary_int(s, OP_ISUB, port_const_int(s, 24),
		port_binary_int(s, OP_BITWISE_AND, e, port_const_int(s, 1))));
	uint32_t from = port_new_id(s), steps;
	int k;
	/* the card's root held within that exponent, and its 24 bits less 16 steps */
	PORT_OP(s, &s->code, OP_EXT, s->t_int, from, s->glsl, GLSL_SCLAMP, near, start,
		port_binary_int(s, OP_BITWISE_OR, start, low));
	steps = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_IADD, port_binary_int(s, OP_ISUB, from, start), hidden),
		port_const_int(s, 16));
	for (k = 4; k >= 0; k--)
	{
		uint32_t t = port_binary_int(s, OP_IADD, steps, port_const_int(s, 1 << k));
		uint32_t left = port_binary_int(s, OP_ISUB, radicand_low,
			port_binary_int(s, OP_IMUL, t, port_binary_int(s, OP_ISUB, t, port_const_int(s, 1))));
		steps = port_select_int(s, port_relation(s, OP_SLESS, port_const_int(s, 0), left), t, steps);
	}
	return port_unary(s, OP_BITCAST, s->t_float,
		port_binary_int(s, OP_IADD, start, port_binary_int(s, OP_ISUB, steps, hidden)));
}

/* a square root, corrected when requested, as port_inverse is */
uint32_t port_root(struct port_spirv *s, uint32_t x)
{
	return s->corrects_rounding ? port_nearest_root(s, x) : port_card_root(s, x);
}

/* Divides k by a constant using its two-part reciprocal (graphics_shader.h's PORT_OVER_ pairs).
   For the supported inputs, including half steps for 127.5, k * first is exact and the sum
   rounds to the same float as division. */
uint32_t port_over_constant(struct port_spirv *s, uint32_t k, float first, float rest)
{
	return port_add(s, port_mul(s, k, port_const_f(s, first)), port_mul(s, k, port_const_f(s, rest)));
}

/* ---- floats to whole numbers ---- */

/* At exponent 23 the significand needs no shift. At 31 the magnitude reaches the sign bit. */
enum
{
	PORT_FLOAT_EXPONENT_BIAS = 127,
	PORT_UNSHIFTED_EXPONENT = PORT_FLOAT_EXPONENT_BIAS + 23,
	PORT_SIGN_EXPONENT = PORT_FLOAT_EXPONENT_BIAS + 31
};

/* Truncates a float toward zero as cvttss2si does, using only the float's bits.
   Values outside the signed integer range, infinities and NaNs give 0x80000000.
   Both shift counts are masked because the shader evaluates both shifts.
   The mask preserves the count whenever the shifted value contributes to the result.
   Magnitudes below 1 give zero. Magnitudes of 2^31 or more give 0x80000000. */
uint32_t port_to_whole(struct port_spirv *s, uint32_t x)
{
	uint32_t bits, e, m, up, down, magnitude, signed_value, out_of_range, unshifted;
	bits = port_unary(s, OP_BITCAST, s->t_int, x);
	e = port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, bits, port_const_int(s, 23)),
		port_const_bits(s, 0xff));
	m = port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, bits, port_const_bits(s, 0x7fffff)),
		port_const_bits(s, 0x800000));
	unshifted = port_const_bits(s, PORT_UNSHIFTED_EXPONENT);
	up = port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, m,
		port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_ISUB, e, unshifted),
		port_const_int(s, 7)));
	down = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, m,
		port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_ISUB, unshifted, e),
		port_const_int(s, 31)));
	magnitude = port_select_int(s, port_relation(s, OP_SGREATEREQUAL, e, unshifted), up, down);
	magnitude = port_select_int(s, port_relation(s, OP_SLESS, e, port_const_bits(s, PORT_FLOAT_EXPONENT_BIAS)),
		port_const_int(s, 0), magnitude);
	signed_value = port_select_int(s, port_relation(s, OP_SLESS, bits, port_const_int(s, 0)),
		port_binary_int(s, OP_ISUB, port_const_int(s, 0), magnitude), magnitude);
	out_of_range = port_relation(s, OP_SGREATEREQUAL, e, port_const_bits(s, PORT_SIGN_EXPONENT));
	return port_select_int(s, out_of_range, port_const_bits(s, 0x80000000u), signed_value);
}

/* Converts a whole float from 0 up to but excluding 2^23 to an integer in fewer steps than port_to_whole.
   Adding 2^23 is exact and leaves the number itself in the low 23 bits of the sum.

   Pixel columns and rows, texture dimensions, mip levels and clamped texel coordinates fit this range. */
uint32_t port_to_whole_small(struct port_spirv *s, uint32_t x)
{
	return port_binary_int(s, OP_BITWISE_AND,
		port_unary(s, OP_BITCAST, s->t_int, port_add(s, x, port_const_f(s, 8388608.0f))),
		port_const_bits(s, 0x7fffff));
}

/* Converts a whole float of magnitude below 2^31 to a signed integer in fewer steps than port_to_whole.
   It converts the high and low halves separately. Adding 1.5 times 2^23 to the high half lets it be negative
   while preserving its bits in the low 16 bits of the sum. */
uint32_t port_to_whole_in_range(struct port_spirv *s, uint32_t x)
{
	uint32_t high, low;
	high = port_glsl1(s, GLSL_FLOOR, port_mul(s, x, port_const_f(s, 1.0f / 65536.0f)));
	low = port_sub(s, x, port_mul(s, high, port_const_f(s, 65536.0f)));
	high = port_unary(s, OP_BITCAST, s->t_int, port_add(s, high, port_const_f(s, 12582912.0f)));
	low = port_unary(s, OP_BITCAST, s->t_int, port_add(s, low, port_const_f(s, 8388608.0f)));
	return port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, high, port_const_int(s, 16)),
		port_binary_int(s, OP_BITWISE_AND, low, port_const_bits(s, 0xffff)));
}
