/* port/graphics/graphics_shader.c: the SPIR-V shaders of the Vulkan backend's pixel stage (no game name of
   its own), written as words by the port itself from the public SPIR-V specification (version 1.0, the Shader
   capability, the GLSL450 extended instructions every Vulkan device takes). The vertex shader passes a corner
   on; each fragment shader is made from one pixel program's shape (graphics_pixel.c reads the same words in
   software): its texture modes, the register combiners' inputs and outputs, the final combiner, the alpha
   test's compare function and the depth mode. The program's constants, the final combiner's, the fog colour,
   each stage's texture size, filters, address modes and border colour, the alpha test's reference, the depth
   clip planes and the blend colour are not part of the shape: they come from a uniform buffer per draw, so the
   game's materials share shaders.

   A texture's texels are fetched whole and the shader filters, addresses and gives the border colour itself, as
   graphics_pixel.c's port_sample does; the shader weighs the pixel's
   colours and coordinates itself from the triangle's three corners (the
   corners' buffer), as graphics_raster.c does (with no 64-bit floats: the
   edges in pairs of 32-bit integers, which every card has); and where the host device reads its colour
   attachment in the order the pixels are drawn, a shape that blends
   reads the target's pixel and blends itself, as port_pixel_finish does.

   The arithmetic is graphics_pixel.c's, step for step and in single
   precision, so the backend draws what the software pixel stage draws
   (the check, HALO2_PORT_GRAPHICS_CHECK, compares the two): each
   register is four scalars, red, green, blue and alpha. Where the
   triangle goes into the depth, the level of detail is worked out at the
   pixel from the triangle's planes (graphics_pixel.c's
   port_pixel_lods_at and its own base 2 logarithm), every step kept
   apart (NoContraction) so the two paths choose the same level; that
   work is behind a branch, so a triangle whose corners share one w (the
   text, the screen rectangles) does none of it. A cube map is read as
   six flat layers: the shader chooses the face and the place on it with
   graphics_lod.h's steps, the software path's own, and reads that layer
   with its edges clamped, at the level of detail the same file's steps
   give for a place worked out at the pixel (the dot-product reads too).

   Each instruction is its word count and operation code in one word, then
   its operands; ids are handed out as they are needed, and the
   declarations (types, constants, variables) are gathered apart from the
   function's code and put before it at the end. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics.h"

/* ---- the words ---- */

struct port_words
{
	uint32_t *words;
	size_t count, room;
};

/* the small integer constants kept by value (the uniform block's
   vectors, PORT_U_VECTORS, are fewer) */
#define PORT_U_VECTORS_ROOM 64

struct port_spirv
{
	struct port_words head, notes, globals, code;
	uint32_t next;                 /* the next id */
	int failed;
	/* ids made once */
	uint32_t glsl, t_void, t_function, t_float, t_vec2, t_vec3, t_vec4, t_bool, t_int;
	uint32_t p_in_vec4, p_out_vec4, p_out_float, p_uniform_vec4, p_in_vec4_builtin;
	/* constants: their bits and ids */
	uint32_t constant_bits[176], constant_ids[176];
	int constants;
	int reciprocal;                /* the host device's quotients made a step off at times (port_card_over; a test's) */
	int steps;                     /* the host device's quotient is not the nearest one: port_over corrects it */
	uint32_t int_ids[PORT_U_VECTORS_ROOM];
	/* other integer constants: their values and ids */
	uint32_t int_values[48], int_value_ids[48];
	int ints;
	uint32_t true_id;
	uint32_t t_int_pair;           /* a structure of two 32-bit integers (a wide product), made when first needed */
	int input_attachment;          /* the module reads an input attachment (its capability) */
	int first_lane;                /* the module reads a value of its subgroup's first lane (SPIR-V
	                                  1.3 and its two capabilities) */
};

/* room for n words more; 0 with no memory */
static __attribute__((noinline)) int port_more(struct port_spirv *s, struct port_words *w, size_t n)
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

static void port_put(struct port_spirv *s, struct port_words *w, uint32_t word)
{
	if (w->count == w->room && !port_more(s, w, 1))
		return;
	w->words[w->count++] = word;
}

/* an instruction: its operation and operands (the word count is put first).
   A level's shaders are some millions of words, written while the game
   waits */
static inline void port_op(struct port_spirv *s, struct port_words *w, uint32_t code, int n, uint32_t const *operands)
{
	uint32_t *to;
	int i;
	if (w->room - w->count < (size_t)n + 1 && !port_more(s, w, (size_t)n + 1))
		return;
	to = w->words + w->count;
	to[0] = ((uint32_t)(n + 1) << 16) | code;
	for (i = 0; i < n; i++)
		to[i + 1] = operands[i];
	w->count += (size_t)n + 1;
}

#define PORT_OP(s, w, code, ...) \
	do { uint32_t const port_operands_[] = { __VA_ARGS__ }; \
		port_op((s), (w), (code), (int)(sizeof(port_operands_) / sizeof(uint32_t)), port_operands_); } while (0)

static uint32_t port_id(struct port_spirv *s)
{
	return s->next++;
}

/* the operation codes used (the specification's numbers) */
enum
{
	OP_EXT_IMPORT = 11, OP_EXT = 12, OP_MEMORY_MODEL = 14, OP_ENTRY = 15, OP_MODE = 16, OP_CAPABILITY = 17,
	OP_VOID = 19, OP_BOOL = 20, OP_INT = 21, OP_FLOAT = 22, OP_VECTOR = 23, OP_IMAGE = 25, OP_SAMPLED_IMAGE = 27,
	OP_ARRAY = 28, OP_STRUCT = 30, OP_POINTER = 32, OP_FUNCTION_TYPE = 33, OP_TRUE = 41, OP_CONSTANT = 43,
	OP_FUNCTION = 54, OP_FUNCTION_END = 56, OP_VARIABLE = 59, OP_LOAD = 61, OP_STORE = 62, OP_ACCESS = 65,
	OP_DECORATE = 71, OP_MEMBER_DECORATE = 72, OP_CONSTRUCT = 80, OP_EXTRACT = 81, OP_CONSTANT_COMPOSITE = 44,
	OP_IMAGE_FETCH = 95, OP_IMAGE_OF = 100, OP_CONVERT_F_TO_S = 110, OP_FCONVERT = 115, OP_RUNTIME_ARRAY = 29,
	OP_CONVERT_S_TO_F = 111, OP_BITCAST = 124, OP_IADD = 128, OP_ISUB = 130, OP_SMOD = 139,
	OP_VECTOR_TIMES_SCALAR = 142, OP_SGREATEREQUAL = 175, OP_SLESS = 177, OP_SHIFT_RIGHT_LOGICAL = 194,
	OP_BITWISE_OR = 197, OP_BITWISE_AND = 199,
	OP_FNEGATE = 127, OP_FADD = 129, OP_FSUB = 131, OP_FMUL = 133, OP_FDIV = 136, OP_OR = 166, OP_AND = 167,
	OP_NOT = 168, OP_SELECT = 169, OP_FEQUAL = 180, OP_FNOTEQUAL = 182, OP_FLESS = 184, OP_FGREATER = 186,
	OP_FLESSEQUAL = 188, OP_FGREATEREQUAL = 190, OP_PHI = 245, OP_MERGE = 247, OP_LABEL = 248, OP_BRANCH = 249,
	OP_BRANCH_IF = 250, OP_KILL = 252, OP_RETURN = 253, OP_IMAGE_READ = 98,
	OP_IMUL = 132, OP_SDIV = 135, OP_SMUL_EXTENDED = 152, OP_BITWISE_XOR = 198, OP_IEQUAL = 170, OP_INOTEQUAL = 171, OP_UGREATER = 172, OP_SGREATER = 173, OP_ULESS = 176,
	OP_SHIFT_LEFT_LOGICAL = 196,
	OP_BROADCAST_FIRST = 338       /* OpGroupNonUniformBroadcastFirst */
};
/* the GLSL450 extended instructions used */
enum
{
	GLSL_ROUND_EVEN = 2, GLSL_FABS = 4, GLSL_FLOOR = 8, GLSL_SQRT = 31, GLSL_FMIN = 37, GLSL_FMAX = 40, GLSL_FCLAMP = 43, GLSL_SCLAMP = 45,
	GLSL_FIND_UMSB = 75
};

static void port_spirv_start(struct port_spirv *s)
{
	memset(s, 0, sizeof(*s));
	s->next = 1;
	s->glsl = port_id(s);
	s->t_void = port_id(s);
	s->t_function = port_id(s);
	s->t_float = port_id(s);
	s->t_vec2 = port_id(s);
	s->t_vec3 = port_id(s);
	s->t_vec4 = port_id(s);
	s->t_bool = port_id(s);
	s->t_int = port_id(s);
	s->p_in_vec4 = port_id(s);
	s->p_out_vec4 = port_id(s);
	s->p_out_float = port_id(s);
	s->p_uniform_vec4 = port_id(s);
	PORT_OP(s, &s->globals, OP_VOID, s->t_void);
	PORT_OP(s, &s->globals, OP_FUNCTION_TYPE, s->t_function, s->t_void);
	PORT_OP(s, &s->globals, OP_FLOAT, s->t_float, 32);
	PORT_OP(s, &s->globals, OP_VECTOR, s->t_vec2, s->t_float, 2);
	PORT_OP(s, &s->globals, OP_VECTOR, s->t_vec3, s->t_float, 3);
	PORT_OP(s, &s->globals, OP_VECTOR, s->t_vec4, s->t_float, 4);
	PORT_OP(s, &s->globals, OP_BOOL, s->t_bool);
	PORT_OP(s, &s->globals, OP_INT, s->t_int, 32, 1);
	PORT_OP(s, &s->globals, OP_POINTER, s->p_in_vec4, 1, s->t_vec4);       /* Input */
	PORT_OP(s, &s->globals, OP_POINTER, s->p_out_vec4, 3, s->t_vec4);      /* Output */
	PORT_OP(s, &s->globals, OP_POINTER, s->p_out_float, 3, s->t_float);
	PORT_OP(s, &s->globals, OP_POINTER, s->p_uniform_vec4, 2, s->t_vec4);  /* Uniform */
}

/* a float constant (made once) */
static uint32_t port_f(struct port_spirv *s, float value)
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
	s->constant_ids[s->constants] = port_id(s);
	PORT_OP(s, &s->globals, OP_CONSTANT, s->t_float, s->constant_ids[s->constants], bits);
	return s->constant_ids[s->constants++];
}

static uint32_t port_int(struct port_spirv *s, uint32_t value);

/* a 32-bit signed integer constant from 0 to PORT_U_VECTORS_ROOM - 1 (the
   uniform block's vectors among them) */
static uint32_t port_i(struct port_spirv *s, int value)
{
	if (value < 0 || value >= PORT_U_VECTORS_ROOM)
		return port_int(s, (uint32_t)value);
	if (!s->int_ids[value])
	{
		s->int_ids[value] = port_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT, s->t_int, s->int_ids[value], (uint32_t)value);
	}
	return s->int_ids[value];
}

/* any other 32-bit signed integer constant (made once; at most 32) */
static uint32_t port_int(struct port_spirv *s, uint32_t value)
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
	s->int_value_ids[s->ints] = port_id(s);
	PORT_OP(s, &s->globals, OP_CONSTANT, s->t_int, s->int_value_ids[s->ints], value);
	return s->int_value_ids[s->ints++];
}

/* an operation of one operand */
static uint32_t port_un(struct port_spirv *s, uint32_t code, uint32_t type, uint32_t a)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, code, type, id, a);
	return id;
}

static uint32_t port_bin(struct port_spirv *s, uint32_t code, uint32_t type, uint32_t a, uint32_t b)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, code, type, id, a, b);
	return id;
}

/* a result no later step may be joined with (decoration 42,
   NoContraction): the host device's compiler then does each multiply and
   add as written. Every sum, difference, product and quotient of the shaders
   is marked: with the combiners' left to it, a compiler took
   A x B + (1 - A) x C in another order, and about one pixel in a million
   came out a step from the software path's (combine_test.cpp) */
static uint32_t port_exact(struct port_spirv *s, uint32_t id)
{
	PORT_OP(s, &s->notes, OP_DECORATE, id, 42);
	return id;
}

static uint32_t port_add(struct port_spirv *s, uint32_t a, uint32_t b) { return port_exact(s, port_bin(s, OP_FADD, s->t_float, a, b)); }
static uint32_t port_sub(struct port_spirv *s, uint32_t a, uint32_t b) { return port_exact(s, port_bin(s, OP_FSUB, s->t_float, a, b)); }
static uint32_t port_mul(struct port_spirv *s, uint32_t a, uint32_t b) { return port_exact(s, port_bin(s, OP_FMUL, s->t_float, a, b)); }

/* one over a number, by the card's own division (port_over is the exact
   one). The interface lets a card round a division up to two and a half
   steps of the last place away from the true quotient. The software driver
   divides exactly, so by itself it shows nothing of that. With
   s->reciprocal (HALO2_PORT_VULKAN_DIVISION, for tests, below) the
   quotient is made a step of the last place too large for the divisors
   whose lowest bit is set, as a card's own reciprocal is off at times, and
   the software driver then draws what such a card draws */
static uint32_t port_card_over(struct port_spirv *s, uint32_t b)
{
	uint32_t over = port_exact(s, port_bin(s, OP_FDIV, s->t_float, port_f(s, 1.0f), b));
	if (!s->reciprocal)
		return over;
	return port_un(s, OP_BITCAST, s->t_float, port_bin(s, OP_IADD, s->t_int, port_un(s, OP_BITCAST, s->t_int, over),
		port_bin(s, OP_BITWISE_AND, s->t_int, port_un(s, OP_BITCAST, s->t_int, b), port_i(s, 1))));
}
static uint32_t port_cmp(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b) { return port_bin(s, code, s->t_bool, a, b); }

static uint32_t port_neg(struct port_spirv *s, uint32_t a)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, OP_FNEGATE, s->t_float, id, a);
	return id;
}

static uint32_t port_select(struct port_spirv *s, uint32_t condition, uint32_t a, uint32_t b)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, OP_SELECT, s->t_float, id, condition, a, b);
	return id;
}

static uint32_t port_ext1(struct port_spirv *s, uint32_t which, uint32_t a)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, OP_EXT, s->t_float, id, s->glsl, which, a);
	return id;
}

static uint32_t port_ext3(struct port_spirv *s, uint32_t which, uint32_t a, uint32_t b, uint32_t c)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, OP_EXT, s->t_float, id, s->glsl, which, a, b, c);
	return id;
}

/* within low and high, as graphics_plan.h's port_clamp (a value below
   low gives low, above high gives high) */
static uint32_t port_clampf(struct port_spirv *s, uint32_t a, float low, float high)
{
	return port_ext3(s, GLSL_FCLAMP, a, port_f(s, low), port_f(s, high));
}

static uint32_t port_extract(struct port_spirv *s, uint32_t vector, int part)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_float, id, vector, (uint32_t)part);
	return id;
}

static uint32_t port_load(struct port_spirv *s, uint32_t type, uint32_t pointer)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, OP_LOAD, type, id, pointer);
	return id;
}

/* a variable: its pointer type and storage class (in the declarations) */
static uint32_t port_variable(struct port_spirv *s, uint32_t pointer_type, uint32_t storage)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->globals, OP_VARIABLE, pointer_type, id, storage);
	return id;
}

/* the words in order, the bound in the header; NULL when out of memory */
static uint32_t *port_spirv_finish(struct port_spirv *s, size_t *count)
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
static void port_spirv_head(struct port_spirv *s, uint32_t model, uint32_t function, uint32_t const *interface, int n)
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
	port_put(s, &s->head, ((uint32_t)(5 + n) << 16) | OP_ENTRY);
	port_put(s, &s->head, model);
	port_put(s, &s->head, function);
	port_put(s, &s->head, 0x6e69616du);                                  /* "main" */
	port_put(s, &s->head, 0);
	for (i = 0; i < n; i++)
		port_put(s, &s->head, interface[i]);
}

/* ---- the vertex shader ---- */

/* what the vertex shader passes on, by row: row 0 the place (already
   given the way the device puts the window: graphics_vulkan.c), rows 1
   to 6 the colour, the specular colour and the four texture coordinates,
   row 7 the triangle's level of detail on the four stages and rows 8 and
   9 its depth plane or its plane of 1/w, with the triangle's first float
   in the buffer, its flag and one over its area (flat), row 10
   the fog factor in its first part (then one over the corner's
   w and its x and y as the software path takes them), rows 11 to 22 its
   planes of each coordinate over w on the four stages (flat;
   port_lod_planes's numbers in order), row 23 the window z's
   plane with the depth on z (flat: port_triangle_z_plane's first three
   numbers); rows 1 to 23 are the fragment shader's inputs 0 to 22.
   The shader reads the rows from the corners' buffer
   (graphics.h's PORT_PIXEL_TRIANGLE_FLOATS): the place, the colours, the
   coordinates and the fog row from its corner, the rest from its
   triangle's record */
#define PORT_CORNER_VECTORS 24
/* what the fragment shader takes of them: all but the place */
#define PORT_FRAGMENT_INPUTS (PORT_CORNER_VECTORS - 1)
/* where row r lies: in the corner (0) or the record (1), and its first float there */
static int port_corner_row(int r, int *in_record)
{
	*in_record = !(r <= 6 || r == 10);
	if (r <= 6)
		return 4 * r;
	if (r == 10)
		return PORT_PIXEL_CORNER_FOG;
	return r <= 9 ? PORT_PIXEL_RECORD_LODS + 4 * (r - 7) : PORT_PIXEL_RECORD_LOD_PLANES + 4 * (r - 11);
}
typedef char port_check_corner_rows[PORT_PIXEL_RECORD_PLANE == 4 && PORT_PIXEL_RECORD_LOD_PLANES == 12 &&
	PORT_PIXEL_RECORD_Z_PLANE == PORT_PIXEL_RECORD_LOD_PLANES + 48 && PORT_PIXEL_CORNER_FOG == 28 &&
	PORT_PIXEL_CORNER_X == 30 && PORT_PIXEL_CORNER_Y == 31 ? 1 : -1];
/* Every device passes 64 parts from one shader to the next; the rows are 92.
   A device that has no more than it must (port_shader_few_parts) gets the
   colours, the coordinates and the fog row, 28 parts, and in the place of the
   flat rows one whole number: the vector in the corners' buffer where the
   triangle's record begins, from which the fragment shader reads those rows
   itself. The numbers are the same either way */
static int port_shader_few;
void port_shader_few_parts(int few)
{
	port_shader_few = few;
}
/* the location of that number: the first flat row's */
#define PORT_FEW_LOCATION 6
typedef char port_check_record_vectors[PORT_PIXEL_RECORD % 4 == 0 && PORT_PIXEL_RECORD_LODS % 4 == 0 &&
	PORT_PIXEL_RECORD_LOD_PLANES % 4 == 0 && PORT_PIXEL_TRIANGLE_FLOATS % 4 == 0 ? 1 : -1];

