/* port/graphics/graphics_shader_fixed.c builds six Vulkan shaders that do not depend on a draw.
   The window's triangle and brightness lookup start at port_shader_window_vertex and port_shader_window_fragment.
   For a rectangle filled with one color, start at port_shader_fill_vertex and port_shader_fill_fragment.

   port_shader_begin and port_shader_end also open and close the entry functions of the draw shaders.
   Both compute shaders start with port_compute_begin. port_shader_depth_words packs depth and
   stencil values. port_shader_pixel_order converts pixels between rows and swizzled order. */

#define _GNU_SOURCE

#include "graphics_shader_internal.h"
#include "graphics_target.h"

/* ---- shader variables and entry functions ---- */

/* a variable of the interface at a location */
static uint32_t port_fixed_variable(struct port_spirv *s, uint32_t type, uint32_t storage, uint32_t location)
{
	uint32_t id = port_declare(s, type, storage);
	PORT_OP(s, &s->notes, OP_DECORATE, id, DECORATION_LOCATION, location);
	return id;
}

/* Begin the shader's entry function and open its first block. */
void port_shader_begin(struct port_spirv *s, uint32_t function)
{
	PORT_OP(s, &s->code, OP_FUNCTION, s->t_void, function, 0, s->t_function);
	PORT_OP(s, &s->code, OP_LABEL, port_new_id(s));
}

/* Close the entry function and return the complete module, or NULL on failure.
   On success write its length in words to *count. */
uint32_t *port_shader_end(struct port_spirv *s, size_t *count)
{
	PORT_OP(s, &s->code, OP_RETURN);
	PORT_OP(s, &s->code, OP_FUNCTION_END);
	return port_spirv_finish(s, count);
}

/* ---- one color ---- */

/* Builds the vertex shader that passes through the fill rectangle's position and color.
   port_vk_clear_corners already scales the position for the viewport.
   The color passes to the fragment shader without perspective correction. */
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
	port_shader_begin(&s, function);
	PORT_OP(&s, &s.code, OP_STORE, position, port_load(&s, s.t_vec4, place));
	PORT_OP(&s, &s.code, OP_STORE, passed, port_load(&s, s.t_vec4, color));
	return port_shader_end(&s, count);
}

/* Builds the fragment shader that writes the rectangle's fill color.
   It subtracts PORT_RASTER_NUDGE from each channel so a value halfway between
   two bytes rounds down, as in the software rasterizer. */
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
	port_shader_begin(&s, function);
	PORT_OP(&s, &s.code, OP_STORE, output, port_texel_binary(&s, OP_FSUB, port_load(&s, s.t_vec4, color), nudges));
	return port_shader_end(&s, count);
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

/* Declare the storage buffer and start the compute shader. Each invocation
   uses its x index as the word number and loads all three push constants. */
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
	port_shader_begin(s, c->function);
	vector = port_load(s, t_numbers, numbers);
	c->word = port_new_id(s);
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, c->word, vector, 0);
	for (k = 0; k < 3; k++)
	{
		uint32_t pointer = port_new_id(s);
		PORT_OP(s, &s->code, OP_ACCESS, p_pushed, pointer, push, port_const_int(s, (int)k));
		c->pushed[k] = port_load(s, s->t_int, pointer);
	}
}

/* a pointer to a word of the buffer */
static uint32_t port_compute_at(struct port_compute *c, uint32_t number)
{
	struct port_spirv *s = &c->s;
	uint32_t pointer = port_new_id(s);
	PORT_OP(s, &s->code, OP_ACCESS, c->p_word, pointer, c->buffer, port_const_int(s, 0), number);
	return pointer;
}

/* bits of a word, moved down: (word >> by) & mask */
static uint32_t port_compute_bits(struct port_spirv *s, uint32_t word, uint32_t by, uint32_t mask)
{
	return port_binary_int(s, OP_BITWISE_AND, port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, word, by), mask);
}

/* Recover the 24-bit depth from a float's bits, as port_vulkan_depth_word does.
   The stored fraction is depth * 2^-24. Nonpositive values and NaNs give zero.
   Values at least 1 give PORT_DEPTH_MAX.

   For a fraction between 0 and 1, shift the 24-bit mantissa right by
   126 minus the stored exponent. Add half a step before shifting to round
   to the nearest depth. A shift above 24 gives zero. */
