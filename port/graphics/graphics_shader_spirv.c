/* port/graphics/graphics_shader_spirv.c: a SPIR-V module's words, and the arithmetic of the
   backend's shaders that gives the same number on every card.

   Each instruction is its word count and operation code in one word, then its operands; ids are
   handed out as they are needed, and the declarations (types, constants, variables) are gathered
   apart from the function's code and put before it at the end. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics_shader_internal.h"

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

/* a 32-bit signed integer constant from 0 to PORT_U_VECTORS_ROOM - 1 (the
   uniform block's vectors among them) */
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

/* any other 32-bit signed integer constant (made once; at most 32) */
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

/* the words in order, the bound in the header; NULL when out of memory */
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

/* a block that leaves the pixel out when the condition holds; returns
   the label of the block the code goes on in */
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

/* ---- single steps, none of them joined with another, and quotients ---- */

/* whether the host device's quotients are known to be the nearest ones
   (port_inverse): graphics_vulkan.c tells it once it has the device */
static int port_shader_divides;

void port_shader_divider(int exact)
{
	port_shader_divides = exact != 0;
}

/* HALO2_PORT_VULKAN_DIVISION, for tests: "reciprocal": every fragment
   shader's quotients are made as by a card's reciprocal (port_card_inverse);
   "reciprocal-some": those of the shapes with an alpha test alone, as two
   programs of one card may divide in two ways; "card": the device's own
   quotients, but in the exact steps a card gets also where the device is
   known to need none (port_inverse), as with the other two. Unset or
   anything else: as the device needs it */
static int port_division = -1;

void port_shader_division_of(struct port_shader_key const *key, struct port_spirv *s)
{
	if (port_division < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_DIVISION");
		port_division = !v ? 0 : !strcmp(v, "reciprocal") ? 1 : !strcmp(v, "reciprocal-some") ? 2 : !strcmp(v, "card") ? 3 : 0;
	}
	s->reciprocal = port_division == 1 || (port_division == 2 && key->alpha_function != 0);
	s->steps = port_division || !port_shader_divides;
}

/* one over a number, by the card's own division (port_inverse is the exact
   one). The interface lets a card round a division up to two and a half
   steps of the last place away from the true quotient. The software driver
   divides exactly, so by itself it shows nothing of that. With
   s->reciprocal (HALO2_PORT_VULKAN_DIVISION, for tests, below) the
   quotient is made a step of the last place too large for the divisors
   whose lowest bit is set, as a card's own reciprocal is off at times, and
   the software driver then draws what such a card draws */
static uint32_t port_card_inverse(struct port_spirv *s, uint32_t b)
{
	uint32_t over = port_uncontracted(s, port_binary(s, OP_FDIV, s->t_float, port_const_f(s, 1.0f), b));
	if (!s->reciprocal)
		return over;
	return port_unary(s, OP_BITCAST, s->t_float,
		port_binary(s, OP_IADD, s->t_int, port_unary(s, OP_BITCAST, s->t_int, over),
		port_binary(s, OP_BITWISE_AND, s->t_int, port_unary(s, OP_BITCAST, s->t_int, b), port_const_index(s, 1))));
}

/* one over a number, the same on every card and in every program: the
   nearest float to it, as the processor's division gives it. A card's own
   quotient may lie some steps of the last place off (port_card_inverse), and where
   something with an edge hangs on it, a step is enough: a pass that asks
   for an equal depth misses the pixels where two programs, or a card and
   the software path, rounded apart; a place that lies on the line between
   two texels reads the other one; a shadow's edge moves. The card's
   quotient is taken as a first one, and the rest is whole numbers, which
   every card works out exactly. With m the 24 bits of the number and e its
   exponent, the inverse's 24 bits are 2 to the 47 over m and its exponent
   253 less e (a power of two's: 2 to the 46 over m, and one more), which is
   what the bits of 2 to the 127 less the number's bits hold in the
   exponent's place. The first quotient's bits, held within that exponent's
   range (it may lie just past either end), are so many whole steps. What
   those steps times m leave of the power of two fits 32 bits, and as the
   power itself has no bit there it is the product turned; its nearest whole
   multiple of m (never half-way: such an inverse would need 25 bits) is the
   steps the first quotient was off, four below to three above. They are
   found by three subtractions of 4, 2 and 1 times m, each kept where
   nothing goes below 0, and not by a whole division, which is the slowest
   thing a card or a processor does. Added to the bits, a carry out of them
   goes into the exponent by itself. One over nothing, infinity, no number,
   and numbers too small or too large for whole bits keep the first quotient
   (host/fraction_test.c works these steps in C for every fraction there is,
   against the processor's division) */