uint32_t *port_shader_vertex(size_t *count)
{
	struct port_spirv s;
	uint32_t outputs[PORT_CORNER_VECTORS], interface[PORT_CORNER_VECTORS + 2], function, i, n = 0, number = 0;
	uint32_t t_floats, t_block, p_block, p_float, p_in_int, corners, vertex_index;
	uint32_t index, triangle, which, start, corner, record;
	port_spirv_start(&s);
	for (i = 0; i < PORT_CORNER_VECTORS; i++)
	{
		outputs[i] = 0;
		if (port_shader_few && ((i >= 7 && i <= 9) || i >= 11))
			continue;
		outputs[i] = port_variable(&s, s.p_out_vec4, 3);
		interface[n++] = outputs[i];
		if (i == 0)
			PORT_OP(&s, &s.notes, OP_DECORATE, outputs[i], 11, 0);      /* BuiltIn Position */
		else
			PORT_OP(&s, &s.notes, OP_DECORATE, outputs[i], 30, i - 1);  /* Location */
		if ((i >= 7 && i <= 9) || i >= 11)
			PORT_OP(&s, &s.notes, OP_DECORATE, outputs[i], 14);         /* Flat */
	}
	if (port_shader_few)
	{
		uint32_t p_out_int = port_id(&s);
		PORT_OP(&s, &s.globals, OP_POINTER, p_out_int, 3, s.t_int);      /* Output */
		number = port_variable(&s, p_out_int, 3);
		PORT_OP(&s, &s.notes, OP_DECORATE, number, 30, PORT_FEW_LOCATION);
		PORT_OP(&s, &s.notes, OP_DECORATE, number, 14);                 /* Flat */
		interface[n++] = number;
	}
	/* the vertex's number (the draw's first vertex counted in: three a
	   triangle, from the triangle's number in the buffer, graphics_vulkan.c) */
	p_in_int = port_id(&s);
	PORT_OP(&s, &s.globals, OP_POINTER, p_in_int, 1, s.t_int);           /* Input */
	vertex_index = port_variable(&s, p_in_int, 1);
	PORT_OP(&s, &s.notes, OP_DECORATE, vertex_index, 11, 42);           /* BuiltIn VertexIndex */
	interface[n++] = vertex_index;
	/* the corners' buffer, as the fragment shader's: a block of floats,
	   read only, set 0, binding 5 */
	t_floats = port_id(&s);
	t_block = port_id(&s);
	p_block = port_id(&s);
	p_float = port_id(&s);
	PORT_OP(&s, &s.globals, OP_RUNTIME_ARRAY, t_floats, s.t_float);
	PORT_OP(&s, &s.notes, OP_DECORATE, t_floats, 6, 4);                 /* ArrayStride 4 */
	PORT_OP(&s, &s.globals, OP_STRUCT, t_block, t_floats);
	PORT_OP(&s, &s.notes, OP_DECORATE, t_block, 3);                     /* BufferBlock */
	PORT_OP(&s, &s.notes, OP_MEMBER_DECORATE, t_block, 0, 35, 0);       /* Offset 0 */
	PORT_OP(&s, &s.notes, OP_MEMBER_DECORATE, t_block, 0, 24);          /* NonWritable */
	PORT_OP(&s, &s.globals, OP_POINTER, p_block, 2, t_block);
	PORT_OP(&s, &s.globals, OP_POINTER, p_float, 2, s.t_float);
	corners = port_variable(&s, p_block, 2);
	PORT_OP(&s, &s.notes, OP_DECORATE, corners, 34, 0);                 /* DescriptorSet 0 */
	PORT_OP(&s, &s.notes, OP_DECORATE, corners, 33, 5);                 /* Binding 5 */
	function = port_id(&s);
	port_spirv_head(&s, 0, function, interface, (int)n);
	PORT_OP(&s, &s.code, OP_FUNCTION, s.t_void, function, 0, s.t_function);
	PORT_OP(&s, &s.code, OP_LABEL, port_id(&s));
	/* the triangle (the vertex's number over three), the corner (what is
	   left), and where each starts */
	index = port_load(&s, s.t_int, vertex_index);
	triangle = port_bin(&s, OP_SDIV, s.t_int, index, port_i(&s, 3));
	which = port_bin(&s, OP_ISUB, s.t_int, index, port_bin(&s, OP_IMUL, s.t_int, triangle, port_i(&s, 3)));
	start = port_bin(&s, OP_IMUL, s.t_int, triangle, port_int(&s, PORT_PIXEL_TRIANGLE_FLOATS));
	corner = port_bin(&s, OP_IADD, s.t_int, start, port_bin(&s, OP_IMUL, s.t_int, which, port_i(&s, PORT_PIXEL_CORNER_FLOATS)));
	record = port_bin(&s, OP_IADD, s.t_int, start, port_int(&s, PORT_PIXEL_RECORD));
	if (number)
		PORT_OP(&s, &s.code, OP_STORE, number, port_bin(&s, OP_SDIV, s.t_int, record, port_i(&s, 4)));
	for (i = 0; i < PORT_CORNER_VECTORS; i++)
	{
		int in_record, at = port_corner_row((int)i, &in_record), c;
		uint32_t part[4], vector;
		if (!outputs[i])
			continue;
		vector = port_id(&s);
		for (c = 0; c < 4; c++)
		{
			uint32_t pointer = port_id(&s);
			PORT_OP(&s, &s.code, OP_ACCESS, p_float, pointer, corners, port_i(&s, 0),
				port_bin(&s, OP_IADD, s.t_int, in_record ? record : corner, port_i(&s, at + c)));
			part[c] = port_load(&s, s.t_float, pointer);
		}
		PORT_OP(&s, &s.code, OP_CONSTRUCT, s.t_vec4, vector, part[0], part[1], part[2], part[3]);
		PORT_OP(&s, &s.code, OP_STORE, outputs[i], vector);
	}
	PORT_OP(&s, &s.code, OP_RETURN);
	PORT_OP(&s, &s.code, OP_FUNCTION_END);
	return port_spirv_finish(&s, count);
}

/* ---- the fragment shader ---- */

/* the uniform buffer's vectors (graphics_vulkan.c fills them per draw) */
enum
{
	PORT_U_C0 = 0,           /* 8: each stage's first constant */
	PORT_U_C1 = 8,           /* 8: its second */
	PORT_U_FINAL = 16,       /* 2: the final combiner's two */
	PORT_U_FOG = 18,         /* the fog colour, alpha 1 */
	PORT_U_BLEND = 19,       /* the blend colour (port_word_color's parts) */
	                         /* 20: not used (the texel reads make their coordinates texels
	                            themselves, PORT_U_TEXEL) */
	PORT_U_TESTS = 21,       /* the alpha test's reference (a byte), the depth clip planes, the depth offset on w */
	PORT_U_LOD = 22,         /* 8: each stage's eight numbers for its level of detail (port_stage_lod_numbers) */
	PORT_U_TEXEL = 30,       /* 12: each stage's three vectors for its texel reads (graphics_vulkan.c):
	                            level 0's width and height and the two address modes; the magnifying
	                            and minifying filters (1 linear), 1 for coordinates in texels (a linear
	                            texture), 1 for an image of bytes (a render target's own); the border
	                            colour */
	PORT_U_PUSH = 42,        /* 4: each stage's four numbers under texture mode 6 (its
	                            D3DTSS_BUMPENVMAT00, 01, 10 and 11); 46 and 47 are not used */
	PORT_U_DEPTH = 48,       /* each stage's volume depth at level 0, a part a stage (1 for others) */
	PORT_U_ADDRESS_W = 49,   /* each stage's third address mode (D3DTSS_ADDRESSW), a part a stage */
	PORT_U_DIVISOR = 50,     /* 4: each stage's divisors of an image of bytes' four channels (255
	                            for a render target's own; a texture's image of bytes its own: vulkan/texel_formats.h's
	                            port_vk_texture_divisors) */
	PORT_U_VECTORS = 54,     /* the block's vectors of floats */
	PORT_U_STIPPLE = 54      /* 8 more, of whole numbers: the stipple pattern's 32 rows, a bit a
	                            column, the lowest the first column's (vulkan/shaders.h's port_vk_stipple_of);
	                            in the block of a shape with key->stipple alone */
};
typedef char port_check_uniform_room[PORT_U_STIPPLE + 8 <= PORT_U_VECTORS_ROOM ? 1 : -1];

struct port_fragment
{
	struct port_spirv s;
	struct port_shader_key const *key;
	uint32_t uniform;            /* the uniform buffer's variable */
	uint32_t w;                  /* with the depth on w, one over the plane of 1/w at the pixel (port_over) */
	uint32_t samplers[PORT_TEXTURE_STAGES];
	uint32_t sampled_types[2];   /* a flat texture's, a cube map's (six flat layers) or a volume's (its
	                                slices as layers) */
	uint32_t image_types[2];     /* the images in them, which the texel reads fetch from */
	uint32_t four_sampled_types[2], four_image_types[2];   /* the same of images of fours: whole numbers */
	uint32_t t_ivec4;
	uint32_t p_uniform_int;      /* a pointer to a whole number of the uniform buffer (with key->stipple) */
	uint32_t t_ivec2, t_ivec3, t_bvec4, half4;   /* three types and a constant of the texel reads */
	uint32_t one4, zero4;        /* a texel that passes the shadow compare, and one that fails it */
	/* the read being made through the shadow compare: its
	   function (0 none: every other read) and the reference's id */
	DWORD shadow_function;
	uint32_t shadow_reference;
	/* the corners' buffer: the variable, a pointer to a
	   vector of four floats in it; and the corners' vectors
	   read in the block the code is in (port_corner_vector_ids), 0 for
	   one not read there */
	uint32_t corners, p_corner_vector;
	uint32_t corner_vectors[3][PORT_PIXEL_CORNER_FLOATS / 4];
	/* the target's colour image as an input attachment (with key->blend):
	   the variable and its type */
	uint32_t target, t_subpass;
	/* the depth buffer's depth part as an input attachment (with
	   key->depth_read): the variable */
	uint32_t depth_target;
	uint32_t lods[PORT_TEXTURE_STAGES];   /* the level of detail of each stage's read */
	/* each stage's four coordinates at the pixel and their changes across
	   one pixel in x and in y, from the triangle's planes, for the stages
	   a cube map or dot-product read needs (port_pixel_lods_at's point) */
	uint32_t point[PORT_TEXTURE_STAGES][3][4];
	uint32_t regs[16][4];
	/* the variables of the interface: the vertex shader's outputs (0: read
	   from the corners' buffer), the triangle's number in place of them, the
	   colour, the depth and the pixel's place; and the inputs' numbers */
	uint32_t inputs[PORT_FRAGMENT_INPUTS], number, output, depth_output, frag_coord;
	uint32_t loaded[PORT_FRAGMENT_INPUTS][4];
};

/* a number of the uniform buffer that the draw's key settles
   (struct port_shader_key's fixed): 1 and its value, else 0. The same
   numbers as vulkan/draw_sets.h's port_vk_pixel_uniforms writes, but that an
   address mode that is none of wrap, mirror and border reads as 3 (every
   such mode clamps) */
static int port_uniform_fixed(struct port_shader_key const *key, int index, int part, float *value)
{
	DWORD fixed;
	if (index >= PORT_U_TEXEL && index < PORT_U_TEXEL + 3 * PORT_TEXTURE_STAGES)
	{
		int row = (index - PORT_U_TEXEL) % 3;
		static DWORD const flags[4] = { PORT_FIXED_MAG_LINEAR, PORT_FIXED_MIN_LINEAR, PORT_FIXED_TEXELS, PORT_FIXED_BYTES };
		fixed = key->fixed[(index - PORT_U_TEXEL) / 3];
		if (!(fixed & PORT_FIXED_SET) || row == 2 || (row == 0 && part < 2))
			return 0;
		*value = row ? ((fixed & flags[part]) ? 1.0f : 0.0f) :
			(float)((fixed >> (part == 2 ? PORT_FIXED_ADDRESS_U : PORT_FIXED_ADDRESS_V)) & 15);
		return 1;
	}
	if (index >= PORT_U_LOD && index < PORT_U_LOD + 2 * PORT_TEXTURE_STAGES)
	{
		int number = 4 * ((index - PORT_U_LOD) % 2) + part;
		fixed = key->fixed[(index - PORT_U_LOD) / 2];
		if (!(fixed & PORT_FIXED_SET) || (fixed & PORT_FIXED_LEVELS_OPEN))
			return 0;
		*value = 0.0f;
		switch (number)
		{
		case 2: return (fixed & PORT_FIXED_NO_BIAS) != 0;
		case 3: case 4: return (fixed & PORT_FIXED_ONE_LEVEL) != 0;
		case 5: *value = (fixed & PORT_FIXED_MIP_READS) ? 1.0f : 0.0f; return 1;
		case 6: *value = (fixed & PORT_FIXED_HELD) ? 1.0f : 0.0f; return 1;
		case 7: *value = (fixed & PORT_FIXED_MIP_LINEAR) ? 1.0f : 0.0f; return 1;
		default: return 0;
		}
	}
	if (index == PORT_U_ADDRESS_W && (key->fixed[part] & PORT_FIXED_SET))
	{
		*value = (float)((key->fixed[part] >> PORT_FIXED_ADDRESS_W) & 15);
		return 1;
	}
	return 0;
}

static uint32_t port_uniform(struct port_fragment *f, int index, int part)
{
	struct port_spirv *s = &f->s;
	uint32_t pointer, vector;
	float value;
	if (port_uniform_fixed(f->key, index, part, &value))
		return port_f(s, value);
	pointer = port_id(s);
	PORT_OP(s, &s->code, OP_ACCESS, s->p_uniform_vec4, pointer, f->uniform, port_i(s, 0), port_i(s, index));
	vector = port_load(s, s->t_vec4, pointer);
	return port_extract(s, vector, part);
}

/* a uniform vector whole */
static uint32_t port_uniform_vector(struct port_fragment *f, int index)
{
	struct port_spirv *s = &f->s;
	uint32_t pointer = port_id(s);
	PORT_OP(s, &s->code, OP_ACCESS, s->p_uniform_vec4, pointer, f->uniform, port_i(s, 0), port_i(s, index));
	return port_load(s, s->t_vec4, pointer);
}

/* ---- single steps, none of them joined with another, and quotients ---- */

/* (the same operations, by the names these steps have them under) */
static uint32_t port_xadd(struct port_spirv *s, uint32_t a, uint32_t b) { return port_add(s, a, b); }
static uint32_t port_xsub(struct port_spirv *s, uint32_t a, uint32_t b) { return port_sub(s, a, b); }
static uint32_t port_xmul(struct port_spirv *s, uint32_t a, uint32_t b) { return port_mul(s, a, b); }

static uint32_t port_bool2(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b)
{
	return port_bin(s, code, s->t_bool, a, b);
}

static uint32_t port_ibin(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b)
{
	return port_bin(s, code, s->t_int, a, b);
}

static uint32_t port_iselect(struct port_spirv *s, uint32_t condition, uint32_t a, uint32_t b)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, OP_SELECT, s->t_int, id, condition, a, b);
	return id;
}

/* one over a number, the same on every card and in every program: the
   nearest float to it, as the processor's division gives it. A card's own
   quotient may lie some steps of the last place off (port_card_over), and where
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
static uint32_t port_inverse_ids(struct port_spirv *s, uint32_t b)
{
	uint32_t near = port_card_over(s, b);
	uint32_t bits = port_un(s, OP_BITCAST, s->t_int, b), low = port_int(s, 0x7fffff), hidden = port_int(s, 0x800000);
	uint32_t size = port_ibin(s, OP_BITWISE_AND, bits, port_int(s, 0x7fffffff));
	uint32_t first = port_ibin(s, OP_BITWISE_AND, port_un(s, OP_BITCAST, s->t_int, near), port_int(s, 0x7fffffff));
	uint32_t start = port_ibin(s, OP_BITWISE_AND, port_ibin(s, OP_ISUB, port_int(s, 0x7f000000), size), port_int(s, 0x7f800000));
	uint32_t from = port_id(s), m = port_ibin(s, OP_BITWISE_OR, port_ibin(s, OP_BITWISE_AND, size, low), hidden);
	uint32_t steps, rest, made, whole;
	int k;
	PORT_OP(s, &s->code, OP_EXT, s->t_int, from, s->glsl, GLSL_SCLAMP, first, start, port_ibin(s, OP_BITWISE_OR, start, low));
	steps = port_ibin(s, OP_BITWISE_OR, port_ibin(s, OP_BITWISE_AND, from, low), hidden);
	/* twice what is left, and m for the half step and 8 for the four */
	rest = port_ibin(s, OP_ISUB, port_ibin(s, OP_IMUL, m, port_i(s, 9)),
		port_ibin(s, OP_IMUL, steps, port_ibin(s, OP_IADD, m, m)));
	made = port_ibin(s, OP_ISUB, from, port_i(s, 4));
	for (k = 2; k >= 0; k--)
	{
		uint32_t less = port_ibin(s, OP_ISUB, rest, port_ibin(s, OP_SHIFT_LEFT_LOGICAL, m, port_i(s, k + 1)));
		uint32_t fits = port_cmp(s, OP_SGREATEREQUAL, less, port_i(s, 0));
		if (k)
			rest = port_iselect(s, fits, less, rest);
		made = port_iselect(s, fits, port_ibin(s, OP_IADD, made, port_i(s, 1 << k)), made);
	}
	made = port_ibin(s, OP_BITWISE_OR, made, port_ibin(s, OP_BITWISE_AND, bits, port_int(s, 0x80000000u)));
	/* (the exponent from 1 to 252, in one compare without a sign; and the
	   first quotient at most 8 steps outside the range) */
	whole = port_cmp(s, OP_ULESS, port_ibin(s, OP_ISUB, size, hidden), port_int(s, 0x7e000000));
	whole = port_bool2(s, OP_AND, whole, port_cmp(s, OP_ULESS, port_ibin(s, OP_IADD, port_ibin(s, OP_ISUB, first, from),
		port_i(s, 8)), port_i(s, 17)));
	return port_select(s, whole, port_un(s, OP_BITCAST, s->t_float, made), near);
}

/* one over a number, the same everywhere: the host device's own quotient
   where it is known to divide as the processor does (port_shader_divider),
   else in exact steps. Every quotient the shaders have is made of it: what
   is divided is multiplied by the divisor's inverse, as the software path
   does, so a divisor that several numbers share costs one of these */
static uint32_t port_over(struct port_spirv *s, uint32_t b)
{
	return s->steps ? port_inverse_ids(s, b) : port_card_over(s, b);
}

/* a square root, by the card's own steps: the interface asks for no more
   than one over the inverse root, each some steps of the last place off.
   The software driver's is the nearest float; with s->reciprocal it is made
   a step too large for the numbers whose lowest bit is set (port_card_over) */
static uint32_t port_card_root(struct port_spirv *s, uint32_t x)
{
	uint32_t root = port_ext1(s, GLSL_SQRT, x);
	if (!s->reciprocal)
		return root;
	return port_un(s, OP_BITCAST, s->t_float, port_ibin(s, OP_IADD, port_un(s, OP_BITCAST, s->t_int, root),
		port_ibin(s, OP_BITWISE_AND, port_un(s, OP_BITCAST, s->t_int, x), port_i(s, 1))));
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
static uint32_t port_root_ids(struct port_spirv *s, uint32_t x)
{
	uint32_t near = port_un(s, OP_BITCAST, s->t_int, port_card_root(s, x));
	uint32_t bits = port_un(s, OP_BITCAST, s->t_int, x), low = port_int(s, 0x7fffff), hidden = port_int(s, 0x800000);
	uint32_t e = port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, bits, port_i(s, 23));
	uint32_t start = port_ibin(s, OP_SHIFT_LEFT_LOGICAL, port_ibin(s, OP_SHIFT_RIGHT_LOGICAL,
		port_ibin(s, OP_IADD, e, port_int(s, 127)), port_i(s, 1)), port_i(s, 23));
	uint32_t whole = port_ibin(s, OP_SHIFT_LEFT_LOGICAL, port_ibin(s, OP_BITWISE_OR, port_ibin(s, OP_BITWISE_AND, bits, low), hidden),
		port_ibin(s, OP_ISUB, port_i(s, 24), port_ibin(s, OP_BITWISE_AND, e, port_i(s, 1))));
	uint32_t from = port_id(s), steps;
	int k;
	PORT_OP(s, &s->code, OP_EXT, s->t_int, from, s->glsl, GLSL_SCLAMP, near, start, port_ibin(s, OP_BITWISE_OR, start, low));
	steps = port_ibin(s, OP_ISUB, port_ibin(s, OP_IADD, port_ibin(s, OP_ISUB, from, start), hidden), port_i(s, 16));
	for (k = 4; k >= 0; k--)
	{
		uint32_t t = port_ibin(s, OP_IADD, steps, port_i(s, 1 << k));
		uint32_t left = port_ibin(s, OP_ISUB, whole, port_ibin(s, OP_IMUL, t, port_ibin(s, OP_ISUB, t, port_i(s, 1))));
		steps = port_iselect(s, port_cmp(s, OP_SLESS, port_i(s, 0), left), t, steps);
	}
	return port_un(s, OP_BITCAST, s->t_float, port_ibin(s, OP_IADD, start, port_ibin(s, OP_ISUB, steps, hidden)));
}

/* a square root, the same everywhere, as port_over is */
static uint32_t port_root(struct port_spirv *s, uint32_t x)
{
	return s->steps ? port_root_ids(s, x) : port_card_root(s, x);
}

/* a whole number k (or one and a half) over a constant, with no division:
   k times the constant's inverse in two parts, the first with so few bits
   that its product with k is exact, so the sum of the two rounds once and
   is the division's own number (host/fraction_test.c holds every k the
   shaders have against the division) */
static uint32_t port_over_ids(struct port_spirv *s, uint32_t k, float first, float rest)
{
	return port_xadd(s, port_xmul(s, k, port_f(s, first)), port_xmul(s, k, port_f(s, rest)));
}

/* ---- the level of detail at a pixel (graphics_pixel.c's
   port_pixel_lods_at, port_stage_lod and port_log2, step for step, each
   step kept apart) ---- */

/* port_log2: the exponent from the bits, the rest from the polynomial */
static uint32_t port_log2_ids(struct port_spirv *s, uint32_t x)
{
	uint32_t bits = port_un(s, OP_BITCAST, s->t_int, x);
	uint32_t exponent_bits = port_bin(s, OP_BITWISE_AND, s->t_int, port_bin(s, OP_SHIFT_RIGHT_LOGICAL, s->t_int, bits,
		port_int(s, 23)), port_int(s, 0xff));
	uint32_t exponent = port_un(s, OP_CONVERT_S_TO_F, s->t_float, port_bin(s, OP_ISUB, s->t_int, exponent_bits,
		port_int(s, 127)));
	uint32_t mantissa_bits = port_bin(s, OP_BITWISE_OR, s->t_int, port_bin(s, OP_BITWISE_AND, s->t_int, bits,
		port_int(s, 0x7fffff)), port_int(s, 0x3f800000));
	uint32_t x1 = port_xsub(s, port_un(s, OP_BITCAST, s->t_float, mantissa_bits), port_f(s, 1.0f));
	static float const less[6] = { PORT_LOG2_P5, PORT_LOG2_P4, PORT_LOG2_P3, PORT_LOG2_P2, PORT_LOG2_P1, PORT_LOG2_P0 };
	uint32_t p = port_f(s, PORT_LOG2_P6);
	int k;
	for (k = 0; k < 6; k++)
		p = port_xadd(s, port_xmul(s, p, x1), port_f(s, less[k]));
	return port_xadd(s, exponent, port_xmul(s, x1, p));
}