static uint32_t port_compute_depth_of_float(struct port_spirv *s, uint32_t bits)
{
	uint32_t const zero = port_const_int(s, 0), one = port_const_int(s, 1);
	uint32_t exponent = port_compute_bits(s, bits, port_const_int(s, 23), port_const_bits(s, 0xff));
	uint32_t mantissa = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_BITWISE_AND, bits, port_const_bits(s, 0x7fffff)), port_const_bits(s, 0x800000));
	uint32_t by = port_binary_int(s, OP_ISUB, port_const_bits(s, 126), exponent);
	uint32_t shift_in_range = port_relation(s, OP_ULESSEQUAL, by, port_const_int(s, 24));
	uint32_t half, depth, negative_or_nan;
	/* (a shift by 32 or more has no result to rely on) */
	by = port_select_int(s, shift_in_range, by, port_const_int(s, 31));
	half = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, one, by), one);
	depth = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, port_binary_int(s, OP_IADD, mantissa, half), by);
	depth = port_select_int(s, shift_in_range, depth, zero);
	depth = port_select_int(s, port_relation(s, OP_UGREATEREQUAL, exponent, port_const_bits(s, 127)),
		port_const_bits(s, PORT_DEPTH_MAX), depth);
	/* Positive zero already gave a shift above 24. As unsigned words,
	   negative floats and all NaNs exceed the bits of positive infinity. */
	negative_or_nan = port_relation(s, OP_UGREATER, bits, port_const_bits(s, 0x7f800000));
	return port_select_int(s, negative_or_nan, zero, depth);
}

/* Emit a test for a PORT_WORDS_ flag in the second push constant. */
static inline uint32_t port_compute_has_flag(struct port_compute *c, int flag)
{
	struct port_spirv *s = &c->s;
	uint32_t bit = port_binary_int(s, OP_BITWISE_AND, c->pushed[1], port_const_int(s, flag));
	return port_relation(s, OP_INOTEQUAL, bit, port_const_int(s, 0));
}

/* Combine separate depth and stencil arrays into the game's pixel words.
   The buffer starts with one depth word per pixel, then one stencil byte per pixel.
   Push constants 0, 1 and 2 give the output word offset, PORT_WORDS_ flags and pixel count.
   The pixel count is also the word offset of the stencil array.

   PORT_WORDS_FLOAT selects floating-point depths. With PORT_WORDS_OVER, divide
   PORT_DEPTH_STEP by the stored reciprocal to recover the depth fraction. The
   result is a float, so PORT_WORDS_FLOAT has to be set too.
   Normally the high 24 bits hold depth and the low 8 hold stencil. PORT_WORDS_RAW
   writes the depth alone for a shadow map, as a float from 0 to PORT_DEPTH_MAX.
   Extra invocations in the last group use the buffer's padding. */
uint32_t *port_shader_depth_words(size_t *count)
{
	struct port_compute c;
	struct port_spirv *s = &c.s;
	uint32_t three, bits, over, stencils, stencil, floating, raw, depth, word, number;
	port_spirv_start(s);
	port_compute_begin(&c);
	three = port_const_int(s, 3);
	bits = port_load(s, s->t_int, port_compute_at(&c, c.word));
	over = port_compute_has_flag(&c, PORT_WORDS_OVER);
	bits = port_select_int(s, over, port_unary(s, OP_BITCAST, s->t_int, port_uncontracted(s, port_binary(s, OP_FDIV,
		s->t_float, port_const_f(s, PORT_DEPTH_STEP), port_unary(s, OP_BITCAST, s->t_float, bits)))), bits);
	/* byte i & 3 of the stencils' word i / 4 */
	stencils = port_load(s, s->t_int, port_compute_at(&c, port_binary_int(s, OP_IADD, c.pushed[2],
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, c.word, port_const_int(s, 2)))));
	stencil = port_compute_bits(s, stencils, port_binary_int(s, OP_SHIFT_LEFT_LOGICAL,
		port_binary_int(s, OP_BITWISE_AND, c.word, three), three), port_const_bits(s, 0xff));
	floating = port_compute_has_flag(&c, PORT_WORDS_FLOAT);
	raw = port_compute_has_flag(&c, PORT_WORDS_RAW);
	depth = port_select_int(s, floating, port_compute_depth_of_float(s, bits),
		port_binary_int(s, OP_BITWISE_AND, bits, port_const_bits(s, PORT_DEPTH_MAX)));
	word = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, depth, port_const_int(s, 8)), stencil);
	number = port_unary(s, OP_BITCAST, s->t_int, port_unary(s, OP_CONVERT_S_TO_F, s->t_float, depth));
	PORT_OP(s, &s->code, OP_STORE, port_compute_at(&c, port_binary_int(s, OP_IADD, c.pushed[0], c.word)),
		port_select_int(s, raw, number, word));
	return port_shader_end(s, count);
}

