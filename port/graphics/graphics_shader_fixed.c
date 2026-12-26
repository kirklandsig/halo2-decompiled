/* port/graphics/graphics_shader_fixed.c: the backend's shaders that no draw's shape changes: the pair
   that fills with one colour, and two compute shaders that work on a target's words in a buffer. */

#define _GNU_SOURCE

#include "graphics_shader_internal.h"
#include "graphics_target.h"

/* ---- one colour ---- */

/* a variable of the interface at a location */
static uint32_t port_fixed_variable(struct port_spirv *s, uint32_t type, uint32_t storage, uint32_t location)
{
	uint32_t id = port_declare(s, type, storage);
	PORT_OP(s, &s->notes, OP_DECORATE, id, DECORATION_LOCATION, location);
	return id;
}

/* the function's first words, and its last with the whole module */
static void port_fixed_begin(struct port_spirv *s, uint32_t function)
{
	PORT_OP(s, &s->code, OP_FUNCTION, s->t_void, function, 0, s->t_function);
	PORT_OP(s, &s->code, OP_LABEL, port_new_id(s));
}

static uint32_t *port_fixed_end(struct port_spirv *s, size_t *count)
{
	PORT_OP(s, &s->code, OP_RETURN);
	PORT_OP(s, &s->code, OP_FUNCTION_END);
	return port_spirv_finish(s, count);
}

/* input 0, the place, already where the device puts the window (port_vk_clear_corners), to the
   position; input 1, the colour, to output 0, not weighed by depth */
uint32_t *port_shader_fill_vertex(size_t *count)
{
	struct port_spirv s;
	uint32_t place, color, position, passed, function;
	port_spirv_start(&s);
	place = port_fixed_variable(&s, s.p_in_vec4, STORAGE_INPUT, 0);
	color = port_fixed_variable(&s, s.p_in_vec4, STORAGE_INPUT, 1);
	position = port_declare(&s, s.p_out_vec4, STORAGE_OUTPUT);
	PORT_OP(&s, &s.notes, OP_DECORATE, position, DECORATION_BUILT_IN, BUILT_IN_POSITION);
	passed = port_fixed_variable(&s, s.p_out_vec4, STORAGE_OUTPUT, 0);
	PORT_OP(&s, &s.notes, OP_DECORATE, passed, DECORATION_NO_PERSPECTIVE);
	function = port_new_id(&s);
	port_spirv_head(&s, SHADER_VERTEX, function, (uint32_t const[]){ place, color, position, passed }, 4);
	port_fixed_begin(&s, function);
	PORT_OP(&s, &s.code, OP_STORE, position, port_load(&s, s.t_vec4, place));
	PORT_OP(&s, &s.code, OP_STORE, passed, port_load(&s, s.t_vec4, color));
	return port_fixed_end(&s, count);
}

/* the colour, each part less PORT_RASTER_NUDGE as every shader's is */
uint32_t *port_shader_fill_fragment(size_t *count)
{
	struct port_spirv s;
	uint32_t color, output, function, nudge, nudges;
	port_spirv_start(&s);
	color = port_fixed_variable(&s, s.p_in_vec4, STORAGE_INPUT, 0);
	PORT_OP(&s, &s.notes, OP_DECORATE, color, DECORATION_NO_PERSPECTIVE);
	output = port_fixed_variable(&s, s.p_out_vec4, STORAGE_OUTPUT, 0);
	nudge = port_const_f(&s, PORT_RASTER_NUDGE);
	nudges = port_new_id(&s);
	PORT_OP(&s, &s.globals, OP_CONSTANT_COMPOSITE, s.t_vec4, nudges, nudge, nudge, nudge, nudge);
	function = port_new_id(&s);
	port_spirv_head(&s, SHADER_FRAGMENT, function, (uint32_t const[]){ color, output }, 2);
	PORT_OP(&s, &s.head, OP_MODE, function, 7);                          /* the window's origin at its upper left */
	port_fixed_begin(&s, function);
	PORT_OP(&s, &s.code, OP_STORE, output, port_texel_binary(&s, OP_FSUB, port_load(&s, s.t_vec4, color), nudges));
	return port_fixed_end(&s, count);
}