/* port_stage_lod, with the stage's eight numbers from the uniform buffer */
static uint32_t port_stage_lod_ids(struct port_fragment *f, DWORD stage, uint32_t rho, uint32_t half_log)
{
	struct port_spirv *s = &f->s;
	uint32_t n[8], exact, bias_set, not_bias, minified, kept, held, nearest, mip, half = port_f(s, 0.5f);
	int i;
	for (i = 0; i < 8; i++)
		n[i] = port_uniform(f, PORT_U_LOD + 2 * (int)stage + i / 4, i % 4);
	exact = port_xadd(s, half_log, n[2]);
	bias_set = port_cmp(s, OP_FNOTEQUAL, n[2], port_f(s, 0.0f));
	not_bias = port_id(s);
	PORT_OP(s, &s->code, OP_NOT, s->t_bool, not_bias, bias_set);
	minified = port_bool2(s, OP_OR, port_bool2(s, OP_AND, bias_set, port_cmp(s, OP_FGREATER, exact, port_f(s, 0.0f))),
		port_bool2(s, OP_AND, not_bias, port_cmp(s, OP_FGREATER, rho, port_f(s, 1.0f))));
	held = port_cmp(s, OP_FGREATER, n[6], half);
	minified = port_bool2(s, OP_OR, held, minified);
	kept = port_select(s, port_cmp(s, OP_FLESS, exact, n[3]), exact, n[3]);
	kept = port_select(s, port_cmp(s, OP_FLESS, kept, n[4]), n[4], kept);
	nearest = port_ext1(s, GLSL_FLOOR, port_xadd(s, kept, half));
	nearest = port_select(s, port_cmp(s, OP_FGREATEREQUAL, nearest, port_f(s, 1.0f)), nearest, port_f(s, 0.25f));
	mip = port_select(s, port_cmp(s, OP_FGREATER, n[7], half), kept, nearest);
	mip = port_select(s, port_cmp(s, OP_FGREATER, n[5], half), mip, port_f(s, 0.25f));
	return port_select(s, minified, mip, port_f(s, 0.0f));
}

/* the stage's level of detail at the pixel from the triangle's planes
   (inputs 7 and 8: the plane of 1/w; inputs 10 to 21: the planes of each
   coordinate over w, of which a flat read takes the first two), where
   the triangle's own number is -1; else that number */
static uint32_t port_pixel_lod_ids(struct port_fragment *f, DWORD stage, uint32_t loaded[PORT_FRAGMENT_INPUTS][4],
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
		uint32_t p = port_xadd(s, port_xadd(s, p0, port_xmul(s, px, across)), port_xmul(s, py, down));
		uint32_t t = port_xmul(s, p, w);
		change[k][0] = port_xmul(s, port_xsub(s, px, port_xmul(s, t, loaded[7][1])), w);
		change[k][1] = port_xmul(s, port_xsub(s, py, port_xmul(s, t, loaded[7][2])), w);
	}
	n0 = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 0);
	n1 = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 1);
	ux = port_xmul(s, change[0][0], n0);
	vx = port_xmul(s, change[1][0], n1);
	uy = port_xmul(s, change[0][1], n0);
	vy = port_xmul(s, change[1][1], n1);
	a = port_xadd(s, port_xmul(s, ux, ux), port_xmul(s, vx, vx));
	b = port_xadd(s, port_xmul(s, uy, uy), port_xmul(s, vy, vy));
	rho = port_select(s, port_cmp(s, OP_FGREATER, a, b), a, b);
	lod = port_stage_lod_ids(f, stage, rho, port_xmul(s, port_f(s, 0.5f), port_log2_ids(s, rho)));
	return port_select(s, port_cmp(s, OP_FLESS, loaded[6][stage], port_f(s, 0.0f)), lod, loaded[6][stage]);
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
#define LOD_CONST(x) port_f(s, (x))
#define LOD_ADD(a, b) port_xadd(s, (a), (b))
#define LOD_SUB(a, b) port_xsub(s, (a), (b))
#define LOD_MUL(a, b) port_xmul(s, (a), (b))
#define LOD_OVER(a) port_over(s, (a))
#define LOD_NEG(a) port_neg(s, (a))
#define LOD_ABS(a) port_ext1(s, GLSL_FABS, (a))
#define LOD_GT(a, b) port_cmp(s, OP_FGREATER, (a), (b))
#define LOD_GE(a, b) port_cmp(s, OP_FGREATEREQUAL, (a), (b))
#define LOD_AND(a, b) port_bool2(s, OP_AND, (a), (b))
#define LOD_SEL(condition, a, b) port_select(s, (condition), (a), (b))
#include "graphics_lod.h"

/* ---- the texel reads: graphics_pixel.c's port_sample_lod, port_sample
   and port_address step for step, each step kept apart (NoContraction).
   The texels are fetched whole from the image, which holds the values
   the software path's texel reader gives (four floats a texel), so the
   host device filters none of them: both paths weigh the same texels by
   the same numbers in the same steps, and an alpha the alpha test reads
   falls on the same side of its reference in both. ---- */

/* a float to a whole number as the software path takes it (cvttss2si), from
   the float's bits alone, in whole-number steps, which every card does alike.
   The exponent e and the 24 bits of the number m (the hidden bit set): from 2
   to the 23 up (e of 150 and above) m shifted up by e less 150, below it
   shifted down by 150 less e (below 1, e under 127, 0); the sign then put on.
   Where the number is 2 to the 31 or more either way, infinite or not a number
   (e of 158 and above), 0x80000000, as the processor gives it. Every shift is
   below 32 (the counts masked; a masked count is used only where it is the
   count itself). The steps give the processor's answer for all 2^32 floats */
static uint32_t port_whole(struct port_spirv *s, uint32_t x)
{
	uint32_t bits, e, m, up, down, size, sized, out_of_range;
	bits = port_un(s, OP_BITCAST, s->t_int, x);
	e = port_ibin(s, OP_BITWISE_AND, port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, bits, port_i(s, 23)), port_int(s, 0xff));
	m = port_ibin(s, OP_BITWISE_OR, port_ibin(s, OP_BITWISE_AND, bits, port_int(s, 0x7fffff)), port_int(s, 0x800000));
	up = port_ibin(s, OP_SHIFT_LEFT_LOGICAL, m,
		port_ibin(s, OP_BITWISE_AND, port_ibin(s, OP_ISUB, e, port_int(s, 150)), port_i(s, 7)));
	down = port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, m,
		port_ibin(s, OP_BITWISE_AND, port_ibin(s, OP_ISUB, port_int(s, 150), e), port_i(s, 31)));
	size = port_iselect(s, port_cmp(s, OP_SGREATEREQUAL, e, port_int(s, 150)), up, down);
	size = port_iselect(s, port_cmp(s, OP_SLESS, e, port_int(s, 127)), port_i(s, 0), size);
	sized = port_iselect(s, port_cmp(s, OP_SLESS, bits, port_i(s, 0)), port_ibin(s, OP_ISUB, port_i(s, 0), size), size);
	out_of_range = port_cmp(s, OP_SGREATEREQUAL, e, port_int(s, 158));
	return port_iselect(s, out_of_range, port_int(s, 0x80000000u), sized);
}

/* port_whole's answer in fewer steps where the number is known to be whole already and within a
   range. Each rests on a sum that is exact: a whole number below 2 to the 23, plus 2 to the 23, has
   the number itself as its low 23 bits. port_small: from 0 to 2 to the 23 less one (a pixel's
   column and row, a texture's size, a level, a face); 2 steps for port_whole's 19 */
static uint32_t port_small(struct port_spirv *s, uint32_t x)
{
	return port_ibin(s, OP_BITWISE_AND, port_un(s, OP_BITCAST, s->t_int, port_xadd(s, x, port_f(s, 8388608.0f))),
		port_int(s, 0x7fffff));
}

/* below 2 to the 31 either way (a corner's place in steps, its place in the
   corners' buffer): the number's part above its low 16 bits and those bits
   apart, each exact; 9 steps. (The upper part's sum starts from 1.5 times 2
   to the 23, whose own low 16 bits are 0, and so holds a part below 0.) */
static uint32_t port_step_whole(struct port_spirv *s, uint32_t x)
{
	uint32_t high, low;
	high = port_ext1(s, GLSL_FLOOR, port_xmul(s, x, port_f(s, 1.0f / 65536.0f)));
	low = port_xsub(s, x, port_xmul(s, high, port_f(s, 65536.0f)));
	high = port_un(s, OP_BITCAST, s->t_int, port_xadd(s, high, port_f(s, 12582912.0f)));
	low = port_un(s, OP_BITCAST, s->t_int, port_xadd(s, low, port_f(s, 8388608.0f)));
	return port_ibin(s, OP_BITWISE_OR, port_ibin(s, OP_SHIFT_LEFT_LOGICAL, high, port_i(s, 16)),
		port_ibin(s, OP_BITWISE_AND, low, port_int(s, 0xffff)));
}

/* a texel's place along one axis (low, whole already) and the one after it,
   through the address mode the draw's key settles: wrap on a size that is a
   power of two below 65536, or clamp (port_level_ids' two quick ways, the
   same places). size: the level's as an integer, size_f as a float.
   Wrapped: the place's low 16 bits alone, as the fraction of the place over
   65536, which 128 plus it holds in its own low bits; a place of 2 to the
   31 or more either way, or no number, counts as 0, whose low bits
   port_whole's 0x80000000 has. Clamped: held within the level while still a
   float; a place of 2 to the 31 or more, or no number, counts as -1, as
   port_whole's 0x80000000 is below 0 */
static void port_places_ids(struct port_spirv *s, uint32_t low, uint32_t size, uint32_t size_f, int wraps, uint32_t out[2])
{
	uint32_t zero = port_f(s, 0.0f), one = port_f(s, 1.0f), far = port_f(s, 2147483648.0f);
	if (wraps)
	{
		uint32_t part = port_xmul(s, low, port_f(s, 1.0f / 65536.0f)), first, mask = port_ibin(s, OP_ISUB, size, port_i(s, 1));
		part = port_xsub(s, part, port_ext1(s, GLSL_FLOOR, part));
		part = port_select(s, port_cmp(s, OP_FLESS, port_ext1(s, GLSL_FABS, low), far), part, zero);
		first = port_un(s, OP_BITCAST, s->t_int, port_xadd(s, part, port_f(s, 128.0f)));
		out[0] = port_ibin(s, OP_BITWISE_AND, first, mask);
		out[1] = port_ibin(s, OP_BITWISE_AND, port_ibin(s, OP_IADD, first, port_i(s, 1)), mask);
	}
	else
	{
		uint32_t last = port_xsub(s, size_f, one), x = port_select(s, port_cmp(s, OP_FLESS, low, far), low, port_f(s, -1.0f));
		uint32_t next = port_xadd(s, x, one);
		x = port_select(s, port_cmp(s, OP_FGREATER, x, zero), x, zero);
		next = port_select(s, port_cmp(s, OP_FGREATER, next, zero), next, zero);
		out[0] = port_small(s, port_select(s, port_cmp(s, OP_FLESS, x, last), x, last));
		out[1] = port_small(s, port_select(s, port_cmp(s, OP_FLESS, next, last), next, last));
	}
}

/* the constant true, made once */
static uint32_t port_true(struct port_spirv *s)
{
	if (!s->true_id)
	{
		s->true_id = port_id(s);
		PORT_OP(s, &s->globals, OP_TRUE, s->t_bool, s->true_id);
	}
	return s->true_id;
}

static uint32_t port_not(struct port_spirv *s, uint32_t a)
{
	uint32_t id = port_id(s);
	PORT_OP(s, &s->code, OP_NOT, s->t_bool, id, a);
	return id;
}

/* an operation on the four parts of a texel at once, kept apart */
static uint32_t port_vbin(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b)
{
	return port_exact(s, port_bin(s, code, s->t_vec4, a, b));
}

static uint32_t port_vscale(struct port_spirv *s, uint32_t vector, uint32_t scalar)
{
	return port_exact(s, port_bin(s, OP_VECTOR_TIMES_SCALAR, s->t_vec4, vector, scalar));
}

/* a where the condition holds, else b, for four parts (version 1.0 wants
   a condition for each part) */
static uint32_t port_vselect(struct port_fragment *f, uint32_t condition, uint32_t a, uint32_t b)
{
	struct port_spirv *s = &f->s;
	uint32_t conditions = port_id(s), id = port_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_bvec4, conditions, condition, condition, condition, condition);
	PORT_OP(s, &s->code, OP_SELECT, s->t_vec4, id, conditions, a, b);
	return id;
}

/* port_address: a whole texel coordinate i through the address mode (1
   wrap, 2 mirror, 4 border, any other clamp) on a level n texels long;
   *inside: false where it lands on the border (0, true always, where
   only clamp is asked for: a cube map's faces) */
static uint32_t port_address_ids(struct port_fragment *f, uint32_t mode, uint32_t i, uint32_t n, int clamp,
	uint32_t *inside)
{
	struct port_spirv *s = &f->s;
	uint32_t zero = port_i(s, 0), one = port_i(s, 1);
	uint32_t below = port_bin(s, OP_SLESS, s->t_bool, i, zero);
	uint32_t above = port_bin(s, OP_SGREATEREQUAL, s->t_bool, i, n);
	uint32_t clamped = port_iselect(s, below, zero, port_iselect(s, above, port_ibin(s, OP_ISUB, n, one), i));
	uint32_t wrapped, period, folded, mirrored;
	*inside = 0;
	if (clamp)
		return clamped;
	/* the remainder with the divisor's sign: i % n, then n added where
	   that is below 0, as port_address does it */
	wrapped = port_ibin(s, OP_SMOD, i, n);
	period = port_ibin(s, OP_IADD, n, n);
	folded = port_ibin(s, OP_SMOD, i, period);
	mirrored = port_iselect(s, port_bin(s, OP_SGREATEREQUAL, s->t_bool, folded, n),
		port_ibin(s, OP_ISUB, port_ibin(s, OP_ISUB, period, one), folded), folded);
	*inside = port_bool2(s, OP_OR, port_cmp(s, OP_FNOTEQUAL, mode, port_f(s, 4.0f)),
		port_not(s, port_bool2(s, OP_OR, below, above)));
	return port_iselect(s, port_cmp(s, OP_FEQUAL, mode, port_f(s, 1.0f)), wrapped,
		port_iselect(s, port_cmp(s, OP_FEQUAL, mode, port_f(s, 2.0f)), mirrored, clamped));
}

/* port_address_ids's choice from the two remainders given (speed: port_level_ids works them out behind a branch, below): the same
   steps after them */
static uint32_t port_address_rest_ids(struct port_fragment *f, uint32_t mode, uint32_t i, uint32_t n,
	uint32_t wrapped, uint32_t folded, uint32_t *inside)
{
	struct port_spirv *s = &f->s;
	uint32_t zero = port_i(s, 0), one = port_i(s, 1);
	uint32_t below = port_bin(s, OP_SLESS, s->t_bool, i, zero);
	uint32_t above = port_bin(s, OP_SGREATEREQUAL, s->t_bool, i, n);
	uint32_t clamped = port_iselect(s, below, zero, port_iselect(s, above, port_ibin(s, OP_ISUB, n, one), i));
	uint32_t period = port_ibin(s, OP_IADD, n, n), mirrored;
	mirrored = port_iselect(s, port_bin(s, OP_SGREATEREQUAL, s->t_bool, folded, n),
		port_ibin(s, OP_ISUB, port_ibin(s, OP_ISUB, period, one), folded), folded);
	*inside = port_bool2(s, OP_OR, port_cmp(s, OP_FNOTEQUAL, mode, port_f(s, 4.0f)),
		port_not(s, port_bool2(s, OP_OR, below, above)));
	return port_iselect(s, port_cmp(s, OP_FEQUAL, mode, port_f(s, 1.0f)), wrapped,
		port_iselect(s, port_cmp(s, OP_FEQUAL, mode, port_f(s, 2.0f)), mirrored, clamped));
}

/* port_texel_at: the texel at x, y of a level (and a layer: a cube map's
   face), as the host device reads it (port_tap_ids); an image of bytes'
   is taken back to its bytes and divided as the software path divides
   them (port_tap_bytes_ids); the border colour where a coordinate lands
   on the border (port_level_ids). */
/* the shadow compare of a fetched texel (graphics_pixel.c's
   port_shadow_test): its depth (the image holds it whole, PORT_SHADOW_RAW)
   on the left, the reference on the right; 1 in all four parts where the
   function holds, else 0. Not-equal is the unordered compare, as C's !=
   (it holds with a NaN); the ordered ones fail with a NaN, as C's do */
static uint32_t port_shadow_tap_ids(struct port_fragment *f, uint32_t texel)
{
	struct port_spirv *s = &f->s;
	uint32_t depth, passes, r = f->shadow_reference;
	switch (f->shadow_function)
	{
	case 0x207: return f->one4;
	case 0x201: case 0x202: case 0x203: case 0x204: case 0x205: case 0x206: break;
	default: return f->zero4;
	}
	depth = port_extract(s, texel, 0);
	switch (f->shadow_function)
	{
	case 0x201: passes = port_cmp(s, OP_FLESS, depth, r); break;
	case 0x202: passes = port_cmp(s, OP_FEQUAL, depth, r); break;
	case 0x203: passes = port_cmp(s, OP_FLESSEQUAL, depth, r); break;
	case 0x204: passes = port_cmp(s, OP_FGREATER, depth, r); break;
	case 0x205: passes = port_cmp(s, OP_FNOTEQUAL + 1, depth, r); break;     /* FUnordNotEqual */
	default: passes = port_cmp(s, OP_FGREATEREQUAL, depth, r); break;
	}
	return port_vselect(f, passes, f->one4, f->zero4);
}

/* a texel fetched (the step for an image of bytes and the
   border colour are the caller's, port_level_ids) */
static uint32_t port_tap_ids(struct port_fragment *f, int cube, uint32_t image, uint32_t layer, uint32_t level,
	uint32_t x, uint32_t y)
{
	struct port_spirv *s = &f->s;
	uint32_t place = port_id(s), texel = port_id(s);
	if (cube)
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec3, place, x, y, layer);
	else
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec2, place, x, y);
	PORT_OP(s, &s->code, OP_IMAGE_FETCH, s->t_vec4, texel, image, place, 2, level);     /* Lod */
	/* a depth texture's texel compared before anything weighs it
	   (the border colour is not compared: port_sample's order) */
	if (f->shadow_function)
		texel = port_shadow_tap_ids(f, texel);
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

/* one over each of those divisors, in port_over_ids' two parts */
static struct { float divisor, part[2]; } const port_overs[4] = {
	{ 255.0f, { PORT_OVER_255 } }, { 63.0f, { PORT_OVER_63 } }, { 31.0f, { PORT_OVER_31 } }, { 15.0f, { PORT_OVER_15 } } };

static uint32_t port_four_fetch_ids(struct port_fragment *f, int cube, uint32_t image, uint32_t layer, uint32_t level,
	uint32_t x, uint32_t y)
{
	struct port_spirv *s = &f->s;
	uint32_t place = port_id(s), words = port_id(s);
	if (cube)
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec3, place, x, y, layer);
	else
		PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec2, place, x, y);
	PORT_OP(s, &s->code, OP_IMAGE_FETCH, f->t_ivec4, words, image, place, 2, level);     /* Lod */
	return words;
}

/* word number which of an image of fours' texel as the texel's four parts */
static uint32_t port_four_texel_ids(struct port_fragment *f, DWORD stage, uint32_t words, int which)
{
	struct port_spirv *s = &f->s;
	unsigned char const *divisors = port_four_divisors[(f->key->fixed[stage] >> PORT_FIXED_DIVISORS) & 3];
	uint32_t word = port_id(s), part[4], texel;
	int c, n;
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, word, words, (uint32_t)which);
	for (c = 0; c < 4; c++)
	{
		uint32_t k = c ? port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, word, port_i(s, 8 * c)) : word;
		if (c < 3)
			k = port_ibin(s, OP_BITWISE_AND, k, port_i(s, 255));
		k = port_un(s, OP_CONVERT_S_TO_F, s->t_float, k);
		for (n = 0; n < 3 && port_overs[n].divisor != (float)divisors[c]; n++)
			;
		part[c] = port_over_ids(s, k, port_overs[n].part[0], port_overs[n].part[1]);
	}
	texel = port_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, texel, part[0], part[1], part[2], part[3]);
	return texel;
}

