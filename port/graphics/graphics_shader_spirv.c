/* port/graphics/graphics_shader_spirv.c: a SPIR-V module's words, and the arithmetic of the backend's shaders that gives
   the same number on every card.

   An instruction is its word count and operation code in one word, then its operands. Ids are handed out as they are
   needed. The declarations (types, constants, variables) are gathered apart from the function's code and put before it
   at the end. A module that runs out of memory or of room for its constants is marked as failed and has no words. */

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

/* a float constant (made once) */
uint32_t port_const_f(struct port_spirv *s, float value)
{
	uint32_t bits;
	int i;
	memcpy(&bits, &value, sizeof(bits));
	for (i = 0; i < s->constants; i++)
		if (s->constant_bits[i] == bits)
			return s->constant_ids[i];
	if (s->constants == (int)(sizeof(s->constant_bits) / sizeof(s->constant_bits[0])))
	{
		s->failed = 1;
		return 0;
	}
	s->constant_bits[s->constants] = bits;
	s->constant_ids[s->constants] = port_new_id(s);
	PORT_OP(s, &s->globals, OP_CONSTANT, s->t_float, s->constant_ids[s->constants], bits);
	return s->constant_ids[s->constants++];
}

/* a 32-bit signed integer constant (made once); those from 0 to PORT_U_VECTORS_ROOM - 1, the uniform block's vectors
   among them, are found by their value */
uint32_t port_const_index(struct port_spirv *s, int value)
{
	if (value < 0 || value >= PORT_U_VECTORS_ROOM)
		return port_const_i(s, (uint32_t)value);
	if (!s->int_ids[value])
	{
		s->int_ids[value] = port_new_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT, s->t_int, s->int_ids[value], (uint32_t)value);
	}
	return s->int_ids[value];
}

/* any other 32-bit integer constant (made once) */
uint32_t port_const_i(struct port_spirv *s, uint32_t value)
{
	int i;
	for (i = 0; i < s->ints; i++)
		if (s->int_values[i] == value)
			return s->int_value_ids[i];
	if (s->ints == (int)(sizeof(s->int_values) / sizeof(s->int_values[0])))
	{
		s->failed = 1;
		return 0;
	}
	s->int_values[s->ints] = value;
	s->int_value_ids[s->ints] = port_new_id(s);
	PORT_OP(s, &s->globals, OP_CONSTANT, s->t_int, s->int_value_ids[s->ints], value);
	return s->int_value_ids[s->ints++];
}

/* the words in order, from malloc; NULL for a module that failed. What it gathered is given back either way */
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

   The interface lets a card round a division up to two and a half steps of the last place away from the true quotient,
   and a square root further. A step is enough where something with an edge hangs on the number: a pass that asks for an
   equal depth misses the pixels where two programs, or a card and the software path, rounded apart; a place on the line
   between two texels reads the other one; a shadow's edge moves. So the shaders take the card's own result as a first
   one and put it right in whole numbers, which every card works out exactly. */

/* whether the host device's own quotients are the nearest ones (graphics_shader.h) */
static int port_shader_divides;

void port_shader_divider(int exact)
{
	port_shader_divides = exact != 0;
}

/* HALO2_PORT_VULKAN_DIVISION, for tests: how the fragment shaders divide. All but the first take the exact steps, also
   where the device is known to need none */
enum
{
	PORT_DIVISION_NEEDED,           /* unset or anything else: as the device needs it */
	PORT_DIVISION_RECIPROCAL,       /* reciprocal: the first quotient is a card's reciprocal's (port_card_inverse) */
	PORT_DIVISION_RECIPROCAL_SOME,  /* reciprocal-some: only in the shapes with an alpha test, as two programs of one
	                                   card may divide in two ways */
	PORT_DIVISION_CARD              /* card: the first quotient is the device's own */
};
static int port_division = -1;      /* not read yet */

void port_shader_division_of(struct port_shader_key const *key, struct port_spirv *s)
{
	if (port_division < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_DIVISION");
		port_division = !v ? PORT_DIVISION_NEEDED : !strcmp(v, "reciprocal") ? PORT_DIVISION_RECIPROCAL :
			!strcmp(v, "reciprocal-some") ? PORT_DIVISION_RECIPROCAL_SOME : !strcmp(v, "card") ? PORT_DIVISION_CARD :
			PORT_DIVISION_NEEDED;
	}
	s->reciprocal = port_division == PORT_DIVISION_RECIPROCAL ||
		(port_division == PORT_DIVISION_RECIPROCAL_SOME && key->alpha_function != 0);
	s->steps = port_division != PORT_DIVISION_NEEDED || !port_shader_divides;
}