/* ---- the words of a buffer ----

   Both compute shaders have one storage buffer of 32-bit words (set 0, binding 0) and three push
   constants, and work on PORT_SHADER_WORDS_GROUP words a group. */

struct port_compute
{
	struct port_spirv s;
	uint32_t function, buffer, p_word;
	uint32_t word;                       /* the number of the word this step is for */
	uint32_t pushed[3];
};

/* the module up to the first step: the buffer, the invocation's number and the push constants declared and read */
static void port_compute_begin(struct port_compute *c)
{
	struct port_spirv *s = &c->s;
	uint32_t t_numbers = port_new_id(s), p_numbers = port_new_id(s), t_words = port_new_id(s), t_block = port_new_id(s);
	uint32_t p_block = port_new_id(s), t_push = port_new_id(s), p_push = port_new_id(s), p_pushed = port_new_id(s);
	uint32_t numbers, push, vector, k;
	c->p_word = port_new_id(s);
	PORT_OP(s, &s->globals, OP_VECTOR, t_numbers, s->t_int, 3);
	PORT_OP(s, &s->globals, OP_POINTER, p_numbers, STORAGE_INPUT, t_numbers);
	PORT_OP(s, &s->globals, OP_RUNTIME_ARRAY, t_words, s->t_int);
	PORT_OP(s, &s->notes, OP_DECORATE, t_words, DECORATION_ARRAY_STRIDE, 4);
	PORT_OP(s, &s->globals, OP_STRUCT, t_block, t_words);
	PORT_OP(s, &s->notes, OP_DECORATE, t_block, DECORATION_BUFFER_BLOCK);
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_block, 0, DECORATION_OFFSET, 0);
	PORT_OP(s, &s->globals, OP_POINTER, p_block, STORAGE_UNIFORM, t_block);
	PORT_OP(s, &s->globals, OP_POINTER, c->p_word, STORAGE_UNIFORM, s->t_int);
	PORT_OP(s, &s->globals, OP_STRUCT, t_push, s->t_int, s->t_int, s->t_int);
	PORT_OP(s, &s->notes, OP_DECORATE, t_push, DECORATION_BLOCK);
	for (k = 0; k < 3; k++)
		PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_push, k, DECORATION_OFFSET, 4 * k);
	PORT_OP(s, &s->globals, OP_POINTER, p_push, STORAGE_PUSH, t_push);
	PORT_OP(s, &s->globals, OP_POINTER, p_pushed, STORAGE_PUSH, s->t_int);
	numbers = port_declare(s, p_numbers, STORAGE_INPUT);
	PORT_OP(s, &s->notes, OP_DECORATE, numbers, DECORATION_BUILT_IN, BUILT_IN_INVOCATION);
	c->buffer = port_declare(s, p_block, STORAGE_UNIFORM);
	PORT_OP(s, &s->notes, OP_DECORATE, c->buffer, DECORATION_SET, 0);
	PORT_OP(s, &s->notes, OP_DECORATE, c->buffer, DECORATION_BINDING, 0);
	push = port_declare(s, p_push, STORAGE_PUSH);
	c->function = port_new_id(s);
	port_spirv_head(s, SHADER_COMPUTE, c->function, &numbers, 1);
	PORT_OP(s, &s->head, OP_MODE, c->function, 17, PORT_SHADER_WORDS_GROUP, 1, 1);   /* LocalSize */
	port_fixed_begin(s, c->function);
	vector = port_load(s, t_numbers, numbers);
	c->word = port_new_id(s);
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, c->word, vector, 0);
	for (k = 0; k < 3; k++)
	{
		uint32_t pointer = port_new_id(s);
		PORT_OP(s, &s->code, OP_ACCESS, p_pushed, pointer, push, port_const_index(s, (int)k));
		c->pushed[k] = port_load(s, s->t_int, pointer);
	}
}