/* an image of bytes' texel: the byte the host device read as a fraction of
   255 taken back (the nearest whole number to 255 times it), then over its
   channel's divisor as the software path has it (its tables port_over_255,
   port_over_63, port_over_31 and port_over_15 hold those single-precision
   quotients): times the divisor's inverse in two parts, as an image of
   fours' bytes are (above), since what one stage reads may place the next
   one's read. over: the two parts for the four channels (port_overs_ids).
   signs: the parts under the stage's colour sign (graphics_pixel.c's
   port_texel_signs), the alpha's bit the lowest, then the red's, the
   green's and the blue's: the byte as a signed number, twice it over 255.
   Twice a signed byte is an even whole number of 256 at most, whose product
   with the first part is exact too, so the sum rounds as the software
   path's division does */
static uint32_t port_tap_bytes_ids(struct port_fragment *f, uint32_t texel, uint32_t const over[2], unsigned signs)
{
	struct port_spirv *s = &f->s;
	uint32_t whole = port_id(s);
	PORT_OP(s, &s->code, OP_EXT, s->t_vec4, whole, s->glsl, GLSL_FLOOR,
		port_vbin(s, OP_FADD, port_vscale(s, texel, port_f(s, 255.0f)), f->half4));
	if (signs)
	{
		uint32_t part[4];
		int c;
		for (c = 0; c < 4; c++)
		{
			part[c] = port_extract(s, whole, c);
			if (signs & (c == 3 ? 1u : 2u << c))
			{
				part[c] = port_select(s, port_cmp(s, OP_FGREATEREQUAL, part[c], port_f(s, 128.0f)),
					port_sub(s, part[c], port_f(s, 256.0f)), part[c]);
				part[c] = port_add(s, part[c], part[c]);
			}
		}
		whole = port_id(s);
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, whole, part[0], part[1], part[2], part[3]);
	}
	return port_vbin(s, OP_FADD, port_vbin(s, OP_FMUL, whole, over[0]), port_vbin(s, OP_FMUL, whole, over[1]));
}

/* the two parts of one over each channel's divisor (the stage's uniform
   vector: 255 for a render target's own image, a texture's image of bytes
   its own) */
static void port_overs_ids(struct port_fragment *f, uint32_t divisor, uint32_t over[2])
{
	struct port_spirv *s = &f->s;
	int c, k, n;
	uint32_t part[2][4];
	for (c = 0; c < 4; c++)
	{
		uint32_t d = port_extract(s, divisor, c);
		for (k = 0; k < 2; k++)
			part[k][c] = port_f(s, port_overs[0].part[k]);
		for (n = 1; n < 4; n++)
		{
			uint32_t is = port_cmp(s, OP_FEQUAL, d, port_f(s, port_overs[n].divisor));
			for (k = 0; k < 2; k++)
				part[k][c] = port_select(s, is, port_f(s, port_overs[n].part[k]), part[k][c]);
		}
	}
	for (k = 0; k < 2; k++)
	{
		over[k] = port_id(s);
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, over[k], part[k][0], part[k][1], part[k][2], part[k][3]);
	}
}

/* The remainders of the places for the wrap ([0], by the size) and the mirror
   ([1], by twice the size), behind a branch: where both of the level 0's sizes
   are powers of two (powers), so every level's is, as the low bits (the
   remainder of a power of two with its sign is exactly that), else by the
   remainder: the host device's is a division for each pixel, the low bits one
   step. labels: the blocks of the two ways and the one after them, which the
   code goes on in */
static void port_remainders_ids(struct port_spirv *s, uint32_t const labels[3], uint32_t powers, uint32_t const sizes[2],
	uint32_t places[2][2], uint32_t bits[2][2][2])
{
	uint32_t const by_bits = labels[0], by_division = labels[1], joined = labels[2], one = port_i(s, 1);
	uint32_t divided[2][2][2];
	int k, i, j;
	PORT_OP(s, &s->code, OP_MERGE, joined, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, powers, by_bits, by_division);
	PORT_OP(s, &s->code, OP_LABEL, by_bits);
	for (k = 0; k < 2; k++)
	{
		uint32_t low_bits = port_ibin(s, OP_ISUB, sizes[k], one);
		uint32_t period_bits = port_ibin(s, OP_ISUB, port_ibin(s, OP_IADD, sizes[k], sizes[k]), one);
		for (i = 0; i < 2; i++)
		{
			bits[k][i][0] = port_ibin(s, OP_BITWISE_AND, places[k][i], low_bits);
			bits[k][i][1] = port_ibin(s, OP_BITWISE_AND, places[k][i], period_bits);
		}
	}
	PORT_OP(s, &s->code, OP_BRANCH, joined);
	PORT_OP(s, &s->code, OP_LABEL, by_division);
	for (k = 0; k < 2; k++)
	{
		uint32_t period = port_ibin(s, OP_IADD, sizes[k], sizes[k]);
		for (i = 0; i < 2; i++)
		{
			divided[k][i][0] = port_ibin(s, OP_SMOD, places[k][i], sizes[k]);
			divided[k][i][1] = port_ibin(s, OP_SMOD, places[k][i], period);
		}
	}
	PORT_OP(s, &s->code, OP_BRANCH, joined);
	PORT_OP(s, &s->code, OP_LABEL, joined);
	/* the block's PHIs first, then the rest */
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
			for (j = 0; j < 2; j++)
			{
				uint32_t value = port_id(s);
				PORT_OP(s, &s->code, OP_PHI, s->t_int, value, bits[k][i][j], by_bits, divided[k][i][j], by_division);
				bits[k][i][j] = value;
			}
}

/* The four places of a read that the draw's key does not settle: each within
   the level by its axis's address mode, and whether it is inside (else on the
   border). bases: level 0's sizes; sizes: this level's. BLOCK as for
   port_level_ids */
static void port_level_places_ids(struct port_fragment *f, DWORD stage, uint32_t const bases[2], uint32_t const sizes[2],
	uint32_t places[2][2], uint32_t x[2][2], uint32_t inside[2][2], uint32_t *block)
{
	struct port_spirv *s = &f->s;
	int const at = PORT_U_TEXEL + 3 * (int)stage;
	int k, i;
	uint32_t by_bits = port_id(s), by_division = port_id(s), joined = port_id(s), one = port_i(s, 1), powers;
	uint32_t bits[2][2][2];
	/* two quick ways first, each behind a branch on the draw's
	   uniforms. Both address modes wrap on sizes that are powers of
	   two: each place's low bits (the wrap's remainder as below),
	   never on the border. Both clamp (neither wrap, mirror nor
	   border): each place held within the level (the clamp's steps
	   below), never on the border. Every other read goes the way
	   below, which works out every mode's place and chooses. The same
	   texel for every place, with no remainder by division where the
	   sizes are not powers of two and both modes clamp */
	uint32_t wrap_fast = port_id(s), clamp_or_other = port_id(s), clamp_fast = port_id(s), other = port_id(s);
	uint32_t rest_done = port_id(s), done = port_id(s), wraps, clamps = 0, xw[2][2], xc[2][2], xo[2][2], io[2][2];
	/* each of level 0's sizes a power of two below 65536 (or 0: every
	   level's size is then 1), so that every level's size and twice it
	   are powers of two a 32-bit integer holds */
	powers = 0;
	for (k = 0; k < 2; k++)
	{
		uint32_t power = port_bool2(s, OP_AND,
			port_bin(s, OP_IEQUAL, s->t_bool, port_ibin(s, OP_BITWISE_AND, bases[k], port_ibin(s, OP_ISUB, bases[k], one)),
				port_i(s, 0)),
			port_bin(s, OP_IEQUAL, s->t_bool, port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, bases[k], port_i(s, 16)),
				port_i(s, 0)));
		powers = powers ? port_bool2(s, OP_AND, powers, power) : power;
	}
	/* known already, where the draw's key settles it */
	if (f->key->fixed[stage] & PORT_FIXED_SET)
		powers = (f->key->fixed[stage] & PORT_FIXED_POWERS) ? port_true(s) : port_not(s, port_true(s));
	wraps = powers;
	for (k = 0; k < 2; k++)
	{
		uint32_t mode = port_uniform(f, at, 2 + k);
		uint32_t clamp = port_bool2(s, OP_AND, port_bool2(s, OP_AND, port_cmp(s, OP_FNOTEQUAL, mode, port_f(s, 1.0f)),
			port_cmp(s, OP_FNOTEQUAL, mode, port_f(s, 2.0f))), port_cmp(s, OP_FNOTEQUAL, mode, port_f(s, 4.0f)));
		wraps = port_bool2(s, OP_AND, wraps, port_cmp(s, OP_FEQUAL, mode, port_f(s, 1.0f)));
		clamps = clamps ? port_bool2(s, OP_AND, clamps, clamp) : clamp;
	}
	PORT_OP(s, &s->code, OP_MERGE, done, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, wraps, wrap_fast, clamp_or_other);
	PORT_OP(s, &s->code, OP_LABEL, wrap_fast);
	for (k = 0; k < 2; k++)
	{
		uint32_t low_bits = port_ibin(s, OP_ISUB, sizes[k], one);
		for (i = 0; i < 2; i++)
			xw[k][i] = port_ibin(s, OP_BITWISE_AND, places[k][i], low_bits);
	}
	PORT_OP(s, &s->code, OP_BRANCH, done);
	PORT_OP(s, &s->code, OP_LABEL, clamp_or_other);
	PORT_OP(s, &s->code, OP_MERGE, rest_done, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, clamps, clamp_fast, other);
	PORT_OP(s, &s->code, OP_LABEL, clamp_fast);
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
		{
			uint32_t below = port_bin(s, OP_SLESS, s->t_bool, places[k][i], port_i(s, 0));
			uint32_t above = port_bin(s, OP_SGREATEREQUAL, s->t_bool, places[k][i], sizes[k]);
			xc[k][i] = port_iselect(s, below, port_i(s, 0),
				port_iselect(s, above, port_ibin(s, OP_ISUB, sizes[k], one), places[k][i]));
		}
	PORT_OP(s, &s->code, OP_BRANCH, rest_done);
	PORT_OP(s, &s->code, OP_LABEL, other);
	port_remainders_ids(s, (uint32_t const[3]){ by_bits, by_division, joined }, powers, sizes, places, bits);
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
			xo[k][i] = port_address_rest_ids(f, port_uniform(f, at, 2 + k), places[k][i], sizes[k], bits[k][i][0],
				bits[k][i][1], &io[k][i]);
	PORT_OP(s, &s->code, OP_BRANCH, rest_done);
	/* the three ways joined: each place and whether it is inside */
	PORT_OP(s, &s->code, OP_LABEL, rest_done);
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
		{
			uint32_t value = port_id(s), in = port_id(s);
			PORT_OP(s, &s->code, OP_PHI, s->t_int, value, xc[k][i], clamp_fast, xo[k][i], joined);
			PORT_OP(s, &s->code, OP_PHI, s->t_bool, in, port_true(s), clamp_fast, io[k][i], joined);
			xo[k][i] = value;
			io[k][i] = in;
		}
	PORT_OP(s, &s->code, OP_BRANCH, done);
	PORT_OP(s, &s->code, OP_LABEL, done);
	*block = done;
	for (k = 0; k < 2; k++)
		for (i = 0; i < 2; i++)
		{
			uint32_t value = port_id(s), in = port_id(s);
			PORT_OP(s, &s->code, OP_PHI, s->t_int, value, xw[k][i], wrap_fast, xo[k][i], rest_done);
			PORT_OP(s, &s->code, OP_PHI, s->t_bool, in, port_true(s), wrap_fast, io[k][i], rest_done);
			x[k][i] = value;
			inside[k][i] = in;
		}
}

/* A read's four texels. A flat texture's are fetched (and through the shadow
   compare) first; then, behind a branch on the draw's flag for an image of
   bytes (bytes), the bytes taken back for all four, each channel divided by its
   divisor; then the border colour where each lands on the border (inside, border:
   0 for a read with none). A draw that reads no image of bytes does none of the
   divisions. A cube map's four the same way: its places are always on its face.
   An image of fours: one fetch for the four where the places are settled (quick),
   else each from its own place, its first word */
static void port_level_texels_ids(struct port_fragment *f, DWORD stage, int cube, int quick, uint32_t image,
	uint32_t layer, uint32_t level, uint32_t bytes, uint32_t divisor, uint32_t border, uint32_t x[2][2],
	uint32_t inside[2][2], uint32_t texel[2][2], uint32_t *block)
{
	struct port_spirv *s = &f->s;
	int const fours = (f->key->fixed[stage] & PORT_FIXED_FOURS) != 0;
	int i, j;
	if (fours)
	{
		uint32_t words = quick ? port_four_fetch_ids(f, cube, image, layer, level, x[0][0], x[1][0]) : 0;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
			{
				texel[j][i] = quick ? port_four_texel_ids(f, stage, words, 2 * j + i) :
					port_four_texel_ids(f, stage, port_four_fetch_ids(f, cube, image, layer, level, x[0][i], x[1][j]), 0);
				if (!cube && !quick)
					texel[j][i] = port_vselect(f, port_bool2(s, OP_AND, inside[0][i], inside[1][j]), texel[j][i], border);
			}
	}
	else
	{
		uint32_t raw[2][2], converted[2][2], over[2], convert = port_id(s), converted_done = port_id(s), entered = *block;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				raw[j][i] = port_tap_ids(f, cube, image, layer, level, x[0][i], x[1][j]);
		PORT_OP(s, &s->code, OP_MERGE, converted_done, 0);
		PORT_OP(s, &s->code, OP_BRANCH_IF, bytes, convert, converted_done);
		PORT_OP(s, &s->code, OP_LABEL, convert);
		port_overs_ids(f, divisor, over);
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				converted[j][i] = port_tap_bytes_ids(f, raw[j][i], over, f->key->signs >> 4 * stage & 15);
		PORT_OP(s, &s->code, OP_BRANCH, converted_done);
		PORT_OP(s, &s->code, OP_LABEL, converted_done);
		*block = converted_done;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
			{
				uint32_t value = port_id(s);
				PORT_OP(s, &s->code, OP_PHI, s->t_vec4, value, converted[j][i], convert, raw[j][i], entered);
				raw[j][i] = value;
			}
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
				texel[j][i] = cube || quick ? raw[j][i] :
					port_vselect(f, port_bool2(s, OP_AND, inside[0][i], inside[1][j]), raw[j][i], border);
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
static uint32_t port_level_ids(struct port_fragment *f, DWORD stage, int cube, uint32_t image, uint32_t layer,
	uint32_t level, uint32_t u, uint32_t v, uint32_t linear, uint32_t *block)
{
	struct port_spirv *s = &f->s;
	int at = PORT_U_TEXEL + 3 * (int)stage, k, i;
	uint32_t coord[2], size, weight[2], x[2][2], inside[2][2], texel[2][2], top, bottom;
	uint32_t sizes[2], bases[2], places[2][2];
	uint32_t zero = port_f(s, 0.0f), half = port_f(s, 0.5f), offset = port_select(s, linear, half, zero);
	uint32_t texels = cube ? 0 : port_cmp(s, OP_FGREATER, port_uniform(f, at + 1, 2), half);
	uint32_t bytes, border = 0, divisor;
	/* where the draw's key settles the texel reads and each axis
	   wraps on a power of two or clamps, the places come from
	   port_places_ids with no branch, never on the border */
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
		uint32_t whole = settled ? port_small(s, port_uniform(f, at, k)) : port_whole(s, port_uniform(f, at, k));
		uint32_t place, low, first, size_f;
		bases[k] = whole;
		/* the level's size: level 0's halved, never below one texel */
		whole = port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, whole, level);
		size = port_iselect(s, port_bin(s, OP_SLESS, s->t_bool, whole, port_i(s, 1)), port_i(s, 1), whole);
		sizes[k] = size;
		size_f = port_un(s, OP_CONVERT_S_TO_F, s->t_float, size);
		place = port_xmul(s, coord[k], size_f);
		if (texels)
			place = port_select(s, texels, coord[k], place);
		place = port_xsub(s, place, offset);
		low = port_ext1(s, GLSL_FLOOR, place);
		weight[k] = port_select(s, linear, port_xsub(s, place, low), zero);
		if (quick)
		{
			port_places_ids(s, low, size, size_f, wraps[k], x[k]);
			/* an image of fours holds the texel after the first place,
			   which on a wrapped axis is the second place's always. On a
			   clamped one the two places are the same texel where the
			   first is below 0 or at the last: the weight goes to 0 there,
			   so that the texel after is not weighed in (the texel plus 0
			   times a difference is the texel, as it is plus the weight
			   times no difference). Times 0, not 0: a weight that is no
			   number stays one, as it was */
			if (fours && !wraps[k])
				weight[k] = port_select(s, port_bool2(s, OP_OR, port_cmp(s, OP_FLESS, low, zero),
					port_cmp(s, OP_FGREATEREQUAL, low, port_xsub(s, size_f, port_f(s, 1.0f)))),
					port_xmul(s, weight[k], zero), weight[k]);
			continue;
		}
		first = port_whole(s, low);
		for (i = 0; i < 2; i++)
		{
			places[k][i] = i ? port_ibin(s, OP_IADD, first, port_i(s, 1)) : first;
			if (cube)
				x[k][i] = port_address_ids(f, 0, places[k][i], size, cube, &inside[k][i]);
		}
	}
	if (!cube && !quick)
		port_level_places_ids(f, stage, bases, sizes, places, x, inside, block);
	/* the flag and the divisors for a cube map's image too (a
	   texture's image of bytes may be one) */
	bytes = port_cmp(s, OP_FGREATER, port_uniform(f, at + 1, 3), half);
	divisor = port_uniform_vector(f, PORT_U_DIVISOR + (int)stage);
	if (!cube && !quick)
	{
		border = port_id(s);
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, border, port_uniform(f, at + 2, 0), port_uniform(f, at + 2, 1),
			port_uniform(f, at + 2, 2), port_uniform(f, at + 2, 3));
	}
	port_level_texels_ids(f, stage, cube, quick, image, layer, level, bytes, divisor, border, x, inside, texel, block);
	top = port_vbin(s, OP_FADD, texel[0][0],
		port_vscale(s, port_vbin(s, OP_FSUB, texel[0][1], texel[0][0]), weight[0]));
	bottom = port_vbin(s, OP_FADD, texel[1][0],
		port_vscale(s, port_vbin(s, OP_FSUB, texel[1][1], texel[1][0]), weight[0]));
	return port_vbin(s, OP_FADD, top, port_vscale(s, port_vbin(s, OP_FSUB, bottom, top), weight[1]));
}

/* port_sample3 on one level of a volume: u and v as
   port_level_ids takes them, w in fractions of the level's depth (level
   0's halved, one slice at least: the layers past it are not read); the
   eight texels around the place weighed in the software path's order
   (each slice's four, then the two slices), or the nearest one; the
   border colour where any of the three lands on the border. A volume is
   never a render target's own image (no image of bytes). */
static uint32_t port_level3_ids(struct port_fragment *f, DWORD stage, uint32_t image, uint32_t level, uint32_t u,
	uint32_t v, uint32_t w, uint32_t linear)
{
	struct port_spirv *s = &f->s;
	int at = PORT_U_TEXEL + 3 * (int)stage, k, i, j, n;
	uint32_t coord[3], size, weight[3], x[3][2], inside[3][2], slices[2], border;
	uint32_t zero = port_f(s, 0.0f), half = port_f(s, 0.5f), offset = port_select(s, linear, half, zero);
	uint32_t texels = port_cmp(s, OP_FGREATER, port_uniform(f, at + 1, 2), half);
	coord[0] = u;
	coord[1] = v;
	coord[2] = w;
	for (k = 0; k < 3; k++)
	{
		uint32_t whole = port_whole(s,
			k < 2 ? port_uniform(f, at, k) : port_uniform(f, PORT_U_DEPTH, (int)stage)), place, low, first;
		whole = port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, whole, level);
		size = port_iselect(s, port_bin(s, OP_SLESS, s->t_bool, whole, port_i(s, 1)), port_i(s, 1), whole);
		place = port_xmul(s, coord[k], port_un(s, OP_CONVERT_S_TO_F, s->t_float, size));
		if (k < 2)
			place = port_select(s, texels, coord[k], place);
		place = port_xsub(s, place, offset);
		low = port_ext1(s, GLSL_FLOOR, place);
		weight[k] = port_select(s, linear, port_xsub(s, place, low), zero);
		first = port_whole(s, low);
		for (i = 0; i < 2; i++)
			x[k][i] = port_address_ids(f, k < 2 ? port_uniform(f, at, 2 + k) : port_uniform(f, PORT_U_ADDRESS_W, (int)stage),
				i ? port_ibin(s, OP_IADD, first, port_i(s, 1)) : first, size, 0, &inside[k][i]);
	}
	border = port_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, border, port_uniform(f, at + 2, 0), port_uniform(f, at + 2, 1),
		port_uniform(f, at + 2, 2), port_uniform(f, at + 2, 3));
	for (n = 0; n < 2; n++)
	{
		uint32_t texel[2][2], top, bottom;
		for (j = 0; j < 2; j++)
			for (i = 0; i < 2; i++)
			{
				uint32_t place = port_id(s), fetched = port_id(s);
				PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_ivec3, place, x[0][i], x[1][j], x[2][n]);
				PORT_OP(s, &s->code, OP_IMAGE_FETCH, s->t_vec4, fetched, image, place, 2, level);     /* Lod */
				texel[j][i] = port_vselect(f, port_bool2(s, OP_AND, port_bool2(s, OP_AND, inside[0][i], inside[1][j]),
					inside[2][n]), fetched, border);
			}
		top = port_vbin(s, OP_FADD, texel[0][0],
			port_vscale(s, port_vbin(s, OP_FSUB, texel[0][1], texel[0][0]), weight[0]));
		bottom = port_vbin(s, OP_FADD, texel[1][0],
			port_vscale(s, port_vbin(s, OP_FSUB, texel[1][1], texel[1][0]), weight[0]));
		slices[n] = port_vbin(s, OP_FADD, top, port_vscale(s, port_vbin(s, OP_FSUB, bottom, top), weight[1]));
	}
	return port_vbin(s, OP_FADD, slices[0], port_vscale(s, port_vbin(s, OP_FSUB, slices[1], slices[0]), weight[2]));
}