/* one over a number, by the card's own division. With s->reciprocal it is made a step of the last place too large for
   the divisors whose lowest bit is set, as a card's reciprocal is at times: the software driver divides exactly, and so
   draws what such a card draws */
static uint32_t port_card_inverse(struct port_spirv *s, uint32_t b)
{
	uint32_t over = port_uncontracted(s, port_binary(s, OP_FDIV, s->t_float, port_const_f(s, 1.0f), b));
	if (!s->reciprocal)
		return over;
	return port_unary(s, OP_BITCAST, s->t_float,
		port_binary(s, OP_IADD, s->t_int, port_unary(s, OP_BITCAST, s->t_int, over),
		port_binary(s, OP_BITWISE_AND, s->t_int, port_unary(s, OP_BITCAST, s->t_int, b), port_const_index(s, 1))));
}

/* One over a number: the nearest float to it, as the processor's division gives it, from the card's own quotient.

   Let m be the number's 24 bits and e its exponent. The inverse's 24 bits are then 2 to the 47 over m, and its exponent
   is 253 less e (for a power of two, 2 to the 46 over m, and one more). The first quotient has that exponent too, or
   lies just past it, and is held within it; its 24 bits are the first steps.

   The steps times m should come to 2 to the 47. What is missing, over m, is how many steps the first quotient is off:
   from four too many to three too few. The missing part fits 32 bits, and as 2 to the 47 has no bit in them, it is the
   product turned. Its nearest whole multiple of m is never half-way, as such an inverse would need 25 bits. It is found
   by taking off 4, 2 and 1 times m, each where nothing goes below 0: a whole division is the slowest thing a card does.

   One over nothing, infinity, no number, and numbers too small or too large for whole bits keep the first quotient.
   host/fraction_test.c works these steps in C for every fraction there is, against the processor's division */
static uint32_t port_nearest_inverse(struct port_spirv *s, uint32_t b)
{
	uint32_t near = port_card_inverse(s, b);
	uint32_t bits = port_unary(s, OP_BITCAST, s->t_int, b), low = port_const_i(s, 0x7fffff),
		hidden = port_const_i(s, 0x800000);
	/* the number and the first quotient without their signs */
	uint32_t size = port_binary_int(s, OP_BITWISE_AND, bits, port_const_i(s, 0x7fffffff));
	uint32_t first = port_binary_int(s, OP_BITWISE_AND, port_unary(s, OP_BITCAST, s->t_int, near),
		port_const_i(s, 0x7fffffff));
	/* the inverse's exponent in its place, from the bits of 2 to the 127 less the number's */
	uint32_t start = port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_ISUB, port_const_i(s, 0x7f000000), size),
		port_const_i(s, 0x7f800000));
	uint32_t from = port_new_id(s), m = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_BITWISE_AND, size, low), hidden);
	uint32_t steps, rest, made, whole;
	int k;
	/* the first quotient held within that exponent, and its 24 bits */
	PORT_OP(s, &s->code, OP_EXT, s->t_int, from, s->glsl, GLSL_SCLAMP, first, start,
		port_binary_int(s, OP_BITWISE_OR, start, low));
	steps = port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, from, low), hidden);
	/* twice what is missing, with m on it to round to the nearest and 8 m for the four steps too many */
	rest = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_IMUL, m, port_const_index(s, 9)),
		port_binary_int(s, OP_IMUL, steps, port_binary_int(s, OP_IADD, m, m)));
	/* four steps down, then up by 4, 2 and 1 as far as the rest goes. (A carry out of the 24 bits goes into the exponent
	   by itself) */
	made = port_binary_int(s, OP_ISUB, from, port_const_index(s, 4));
	for (k = 2; k >= 0; k--)
	{
		uint32_t less = port_binary_int(s, OP_ISUB, rest,
			port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, m, port_const_index(s, k + 1)));
		uint32_t fits = port_relation(s, OP_SGREATEREQUAL, less, port_const_index(s, 0));
		if (k)
			rest = port_select_int(s, fits, less, rest);
		made = port_select_int(s, fits, port_binary_int(s, OP_IADD, made, port_const_index(s, 1 << k)), made);
	}
	/* the number's sign */
	made = port_binary_int(s, OP_BITWISE_OR, made,
		port_binary_int(s, OP_BITWISE_AND, bits, port_const_i(s, 0x80000000u)));
	/* only where the number's exponent is 1 to 252 (one compare without a sign), and the first quotient at most 8 steps
	   outside its range */
	whole = port_relation(s, OP_ULESS, port_binary_int(s, OP_ISUB, size, hidden), port_const_i(s, 0x7e000000));
	whole = port_binary_bool(s, OP_AND, whole,
		port_relation(s, OP_ULESS, port_binary_int(s, OP_IADD, port_binary_int(s, OP_ISUB, first, from),
		port_const_index(s, 8)), port_const_index(s, 17)));
	return port_select(s, whole, port_unary(s, OP_BITCAST, s->t_float, made), near);
}