/* a pointer to a word of the buffer */
static uint32_t port_compute_at(struct port_compute *c, uint32_t number)
{
	struct port_spirv *s = &c->s;
	uint32_t pointer = port_new_id(s);
	PORT_OP(s, &s->code, OP_ACCESS, c->p_word, pointer, c->buffer, port_const_index(s, 0), number);
	return pointer;
}

/* bits of a word, moved down: (word >> by) & mask */
static uint32_t port_compute_bits(struct port_spirv *s, uint32_t word, uint32_t by, uint32_t mask)
{
	return port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, word, by), mask);
}

/* a depth buffer's float (its 32 bits) as the 24-bit depth port_vulkan_depth_word gives: the float is
   the depth times 2 to the power -24 (PORT_DEPTH_STEP). 0 for no more than zero and for no number, the
   largest for 1 and above, else (m + h) >> n, with m the float's 24-bit mantissa, n 126 less its
   exponent (0 where that is more than 24) and h the rounding's half, 2 to the power n - 1 (nothing
   where n is 0: a depth's own float has no bit below its step, so it comes back whole) */
static uint32_t port_compute_depth_of_float(struct port_spirv *s, uint32_t bits)
{
	uint32_t const zero = port_const_index(s, 0), one = port_const_index(s, 1);
	uint32_t exponent = port_compute_bits(s, bits, port_const_index(s, 23), port_const_i(s, 0xff));
	uint32_t mantissa = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_BITWISE_AND, bits, port_const_i(s, 0x7fffff)), port_const_i(s, 0x800000));
	uint32_t by = port_binary_int(s, OP_ISUB, port_const_i(s, 126), exponent);
	uint32_t near = port_relation(s, OP_ULESSEQUAL, by, port_const_index(s, 24));
	uint32_t half, depth, nothing;
	/* (a shift by 32 or more has no result to rely on) */
	by = port_select_int(s, near, by, port_const_index(s, 31));
	half = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, one, by), one);
	depth = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, port_binary_int(s, OP_IADD, mantissa, half), by);
	depth = port_select_int(s, near, depth, zero);
	depth = port_select_int(s, port_relation(s, OP_UGREATEREQUAL, exponent, port_const_i(s, 127)),
		port_const_i(s, PORT_DEPTH_MAX), depth);
	/* (as a number without a sign, one below zero is above infinity's bits) */
	nothing = port_binary_bool(s, OP_OR, port_relation(s, OP_IEQUAL, bits, zero),
		port_relation(s, OP_UGREATER, bits, port_const_i(s, 0x7f800000)));
	return port_select_int(s, nothing, zero, depth);
}

/* A depth buffer's words from its image's two parts. The buffer holds the depths first, a word a pixel,
   then the stencils, a byte a pixel; push constant 0: the word the result starts at, 1: the PORT_WORDS_
   bits, 2: the number of pixels, where the stencils start. Pixel i's word goes to the start's word + i:
   the depth in the upper 24 bits, the stencil in the low 8; with PORT_WORDS_RAW the depth alone, as a
   float's bits (a shadow map's image); with PORT_WORDS_OVER a float held is one over the word, and the step
   over it is the word's fraction. The group's last steps past the last pixel read and write the
   buffer's padding */