/* Convert between rows and swizzled order. Push constants 0 and 1 give the output
   and input offsets in words. Constant 2 packs log2(width) at bit 0 and
   log2(shorter side) at bit 8. Bit 16 selects swizzled to rows when set,
   rows to swizzled when clear.

   As in port_swizzle, interleave column and row bits, column first.
   Append the remaining bits of the longer side. */
uint32_t *port_shader_pixel_order(size_t *count)
{
	struct port_compute c;
	struct port_spirv *s = &c.s;
	uint32_t zero, one, field_mask, wide, shared, back, column, row, place, from, to;
	int b;
	port_spirv_start(s);
	port_compute_begin(&c);
	zero = port_const_int(s, 0);
	one = port_const_int(s, 1);
	field_mask = port_const_int(s, 31);
	wide = port_binary_int(s, OP_BITWISE_AND, c.pushed[2], field_mask);
	shared = port_compute_bits(s, c.pushed[2], port_const_int(s, 8), field_mask);
	back = port_relation(s, OP_INOTEQUAL,
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, c.pushed[2], port_const_int(s, 16)), zero);
	column = port_binary_int(s, OP_BITWISE_AND, c.word,
		port_binary_int(s, OP_ISUB, port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, one, wide), one));
	row = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, c.word, wide);
	place = zero;
	for (b = 0; b < PORT_SHADER_SIDE_BITS; b++)
	{
		uint32_t const bit = port_const_int(s, b), both = port_relation(s, OP_ULESS, bit, shared);
		uint32_t const past = port_binary_int(s, OP_IADD, shared, bit);
		uint32_t const column_to = port_select_int(s, both, port_const_int(s, 2 * b), past);
		uint32_t const row_to = port_select_int(s, both, port_const_int(s, 2 * b + 1), past);
		place = port_binary_int(s, OP_BITWISE_OR, place,
			port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, port_compute_bits(s, column, bit, one), column_to));
		place = port_binary_int(s, OP_BITWISE_OR, place,
			port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, port_compute_bits(s, row, bit, one), row_to));
	}
	from = port_binary_int(s, OP_IADD, c.pushed[1], port_select_int(s, back, place, c.word));
	to = port_binary_int(s, OP_IADD, c.pushed[0], port_select_int(s, back, c.word, place));
	from = port_load(s, s->t_int, port_compute_at(&c, from));
	PORT_OP(s, &s->code, OP_STORE, port_compute_at(&c, to), from);
	return port_shader_end(s, count);
}

/* ---- the window ----

   A single triangle covers the source image. Keep one pixel per texel
   here so even a nonlinear brightness curve precedes the window filter. */
uint32_t *port_shader_window_vertex(size_t *count)
{
	struct port_spirv s;
	port_spirv_start(&s);
	uint32_t corner = port_fixed_variable(&s, s.p_in_vec4, STORAGE_INPUT, 0);
	uint32_t position = port_declare(&s, s.p_out_vec4, STORAGE_OUTPUT);
	port_shader_position(&s, position);
	uint32_t function = port_new_id(&s);
	port_spirv_head(&s, SHADER_VERTEX, function, (uint32_t[]){ corner, position }, 2);
	port_shader_begin(&s, function);
	PORT_OP(&s, &s.code, OP_STORE, position, port_load(&s, s.t_vec4, corner));
	return port_shader_end(&s, count);
}

/* Binding 0 is the back buffer. Fetch by integer pixel position, without
   filtering. Binding 1 has one packed RGB word for each possible byte.
   Each channel chooses its own word. Alpha is always one. */