/* one over a number, the same everywhere: the host device's own quotient where that is the nearest, else in exact steps.
   Every quotient the shaders have is made of it: what is divided is multiplied by the divisor's inverse, as the
   software path does, so a divisor that several numbers share costs one of these */
uint32_t port_inverse(struct port_spirv *s, uint32_t b)
{
	return s->steps ? port_nearest_inverse(s, b) : port_card_inverse(s, b);
}

/* a square root, by the card's own steps; the interface asks for no more than one over the inverse root. With
   s->reciprocal it is made a step too large for the numbers whose lowest bit is set, as in port_card_inverse */
static uint32_t port_card_root(struct port_spirv *s, uint32_t x)
{
	uint32_t root = port_glsl1(s, GLSL_SQRT, x);
	if (!s->reciprocal)
		return root;
	return port_unary(s, OP_BITCAST, s->t_float, port_binary_int(s, OP_IADD, port_unary(s, OP_BITCAST, s->t_int, root),
		port_binary_int(s, OP_BITWISE_AND, port_unary(s, OP_BITCAST, s->t_int, x), port_const_index(s, 1))));
}

/* The square root of a number above nothing that is not too small for whole bits: the nearest float to it, as the
   processor gives it, from the card's own root.

   Let m be the number's 24 bits and e its exponent. The root's 24 bits are the root of X, which is m times 2 to the 23,
   or to the 24 where e is even, so that the exponent halves. A number t of whole steps is no more than the nearest one
   where t times t - 1 is below X. So t starts 16 steps below the card's root and goes up by 16, 8, 4, 2 and 1, each
   kept where that holds. Near the root the difference fits 32 bits, whatever is lost above them.

   host/fraction_test.c has these steps in C, for every fraction and both kinds of exponent */
static uint32_t port_nearest_root(struct port_spirv *s, uint32_t x)
{
	uint32_t near = port_unary(s, OP_BITCAST, s->t_int, port_card_root(s, x));
	uint32_t bits = port_unary(s, OP_BITCAST, s->t_int, x), low = port_const_i(s, 0x7fffff),
		hidden = port_const_i(s, 0x800000);
	uint32_t e = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, bits, port_const_index(s, 23));
	/* the root's exponent in its place */
	uint32_t start = port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL,
		port_binary_int(s, OP_IADD, e, port_const_i(s, 127)), port_const_index(s, 1)), port_const_index(s, 23));
	/* X's low 32 bits */
	uint32_t whole = port_binary_int(s, OP_SHIFT_LEFT_LOGICAL,
		port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, bits, low), hidden),
		port_binary_int(s, OP_ISUB, port_const_index(s, 24),
		port_binary_int(s, OP_BITWISE_AND, e, port_const_index(s, 1))));
	uint32_t from = port_new_id(s), steps;
	int k;
	/* the card's root held within that exponent, and its 24 bits less 16 steps */
	PORT_OP(s, &s->code, OP_EXT, s->t_int, from, s->glsl, GLSL_SCLAMP, near, start,
		port_binary_int(s, OP_BITWISE_OR, start, low));
	steps = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_IADD, port_binary_int(s, OP_ISUB, from, start), hidden),
		port_const_index(s, 16));
	for (k = 4; k >= 0; k--)
	{
		uint32_t t = port_binary_int(s, OP_IADD, steps, port_const_index(s, 1 << k));
		uint32_t left = port_binary_int(s, OP_ISUB, whole,
			port_binary_int(s, OP_IMUL, t, port_binary_int(s, OP_ISUB, t, port_const_index(s, 1))));
		steps = port_select_int(s, port_relation(s, OP_SLESS, port_const_index(s, 0), left), t, steps);
	}
	return port_unary(s, OP_BITCAST, s->t_float,
		port_binary_int(s, OP_IADD, start, port_binary_int(s, OP_ISUB, steps, hidden)));
}