static uint32_t port_nearest_inverse(struct port_spirv *s, uint32_t b)
{
	uint32_t near = port_card_inverse(s, b);
	uint32_t bits = port_unary(s, OP_BITCAST, s->t_int, b), low = port_const_i(s, 0x7fffff),
		hidden = port_const_i(s, 0x800000);
	uint32_t size = port_binary_int(s, OP_BITWISE_AND, bits, port_const_i(s, 0x7fffffff));
	uint32_t first = port_binary_int(s, OP_BITWISE_AND, port_unary(s, OP_BITCAST, s->t_int, near),
		port_const_i(s, 0x7fffffff));
	uint32_t start = port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_ISUB, port_const_i(s, 0x7f000000), size),
		port_const_i(s, 0x7f800000));
	uint32_t from = port_new_id(s), m = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_BITWISE_AND, size, low), hidden);
	uint32_t steps, rest, made, whole;
	int k;
	PORT_OP(s, &s->code, OP_EXT, s->t_int, from, s->glsl, GLSL_SCLAMP, first, start,
		port_binary_int(s, OP_BITWISE_OR, start, low));
	steps = port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, from, low), hidden);
	/* twice what is left, and m for the half step and 8 for the four */
	rest = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_IMUL, m, port_const_index(s, 9)),
		port_binary_int(s, OP_IMUL, steps, port_binary_int(s, OP_IADD, m, m)));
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
	made = port_binary_int(s, OP_BITWISE_OR, made,
		port_binary_int(s, OP_BITWISE_AND, bits, port_const_i(s, 0x80000000u)));
	/* (the exponent from 1 to 252, in one compare without a sign; and the
	   first quotient at most 8 steps outside the range) */
	whole = port_relation(s, OP_ULESS, port_binary_int(s, OP_ISUB, size, hidden), port_const_i(s, 0x7e000000));
	whole = port_binary_bool(s, OP_AND, whole,
		port_relation(s, OP_ULESS, port_binary_int(s, OP_IADD, port_binary_int(s, OP_ISUB, first, from),
		port_const_index(s, 8)), port_const_index(s, 17)));
	return port_select(s, whole, port_unary(s, OP_BITCAST, s->t_float, made), near);
}

/* one over a number, the same everywhere: the host device's own quotient
   where it is known to divide as the processor does (port_shader_divider),
   else in exact steps. Every quotient the shaders have is made of it: what
   is divided is multiplied by the divisor's inverse, as the software path
   does, so a divisor that several numbers share costs one of these */
uint32_t port_inverse(struct port_spirv *s, uint32_t b)
{
	return s->steps ? port_nearest_inverse(s, b) : port_card_inverse(s, b);
}

/* a square root, by the card's own steps: the interface asks for no more
   than one over the inverse root, each some steps of the last place off.
   The software driver's is the nearest float; with s->reciprocal it is made
   a step too large for the numbers whose lowest bit is set (port_card_inverse) */
static uint32_t port_card_root(struct port_spirv *s, uint32_t x)
{
	uint32_t root = port_glsl1(s, GLSL_SQRT, x);
	if (!s->reciprocal)
		return root;
	return port_unary(s, OP_BITCAST, s->t_float, port_binary_int(s, OP_IADD, port_unary(s, OP_BITCAST, s->t_int, root),
		port_binary_int(s, OP_BITWISE_AND, port_unary(s, OP_BITCAST, s->t_int, x), port_const_index(s, 1))));
}