uint32_t *port_shader_window_fragment(size_t *count)
{
	struct port_spirv s;
	port_spirv_start(&s);
	uint32_t position = port_declare(&s, s.p_in_vec4, STORAGE_INPUT);
	PORT_OP(&s, &s.notes, OP_DECORATE, position, DECORATION_BUILT_IN, BUILT_IN_FRAG_COORD);
	uint32_t output = port_fixed_variable(&s, s.p_out_vec4, STORAGE_OUTPUT, 0);
	uint32_t pair = port_new_id(&s), image = port_new_id(&s), sampled = port_new_id(&s), texture = port_new_id(&s);
	PORT_OP(&s, &s.globals, OP_VECTOR, pair, s.t_int, 2);
	PORT_OP(&s, &s.globals, OP_IMAGE, image, s.t_float, 1, 0, 0, 0, 1, 0);
	PORT_OP(&s, &s.globals, OP_SAMPLED_IMAGE, sampled, image);
	PORT_OP(&s, &s.globals, OP_POINTER, texture, STORAGE_RESOURCE, sampled);
	uint32_t source = port_declare(&s, texture, STORAGE_RESOURCE);
	PORT_OP(&s, &s.notes, OP_DECORATE, source, DECORATION_SET, 0);
	PORT_OP(&s, &s.notes, OP_DECORATE, source, DECORATION_BINDING, 0);

	uint32_t words = port_new_id(&s), block = port_new_id(&s), table = port_new_id(&s), word = port_new_id(&s);
	PORT_OP(&s, &s.globals, OP_ARRAY, words, s.t_int, port_const_int(&s, 256));
	PORT_OP(&s, &s.notes, OP_DECORATE, words, DECORATION_ARRAY_STRIDE, 4);
	PORT_OP(&s, &s.globals, OP_STRUCT, block, words);
	PORT_OP(&s, &s.notes, OP_DECORATE, block, DECORATION_BUFFER_BLOCK);
	PORT_OP(&s, &s.notes, OP_MEMBER_DECORATE, block, 0, DECORATION_OFFSET, 0);
	PORT_OP(&s, &s.notes, OP_MEMBER_DECORATE, block, 0, DECORATION_NON_WRITABLE);
	PORT_OP(&s, &s.globals, OP_POINTER, table, STORAGE_UNIFORM, block);
	PORT_OP(&s, &s.globals, OP_POINTER, word, STORAGE_UNIFORM, s.t_int);
	uint32_t curve = port_declare(&s, table, STORAGE_UNIFORM);
	PORT_OP(&s, &s.notes, OP_DECORATE, curve, DECORATION_SET, 0);
	PORT_OP(&s, &s.notes, OP_DECORATE, curve, DECORATION_BINDING, 1);

	uint32_t function = port_new_id(&s);
	port_spirv_head(&s, SHADER_FRAGMENT, function, (uint32_t[]){ position, output }, 2);
	PORT_OP(&s, &s.head, OP_MODE, function, 7);   /* origin at the upper left */
	port_shader_begin(&s, function);
	uint32_t point = port_load(&s, s.t_vec4, position), xy = port_new_id(&s);
	uint32_t zero = port_const_int(&s, 0), pixel = port_new_id(&s), rgb[3], result = port_new_id(&s);
	uint32_t read = port_unary(&s, OP_IMAGE_OF, image, port_load(&s, sampled, source));
	PORT_OP(&s, &s.code, OP_CONSTRUCT, pair, xy,
		port_unary(&s, OP_CONVERT_F_TO_S, s.t_int, port_extract(&s, point, 0)),
		port_unary(&s, OP_CONVERT_F_TO_S, s.t_int, port_extract(&s, point, 1)));
	PORT_OP(&s, &s.code, OP_IMAGE_FETCH, s.t_vec4, pixel, read, xy, 2, zero);
	for (int c = 0; c < 3; c++)
	{
		uint32_t scaled = port_mul(&s, port_extract(&s, pixel, c), port_const_f(&s, 255));
		uint32_t index = port_unary(&s, OP_CONVERT_F_TO_S, s.t_int, port_add(&s, scaled, port_const_f(&s, 0.5f)));
		uint32_t entry = port_new_id(&s);
		PORT_OP(&s, &s.code, OP_ACCESS, word, entry, curve, zero, index);
		uint32_t byte = port_compute_bits(&s, port_load(&s, s.t_int, entry), port_const_int(&s, 8 * c),
			port_const_int(&s, 255));
		rgb[c] = port_mul(&s, port_unary(&s, OP_CONVERT_S_TO_F, s.t_float, byte), port_const_f(&s, 1.0f / 255));
	}
	PORT_OP(&s, &s.code, OP_CONSTRUCT, s.t_vec4, result, rgb[0], rgb[1], rgb[2], port_const_f(&s, 1));
	PORT_OP(&s, &s.code, OP_STORE, output, result);
	return port_shader_end(&s, count);
}