/* a square root, the same everywhere, as port_inverse is */
uint32_t port_root(struct port_spirv *s, uint32_t x)
{
	return s->steps ? port_nearest_root(s, x) : port_card_root(s, x);
}

/* a whole number k over a constant, with no division: k times the constant's inverse in two parts (graphics_shader.h's
   PORT_OVER_ pairs). The first has so few bits that its product with k is exact, so the sum rounds once and is the
   division's own number */
uint32_t port_over_constant(struct port_spirv *s, uint32_t k, float first, float rest)
{
	return port_add(s, port_mul(s, k, port_const_f(s, first)), port_mul(s, k, port_const_f(s, rest)));
}

/* ---- floats to whole numbers ---- */

/* Any float to a whole number as the processor does it (cvttss2si), towards 0, from its bits alone. With m its 24 bits
   and e its exponent, that is m moved up by e less 150 where e is 150 or more, else down by 150 less e, and 0 where e is
   below 127; then the sign. A number of 2 to the 31 or more either way, an infinite one and no number (e of 158 and
   above) give 0x80000000. A shift by 32 or more has no result to rely on, so the counts are masked; a masked count is
   used only where it is the count itself. Tried for all 2 to the 32 floats */
uint32_t port_to_whole(struct port_spirv *s, uint32_t x)
{
	uint32_t bits, e, m, up, down, size, sized, out_of_range;
	bits = port_unary(s, OP_BITCAST, s->t_int, x);
	e = port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, bits, port_const_index(s, 23)),
		port_const_i(s, 0xff));
	m = port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, bits, port_const_i(s, 0x7fffff)),
		port_const_i(s, 0x800000));
	up = port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, m,
		port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_ISUB, e, port_const_i(s, 150)),
		port_const_index(s, 7)));
	down = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, m,
		port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_ISUB, port_const_i(s, 150), e),
		port_const_index(s, 31)));
	size = port_select_int(s, port_relation(s, OP_SGREATEREQUAL, e, port_const_i(s, 150)), up, down);
	size = port_select_int(s, port_relation(s, OP_SLESS, e, port_const_i(s, 127)), port_const_index(s, 0), size);
	sized = port_select_int(s, port_relation(s, OP_SLESS, bits, port_const_index(s, 0)),
		port_binary_int(s, OP_ISUB, port_const_index(s, 0), size), size);
	out_of_range = port_relation(s, OP_SGREATEREQUAL, e, port_const_i(s, 158));
	return port_select_int(s, out_of_range, port_const_i(s, 0x80000000u), sized);
}

/* The same in fewer steps for a number that is whole already and within a range. A whole number below 2 to the 23, plus
   2 to the 23, is exact and has the number itself as its low 23 bits.

   From 0 to 2 to the 23 less one: a pixel's column and row, a texture's size, a level, a face */
uint32_t port_to_whole_small(struct port_spirv *s, uint32_t x)
{
	return port_binary_int(s, OP_BITWISE_AND,
		port_unary(s, OP_BITCAST, s->t_int, port_add(s, x, port_const_f(s, 8388608.0f))),
		port_const_i(s, 0x7fffff));
}

/* below 2 to the 31 either way: a corner's place in steps, its place in the corners' buffer. The part above the low 16
   bits and those bits go apart. (The upper part is added to 1.5 times 2 to the 23, whose own low 16 bits are 0, and so
   may lie below 0) */
uint32_t port_to_whole_far(struct port_spirv *s, uint32_t x)
{
	uint32_t high, low;
	high = port_glsl1(s, GLSL_FLOOR, port_mul(s, x, port_const_f(s, 1.0f / 65536.0f)));
	low = port_sub(s, x, port_mul(s, high, port_const_f(s, 65536.0f)));
	high = port_unary(s, OP_BITCAST, s->t_int, port_add(s, high, port_const_f(s, 12582912.0f)));
	low = port_unary(s, OP_BITCAST, s->t_int, port_add(s, low, port_const_f(s, 8388608.0f)));
	return port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, high, port_const_index(s, 16)),
		port_binary_int(s, OP_BITWISE_AND, low, port_const_i(s, 0xffff)));
}