/* port_sample_lod: a flat texture, or a cube map's face (its number a
   layer), at u, v through the stage's level of detail: 0 or below, the
   magnifying filter on level 0; above, the minifying filter on the level
   the whole part names (the last at most) and, with the linear mip
   filter, a part left over and a level after it, on that level too, the
   two weighed by the part. The second level is behind a branch, so a
   read of one level does none of it. The four parts. cube: 1 a cube map's
   face, 2 a volume at u, v and face, its third coordinate. */
static void port_read_ids(struct port_fragment *f, DWORD stage, int cube, uint32_t u, uint32_t v, uint32_t face,
	uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	int at = PORT_U_TEXEL + 3 * (int)stage, c;
	uint32_t zero = port_f(s, 0.0f), half = port_f(s, 0.5f);
	/* with one level and the same filter either way the level of
	   detail chooses nothing, so it is not worked out (what works it out is
	   left with no reader, and the host device's compiler drops it) */
	DWORD same = f->key->fixed[stage] & (PORT_FIXED_SET | PORT_FIXED_ONE_LEVEL);
	DWORD filters = f->key->fixed[stage] & (PORT_FIXED_MAG_LINEAR | PORT_FIXED_MIN_LINEAR);
	uint32_t lod = same == (PORT_FIXED_SET | PORT_FIXED_ONE_LEVEL) &&
		(!filters || filters == (PORT_FIXED_MAG_LINEAR | PORT_FIXED_MIN_LINEAR)) ? zero : f->lods[stage];
	int fours = (f->key->fixed[stage] & PORT_FIXED_FOURS) != 0;
	uint32_t image = port_un(s, OP_IMAGE_OF, (fours ? f->four_image_types : f->image_types)[cube != 0],
		port_load(s, (fours ? f->four_sampled_types : f->sampled_types)[cube != 0], f->samplers[stage]));
	uint32_t last = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 3);
	uint32_t mip_linear = port_cmp(s, OP_FGREATER, port_uniform(f, PORT_U_LOD + 2 * (int)stage + 1, 3), half);
	uint32_t minified = port_cmp(s, OP_FGREATER, lod, zero);
	uint32_t linear = port_cmp(s, OP_FGREATER,
		port_select(s, minified, port_uniform(f, at + 1, 1), port_uniform(f, at + 1, 0)), half);
	uint32_t whole = port_ext1(s, GLSL_FLOOR, lod), part = port_xsub(s, lod, whole);
	uint32_t number = port_select(s, minified, port_select(s, port_cmp(s, OP_FGREATER, whole, last), last, whole), zero);
	/* (the number is 0 or a whole one up to the last level) */
	uint32_t level = f->key->fixed[stage] & PORT_FIXED_SET ? port_small(s, number) : port_whole(s, number), layer = 0;
	uint32_t here = port_id(s), blend = port_id(s), joined = port_id(s), texel, next, weighed, weighs, result;
	uint32_t first_block, second_block;   /* where each level's read ends (port_level_ids) */
	part = port_select(s, port_bool2(s, OP_AND, port_bool2(s, OP_AND, minified, mip_linear),
		port_cmp(s, OP_FLESS, number, last)), part, zero);
	if (cube == 1)
		layer = port_whole(s, face);
	PORT_OP(s, &s->code, OP_BRANCH, here);
	PORT_OP(s, &s->code, OP_LABEL, here);
	first_block = here;
	texel = cube == 2 ? port_level3_ids(f, stage, image, level, u, v, face, linear) :
		port_level_ids(f, stage, cube, image, layer, level, u, v, linear, &first_block);
	weighs = port_cmp(s, OP_FGREATER, part, zero);
	PORT_OP(s, &s->code, OP_MERGE, joined, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, weighs, blend, joined);
	PORT_OP(s, &s->code, OP_LABEL, blend);
	second_block = blend;
	next = cube == 2 ? port_level3_ids(f, stage, image, port_ibin(s, OP_IADD, level, port_i(s, 1)), u, v, face, linear) :
		port_level_ids(f, stage, cube, image, layer, port_ibin(s, OP_IADD, level, port_i(s, 1)), u, v, linear,
			&second_block);
	weighed = port_vbin(s, OP_FADD, texel, port_vscale(s, port_vbin(s, OP_FSUB, next, texel), part));
	PORT_OP(s, &s->code, OP_BRANCH, joined);
	PORT_OP(s, &s->code, OP_LABEL, joined);
	result = port_id(s);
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
static void port_sample_spread_ids(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	/* a read's place along the step by the count of reads and its number:
	   its number from 1 over the count and one, less a half */
	static float const places[PORT_SPREAD_READS + 1][PORT_SPREAD_READS] = {
		{ 0.0f }, { 0.0f }, { -1.0f / 6.0f, 1.0f / 6.0f }, { -0.25f, 0.0f, 0.25f }, { -0.3f, -0.1f, 0.1f, 0.3f }
	};
	struct port_spirv *s = &f->s;
	DWORD most = PORT_FIXED_SPREAD_OF(f->key->fixed[stage]), k, i;
	uint32_t const (*point)[4] = (uint32_t const (*)[4])f->point[stage];
	uint32_t zero = port_f(s, 0.0f), one = port_f(s, 1.0f), half = port_f(s, 0.5f);
	uint32_t n0 = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 0), n1 = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 1);
	uint32_t ux = port_xmul(s, point[1][0], n0), vx = port_xmul(s, point[1][1], n1);
	uint32_t uy = port_xmul(s, point[2][0], n0), vy = port_xmul(s, point[2][1], n1);
	uint32_t a = port_xadd(s, port_xmul(s, ux, ux), port_xmul(s, vx, vx));
	uint32_t b = port_xadd(s, port_xmul(s, uy, uy), port_xmul(s, vy, vy));
	uint32_t across = port_cmp(s, OP_FGREATER, a, b);
	uint32_t rho = port_select(s, across, a, b), shorter = port_select(s, across, b, a), least, over = one, step[2];
	uint32_t several = port_cmp(s, OP_FGREATER, rho, one);
	uint32_t more[PORT_SPREAD_READS + 1];    /* whether the pixel takes so many reads at least */
	uint32_t joined[PORT_SPREAD_READS + 1], first[4], sum[PORT_SPREAD_READS + 1][4], ends[PORT_SPREAD_READS + 1], from;
	int c;
	for (k = 2; k <= most; k++)
		more[k] = port_bool2(s, OP_AND, several, port_cmp(s, OP_FGREATER, rho, port_xmul(s, port_f(s,
			(float)((k - 1) * (k - 1))), shorter)));
	least = port_xmul(s, rho, port_f(s, 1.0f / (float)(most * most)));
	least = port_select(s, port_cmp(s, OP_FGREATER, shorter, least), shorter, least);
	f->lods[stage] = port_stage_lod_ids(f, stage, least, port_xmul(s, half, port_log2_ids(s, least)));
	for (c = 0; c < 2; c++)
		step[c] = port_select(s, more[2], port_select(s, across, point[1][c], point[2][c]), zero);
	for (k = 2; k <= most; k++)
		over = port_select(s, more[k], port_f(s, 1.0f / (float)k), over);
	for (i = 0; i < most; i++)
	{
		uint32_t at = zero, texel[4];
		for (k = i ? i + 1 : 2; k <= most; k++)
			at = k == i + 1 ? port_f(s, places[k][i]) : port_select(s, more[k], port_f(s, places[k][i]), at);
		if (i)
		{
			uint32_t behind = port_id(s);
			/* (the block this branch ends, for the joining below) */
			from = port_id(s);
			PORT_OP(s, &s->code, OP_BRANCH, from);
			PORT_OP(s, &s->code, OP_LABEL, from);
			ends[i] = from;
			joined[i] = port_id(s);
			PORT_OP(s, &s->code, OP_MERGE, joined[i], 0);
			PORT_OP(s, &s->code, OP_BRANCH_IF, more[i + 1], behind, joined[i]);
			PORT_OP(s, &s->code, OP_LABEL, behind);
		}
		port_read_ids(f, stage, 0, port_xadd(s, u, port_xmul(s, step[0], at)), port_xadd(s, v, port_xmul(s, step[1], at)), 0, texel);
		for (c = 0; c < 4; c++)
			if (!i)
			{
				first[c] = texel[c];
				sum[0][c] = zero;
			}
			else
				sum[i][c] = port_xadd(s, sum[i - 1][c], port_xsub(s, texel[c], first[c]));
	}
	/* out again, the last read's branch first */
	for (i = most - 1; i > 0; i--)
	{
		from = port_id(s);
		PORT_OP(s, &s->code, OP_BRANCH, from);
		PORT_OP(s, &s->code, OP_LABEL, from);
		PORT_OP(s, &s->code, OP_BRANCH, joined[i]);
		PORT_OP(s, &s->code, OP_LABEL, joined[i]);
		for (c = 0; c < 4; c++)
		{
			uint32_t value = port_id(s);
			PORT_OP(s, &s->code, OP_PHI, s->t_float, value, sum[i][c], from, sum[i - 1][c], ends[i]);
			sum[i - 1][c] = value;
		}
	}
	for (c = 0; c < 4; c++)
		out[c] = port_xadd(s, first[c], port_xmul(s, sum[0][c], over));
}

/* a flat texture at u, v (in texels for a linear texture, else in
   fractions of its size) */
static void port_sample_flat_ids(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	if (PORT_FIXED_SPREAD_OF(f->key->fixed[stage]) > 1)
		port_sample_spread_ids(f, stage, u, v, out);
	else
		port_read_ids(f, stage, 0, u, v, 0, out);
}

/* a depth texture through the shadow compare (graphics_pixel.c's
   port_sample_shadow): at the first two coordinates over q (in texels for
   a linear map) through the stage's filters and address modes, as a flat
   texture of one level, each texel compared with the third coordinate
   over q before the filter weighs them */
static void port_sample_shadow_ids(struct port_fragment *f, DWORD stage, uint32_t const coord[4], uint32_t over,
	uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	f->shadow_function = f->key->shadow_functions[stage];
	f->shadow_reference = port_xmul(s, coord[2], over);
	port_sample_flat_ids(f, stage, port_xmul(s, coord[0], over), port_xmul(s, coord[1], over), out);
	f->shadow_function = 0;
}

/* ---- the colours and coordinates at a pixel, weighed as the software
   rasteriser weighs them (graphics_raster.c's port_raster_band), from the
   triangle's three corners read back from the corners' buffer; every
   step kept apart (NoContraction) and in the software path's order, so
   both paths give a pixel the same numbers ---- */

struct port_weighing;
static uint32_t port_corner_ids(struct port_fragment *f, struct port_weighing const *g, int corner, int field);

/* ---- whole numbers wider than 32 bits, in pairs of 32-bit integers:
   port_edge's products and differences (places in steps within the guard
   lines: below 2 to the 21 each, so the products and the edge below 2 to
   the 45) and their conversion to a float, rounded to the nearest (ties to
   even) as the software path's (float) of a long long is. Core SPIR-V
   only: no 64-bit integers or floats in the shaders, so any host device
   weighs the same way ---- */

struct port_wide
{
	uint32_t low, high;           /* the low and the high 32 bits (the high ones carry the sign) */
};

/* a times b, signed, to its whole 64 bits */
static struct port_wide port_wide_product(struct port_spirv *s, uint32_t a, uint32_t b)
{
	struct port_wide w;
	uint32_t pair = port_id(s);
	if (!s->t_int_pair)
	{
		s->t_int_pair = port_id(s);
		PORT_OP(s, &s->globals, OP_STRUCT, s->t_int_pair, s->t_int, s->t_int);
	}
	PORT_OP(s, &s->code, OP_SMUL_EXTENDED, s->t_int_pair, pair, a, b);
	w.low = port_id(s);
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, w.low, pair, 0);
	w.high = port_id(s);
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, w.high, pair, 1);
	return w;
}

/* a less b: the low words' difference, and the high words' less the
   borrow out of the low ones */
static struct port_wide port_wide_sub(struct port_spirv *s, struct port_wide a, struct port_wide b)
{
	struct port_wide w;
	uint32_t borrow = port_cmp(s, OP_ULESS, a.low, b.low);
	w.low = port_ibin(s, OP_ISUB, a.low, b.low);
	w.high = port_ibin(s, OP_ISUB, port_ibin(s, OP_ISUB, a.high, b.high),
		port_iselect(s, borrow, port_i(s, 1), port_i(s, 0)));
	return w;
}

/* port_edge: (bx - ax) * (py - ay) - (by - ay) * (px - ax), each place a
   32-bit integer in steps */
static struct port_wide port_edge_wide(struct port_spirv *s, uint32_t ax, uint32_t ay, uint32_t bx, uint32_t by,
	uint32_t px, uint32_t py)
{
	return port_wide_sub(s,
		port_wide_product(s, port_ibin(s, OP_ISUB, bx, ax), port_ibin(s, OP_ISUB, py, ay)),
		port_wide_product(s, port_ibin(s, OP_ISUB, by, ay), port_ibin(s, OP_ISUB, px, ax)));
}

/* a wide number to the nearest float, ties to even. The numbers given are port_edge's (the corners
   and the pixel within the guard lines, below 2 to the 20 in steps either way: an edge below 2 to
   the 43 either way), and any number below 2 to the 46 either way is A times 2 to the 22 plus B,
   where A is the number shifted down by 22 bits with its sign (the high word's low bits and the low
   word's top 10: below 2 to the 24 either way) and B the low word's low 22 bits (0 or more). A and
   B are floats exactly, A times 2 to the 22 too, so their one addition rounds the exact number
   once, to the nearest, ties to even; 0 as +0 */
static uint32_t port_wide_float(struct port_spirv *s, struct port_wide w)
{
	uint32_t a = port_ibin(s, OP_BITWISE_OR, port_ibin(s, OP_SHIFT_LEFT_LOGICAL, w.high, port_i(s, 10)),
		port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, w.low, port_i(s, 22)));
	uint32_t b = port_ibin(s, OP_BITWISE_AND, w.low, port_int(s, 0x3fffff));
	return port_xadd(s, port_xmul(s, port_un(s, OP_CONVERT_S_TO_F, s->t_float, a), port_f(s, 4194304.0f)),
		port_un(s, OP_CONVERT_S_TO_F, s->t_float, b));
}

struct port_weighing
{
	uint32_t base[3];             /* each corner's first vector of four floats */
	uint32_t through_w;           /* the triangle is weighed through 1/w */
	uint32_t dx01, dy01, dx20, dy20, inverse, across, down;   /* the planes' numbers */
	uint32_t share[3];            /* each corner's share through 1/w */
};

/* the corners' buffer read a vector of four floats at a time. A corner is a whole number of vectors
   (the backend puts each triangle on a whole triangle's step: three corners of
   PORT_PIXEL_CORNER_FLOATS, 32, then its record), so its field is part field % 4 of its vector
   field / 4. Each vector is read once in a block and kept (corner_vectors; port_weigh_ids keeps
   those read before its branch for both sides, and forgets those one side read before the other
   side) */
static uint32_t port_corner_vector_ids(struct port_fragment *f, struct port_weighing const *g, int corner, int vector)
{
	struct port_spirv *s = &f->s;
	uint32_t *kept = &f->corner_vectors[corner][vector];
	if (!*kept)
	{
		uint32_t pointer = port_id(s);
		PORT_OP(s, &s->code, OP_ACCESS, f->p_corner_vector, pointer, f->corners, port_i(s, 0),
			port_ibin(s, OP_IADD, g->base[corner], port_i(s, vector)));
		*kept = port_load(s, s->t_vec4, pointer);
	}
	return *kept;
}

/* a corner's float: its field (port_corner_vector_ids) */
static uint32_t port_corner_ids(struct port_fragment *f, struct port_weighing const *g, int corner, int field)
{
	return port_extract(&f->s, port_corner_vector_ids(f, g, corner, field / 4), field % 4);
}

/* one part at the pixel: on a triangle with one w, the part's plane
   (the first corner's value plus its changes across and down times the
   pixel's distance from that corner); through 1/w, the corners' values
   times their shares. Each is worked out on its own side of a branch on
   the triangle's flag, so a pixel works out only the one its triangle
   takes */
static uint32_t port_weigh_plane_ids(struct port_fragment *f, struct port_weighing const *g, int field)
{
	struct port_spirv *s = &f->s;
	uint32_t a[3], da01, da20, dadx, dady;
	int i;
	for (i = 0; i < 3; i++)
		a[i] = port_corner_ids(f, g, i, field);
	da01 = port_xsub(s, a[0], a[1]);
	da20 = port_xsub(s, a[2], a[0]);
	dadx = port_xmul(s, port_xsub(s, port_xmul(s, da01, g->dy20), port_xmul(s, g->dy01, da20)), g->inverse);
	dady = port_xmul(s, port_xsub(s, port_xmul(s, da20, g->dx01), port_xmul(s, g->dx20, da01)), g->inverse);
	return port_xadd(s, port_xadd(s, a[0], port_xmul(s, dadx, g->across)), port_xmul(s, dady, g->down));
}

static uint32_t port_weigh_shared_ids(struct port_fragment *f, struct port_weighing const *g, int field)
{
	struct port_spirv *s = &f->s;
	uint32_t a[3];
	int i;
	for (i = 0; i < 3; i++)
		a[i] = port_corner_ids(f, g, i, field);
	return port_xadd(s, port_xadd(s, port_xmul(s, a[0], g->share[0]), port_xmul(s, a[1], g->share[1])),
		port_xmul(s, a[2], g->share[2]));
}

/* the parts the weighing gives: the colour, the specular colour, the
   four stages' four coordinates, the fog factor (loaded[0] to [5], and
   [9]'s first) */
#define PORT_WEIGHED_PARTS 25

static int port_weighed_field(int k, int *row, int *part)
{
	if (k < 24)
	{
		*row = k / 4;
		*part = k % 4;
		return k < 4 ? PORT_PIXEL_CORNER_COLOR + k : k < 8 ? PORT_PIXEL_CORNER_SPECULAR + (k - 4) :
			PORT_PIXEL_CORNER_TEXTURE + (k - 8);
	}
	*row = 9;
	*part = 0;
	return PORT_PIXEL_CORNER_FOG;
}

/* the colour, the specular colour, the four texture coordinates and the fog factor at the pixel, in place
   of the host device's weighing of the inputs (loaded 0 to 5 and 9's first part). Where the triangle's first
   corner starts in the buffer (in floats) and whether it is weighed through 1/w come flat (input 8, its
   second and third parts). Through 1/w: the edges at the pixel in steps (exactly, in pairs of 32-bit
   integers), each to a float, times one over the area and the corner's 1/w, over their sum; with one w: the
   planes the software path works out per triangle, from the corners' places less a half. Each on its own side
   of a branch on the triangle's flag. Returns the label of the block the code goes on in. */