uint32_t *port_shader_depth_words(size_t *count)
{
	struct port_compute c;
	struct port_spirv *s = &c.s;
	uint32_t zero, three, bits, over, stencils, stencil, floating, raw, depth, word, number;
	port_spirv_start(s);
	port_compute_begin(&c);
	zero = port_const_index(s, 0);
	three = port_const_index(s, 3);
	bits = port_load(s, s->t_int, port_compute_at(&c, c.word));
	over = port_relation(s, OP_INOTEQUAL,
		port_binary_int(s, OP_BITWISE_AND, c.pushed[1], port_const_index(s, PORT_WORDS_OVER)), zero);
	bits = port_select_int(s, over, port_unary(s, OP_BITCAST, s->t_int, port_uncontracted(s, port_binary(s, OP_FDIV,
		s->t_float, port_const_f(s, PORT_DEPTH_STEP), port_unary(s, OP_BITCAST, s->t_float, bits)))), bits);
	/* byte i & 3 of the stencils' word i / 4 */
	stencils = port_load(s, s->t_int, port_compute_at(&c, port_binary_int(s, OP_IADD, c.pushed[2],
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, c.word, port_const_index(s, 2)))));
	stencil = port_compute_bits(s, stencils, port_binary_int(s, OP_SHIFT_LEFT_LOGICAL,
		port_binary_int(s, OP_BITWISE_AND, c.word, three), three), port_const_i(s, 0xff));
	floating = port_relation(s, OP_INOTEQUAL,
		port_binary_int(s, OP_BITWISE_AND, c.pushed[1], port_const_index(s, PORT_WORDS_FLOAT)), zero);
	raw = port_relation(s, OP_INOTEQUAL,
		port_binary_int(s, OP_BITWISE_AND, c.pushed[1], port_const_index(s, PORT_WORDS_RAW)), zero);
	depth = port_select_int(s, floating, port_compute_depth_of_float(s, bits),
		port_binary_int(s, OP_BITWISE_AND, bits, port_const_i(s, PORT_DEPTH_MAX)));
	word = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, depth, port_const_index(s, 8)), stencil);
	number = port_unary(s, OP_BITCAST, s->t_int, port_unary(s, OP_CONVERT_S_TO_F, s->t_float, depth));
	PORT_OP(s, &s->code, OP_STORE, port_compute_at(&c, port_binary_int(s, OP_IADD, c.pushed[0], c.word)),
		port_select_int(s, raw, number, word));
	return port_fixed_end(s, count);
}

/* A swizzled target's words put in the other order. Push constant 0: the word the result starts at, 1: the
   word the input starts at, 2: the width's bits, the shorter side's bits (from bit 8), and from bit 16
   1 for the way from the memory's order to rows. Bit b of a column goes to bit 2 b of the place while
   both sides have such a bit, and a row's to the one above it; the longer side's further bits follow in
   turn (port_swizzle's order) */
uint32_t *port_shader_pixel_order(size_t *count)
{
	struct port_compute c;
	struct port_spirv *s = &c.s;
	uint32_t zero, one, all, wide, shared, back, column, row, place, from, to;
	int b;
	port_spirv_start(s);
	port_compute_begin(&c);
	zero = port_const_index(s, 0);
	one = port_const_index(s, 1);
	all = port_const_index(s, 31);
	wide = port_binary_int(s, OP_BITWISE_AND, c.pushed[2], all);
	shared = port_compute_bits(s, c.pushed[2], port_const_index(s, 8), all);
	back = port_relation(s, OP_INOTEQUAL,
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, c.pushed[2], port_const_index(s, 16)), zero);
	column = port_binary_int(s, OP_BITWISE_AND, c.word,
		port_binary_int(s, OP_ISUB, port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, one, wide), one));
	row = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, c.word, wide);
	place = zero;
	for (b = 0; b < PORT_SHADER_SIDE_BITS; b++)
	{
		uint32_t const bit = port_const_index(s, b), both = port_relation(s, OP_ULESS, bit, shared);
		uint32_t const past = port_binary_int(s, OP_IADD, shared, bit);
		uint32_t const column_to = port_select_int(s, both, port_const_index(s, 2 * b), past);
		uint32_t const row_to = port_select_int(s, both, port_const_index(s, 2 * b + 1), past);
		place = port_binary_int(s, OP_BITWISE_OR, place,
			port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, port_compute_bits(s, column, bit, one), column_to));
		place = port_binary_int(s, OP_BITWISE_OR, place,
			port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, port_compute_bits(s, row, bit, one), row_to));
	}
	from = port_binary_int(s, OP_IADD, c.pushed[1], port_select_int(s, back, place, c.word));
	to = port_binary_int(s, OP_IADD, c.pushed[0], port_select_int(s, back, c.word, place));
	from = port_load(s, s->t_int, port_compute_at(&c, from));
	PORT_OP(s, &s->code, OP_STORE, port_compute_at(&c, to), from);
	return port_fixed_end(s, count);
}