/* the square root of a number above nothing that is not too small for whole
   bits, the same on every card: the nearest float to it, as the processor's.
   With m the number's 24 bits and e its exponent, the root's 24 bits are the
   root of m times 2 to the 23, or 24 where e is even, so that the exponent
   halves: X. A number t of whole steps is at most the nearest one where t
   times t - 1 is below X (never at it, or half-way: X is whole and such a
   root is not). Near the root the difference fits 32 bits, whatever is lost
   above them, so t goes up from 16 steps below the card's own root by 16, 8,
   4, 2 and 1, each kept where that holds (host/fraction_test.c has the steps
   in C, for every fraction and both kinds of exponent) */
static uint32_t port_nearest_root(struct port_spirv *s, uint32_t x)
{
	uint32_t near = port_unary(s, OP_BITCAST, s->t_int, port_card_root(s, x));
	uint32_t bits = port_unary(s, OP_BITCAST, s->t_int, x), low = port_const_i(s, 0x7fffff),
		hidden = port_const_i(s, 0x800000);
	uint32_t e = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, bits, port_const_index(s, 23));
	uint32_t start = port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL,
		port_binary_int(s, OP_IADD, e, port_const_i(s, 127)), port_const_index(s, 1)), port_const_index(s, 23));
	uint32_t whole = port_binary_int(s, OP_SHIFT_LEFT_LOGICAL,
		port_binary_int(s, OP_BITWISE_OR, port_binary_int(s, OP_BITWISE_AND, bits, low), hidden),
		port_binary_int(s, OP_ISUB, port_const_index(s, 24),
		port_binary_int(s, OP_BITWISE_AND, e, port_const_index(s, 1))));
	uint32_t from = port_new_id(s), steps;
	int k;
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

/* a whole number k (or one and a half) over a constant, with no division:
   k times the constant's inverse in two parts, the first with so few bits
   that its product with k is exact, so the sum of the two rounds once and
   is the division's own number (host/fraction_test.c holds every k the
   shaders have against the division) */
uint32_t port_over_constant(struct port_spirv *s, uint32_t k, float first, float rest)
{
	return port_add(s, port_mul(s, k, port_const_f(s, first)), port_mul(s, k, port_const_f(s, rest)));
}

/* a float to a whole number as the software path takes it (cvttss2si), from
   the float's bits alone, in whole-number steps, which every card does alike.
   The exponent e and the 24 bits of the number m (the hidden bit set): from 2
   to the 23 up (e of 150 and above) m shifted up by e less 150, below it
   shifted down by 150 less e (below 1, e under 127, 0); the sign then put on.
   Where the number is 2 to the 31 or more either way, infinite or not a number
   (e of 158 and above), 0x80000000, as the processor gives it. Every shift is
   below 32 (the counts masked; a masked count is used only where it is the
   count itself). The steps give the processor's answer for all 2^32 floats */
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

/* port_to_whole's answer in fewer steps where the number is known to be whole already and within a
   range. Each rests on a sum that is exact: a whole number below 2 to the 23, plus 2 to the 23, has
   the number itself as its low 23 bits. port_to_whole_small: from 0 to 2 to the 23 less one (a pixel's
   column and row, a texture's size, a level, a face); 2 steps for port_to_whole's 19 */
uint32_t port_to_whole_small(struct port_spirv *s, uint32_t x)
{
	return port_binary_int(s, OP_BITWISE_AND,
		port_unary(s, OP_BITCAST, s->t_int, port_add(s, x, port_const_f(s, 8388608.0f))),
		port_const_i(s, 0x7fffff));
}

/* below 2 to the 31 either way (a corner's place in steps, its place in the
   corners' buffer): the number's part above its low 16 bits and those bits
   apart, each exact; 9 steps. (The upper part's sum starts from 1.5 times 2
   to the 23, whose own low 16 bits are 0, and so holds a part below 0.) */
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