static uint32_t port_weigh_ids(struct port_fragment *f, uint32_t loaded[PORT_FRAGMENT_INPUTS][4], uint32_t frag_coord)
{
	struct port_spirv *s = &f->s;
	struct port_weighing g;
	uint32_t place = port_load(s, s->t_vec4, frag_coord), half = port_f(s, 0.5f), zero = port_f(s, 0.0f);
	uint32_t column = port_xsub(s, port_extract(s, place, 0), half), row = port_xsub(s, port_extract(s, place, 1), half);
	uint32_t x[3], y[3], fx[3], fy[3], corner_vectors = port_i(s, PORT_PIXEL_CORNER_FLOATS / 4);
	uint32_t before[3][PORT_PIXEL_CORNER_FLOATS / 4];
	uint32_t by_w = port_id(s), by_plane = port_id(s), merged = port_id(s);
	uint32_t shared[PORT_WEIGHED_PARTS], planed[PORT_WEIGHED_PARTS];
	int i, k;
	g.through_w = port_cmp(s, OP_FGREATER, loaded[8][2], half);
	/* the first corner's first vector: its first float's number (a
	   multiple of 4) over 4 */
	g.base[0] = port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, port_step_whole(s, loaded[8][1]), port_i(s, 2));
	g.base[1] = port_ibin(s, OP_IADD, g.base[0], corner_vectors);
	g.base[2] = port_ibin(s, OP_IADD, g.base[1], corner_vectors);
	memset(f->corner_vectors, 0, sizeof(f->corner_vectors));
	for (i = 0; i < 3; i++)
	{
		x[i] = port_corner_ids(f, &g, i, PORT_PIXEL_CORNER_X);
		y[i] = port_corner_ids(f, &g, i, PORT_PIXEL_CORNER_Y);
		fx[i] = port_xsub(s, x[i], half);
		fy[i] = port_xsub(s, y[i], half);
	}
	memcpy(before, f->corner_vectors, sizeof(before));
	PORT_OP(s, &s->code, OP_MERGE, merged, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, g.through_w, by_w, by_plane);
	/* the shares (through 1/w): corner k's share is the edge opposite it
	   (the edge from the corner after it to the one after that), its sign
	   turned for a triangle turned the other way, as port_raster_band's
	   order turns it */
	PORT_OP(s, &s->code, OP_LABEL, by_w);
	{
		uint32_t X[3], Y[3], P, Q, sum, over_area;
		struct port_wide E[3];
		/* the places in steps as integers: the corners' (whole steps, from
		   port_raster_snap, on a triangle weighed through 1/w) and the
		   pixel's centre (the whole pixel times the step) */
		for (i = 0; i < 3; i++)
		{
			X[i] = port_step_whole(s, x[i]);
			Y[i] = port_step_whole(s, y[i]);
		}
		P = port_ibin(s, OP_IMUL, port_small(s, column),
			port_int(s, PORT_RASTER_STEP));
		Q = port_ibin(s, OP_IMUL, port_small(s, row),
			port_int(s, PORT_RASTER_STEP));
		E[2] = port_edge_wide(s, X[0], Y[0], X[1], Y[1], P, Q);
		E[0] = port_edge_wide(s, X[1], Y[1], X[2], Y[2], P, Q);
		E[1] = port_edge_wide(s, X[2], Y[2], X[0], Y[0], P, Q);
		/* one over the area's size, as the software path works it out once a triangle, with the
		   area's sign, and each corner's one over w: the backend worked them out for the triangle
		   (the record's, flat, and the corner's). The edge turned with a triangle turned the other
		   way times one over the size is the edge times one over the size turned, as a float turned
		   is exact */
		over_area = loaded[8][3];
		for (i = 0; i < 3; i++)
		{
			uint32_t edge = port_wide_float(s, E[i]);
			uint32_t over_w = port_corner_ids(f, &g, i, PORT_PIXEL_CORNER_OVER_W);
			g.share[i] = port_xmul(s, port_xmul(s, edge, over_area), over_w);
		}
		sum = port_xadd(s, port_xadd(s, g.share[0], g.share[1]), g.share[2]);
		sum = port_select(s, port_cmp(s, OP_FGREATER, sum, zero), port_over(s, sum), zero);
		for (i = 0; i < 3; i++)
			g.share[i] = port_xmul(s, g.share[i], sum);
		for (k = 0; k < PORT_WEIGHED_PARTS; k++)
		{
			int r, c;
			shared[k] = port_weigh_shared_ids(f, &g, port_weighed_field(k, &r, &c));
		}
	}
	PORT_OP(s, &s->code, OP_BRANCH, merged);
	/* the planes (one w): the vectors read before the branch alone */
	memcpy(f->corner_vectors, before, sizeof(before));
	PORT_OP(s, &s->code, OP_LABEL, by_plane);
	g.dx01 = port_xsub(s, fx[0], fx[1]);
	g.dy01 = port_xsub(s, fy[0], fy[1]);
	g.dx20 = port_xsub(s, fx[2], fx[0]);
	g.dy20 = port_xsub(s, fy[2], fy[0]);
	/* (one over the planes' denominator, worked out by graphics_vulkan.c
	   once a triangle, as the software path has it) */
	g.inverse = loaded[8][3];
	g.across = port_xsub(s, column, fx[0]);
	g.down = port_xsub(s, row, fy[0]);
	for (k = 0; k < PORT_WEIGHED_PARTS; k++)
	{
		int r, c;
		planed[k] = port_weigh_plane_ids(f, &g, port_weighed_field(k, &r, &c));
	}
	PORT_OP(s, &s->code, OP_BRANCH, merged);
	PORT_OP(s, &s->code, OP_LABEL, merged);
	memset(f->corner_vectors, 0, sizeof(f->corner_vectors));
	for (k = 0; k < PORT_WEIGHED_PARTS; k++)
	{
		int r, c;
		uint32_t value = port_id(s);
		port_weighed_field(k, &r, &c);
		PORT_OP(s, &s->code, OP_PHI, s->t_float, value, shared[k], by_w, planed[k], by_plane);
		loaded[r][c] = value;
	}
	return merged;
}

/* a cube map at a direction (graphics_pixel.c's port_sample_cube): the
   face and the place on it, that layer read with its edges clamped; zero
   for a direction with no size */
static void port_sample_cube_ids(struct port_fragment *f, DWORD stage, uint32_t const direction[3], uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t coords[3], texel[4], valid;
	int c;
	port_lods_cube_place(s, direction, &coords[2], &coords[0], &coords[1], &valid);
	port_read_ids(f, stage, 1, coords[0], coords[1], coords[2], texel);
	for (c = 0; c < 4; c++)
		out[c] = port_select(s, valid, texel[c], port_f(s, 0.0f));
}

/* the level of detail of a read whose place is worked out at the pixel
   (graphics_pixel.c's port_lookup_lod) */
static uint32_t port_lookup_lod_ids(struct port_fragment *f, DWORD stage, DWORD mode,
	uint32_t const vectors[PORT_TEXTURE_STAGES][3])
{
	struct port_spirv *s = &f->s;
	uint32_t width = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 0);
	uint32_t height = port_uniform(f, PORT_U_LOD + 2 * (int)stage, 1);
	uint32_t rho;
	rho = port_lods_lookup_rho(s, stage, mode, (uint32_t const (*)[3][4])f->point, vectors, width, height);
	return port_stage_lod_ids(f, stage, rho, port_xmul(s, port_f(s, 0.5f), port_log2_ids(s, rho)));
}

/* a byte of a part (0 to 1), as graphics_pixel.c takes it: the part kept
   within 0 to 1, times 255, plus a half, rounded down */
static uint32_t port_byte_of(struct port_spirv *s, uint32_t value)
{
	return port_ext1(s, GLSL_FLOOR, port_xadd(s, port_xmul(s, port_clampf(s, value, 0.0f, 1.0f), port_f(s, 255.0f)),
		port_f(s, 0.5f)));
}

/* the vector a dot-product mode makes of a texel (graphics_pixel.c's
   port_dot_vector, mapping by mapping) */
static void port_dot_vector_ids(struct port_spirv *s, uint32_t const texel[4], DWORD mapping, uint32_t out[3])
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
			uint32_t byte = port_byte_of(s, texel[c]);
			if (mapping == 1)
				out[c] = port_over_ids(s, port_xsub(s, byte, port_f(s, 128.0f)), PORT_OVER_127);
			else
			{
				uint32_t high = port_cmp(s, OP_FGREATEREQUAL, byte, port_f(s, 128.0f));
				if (mapping == 2)
					out[c] = port_over_ids(s, port_select(s, high, port_xsub(s, byte, port_f(s, 255.5f)),
						port_xadd(s, byte, port_f(s, 0.5f))), PORT_OVER_127_5);
				else
					out[c] = port_over_ids(s, port_select(s, high, port_xsub(s, byte, port_f(s, 256.0f)), byte),
						PORT_OVER_127);
			}
		}
		return;
	}
	{
		uint32_t high = port_xadd(s, port_xmul(s, port_byte_of(s, texel[3]), port_f(s, 256.0f)), port_byte_of(s, texel[0]));
		uint32_t low = port_xadd(s, port_xmul(s, port_byte_of(s, texel[1]), port_f(s, 256.0f)), port_byte_of(s, texel[2]));
		if (mapping == 4)
		{
			out[0] = port_over_ids(s, high, PORT_OVER_65535);
			out[1] = port_over_ids(s, low, PORT_OVER_65535);
			out[2] = port_f(s, 1.0f);
			return;
		}
		out[0] = port_over_ids(s, port_select(s, port_cmp(s, OP_FGREATEREQUAL, high, port_f(s, 32768.0f)),
			port_xsub(s, high, port_f(s, 65536.0f)), high), PORT_OVER_32767);
		out[1] = port_over_ids(s, port_select(s, port_cmp(s, OP_FGREATEREQUAL, low, port_f(s, 32768.0f)),
			port_xsub(s, low, port_f(s, 65536.0f)), low), PORT_OVER_32767);
		{
			uint32_t rest = port_xsub(s, port_xsub(s, port_f(s, 1.0f), port_xmul(s, out[0], out[0])),
				port_xmul(s, out[1], out[1]));
			out[2] = port_select(s, port_cmp(s, OP_FGREATER, rest, port_f(s, 0.0f)), port_root(s, rest),
				port_f(s, 0.0f));
		}
	}
}

static uint32_t port_dot3(struct port_spirv *s, uint32_t const a[3], uint32_t const b[3])
{
	return port_xadd(s, port_xadd(s, port_xmul(s, a[0], b[0]), port_xmul(s, a[1], b[1])), port_xmul(s, a[2], b[2]));
}

/* an input's mapping (graphics_pixel.c's port_map) */
static uint32_t port_map_ids(struct port_spirv *s, uint32_t value, unsigned mapping)
{
	uint32_t c;
	switch (mapping & 7)
	{
	case 0: return port_clampf(s, value, 0.0f, 1.0f);
	case 1: return port_xsub(s, port_f(s, 1.0f), port_clampf(s, value, 0.0f, 1.0f));
	case 2: return port_xsub(s, port_xmul(s, port_f(s, 2.0f), port_clampf(s, value, 0.0f, 1.0f)), port_f(s, 1.0f));
	case 3: return port_xadd(s, port_xmul(s, port_f(s, -2.0f), port_clampf(s, value, 0.0f, 1.0f)), port_f(s, 1.0f));
	case 4: return port_xsub(s, port_clampf(s, value, 0.0f, 1.0f), port_f(s, 0.5f));
	case 5:
		c = port_clampf(s, value, 0.0f, 1.0f);
		return port_xadd(s, port_neg(s, c), port_f(s, 0.5f));
	case 6: return value;
	default: return port_neg(s, value);
	}
}

/* an output's scale and bias (port_scale), then kept within -1 to 1 */
static uint32_t port_scale_ids(struct port_spirv *s, uint32_t value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 1: value = port_xsub(s, value, port_f(s, 0.5f)); break;
	case 2: value = port_xmul(s, value, port_f(s, 2.0f)); break;
	case 3: value = port_xmul(s, port_xsub(s, value, port_f(s, 0.5f)), port_f(s, 2.0f)); break;
	case 4: value = port_xmul(s, value, port_f(s, 4.0f)); break;
	case 6: value = port_xmul(s, value, port_f(s, 0.5f)); break;
	default: break;
	}
	return port_clampf(s, value, -1.0f, 1.0f);
}

/* one input byte (port_input): three values for the colour half, one for
   the alpha half */
static void port_input_ids(struct port_fragment *f, unsigned byte, int alpha_portion, uint32_t out[3])
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, mapping = (byte >> 5) & 7;
	int i;
	if (alpha_portion)
	{
		out[0] = port_map_ids(&f->s, f->regs[reg][use_alpha ? 3 : 2], mapping);
		return;
	}
	for (i = 0; i < 3; i++)
		out[i] = port_map_ids(&f->s, f->regs[reg][use_alpha ? 3 : i], mapping);
}

/* one general combiner stage's half (port_combiner_half), into next */
static void port_half_ids(struct port_fragment *f, uint32_t next[16][4], DWORD inputs, DWORD outputs, int alpha_portion,
	int mux_msb)
{
	struct port_spirv *s = &f->s;
	int n = alpha_portion ? 1 : 3, i;
	uint32_t a[3], b[3], c[3], d[3], ab[3], cd[3], sum[3], choose = 0;
	unsigned ab_out = (outputs >> 4) & 15, cd_out = outputs & 15, sum_out = (outputs >> 8) & 15;
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = !alpha_portion && (outputs & 0x2000), cd_dot = !alpha_portion && (outputs & 0x1000);
	int mux = (outputs & 0x4000) != 0;
	port_input_ids(f, (inputs >> 24) & 0xff, alpha_portion, a);
	port_input_ids(f, (inputs >> 16) & 0xff, alpha_portion, b);
	port_input_ids(f, (inputs >> 8) & 0xff, alpha_portion, c);
	port_input_ids(f, inputs & 0xff, alpha_portion, d);
	if (ab_dot)
		ab[0] = ab[1] = ab[2] = port_dot3(s, a, b);
	else
		for (i = 0; i < n; i++)
			ab[i] = port_xmul(s, a[i], b[i]);
	if (cd_dot)
		cd[0] = cd[1] = cd[2] = port_dot3(s, c, d);
	else
		for (i = 0; i < n; i++)
			cd[i] = port_xmul(s, c[i], d[i]);
	if (mux)
	{
		/* R0's alpha as a byte (rounded to the nearest, as lrintf): its top
		   bit or its low bit */
		uint32_t byte = port_ext1(s, GLSL_ROUND_EVEN, port_xmul(s, port_clampf(s, f->regs[12][3], 0.0f, 1.0f),
			port_f(s, 255.0f)));
		if (mux_msb)
			choose = port_cmp(s, OP_FGREATEREQUAL, byte, port_f(s, 128.0f));
		else
		{
			uint32_t half = port_ext1(s, GLSL_FLOOR, port_xmul(s, byte, port_f(s, 0.5f)));
			choose = port_cmp(s, OP_FNOTEQUAL, port_xsub(s, byte, port_xmul(s, half, port_f(s, 2.0f))), port_f(s, 0.0f));
		}
	}
	for (i = 0; i < n; i++)
	{
		sum[i] = mux ? port_select(s, choose, cd[i], ab[i]) : port_xadd(s, ab[i], cd[i]);
		ab[i] = port_scale_ids(s, ab[i], mapping);
		cd[i] = port_scale_ids(s, cd[i], mapping);
		sum[i] = port_scale_ids(s, sum[i], mapping);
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
	if ((outputs & 0x80000) && ab_out)
		next[ab_out][3] = ab[2];
	if ((outputs & 0x40000) && cd_out)
		next[cd_out][3] = cd[2];
}

/* the most the final combiner's V1 + R0 comes to where the program does not hold it at 1 (flag
   0x80): 2, as in the software path (graphics.h) */
#ifdef port_depth_culled
#define PORT_FINAL_SUM_MOST 2.0f
#else
#define PORT_FINAL_SUM_MOST 1.0f
#endif

/* the final combiner's input (port_final_input) */
static void port_final_ids(struct port_fragment *f, unsigned byte, uint32_t const sum[3], uint32_t const ef[3],
	int alpha_portion, uint32_t out[3])
{
	struct port_spirv *s = &f->s;
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, invert = (byte >> 5) & 1;
	int i;
	for (i = 0; i < (alpha_portion ? 1 : 3); i++)
	{
		uint32_t value;
		if (reg == 14 && !alpha_portion)
			value = use_alpha ? port_f(s, 0.0f) : sum[i];
		else if (reg == 15 && !alpha_portion)
			value = use_alpha ? port_f(s, 0.0f) : ef[i];
		else if (alpha_portion)
			value = f->regs[reg][use_alpha ? 3 : 2];
		else
			value = f->regs[reg][use_alpha ? 3 : i];
		value = port_clampf(s, value, 0.0f, reg == 14 && !alpha_portion && !invert ? PORT_FINAL_SUM_MOST : 1.0f);
		out[i] = invert ? port_xsub(s, port_f(s, 1.0f), value) : value;
	}
}

/* the alpha test's compare (port_compare): 0 never, 1 always, else the
   condition's id */
static uint32_t port_compare_ids(struct port_spirv *s, DWORD function, uint32_t value, uint32_t reference, int *constant)
{
	*constant = -1;
	switch (function)
	{
	case 0x200: *constant = 0; return 0;
	case 0x201: return port_cmp(s, OP_FLESS, value, reference);
	case 0x202: return port_cmp(s, OP_FEQUAL, value, reference);
	case 0x203: return port_cmp(s, OP_FLESSEQUAL, value, reference);
	case 0x204: return port_cmp(s, OP_FGREATER, value, reference);
	case 0x205: return port_cmp(s, OP_FNOTEQUAL, value, reference);
	case 0x206: return port_cmp(s, OP_FGREATEREQUAL, value, reference);
	default: *constant = 1; return 0;
	}
}

/* a block that leaves the pixel out when the condition holds; returns
   the label of the block the code goes on in */
static uint32_t port_kill_if(struct port_spirv *s, uint32_t condition)
{
	uint32_t kill = port_id(s), go_on = port_id(s);
	PORT_OP(s, &s->code, OP_MERGE, go_on, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, condition, kill, go_on);
	PORT_OP(s, &s->code, OP_LABEL, kill);
	PORT_OP(s, &s->code, OP_KILL);
	PORT_OP(s, &s->code, OP_LABEL, go_on);
	return go_on;
}

/* ---- the blend (graphics_pixel.c's port_factor and port_pixel_finish,
   step for step, each step kept apart) ---- */

/* a blend factor's part c, from the source colour, the destination's and
   the blend colour */
static uint32_t port_factor_ids(struct port_spirv *s, DWORD factor, uint32_t const source[4], uint32_t const d[4],
	uint32_t const k[4], int c)
{
	uint32_t one = port_f(s, 1.0f), rest;
	switch (factor)
	{
	case 0: return port_f(s, 0.0f);
	case 1: return one;
	case 0x300: return source[c];
	case 0x301: return port_xsub(s, one, source[c]);
	case 0x302: return source[3];
	case 0x303: return port_xsub(s, one, source[3]);
	case 0x304: return d[3];
	case 0x305: return port_xsub(s, one, d[3]);
	case 0x306: return d[c];
	case 0x307: return port_xsub(s, one, d[c]);
	case 0x308:
		if (c == 3)
			return one;
		rest = port_xsub(s, one, d[3]);
		return port_select(s, port_cmp(s, OP_FLESS, source[3], rest), source[3], rest);
	case 0x8001: return k[c];
	case 0x8002: return port_xsub(s, one, k[c]);
	case 0x8003: return k[3];
	case 0x8004: return port_xsub(s, one, k[3]);
	default: return one;
	}
}

/* the pixel blended with the target's: the target's pixel read where this
   one lies (the input attachment), each part taken back to its byte and
   made the destination's part as port_word_color makes it (the byte over
   255), the two factors, then the operation, kept within 0 and 1 */
static void port_blend_ids(struct port_fragment *f, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	struct port_shader_key const *key = f->key;
	uint32_t image = port_load(s, f->t_subpass, f->target), pixel = port_id(s), origin = port_id(s);
	uint32_t source[4], d[4], k[4];
	int c;
	PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, f->t_ivec2, origin, port_i(s, 0), port_i(s, 0));
	PORT_OP(s, &s->code, OP_IMAGE_READ, s->t_vec4, pixel, image, origin);
	for (c = 0; c < 4; c++)
	{
		uint32_t byte = port_ext1(s, GLSL_FLOOR,
			port_xadd(s, port_xmul(s, port_extract(s, pixel, c), port_f(s, 255.0f)), port_f(s, 0.5f)));
		d[c] = port_over_ids(s, byte, PORT_OVER_255);
		k[c] = port_uniform(f, PORT_U_BLEND, c);
		source[c] = out[c];
	}
	for (c = 0; c < 4; c++)
	{
		uint32_t sf = port_factor_ids(s, key->blend_source, source, d, k, c);
		uint32_t df = port_factor_ids(s, key->blend_destination, source, d, k, c);
		uint32_t a = port_xmul(s, source[c], sf), b = port_xmul(s, d[c], df), v;
		switch (key->blend_operation)
		{
		case 0x8007: v = port_select(s, port_cmp(s, OP_FLESS, source[c], d[c]), source[c], d[c]); break;
		case 0x8008: v = port_select(s, port_cmp(s, OP_FGREATER, source[c], d[c]), source[c], d[c]); break;
		case 0x800a: v = port_xsub(s, a, b); break;
		case 0x800b: v = port_xsub(s, b, a); break;
		default: v = port_xadd(s, a, b); break;
		}
		out[c] = port_clampf(s, v, 0.0f, 1.0f);
	}
}

/* ---- the depth word and the early depth test ---- */

/* the kind of the host device's depth buffer (graphics.h): 1 a
   floating-point one, which holds a word as a fraction of 2 to the 24 */
static int port_shader_float_depth;

void port_shader_depth_float(int on)
{
	port_shader_float_depth = on != 0;
}

/* the pixel's depth word's 24 bits as graphics_raster.c takes them, as a
   float (a whole number from 0 to the largest, 16777215). On w (key->depth
   2): one over w from the triangle's depth plane at the pixel's column and
   row (the place less a half), summed as the software rasteriser sums it
   (port_triangle_depth_plane; each step kept as it is written, never joined
   into one: the NoContraction decoration), then w itself, the pixel left out
   beyond the depth clip planes, and the depth offset added where one is on;
   0 at or below 0, the largest at or past it, else w plus a half, then its
   whole part. On z (key->depth 1) from the triangle's plane
   (port_triangle_z_plane: the window z, with the depth offset where it is
   on; input 22, the place less a half from the planes' 7 and 8), at the
   pixel's column and row, summed as the software rasteriser sums it, then
   held at 0 and the largest and made the 24 bits as on w; no clip planes
   (the light passes' cut at the depth range was made on the triangles,
   graphics_target.c). These are the shader's first steps (the depth needs no
   colour), so that the early depth test can come before the colours. *block:
   the label of the block the code goes on in (after the clip planes' test on
   w) */
static uint32_t port_depth_whole_ids(struct port_fragment *f, uint32_t loaded[PORT_FRAGMENT_INPUTS][4],
	uint32_t frag_coord, uint32_t *block)
{
	struct port_spirv *s = &f->s;
	uint32_t zero = port_f(s, 0.0f), whole;
	uint32_t place = port_load(s, s->t_vec4, frag_coord);
	uint32_t column = port_xsub(s, port_extract(s, place, 0), port_f(s, 0.5f));
	uint32_t row = port_xsub(s, port_extract(s, place, 1), port_f(s, 0.5f));
	if (f->key->depth == 2)
	{
		uint32_t across = port_mul(s, loaded[7][1], port_sub(s, column, loaded[7][3]));
		uint32_t down = port_mul(s, loaded[7][2], port_sub(s, row, loaded[8][0]));
		uint32_t over = port_add(s, port_add(s, loaded[7][0], across), down);
		/* (exact: the depth word hangs on it, and the levels of detail go on
		   from it) */
		uint32_t w = port_select(s, port_cmp(s, OP_FGREATER, over, zero), f->w = port_over(s, over), zero);
		uint32_t inside = port_bin(s, OP_AND, s->t_bool, port_cmp(s, OP_FGREATEREQUAL, w, port_uniform(f, PORT_U_TESTS, 1)),
			port_cmp(s, OP_FLESSEQUAL, w, port_uniform(f, PORT_U_TESTS, 2)));
		uint32_t outside = port_id(s);
		PORT_OP(s, &s->code, OP_NOT, s->t_bool, outside, inside);
		*block = port_kill_if(s, outside);
		/* the depth offset on w (graphics_pixel.c: what is laid on a
		   surface), added to the pixel's w as the software rasteriser adds
		   it; 0 without one, and w plus 0 is w */
		w = port_xadd(s, w, port_uniform(f, PORT_U_TESTS, 3));
		whole = port_ext1(s, GLSL_FLOOR, port_xadd(s, w, port_f(s, 0.5f)));
		whole = port_select(s, port_cmp(s, OP_FGREATEREQUAL, w, port_f(s, 16777215.0f)), port_f(s, 16777215.0f),
			whole);
		whole = port_select(s, port_cmp(s, OP_FLESSEQUAL, w, zero), zero, whole);
	}
	else
	{
		uint32_t across = port_mul(s, loaded[22][1], port_sub(s, column, loaded[7][3]));
		uint32_t down = port_mul(s, loaded[22][2], port_sub(s, row, loaded[8][0]));
		uint32_t d = port_add(s, port_add(s, loaded[22][0], across), down);
		whole = port_ext1(s, GLSL_FLOOR, port_xadd(s, d, port_f(s, 0.5f)));
		whole = port_select(s, port_cmp(s, OP_FGREATEREQUAL, d, port_f(s, 16777215.0f)), port_f(s, 16777215.0f), whole);
		whole = port_select(s, port_cmp(s, OP_FLESSEQUAL, d, zero), zero, whole);
	}
	return whole;
}

/* the stipple pattern (key->stipple; the rule is in
   README.md: a pixel of the target at a column and a row has the word row
   modulo 32 of the pattern and in it the bit of column modulo 32, the
   highest bit the first column's; a pixel whose bit is 0 is not drawn).
   It is out before the depth and the stencil tests, so it writes nothing
   and counts for nothing: the shader leaves it out before its first other
   step, and as it can leave pixels out, the host device writes no depth
   and counts no sample before it. The rows come with each word's bits
   turned round, so a column's bit is its number. Returns the label of the
   block the code goes on in */
static uint32_t port_stipple_ids(struct port_fragment *f, uint32_t frag_coord)
{
	struct port_spirv *s = &f->s;
	uint32_t place = port_load(s, s->t_vec4, frag_coord), half = port_f(s, 0.5f), low = port_i(s, 31);
	uint32_t column = port_ibin(s, OP_BITWISE_AND, port_small(s, port_xsub(s, port_extract(s, place, 0), half)), low);
	uint32_t row = port_ibin(s, OP_BITWISE_AND, port_small(s, port_xsub(s, port_extract(s, place, 1), half)), low);
	uint32_t pointer = port_id(s), word;
	PORT_OP(s, &s->code, OP_ACCESS, f->p_uniform_int, pointer, f->uniform, port_i(s, 1),
		port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, row, port_i(s, 2)), port_ibin(s, OP_BITWISE_AND, row, port_i(s, 3)));
	word = port_load(s, s->t_int, pointer);
	return port_kill_if(s, port_bin(s, OP_IEQUAL, s->t_bool, port_ibin(s, OP_BITWISE_AND,
		port_ibin(s, OP_SHIFT_RIGHT_LOGICAL, word, column), port_i(s, 1)), port_i(s, 0)));
}

/* the early depth test (key->depth_read). The depth buffer's stored word at the pixel, read in the
   order the pixels are drawn (the input attachment of the depth part, binding 7: what the draw's earlier
   pixels there left), comes back as the fraction the buffer holds (graphics.h, PORT_DEPTH_STEP); times
   the number of steps in it and rounded to even it is the word within PORT_DEPTH_READ_MARGIN steps. The
   pixel is left out where its own word fails the draw's compare function against every word within the
   margin of that: the host device's test after the shader, on the exact words, then fails it too, so the
   same pixels are drawn as without the early test, and those it leaves out are spared the weighing, the
   texture reads and the combiners. A pixel within the margin goes on to the host device's test as
   before. Not equal has no early test (graphics_vulkan.c leaves depth_read 0 for it). Returns the label
   of the block the code goes on in */
static uint32_t port_depth_test_ids(struct port_fragment *f, uint32_t whole, uint32_t block)
{
	struct port_spirv *s = &f->s;
	uint32_t image = port_load(s, f->t_subpass, f->depth_target), pixel = port_id(s), origin = port_id(s);
	uint32_t stored, ahead, margin = port_f(s, (float)PORT_DEPTH_READ_MARGIN), fails;
	PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, f->t_ivec2, origin, port_i(s, 0), port_i(s, 0));
	PORT_OP(s, &s->code, OP_IMAGE_READ, s->t_vec4, pixel, image, origin);
	/* (a floating-point depth buffer holds the word times 2 to the -24) */
	stored = port_ext1(s, GLSL_ROUND_EVEN, port_xmul(s, port_extract(s, pixel, 0),
		port_f(s, port_shader_float_depth ? 16777216.0f : 16777215.0f)));
	/* how far the pixel's word lies behind the stored one (exact: two
	   whole numbers from 0 to the largest) */
	ahead = port_xsub(s, whole, stored);
	switch (f->key->depth_read)
	{
	case 0x201:   /* less: fails at or behind the stored word */
		fails = port_cmp(s, OP_FGREATEREQUAL, ahead, margin);
		break;
	case 0x202:   /* equal: fails anywhere else */
		fails = port_cmp(s, OP_FGREATER, port_ext1(s, GLSL_FABS, ahead), margin);
		break;
	case 0x203:   /* less or equal: fails behind it */
		fails = port_cmp(s, OP_FGREATER, ahead, margin);
		break;
	case 0x204:   /* greater: fails at or before it */
		fails = port_cmp(s, OP_FLESSEQUAL, ahead, port_f(s, -(float)PORT_DEPTH_READ_MARGIN));
		break;
	case 0x206:   /* greater or equal: fails before it */
		fails = port_cmp(s, OP_FLESS, ahead, port_f(s, -(float)PORT_DEPTH_READ_MARGIN));
		break;
	default:
		return block;
	}
	return port_kill_if(s, fails);
}

/* whether the host device's quotients are known to be the nearest ones
   (port_over): graphics_vulkan.c tells it once it has the device */
static int port_shader_divides;

void port_shader_divider(int exact)
{
	port_shader_divides = exact != 0;
}

/* HALO2_PORT_VULKAN_DIVISION, for tests: "reciprocal": every fragment
   shader's quotients are made as by a card's reciprocal (port_card_over);
   "reciprocal-some": those of the shapes with an alpha test alone, as two
   programs of one card may divide in two ways; "card": the device's own
   quotients, but in the exact steps a card gets also where the device is
   known to need none (port_over), as with the other two. Unset or
   anything else: as the device needs it */
static int port_division = -1;

static void port_division_of(struct port_shader_key const *key, struct port_spirv *s)
{
	if (port_division < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_DIVISION");
		port_division = !v ? 0 : !strcmp(v, "reciprocal") ? 1 : !strcmp(v, "reciprocal-some") ? 2 : !strcmp(v, "card") ? 3 : 0;
	}
	s->reciprocal = port_division == 1 || (port_division == 2 && key->alpha_function != 0);
	s->steps = port_division || !port_shader_divides;
}

/* ---- a fragment shader, part by part ---- */

/* The interface: the colour, the specular colour and four texture
   coordinates, the triangle's four levels of detail and its depth
   plane in two vectors (flat: one corner's, all three being the
   same), the fog factor, the planes of each coordinate over w (flat),
   the colour output, the fragment's place (its pixel), and with the
   depth on w (or on z from the plane) its depth.
   How many variables */
static int port_fragment_interface(struct port_fragment *f, uint32_t interface[PORT_FRAGMENT_INPUTS + 4])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	int n = 0, i;
	if (port_shader_few)
	{
		uint32_t p_in_int = port_id(s);
		PORT_OP(s, &s->globals, OP_POINTER, p_in_int, 1, s->t_int);           /* Input */
		f->number = port_variable(s, p_in_int, 1);
		PORT_OP(s, &s->notes, OP_DECORATE, f->number, 30, PORT_FEW_LOCATION);
		PORT_OP(s, &s->notes, OP_DECORATE, f->number, 14);                       /* Flat */
		interface[n++] = f->number;
	}
	for (i = 0; i < PORT_FRAGMENT_INPUTS; i++)
	{
		f->inputs[i] = 0;
		if (port_shader_few && ((i >= 6 && i <= 8) || i >= 10))
			continue;
		f->inputs[i] = port_variable(s, s->p_in_vec4, 1);
		PORT_OP(s, &s->notes, OP_DECORATE, f->inputs[i], 30, (uint32_t)i);
		if ((i >= 6 && i <= 8) || i >= 10)
			PORT_OP(s, &s->notes, OP_DECORATE, f->inputs[i], 14);                /* Flat */
		interface[n++] = f->inputs[i];
	}
	f->output = port_variable(s, s->p_out_vec4, 3);
	PORT_OP(s, &s->notes, OP_DECORATE, f->output, 30, 0);
	interface[n++] = f->output;
	f->frag_coord = port_variable(s, s->p_in_vec4, 1);
	PORT_OP(s, &s->notes, OP_DECORATE, f->frag_coord, 11, 15);                /* BuiltIn FragCoord */
	interface[n++] = f->frag_coord;
	if (key->depth)
	{
		f->depth_output = port_variable(s, s->p_out_float, 3);
		PORT_OP(s, &s->notes, OP_DECORATE, f->depth_output, 11, 22);          /* BuiltIn FragDepth */
		interface[n++] = f->depth_output;
	}
	return n;
}

/* the uniform buffer: a block of PORT_U_VECTORS vectors, set 0, binding 4 */
static void port_fragment_uniforms(struct port_fragment *f)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t t_struct, t_array, p_struct;
	t_array = port_id(s);
	PORT_OP(s, &s->globals, OP_ARRAY, t_array, s->t_vec4, port_int(s, PORT_U_VECTORS));
	t_struct = port_id(s);
	if (key->stipple)
	{
		/* and 8 vectors of whole numbers after them */
		uint32_t t_vector = port_id(s), t_rows = port_id(s);
		f->t_ivec4 = t_vector;
		PORT_OP(s, &s->globals, OP_VECTOR, t_vector, s->t_int, 4);
		PORT_OP(s, &s->globals, OP_ARRAY, t_rows, t_vector, port_i(s, 8));
		PORT_OP(s, &s->notes, OP_DECORATE, t_rows, 6, 16);                 /* ArrayStride 16 */
		PORT_OP(s, &s->globals, OP_STRUCT, t_struct, t_array, t_rows);
		PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_struct, 1, 35, 16 * PORT_U_STIPPLE);   /* Offset */
		f->p_uniform_int = port_id(s);
		PORT_OP(s, &s->globals, OP_POINTER, f->p_uniform_int, 2, s->t_int);
	}
	else
		PORT_OP(s, &s->globals, OP_STRUCT, t_struct, t_array);
	p_struct = port_id(s);
	PORT_OP(s, &s->globals, OP_POINTER, p_struct, 2, t_struct);
	f->uniform = port_variable(s, p_struct, 2);
	PORT_OP(s, &s->notes, OP_DECORATE, t_array, 6, 16);                     /* ArrayStride 16 */
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_struct, 0, 35, 0);         /* Offset 0 */
	PORT_OP(s, &s->notes, OP_DECORATE, t_struct, 2);                       /* Block */
	PORT_OP(s, &s->notes, OP_DECORATE, f->uniform, 34, 0);                 /* DescriptorSet 0 */
	PORT_OP(s, &s->notes, OP_DECORATE, f->uniform, 33, 4);                 /* Binding 4 */
}

/* the textures: a flat one (dimension 2D), or a cube map as its six
   faces in layers (dimension 2D, arrayed), sampled */
static void port_fragment_textures(struct port_fragment *f)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t t_image[2], p_sampled[2], p_four_sampled[2] = { 0, 0 };
	DWORD stage;
	int i;
	for (i = 0; i < 2; i++)
	{
		t_image[i] = port_id(s);
		PORT_OP(s, &s->globals, OP_IMAGE, t_image[i], s->t_float, 1u, 0, i ? 1u : 0u, 0, 1, 0);
		f->image_types[i] = t_image[i];
		f->sampled_types[i] = port_id(s);
		PORT_OP(s, &s->globals, OP_SAMPLED_IMAGE, f->sampled_types[i], t_image[i]);
		p_sampled[i] = port_id(s);
		PORT_OP(s, &s->globals, OP_POINTER, p_sampled[i], 0, f->sampled_types[i]);
	}
	/* and of images of fours, read as whole numbers */
	if ((key->fixed[0] | key->fixed[1] | key->fixed[2] | key->fixed[3]) & PORT_FIXED_FOURS)
	{
		if (!f->t_ivec4)
		{
			f->t_ivec4 = port_id(s);
			PORT_OP(s, &s->globals, OP_VECTOR, f->t_ivec4, s->t_int, 4);
		}
		for (i = 0; i < 2; i++)
		{
			f->four_image_types[i] = port_id(s);
			PORT_OP(s, &s->globals, OP_IMAGE, f->four_image_types[i], s->t_int, 1u, 0, i ? 1u : 0u, 0, 1, 0);
			f->four_sampled_types[i] = port_id(s);
			PORT_OP(s, &s->globals, OP_SAMPLED_IMAGE, f->four_sampled_types[i], f->four_image_types[i]);
			p_four_sampled[i] = port_id(s);
			PORT_OP(s, &s->globals, OP_POINTER, p_four_sampled[i], 0, f->four_sampled_types[i]);
		}
	}
	/* the texel reads' coordinates (two and three whole numbers), a
	   condition for each of four parts, and four halves and four 255s */
	f->t_ivec2 = port_id(s);
	PORT_OP(s, &s->globals, OP_VECTOR, f->t_ivec2, s->t_int, 2);
	f->t_ivec3 = port_id(s);
	PORT_OP(s, &s->globals, OP_VECTOR, f->t_ivec3, s->t_int, 3);
	f->t_bvec4 = port_id(s);
	PORT_OP(s, &s->globals, OP_VECTOR, f->t_bvec4, s->t_bool, 4);
	{
		uint32_t half = port_f(s, 0.5f);
		f->half4 = port_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, s->t_vec4, f->half4, half, half, half, half);
	}
	{
		uint32_t one = port_f(s, 1.0f), nought = port_f(s, 0.0f);
		f->one4 = port_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, s->t_vec4, f->one4, one, one, one, one);
		f->zero4 = port_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, s->t_vec4, f->zero4, nought, nought, nought, nought);
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD mode = key->modes[stage];
		/* a depth texture under mode 2 is a flat image */
		int cube = (mode == 2 && !key->shadow_functions[stage]) || mode == 3 || mode == 11 || mode == 12;
		if ((mode == 1 || mode == 2 || mode == 3 || mode == 6 || mode == 9 || mode == 11 || mode == 12) &&
			(key->reads & (1u << stage)))
		{
			f->samplers[stage] = port_variable(s, (key->fixed[stage] & PORT_FIXED_FOURS ? p_four_sampled : p_sampled)[cube], 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->samplers[stage], 34, 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->samplers[stage], 33, stage);
		}
	}
}

/* the corners' buffer: a block of vectors of four floats, read only, set 0, binding 5 */
static void port_fragment_corners(struct port_fragment *f)
{
	struct port_spirv *s = &f->s;
	uint32_t t_vectors = port_id(s), t_block = port_id(s), p_block = port_id(s);
	PORT_OP(s, &s->globals, OP_RUNTIME_ARRAY, t_vectors, s->t_vec4);
	PORT_OP(s, &s->notes, OP_DECORATE, t_vectors, 6, 16);              /* ArrayStride 16 */
	PORT_OP(s, &s->globals, OP_STRUCT, t_block, t_vectors);
	PORT_OP(s, &s->notes, OP_DECORATE, t_block, 3);                    /* BufferBlock */
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_block, 0, 35, 0);      /* Offset 0 */
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_block, 0, 24);         /* NonWritable */
	PORT_OP(s, &s->globals, OP_POINTER, p_block, 2, t_block);
	f->p_corner_vector = port_id(s);
	PORT_OP(s, &s->globals, OP_POINTER, f->p_corner_vector, 2, s->t_vec4);
	f->corners = port_variable(s, p_block, 2);
	PORT_OP(s, &s->notes, OP_DECORATE, f->corners, 34, 0);             /* DescriptorSet 0 */
	PORT_OP(s, &s->notes, OP_DECORATE, f->corners, 33, 5);             /* Binding 5 */
}

/* with key->blend, the target's colour image: an input attachment
   (dimension SubpassData, read without a sampler), set 0, binding 6,
   the first input attachment; with key->depth_read, the
   depth buffer's depth part: an input attachment of the same type,
   set 0, binding 7, the second input attachment */
static void port_fragment_targets(struct port_fragment *f)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	s->first_lane = key->first_lane;   /* input 8 read from the first lane */
	if (key->blend || key->depth_read)
	{
		uint32_t p_subpass = port_id(s);
		s->input_attachment = 1;
		f->t_subpass = port_id(s);
		PORT_OP(s, &s->globals, OP_IMAGE, f->t_subpass, s->t_float, 6u, 0, 0, 0, 2, 0);
		PORT_OP(s, &s->globals, OP_POINTER, p_subpass, 0, f->t_subpass);
		if (key->blend)
		{
			f->target = port_variable(s, p_subpass, 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->target, 34, 0);          /* DescriptorSet 0 */
			PORT_OP(s, &s->notes, OP_DECORATE, f->target, 33, 6);          /* Binding 6 */
			PORT_OP(s, &s->notes, OP_DECORATE, f->target, 43, 0);          /* InputAttachmentIndex 0 */
		}
		if (key->depth_read)
		{
			f->depth_target = port_variable(s, p_subpass, 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->depth_target, 34, 0);    /* DescriptorSet 0 */
			PORT_OP(s, &s->notes, OP_DECORATE, f->depth_target, 33, 7);    /* Binding 7 */
			PORT_OP(s, &s->notes, OP_DECORATE, f->depth_target, 43, 1);    /* InputAttachmentIndex 1 */
		}
	}
}

/* the inputs' numbers, each from its variable or from the triangle's record */
static void port_fragment_loads(struct port_fragment *f)
{
	struct port_spirv *s = &f->s;
	int i, c;
	if (f->number)
		f->number = port_load(s, s->t_int, f->number);
	for (i = 0; i < PORT_FRAGMENT_INPUTS; i++)
	{
		uint32_t vector;
		if (f->inputs[i])
			vector = port_load(s, s->t_vec4, f->inputs[i]);
		else
		{
			/* the flat row of the triangle's record (above port_shader_vertex) */
			int in_record, at = port_corner_row(i + 1, &in_record);
			uint32_t pointer = port_id(s);
			PORT_OP(s, &s->code, OP_ACCESS, f->p_corner_vector, pointer, f->corners, port_i(s, 0),
				port_bin(s, OP_IADD, s->t_int, f->number, port_i(s, at / 4)));
			vector = port_load(s, s->t_vec4, pointer);
		}
		/* with key->first_lane, the triangle's place in the
		   corners' buffer and its other flat numbers (input 8) as the
		   subgroup's first lane has them: the host device shades one
		   triangle's pixels at a time in a subgroup (llvmpipe), so every
		   lane holds the same, and the host device then reads the corners
		   once for all the lanes where it gathered them lane by lane */
		if (i == 8 && s->first_lane)
		{
			uint32_t first = port_id(s);
			PORT_OP(s, &s->code, OP_BROADCAST_FIRST, s->t_vec4, first, port_i(s, 3), vector);   /* Subgroup */
			vector = first;
		}
		for (c = 0; c < 4; c++)
			f->loaded[i][c] = port_extract(s, vector, c);
	}
}

/* each stage's level of detail. A flat texture read at the stage's own
   coordinates: the triangle's number, or where that is -1 (the
   corners' w differ) the one at the pixel (its column and row: the
   place less a half), worked out behind a branch that a triangle with
   one w never takes. A cube map or a dot-product read: at the pixel
   always, where the stage reads (below); here the coordinates it
   needs there and their changes, from the planes. ENTRY: the block the code is in. */
static void port_fragment_lods(struct port_fragment *f, uint32_t entry)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_f(s, 0.0f);
	int c;
	DWORD flat = 0, needs = key->program ? port_pixel_lookup_needs(key->modes, key->reads) : 0;
	uint32_t across = 0, down = 0, w = 0;
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		f->lods[stage] = f->loaded[6][stage];
		if (f->samplers[stage] && PORT_FIXED_SPREAD_OF(key->fixed[stage]) > 1)
			needs |= 1u << stage;    /* (its level goes with its reads: port_sample_spread_ids) */
		else if (f->samplers[stage] && !port_pixel_mode_looks_up(key->modes[stage]))
			flat |= 1u << stage;
	}
	if (flat || needs)
	{
		uint32_t place = port_load(s, s->t_vec4, f->frag_coord);
		across = port_xsub(s, port_xsub(s, port_extract(s, place, 0), port_f(s, 0.5f)), f->loaded[7][3]);
		down = port_xsub(s, port_xsub(s, port_extract(s, place, 1), port_f(s, 0.5f)), f->loaded[8][0]);
		/* (with the depth on w the depth word began with the same steps) */
		w = f->w ? f->w : port_over(s, port_xadd(s, port_xadd(s, f->loaded[7][0], port_xmul(s, f->loaded[7][1], across)),
			port_xmul(s, f->loaded[7][2], down)));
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
		uint32_t worked = port_id(s), joined = port_id(s), any = 0, at_pixel[PORT_TEXTURE_STAGES];
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (flat & (1u << stage))
			{
				uint32_t marked = port_cmp(s, OP_FLESS, f->loaded[6][stage], zero);
				any = any ? port_bool2(s, OP_OR, any, marked) : marked;
			}
		PORT_OP(s, &s->code, OP_MERGE, joined, 0);
		PORT_OP(s, &s->code, OP_BRANCH_IF, any, worked, joined);
		PORT_OP(s, &s->code, OP_LABEL, worked);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (flat & (1u << stage))
				at_pixel[stage] = port_pixel_lod_ids(f, stage, f->loaded, across, down, w);
		PORT_OP(s, &s->code, OP_BRANCH, joined);
		PORT_OP(s, &s->code, OP_LABEL, joined);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (flat & (1u << stage))
			{
				f->lods[stage] = port_id(s);
				PORT_OP(s, &s->code, OP_PHI, s->t_float, f->lods[stage], at_pixel[stage], worked, f->loaded[6][stage],
					entry);
			}
	}
}

/* a coordinate's q as its divisor: one over it, 1 where it is 0 */
static uint32_t port_fragment_over_q(struct port_spirv *s, uint32_t q)
{
	return port_over(s, port_select(s, port_cmp(s, OP_FNOTEQUAL, q, port_f(s, 0.0f)), q, port_f(s, 1.0f)));
}

/* a texture stage (port_pixel_shade): its texel into its register. dots and
   vectors: the dot products and the vectors of the stages so far */
static void port_fragment_stage(struct port_fragment *f, DWORD stage, uint32_t dots[PORT_TEXTURE_STAGES],
	uint32_t vectors[PORT_TEXTURE_STAGES][3])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_f(s, 0.0f);
	int c;
	uint32_t *t = f->regs[8 + stage], *coord = f->loaded[2 + stage];
	DWORD const mode = key->modes[stage];
	int const reads = (key->reads & (1u << stage)) != 0;
	switch (mode)
	{
	case 1:
		if (!reads)
			break;
	{
		/* a depth texture: the shadow compare */
		uint32_t over = port_fragment_over_q(s, coord[3]);
		if (key->shadow_functions[stage])
			port_sample_shadow_ids(f, stage, coord, over, t);
		else
			port_sample_flat_ids(f, stage, port_xmul(s, coord[0], over), port_xmul(s, coord[1], over), t);
		break;
	}
	case 2:
		if (reads)
		{
			/* a volume: the three coordinates over q; a
			   depth texture: the shadow compare, as the
			   game's light passes read their maps */
			uint32_t over = port_fragment_over_q(s, coord[3]);
			if (key->shadow_functions[stage])
				port_sample_shadow_ids(f, stage, coord, over, t);
			else
				port_read_ids(f, stage, 2, port_xmul(s, coord[0], over), port_xmul(s, coord[1], over),
					port_xmul(s, coord[2], over), t);
		}
		break;
	case 3:
		if (reads)
		{
			f->lods[stage] = port_lookup_lod_ids(f, stage, mode, (uint32_t const (*)[3])vectors);
			port_sample_cube_ids(f, stage, coord, t);
		}
		break;
	case 4:
		for (c = 0; c < 4; c++)
			t[c] = port_clampf(s, coord[c], 0.0f, 1.0f);
		break;
	case 6:
		/* the water (graphics_pixel.c's port_pixel_push): a flat texture at the stage's own
		   place over q, moved by the pair an earlier stage read (its blue the first, its
		   green the second) turned by the stage's four numbers */
		if (reads && stage)
		{
			uint32_t over = port_fragment_over_q(s, coord[3]);
			uint32_t const *pair = f->regs[8 + key->input_textures[stage]];
			uint32_t place[2];
			for (c = 0; c < 2; c++)
				place[c] = port_xadd(s, port_xmul(s, coord[c], over), port_xadd(s,
					port_xmul(s, port_uniform(f, PORT_U_PUSH + (int)stage, c), pair[2]),
					port_xmul(s, port_uniform(f, PORT_U_PUSH + (int)stage, 2 + c), pair[1])));
			port_sample_flat_ids(f, stage, place[0], place[1], t);
		}
		break;
	case 17: case 9: case 11: case 12:
	{
		uint32_t *vector = vectors[stage];
		port_dot_vector_ids(s, f->regs[8 + key->input_textures[stage]], key->dot_mappings[stage], vector);
		dots[stage] = port_dot3(s, coord, vector);
		if (!reads || mode == 17)
			break;
		if (mode == 9)
		{
			f->lods[stage] = port_lookup_lod_ids(f, stage, mode, (uint32_t const (*)[3])vectors);
			port_sample_flat_ids(f, stage, dots[1], dots[2], t);
		}
		else if (mode == 11)
		{
			uint32_t normal[3];
			vector = vectors[3];
			port_dot_vector_ids(s, f->regs[8 + key->input_textures[3]], key->dot_mappings[3], vector);
			normal[0] = dots[1];
			normal[1] = dots[2];
			normal[2] = port_dot3(s, f->loaded[5], vector);
			f->lods[stage] = port_lookup_lod_ids(f, stage, mode, (uint32_t const (*)[3])vectors);
			port_sample_cube_ids(f, stage, normal, t);
		}
		else if (mode == 12)
		{
			uint32_t normal[3], eye[3], reflection[3], length, along;
			normal[0] = dots[1];
			normal[1] = dots[2];
			normal[2] = dots[3];
			eye[0] = f->loaded[3][3];
			eye[1] = f->loaded[4][3];
			eye[2] = f->loaded[5][3];
			length = port_dot3(s, normal, normal);
			along = port_dot3(s, normal, eye);
			along = port_select(s, port_cmp(s, OP_FGREATER, length, zero),
				port_xmul(s, port_xmul(s, port_f(s, 2.0f), along), port_over(s, length)), zero);
			for (c = 0; c < 3; c++)
				reflection[c] = port_xsub(s, port_xmul(s, normal[c], along), eye[c]);
			f->lods[stage] = port_lookup_lod_ids(f, stage, mode, (uint32_t const (*)[3])vectors);
			port_sample_cube_ids(f, stage, reflection, t);
		}
		break;
	}
	default:
		break;
	}
}

/* the pixel program: the four texture stages, their alpha kill, then the
   combiners (port_fragment_combine) */
static void port_fragment_combine(struct port_fragment *f, uint32_t out[4]);
static void port_fragment_program(struct port_fragment *f, uint32_t out[4])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_f(s, 0.0f);
	uint32_t dots[PORT_TEXTURE_STAGES], vectors[PORT_TEXTURE_STAGES][3];
	DWORD stage;
	int i, c;
	for (i = 0; i < 16; i++)
		for (c = 0; c < 4; c++)
			f->regs[i][c] = zero;
	for (c = 0; c < 4; c++)
	{
		f->regs[4][c] = port_clampf(s, f->loaded[0][c], 0.0f, 1.0f);
		f->regs[5][c] = port_clampf(s, f->loaded[1][c], 0.0f, 1.0f);
		f->regs[3][c] = port_uniform(f, PORT_U_FOG, c);
	}
	/* with fog, the fog register's alpha is the fog factor weighed
	   across the triangle, within 0 to 1 (port_pixel_shade) */
	if (key->fog)
		f->regs[3][3] = port_clampf(s, f->loaded[9][0], 0.0f, 1.0f);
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
			port_kill_if(s, port_bool2(s, OP_AND, port_cmp(s, OP_FLESS, f->regs[8 + c][3], port_f(s, PORT_ALPHA_KILLED)),
				port_cmp(s, OP_FGREATEREQUAL, f->regs[8 + c][3], port_f(s, -PORT_ALPHA_KILLED))));
	/* R0 starts with stage 0's alpha */
	f->regs[12][3] = f->regs[8][3];
	port_fragment_combine(f, out);
}

/* the general combiners and the final one (port_combine) */
static void port_fragment_combine(struct port_fragment *f, uint32_t out[4])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_f(s, 0.0f);
	int c;
	DWORD stages = key->combiners & 0xff, k;
	int mux_msb = (key->combiners & 0x100) != 0;
	int unique_c0 = (key->combiners & 0x1000) != 0, unique_c1 = (key->combiners & 0x10000) != 0;
	uint32_t next[16][4], e[3], ff[3], ef[3], sum[3], a[3], b[3], cc[3], d[3], g[3];
	unsigned flags = key->final_efg & 0xff;
	if (stages > 8)
		stages = 8;
	for (k = 0; k < stages; k++)
	{
		for (c = 0; c < 4; c++)
		{
			f->regs[1][c] = port_uniform(f, PORT_U_C0 + (unique_c0 ? (int)k : 0), c);
			f->regs[2][c] = port_uniform(f, PORT_U_C1 + (unique_c1 ? (int)k : 0), c);
		}
		memcpy(next, f->regs, sizeof(next));
		port_half_ids(f, next, key->stage_rgb_in[k], key->stage_rgb_out[k], 0, mux_msb);
		port_half_ids(f, next, key->stage_alpha_in[k], key->stage_alpha_out[k], 1, mux_msb);
		memcpy(f->regs, next, sizeof(next));
	}
	for (c = 0; c < 4; c++)
	{
		f->regs[1][c] = port_uniform(f, PORT_U_FINAL, c);
		f->regs[2][c] = port_uniform(f, PORT_U_FINAL + 1, c);
	}
	for (c = 0; c < 3; c++)
		sum[c] = ef[c] = zero;
	port_final_ids(f, (key->final_efg >> 24) & 0xff, sum, ef, 0, e);
	port_final_ids(f, (key->final_efg >> 16) & 0xff, sum, ef, 0, ff);
	for (c = 0; c < 3; c++)
	{
		uint32_t v1 = port_clampf(s, f->regs[5][c], 0.0f, 1.0f), r0 = port_clampf(s, f->regs[12][c], 0.0f, 1.0f);
		if (flags & 0x40)
			v1 = port_xsub(s, port_f(s, 1.0f), v1);
		if (flags & 0x20)
			r0 = port_xsub(s, port_f(s, 1.0f), r0);
		sum[c] = port_xadd(s, v1, r0);
		if (flags & 0x80)
			sum[c] = port_clampf(s, sum[c], 0.0f, 1.0f);
		ef[c] = port_xmul(s, e[c], ff[c]);
	}
	port_final_ids(f, (key->final_abcd >> 24) & 0xff, sum, ef, 0, a);
	port_final_ids(f, (key->final_abcd >> 16) & 0xff, sum, ef, 0, b);
	port_final_ids(f, (key->final_abcd >> 8) & 0xff, sum, ef, 0, cc);
	port_final_ids(f, key->final_abcd & 0xff, sum, ef, 0, d);
	port_final_ids(f, (key->final_efg >> 8) & 0xff, sum, ef, 1, g);
	for (c = 0; c < 3; c++)
		out[c] = port_clampf(s, port_xadd(s, port_xadd(s, port_xmul(s, a[c], b[c]),
			port_xmul(s, port_xsub(s, port_f(s, 1.0f), a[c]), cc[c])), d[c]), 0.0f, 1.0f);
	out[3] = port_clampf(s, g[0], 0.0f, 1.0f);
}

/* the alpha test: the alpha as a byte (to the nearest, as lrintf)
   against the reference */
static void port_fragment_alpha_test(struct port_fragment *f, uint32_t alpha)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	int constant;
	uint32_t byte = port_ext1(s, GLSL_ROUND_EVEN, port_xmul(s, port_clampf(s, alpha, 0.0f, 1.0f), port_f(s, 255.0f)));
	uint32_t passes = port_compare_ids(s, key->alpha_function, byte, port_uniform(f, PORT_U_TESTS, 0), &constant);
	if (constant == 0)
	{
		PORT_OP(s, &s->code, OP_KILL);
		PORT_OP(s, &s->code, OP_LABEL, port_id(s));
	}
	else if (constant < 0)
	{
		uint32_t fails = port_id(s);
		PORT_OP(s, &s->code, OP_NOT, s->t_bool, fails, passes);
		port_kill_if(s, fails);
	}
}

uint32_t *port_shader_fragment(struct port_shader_key const *key, size_t *count)
{
	struct port_fragment fragment;
	struct port_fragment *f = &fragment;
	struct port_spirv *s = &f->s;
	uint32_t interface[PORT_FRAGMENT_INPUTS + 4], out[4], function, entry, whole = 0;
	int n, c;
	memset(f, 0, sizeof(*f));
	f->key = key;
	port_spirv_start(s);
	port_division_of(key, s);
	n = port_fragment_interface(f, interface);
	port_fragment_uniforms(f);
	port_fragment_textures(f);
	port_fragment_corners(f);
	port_fragment_targets(f);
	function = port_id(s);
	port_spirv_head(s, 4, function, interface, n);
	PORT_OP(s, &s->head, OP_MODE, function, 7);                            /* OriginUpperLeft */
	if (key->depth)
		PORT_OP(s, &s->head, OP_MODE, function, 12);                       /* DepthReplacing */
	PORT_OP(s, &s->code, OP_FUNCTION, s->t_void, function, 0, s->t_function);
	entry = port_id(s);
	PORT_OP(s, &s->code, OP_LABEL, entry);
	port_f(s, 0.0f);                 /* (every shader has it, before the numbers of its parts) */
	port_fragment_loads(f);
	/* the stipple pattern's holes before anything else */
	if (key->stipple)
		entry = port_stipple_ids(f, f->frag_coord);
	/* the depth word before anything else (with the depth on
	   w, the pixels beyond the depth clip planes left out there), and
	   with key->depth_read the early depth test, so a pixel the test
	   leaves out is spared the weighing and the texture reads */
	if (key->depth)
	{
		whole = port_depth_whole_ids(f, f->loaded, f->frag_coord, &entry);
		if (key->depth_read)
			entry = port_depth_test_ids(f, whole, entry);
	}
	entry = port_weigh_ids(f, f->loaded, f->frag_coord);   /* the block the code goes on in */
	port_fragment_lods(f, entry);
	if (key->program)
		port_fragment_program(f, out);
	else
		memcpy(out, f->loaded[0], sizeof(out));      /* the vertex colour */
	if (key->alpha_function)
		port_fragment_alpha_test(f, out[3]);
	/* the depth word (port_depth_whole_ids) as the fraction the depth buffer holds for it
	   (graphics.h, PORT_DEPTH_STEP), with no division, so that every card and every program writes
	   the float the clear and the copy from the memory write for that word: a floating-point buffer
	   the word times 2 to the -24; a 24-bit one the nearest float to the word over the largest,
	   which the card's own rounding to its 24 bits gives back as the word, for every one of them */
	if (key->depth)
	{
		uint32_t fraction = port_xmul(s, whole, port_f(s, PORT_DEPTH_STEP));
		if (!port_shader_float_depth)
			fraction = port_xadd(s, fraction, port_xmul(s, fraction, port_f(s, PORT_DEPTH_REST)));
		PORT_OP(s, &s->code, OP_STORE, f->depth_output, fraction);
	}
	/* the blend, with key->blend (after the alpha test, as
	   port_pixel_finish) */
	if (key->blend)
		port_blend_ids(f, out);
	/* less PORT_RASTER_NUDGE, as the software rasteriser's bytes */
	{
		uint32_t vector = port_id(s), nudge = port_f(s, PORT_RASTER_NUDGE);
		for (c = 0; c < 4; c++)
			out[c] = port_xsub(s, out[c], nudge);
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, vector, out[0], out[1], out[2], out[3]);
		PORT_OP(s, &s->code, OP_STORE, f->output, vector);
	}
	PORT_OP(s, &s->code, OP_RETURN);
	PORT_OP(s, &s->code, OP_FUNCTION_END);
	return port_spirv_finish(s, count);
}

/* the shape of a draw's pixel stage (graphics_vulkan.c keys its shaders
   on it) */
void port_shader_key_of(struct port_pixel_state const *state, struct port_shader_key *key)
{
	DWORD i;
	memset(key, 0, sizeof(*key));
	key->program = state->program;
	key->fog = state->program && state->fog;
	/* the depth on w or on z, worked out in the shader (on z from port_triangle_z_plane's plane,
	   with the depth offset where it is on): held at 0 and the largest as the software path holds
	   it, and the same 24 bits */
	key->depth = state->depth == 2 ? 2 : state->depth == 1 ? 1 : 0;
	key->alpha_function = state->alpha_test ? (state->alpha_function ? state->alpha_function : 0x207) : 0;
	if (state->alpha_test && key->alpha_function == 0x207)
		key->alpha_function = 0;
	if (!state->program)
		return;
	key->kill = state->kill;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		key->modes[i] = state->texture_modes[i];
		if (state->samplers[i].on)
			key->reads |= 1u << i;
		key->dot_mappings[i] = state->dot_mappings[i];
		key->input_textures[i] = state->input_textures[i];
		/* a depth texture through the shadow compare: modes 1
		   and 2 read it so (graphics_pixel.c's port_pixel_shade) */
		if (state->samplers[i].on && state->samplers[i].format == PORT_SHADOW_FORMAT &&
			(state->texture_modes[i] == 1 || state->texture_modes[i] == 2))
		{
			DWORD function = state->samplers[i].shadow_function;
			key->shadow_functions[i] = function >= 0x201 && function <= 0x207 ? function : 0x200;
		}
	}
	key->combiners = state->definition.PSCombinerCount;
	for (i = 0; i < 8 && i < (key->combiners & 0xff); i++)
	{
		key->stage_rgb_in[i] = state->definition.PSRGBInputs[i];
		key->stage_rgb_out[i] = state->definition.PSRGBOutputs[i];
		key->stage_alpha_in[i] = state->definition.PSAlphaInputs[i];
		key->stage_alpha_out[i] = state->definition.PSAlphaOutputs[i];
	}
	key->final_abcd = state->definition.PSFinalCombinerInputsABCD;
	key->final_efg = state->definition.PSFinalCombinerInputsEFG;
}
