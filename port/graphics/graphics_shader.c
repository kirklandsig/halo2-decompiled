/* port/graphics/graphics_shader.c: the SPIR-V shaders of the Vulkan
   backend's pixel stage (no game name of its own), written as words by
   the port itself from the public SPIR-V specification (version 1.0, the
   Shader capability, the GLSL450 extended instructions every Vulkan
   device takes). The vertex shader passes a corner on; each fragment
   shader is made from one pixel program's shape (graphics_pixel.c reads
   the same words in software): its texture modes, the register
   combiners' inputs and outputs, the final combiner, the alpha test's
   compare function and the depth mode. The program's constants, the
   final combiner's, the fog colour, the textures' scales, the alpha
   test's reference and the depth clip planes are not part of the shape:
   they come from a uniform buffer per draw, so the game's materials share
   shaders.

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

struct port_spirv
{
	struct port_words head, notes, globals, code;
	uint32_t next;                 /* the next id */
	int failed;
	/* ids made once */
	uint32_t glsl, t_void, t_function, t_float, t_vec2, t_vec3, t_vec4, t_bool, t_int;
	uint32_t p_in_vec4, p_out_vec4, p_out_float, p_uniform_vec4, p_in_vec4_builtin;
	/* constants: their bits and ids */
	uint32_t constant_bits[160], constant_ids[160];
	int constants;
	uint32_t int_ids[40];
	/* other integer constants: their values and ids */
	uint32_t int_values[8], int_value_ids[8];
	int ints;
	uint32_t true_id;
};

static void port_put(struct port_spirv *s, struct port_words *w, uint32_t word)
{
	if (w->count == w->room)
	{
		size_t room = w->room ? 2 * w->room : 256;
		uint32_t *more = realloc(w->words, room * sizeof(uint32_t));
		if (!more)
		{
			s->failed = 1;
			return;
		}
		w->words = more;
		w->room = room;
	}
	w->words[w->count++] = word;
}

/* an instruction: its operation and operands (the word count is put first) */
static void port_op(struct port_spirv *s, struct port_words *w, uint32_t code, int n, uint32_t const *operands)
{
	int i;
	port_put(s, w, ((uint32_t)(n + 1) << 16) | code);
	for (i = 0; i < n; i++)
		port_put(s, w, operands[i]);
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
	OP_DECORATE = 71, OP_MEMBER_DECORATE = 72, OP_CONSTRUCT = 80, OP_EXTRACT = 81, OP_SAMPLE_LOD = 88,
	OP_CONVERT_S_TO_F = 111, OP_BITCAST = 124, OP_ISUB = 130, OP_SHIFT_RIGHT_LOGICAL = 194, OP_BITWISE_OR = 197,
	OP_BITWISE_AND = 199,
	OP_FNEGATE = 127, OP_FADD = 129, OP_FSUB = 131, OP_FMUL = 133, OP_FDIV = 136, OP_OR = 166, OP_AND = 167,
	OP_NOT = 168, OP_SELECT = 169, OP_FEQUAL = 180, OP_FNOTEQUAL = 182, OP_FLESS = 184, OP_FGREATER = 186,
	OP_FLESSEQUAL = 188, OP_FGREATEREQUAL = 190, OP_PHI = 245, OP_MERGE = 247, OP_LABEL = 248, OP_BRANCH = 249,
	OP_BRANCH_IF = 250, OP_KILL = 252, OP_RETURN = 253
};
/* the GLSL450 extended instructions used */
enum
{
	GLSL_ROUND_EVEN = 2, GLSL_FABS = 4, GLSL_FLOOR = 8, GLSL_SQRT = 31, GLSL_FMIN = 37, GLSL_FMAX = 40, GLSL_FCLAMP = 43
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

/* a 32-bit signed integer constant from 0 to 39 */
static uint32_t port_i(struct port_spirv *s, int value)
{
	if (!s->int_ids[value])
	{
		s->int_ids[value] = port_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT, s->t_int, s->int_ids[value], (uint32_t)value);
	}
	return s->int_ids[value];
}

/* any other 32-bit signed integer constant (made once; at most eight) */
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

static uint32_t port_add(struct port_spirv *s, uint32_t a, uint32_t b) { return port_bin(s, OP_FADD, s->t_float, a, b); }
static uint32_t port_sub(struct port_spirv *s, uint32_t a, uint32_t b) { return port_bin(s, OP_FSUB, s->t_float, a, b); }
static uint32_t port_mul(struct port_spirv *s, uint32_t a, uint32_t b) { return port_bin(s, OP_FMUL, s->t_float, a, b); }
static uint32_t port_div(struct port_spirv *s, uint32_t a, uint32_t b) { return port_bin(s, OP_FDIV, s->t_float, a, b); }
static uint32_t port_cmp(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b) { return port_bin(s, code, s->t_bool, a, b); }

/* a result no later step may be joined with (decoration 42,
   NoContraction): the host device's compiler then does each multiply and
   add as written */
static uint32_t port_exact(struct port_spirv *s, uint32_t id)
{
	PORT_OP(s, &s->notes, OP_DECORATE, id, 42);
	return id;
}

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

/* within low and high, as graphics_pixel.c's port_clamp (a value below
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
		words[1] = 0x00010000u;   /* version 1.0 */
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

/* input 0 the place (already given the way the device puts the window:
   graphics_vulkan.c), inputs 1 to 6 the colour, the specular colour and
   the four texture coordinates, input 7 the triangle's level of detail on
   the four stages and inputs 8 and 9 its depth plane or its plane of 1/w
   (the same at its three corners, and passed on flat), input 10 the fog
   factor in its first part, inputs 11 to 22 its planes of each coordinate
   over w on the four stages (flat; port_lod_planes's numbers in order),
   passed on as outputs 0 to 21 */
#define PORT_CORNER_VECTORS 23
/* what the fragment shader takes of them: all but the place */
#define PORT_FRAGMENT_INPUTS (PORT_CORNER_VECTORS - 1)
uint32_t *port_shader_vertex(size_t *count)
{
	struct port_spirv s;
	uint32_t inputs[PORT_CORNER_VECTORS], outputs[PORT_CORNER_VECTORS], interface[2 * PORT_CORNER_VECTORS], function, i;
	port_spirv_start(&s);
	for (i = 0; i < PORT_CORNER_VECTORS; i++)
	{
		inputs[i] = port_variable(&s, s.p_in_vec4, 1);
		outputs[i] = port_variable(&s, s.p_out_vec4, 3);
		interface[i] = inputs[i];
		interface[PORT_CORNER_VECTORS + i] = outputs[i];
		PORT_OP(&s, &s.notes, OP_DECORATE, inputs[i], 30, i);           /* Location */
		if (i == 0)
			PORT_OP(&s, &s.notes, OP_DECORATE, outputs[i], 11, 0);      /* BuiltIn Position */
		else
			PORT_OP(&s, &s.notes, OP_DECORATE, outputs[i], 30, i - 1);
		if ((i >= 7 && i <= 9) || i >= 11)
			PORT_OP(&s, &s.notes, OP_DECORATE, outputs[i], 14);         /* Flat */
	}
	function = port_id(&s);
	port_spirv_head(&s, 0, function, interface, 2 * PORT_CORNER_VECTORS);
	PORT_OP(&s, &s.code, OP_FUNCTION, s.t_void, function, 0, s.t_function);
	PORT_OP(&s, &s.code, OP_LABEL, port_id(&s));
	for (i = 0; i < PORT_CORNER_VECTORS; i++)
		PORT_OP(&s, &s.code, OP_STORE, outputs[i], port_load(&s, s.t_vec4, inputs[i]));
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
	PORT_U_SCALE = 19,       /* 2: the stages' coordinate scales, u and v two stages a vector */
	PORT_U_TESTS = 21,       /* the alpha test's reference (a byte), the depth clip planes */
	PORT_U_LOD = 22          /* 8: each stage's eight numbers for its level of detail (port_stage_lod_numbers) */
};

struct port_fragment
{
	struct port_spirv s;
	struct port_shader_key const *key;
	uint32_t uniform;            /* the uniform buffer's variable */
	uint32_t samplers[PORT_TEXTURE_STAGES];
	uint32_t sampled_types[2];   /* a flat texture's, a cube map's (six flat layers) */
	uint32_t lods[PORT_TEXTURE_STAGES];   /* the level of detail of each stage's read */
	/* each stage's four coordinates at the pixel and their changes across
	   one pixel in x and in y, from the triangle's planes, for the stages
	   a cube map or dot-product read needs (port_pixel_lods_at's point) */
	uint32_t point[PORT_TEXTURE_STAGES][3][4];
	uint32_t regs[16][4];
};

static uint32_t port_uniform(struct port_fragment *f, int index, int part)
{
	struct port_spirv *s = &f->s;
	uint32_t pointer = port_id(s), vector;
	PORT_OP(s, &s->code, OP_ACCESS, s->p_uniform_vec4, pointer, f->uniform, port_i(s, 0), port_i(s, index));
	vector = port_load(s, s->t_vec4, pointer);
	return port_extract(s, vector, part);
}

/* a texture read: a flat texture at two coordinates, or one face of a
   cube map at two coordinates and the face's number (a layer), at the
   read's level of detail on the stage (the image operand 2: an explicit
   level of detail), so the host device works out none of its own; the
   four parts */
static void port_sample_ids(struct port_fragment *f, DWORD stage, int cube, uint32_t const *coords, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t image = port_load(s, f->sampled_types[cube], f->samplers[stage]);
	uint32_t place = port_id(s), texel = port_id(s);
	int c;
	if (cube)
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec3, place, coords[0], coords[1], coords[2]);
	else
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec2, place, coords[0], coords[1]);
	PORT_OP(s, &s->code, OP_SAMPLE_LOD, s->t_vec4, texel, image, place, 2, f->lods[stage]);
	for (c = 0; c < 4; c++)
		out[c] = port_extract(s, texel, c);
}

/* a flat texture at u, v: times the stage's scale (one over the size for a
   linear texture, whose coordinates are in texels; 1 otherwise) */
static void port_sample_flat_ids(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t coords[2];
	coords[0] = port_mul(s, u, port_uniform(f, PORT_U_SCALE + (int)stage / 2, (int)(stage & 1) * 2));
	coords[1] = port_mul(s, v, port_uniform(f, PORT_U_SCALE + (int)stage / 2, (int)(stage & 1) * 2 + 1));
	port_sample_ids(f, stage, 0, coords, out);
}

/* ---- the level of detail at a pixel (graphics_pixel.c's
   port_pixel_lods_at, port_stage_lod and port_log2, step for step, each
   step kept apart) ---- */

static uint32_t port_xadd(struct port_spirv *s, uint32_t a, uint32_t b) { return port_exact(s, port_add(s, a, b)); }
static uint32_t port_xsub(struct port_spirv *s, uint32_t a, uint32_t b) { return port_exact(s, port_sub(s, a, b)); }
static uint32_t port_xmul(struct port_spirv *s, uint32_t a, uint32_t b) { return port_exact(s, port_mul(s, a, b)); }
static uint32_t port_xdiv(struct port_spirv *s, uint32_t a, uint32_t b) { return port_exact(s, port_div(s, a, b)); }

/* port_log2: the exponent from the bits, the rest from the series */
static uint32_t port_log2_ids(struct port_spirv *s, uint32_t x)
{
	uint32_t bits = port_un(s, OP_BITCAST, s->t_int, x);
	uint32_t exponent_bits = port_bin(s, OP_BITWISE_AND, s->t_int, port_bin(s, OP_SHIFT_RIGHT_LOGICAL, s->t_int, bits,
		port_int(s, 23)), port_int(s, 0xff));
	uint32_t exponent = port_un(s, OP_CONVERT_S_TO_F, s->t_float, port_bin(s, OP_ISUB, s->t_int, exponent_bits,
		port_int(s, 127)));
	uint32_t mantissa_bits = port_bin(s, OP_BITWISE_OR, s->t_int, port_bin(s, OP_BITWISE_AND, s->t_int, bits,
		port_int(s, 0x7fffff)), port_int(s, 0x3f800000));
	uint32_t m = port_un(s, OP_BITCAST, s->t_float, mantissa_bits);
	uint32_t one = port_f(s, 1.0f);
	uint32_t t = port_xdiv(s, port_xsub(s, m, one), port_xadd(s, m, one));
	uint32_t t2 = port_xmul(s, t, t);
	uint32_t p = port_f(s, PORT_LOG2_C9);
	p = port_xadd(s, port_xmul(s, p, t2), port_f(s, PORT_LOG2_C7));
	p = port_xadd(s, port_xmul(s, p, t2), port_f(s, PORT_LOG2_C5));
	p = port_xadd(s, port_xmul(s, p, t2), port_f(s, PORT_LOG2_C3));
	p = port_xadd(s, port_xmul(s, p, t2), one);
	return port_xadd(s, exponent, port_xmul(s, port_xmul(s, t, p), port_f(s, PORT_LOG2_SCALE)));
}

static uint32_t port_bool2(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b)
{
	return port_bin(s, code, s->t_bool, a, b);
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
	uint32_t across, uint32_t down, uint32_t q)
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
		uint32_t t = port_xdiv(s, p, q);
		change[k][0] = port_xdiv(s, port_xsub(s, px, port_xmul(s, t, loaded[7][1])), q);
		change[k][1] = port_xdiv(s, port_xsub(s, py, port_xmul(s, t, loaded[7][2])), q);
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
#define LOD_DIV(a, b) port_xdiv(s, (a), (b))
#define LOD_NEG(a) port_neg(s, (a))
#define LOD_ABS(a) port_ext1(s, GLSL_FABS, (a))
#define LOD_GT(a, b) port_cmp(s, OP_FGREATER, (a), (b))
#define LOD_GE(a, b) port_cmp(s, OP_FGREATEREQUAL, (a), (b))
#define LOD_AND(a, b) port_bool2(s, OP_AND, (a), (b))
#define LOD_SEL(condition, a, b) port_select(s, (condition), (a), (b))
#include "graphics_lod.h"

/* a cube map at a direction (graphics_pixel.c's port_sample_cube): the
   face and the place on it, that layer read with its edges clamped; zero
   for a direction with no size */
static void port_sample_cube_ids(struct port_fragment *f, DWORD stage, uint32_t const direction[3], uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t coords[3], texel[4], valid;
	int c;
	port_lods_cube_place(s, direction, &coords[2], &coords[0], &coords[1], &valid);
	port_sample_ids(f, stage, 1, coords, texel);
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
	uint32_t rho = port_lods_lookup_rho(s, stage, mode, (uint32_t const (*)[3][4])f->point, vectors, width, height);
	return port_stage_lod_ids(f, stage, rho, port_xmul(s, port_f(s, 0.5f), port_log2_ids(s, rho)));
}

/* a byte of a part (0 to 1), as graphics_pixel.c takes it: the part kept
   within 0 to 1, times 255, plus a half, rounded down */
static uint32_t port_byte_of(struct port_spirv *s, uint32_t value)
{
	return port_ext1(s, GLSL_FLOOR, port_add(s, port_mul(s, port_clampf(s, value, 0.0f, 1.0f), port_f(s, 255.0f)),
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
				out[c] = port_div(s, port_sub(s, byte, port_f(s, 128.0f)), port_f(s, 127.0f));
			else
			{
				uint32_t high = port_cmp(s, OP_FGREATEREQUAL, byte, port_f(s, 128.0f));
				if (mapping == 2)
					out[c] = port_select(s, high, port_div(s, port_sub(s, byte, port_f(s, 255.5f)), port_f(s, 127.5f)),
						port_div(s, port_add(s, byte, port_f(s, 0.5f)), port_f(s, 127.5f)));
				else
					out[c] = port_select(s, high, port_div(s, port_sub(s, byte, port_f(s, 256.0f)), port_f(s, 127.0f)),
						port_div(s, byte, port_f(s, 127.0f)));
			}
		}
		return;
	}
	{
		uint32_t high = port_add(s, port_mul(s, port_byte_of(s, texel[3]), port_f(s, 256.0f)), port_byte_of(s, texel[0]));
		uint32_t low = port_add(s, port_mul(s, port_byte_of(s, texel[1]), port_f(s, 256.0f)), port_byte_of(s, texel[2]));
		if (mapping == 4)
		{
			out[0] = port_div(s, high, port_f(s, 65535.0f));
			out[1] = port_div(s, low, port_f(s, 65535.0f));
			out[2] = port_f(s, 1.0f);
			return;
		}
		out[0] = port_div(s, port_select(s, port_cmp(s, OP_FGREATEREQUAL, high, port_f(s, 32768.0f)),
			port_sub(s, high, port_f(s, 65536.0f)), high), port_f(s, 32767.0f));
		out[1] = port_div(s, port_select(s, port_cmp(s, OP_FGREATEREQUAL, low, port_f(s, 32768.0f)),
			port_sub(s, low, port_f(s, 65536.0f)), low), port_f(s, 32767.0f));
		{
			uint32_t rest = port_sub(s, port_sub(s, port_f(s, 1.0f), port_mul(s, out[0], out[0])), port_mul(s, out[1], out[1]));
			out[2] = port_select(s, port_cmp(s, OP_FGREATER, rest, port_f(s, 0.0f)), port_ext1(s, GLSL_SQRT, rest),
				port_f(s, 0.0f));
		}
	}
}

static uint32_t port_dot3(struct port_spirv *s, uint32_t const a[3], uint32_t const b[3])
{
	return port_add(s, port_add(s, port_mul(s, a[0], b[0]), port_mul(s, a[1], b[1])), port_mul(s, a[2], b[2]));
}

/* an input's mapping (graphics_pixel.c's port_map) */
static uint32_t port_map_ids(struct port_spirv *s, uint32_t value, unsigned mapping)
{
	uint32_t c;
	switch (mapping & 7)
	{
	case 0: return port_clampf(s, value, 0.0f, 1.0f);
	case 1: return port_sub(s, port_f(s, 1.0f), port_clampf(s, value, 0.0f, 1.0f));
	case 2: return port_sub(s, port_mul(s, port_f(s, 2.0f), port_clampf(s, value, 0.0f, 1.0f)), port_f(s, 1.0f));
	case 3: return port_add(s, port_mul(s, port_f(s, -2.0f), port_clampf(s, value, 0.0f, 1.0f)), port_f(s, 1.0f));
	case 4: return port_sub(s, port_clampf(s, value, 0.0f, 1.0f), port_f(s, 0.5f));
	case 5:
		c = port_clampf(s, value, 0.0f, 1.0f);
		return port_add(s, port_neg(s, c), port_f(s, 0.5f));
	case 6: return value;
	default: return port_neg(s, value);
	}
}

/* an output's scale and bias (port_scale), then kept within -1 to 1 */
static uint32_t port_scale_ids(struct port_spirv *s, uint32_t value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 1: value = port_sub(s, value, port_f(s, 0.5f)); break;
	case 2: value = port_mul(s, value, port_f(s, 2.0f)); break;
	case 3: value = port_mul(s, port_sub(s, value, port_f(s, 0.5f)), port_f(s, 2.0f)); break;
	case 4: value = port_mul(s, value, port_f(s, 4.0f)); break;
	case 6: value = port_mul(s, value, port_f(s, 0.5f)); break;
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
			ab[i] = port_mul(s, a[i], b[i]);
	if (cd_dot)
		cd[0] = cd[1] = cd[2] = port_dot3(s, c, d);
	else
		for (i = 0; i < n; i++)
			cd[i] = port_mul(s, c[i], d[i]);
	if (mux)
	{
		/* R0's alpha as a byte (rounded to the nearest, as lrintf): its top
		   bit or its low bit */
		uint32_t byte = port_ext1(s, GLSL_ROUND_EVEN, port_mul(s, port_clampf(s, f->regs[12][3], 0.0f, 1.0f),
			port_f(s, 255.0f)));
		if (mux_msb)
			choose = port_cmp(s, OP_FGREATEREQUAL, byte, port_f(s, 128.0f));
		else
		{
			uint32_t half = port_ext1(s, GLSL_FLOOR, port_mul(s, byte, port_f(s, 0.5f)));
			choose = port_cmp(s, OP_FNOTEQUAL, port_sub(s, byte, port_mul(s, half, port_f(s, 2.0f))), port_f(s, 0.0f));
		}
	}
	for (i = 0; i < n; i++)
	{
		sum[i] = mux ? port_select(s, choose, cd[i], ab[i]) : port_add(s, ab[i], cd[i]);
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
	if ((outputs & 0x40000) && ab_out)
		next[ab_out][3] = ab[2];
	if ((outputs & 0x80000) && cd_out)
		next[cd_out][3] = cd[2];
}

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
		value = port_clampf(s, value, 0.0f, 1.0f);
		out[i] = invert ? port_sub(s, port_f(s, 1.0f), value) : value;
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

/* a block that leaves the pixel out when the condition holds */
static void port_kill_if(struct port_spirv *s, uint32_t condition)
{
	uint32_t kill = port_id(s), go_on = port_id(s);
	PORT_OP(s, &s->code, OP_MERGE, go_on, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, condition, kill, go_on);
	PORT_OP(s, &s->code, OP_LABEL, kill);
	PORT_OP(s, &s->code, OP_KILL);
	PORT_OP(s, &s->code, OP_LABEL, go_on);
}

uint32_t *port_shader_fragment(struct port_shader_key const *key, size_t *count)
{
	struct port_fragment fragment;
	struct port_fragment *f = &fragment;
	struct port_spirv *s = &f->s;
	uint32_t inputs[PORT_FRAGMENT_INPUTS], output, depth_output = 0, frag_coord, interface[PORT_FRAGMENT_INPUTS + 3];
	uint32_t loaded[PORT_FRAGMENT_INPUTS][4], t_struct, t_array, p_struct, t_image[2], p_sampled[2], function, entry;
	uint32_t out[4], zero;
	uint32_t dots[PORT_TEXTURE_STAGES], vectors[PORT_TEXTURE_STAGES][3];
	int n = 0, i, c;
	DWORD stage;
	memset(f, 0, sizeof(*f));
	f->key = key;
	port_spirv_start(s);
	/* the interface: the colour, the specular colour and four texture
	   coordinates, the triangle's four levels of detail and its depth
	   plane in two vectors (flat: one corner's, all three being the
	   same), the fog factor, the planes of each coordinate over w (flat),
	   the colour output, the fragment's place (its pixel), and with the
	   depth on w its depth */
	for (i = 0; i < PORT_FRAGMENT_INPUTS; i++)
	{
		inputs[i] = port_variable(s, s->p_in_vec4, 1);
		PORT_OP(s, &s->notes, OP_DECORATE, inputs[i], 30, (uint32_t)i);
		if ((i >= 6 && i <= 8) || i >= 10)
			PORT_OP(s, &s->notes, OP_DECORATE, inputs[i], 14);                /* Flat */
		interface[n++] = inputs[i];
	}
	output = port_variable(s, s->p_out_vec4, 3);
	PORT_OP(s, &s->notes, OP_DECORATE, output, 30, 0);
	interface[n++] = output;
	frag_coord = port_variable(s, s->p_in_vec4, 1);
	PORT_OP(s, &s->notes, OP_DECORATE, frag_coord, 11, 15);                /* BuiltIn FragCoord */
	interface[n++] = frag_coord;
	if (key->depth == 2)
	{
		depth_output = port_variable(s, s->p_out_float, 3);
		PORT_OP(s, &s->notes, OP_DECORATE, depth_output, 11, 22);          /* BuiltIn FragDepth */
		interface[n++] = depth_output;
	}
	/* the uniform buffer: a block of 32 vectors, set 0, binding 4 */
	t_array = port_id(s);
	PORT_OP(s, &s->globals, OP_ARRAY, t_array, s->t_vec4, port_i(s, 32));
	t_struct = port_id(s);
	PORT_OP(s, &s->globals, OP_STRUCT, t_struct, t_array);
	p_struct = port_id(s);
	PORT_OP(s, &s->globals, OP_POINTER, p_struct, 2, t_struct);
	f->uniform = port_variable(s, p_struct, 2);
	PORT_OP(s, &s->notes, OP_DECORATE, t_array, 6, 16);                     /* ArrayStride 16 */
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_struct, 0, 35, 0);         /* Offset 0 */
	PORT_OP(s, &s->notes, OP_DECORATE, t_struct, 2);                       /* Block */
	PORT_OP(s, &s->notes, OP_DECORATE, f->uniform, 34, 0);                 /* DescriptorSet 0 */
	PORT_OP(s, &s->notes, OP_DECORATE, f->uniform, 33, 4);                 /* Binding 4 */
	/* the textures: a flat one (dimension 2D), or a cube map as its six
	   faces in layers (dimension 2D, arrayed), sampled */
	for (i = 0; i < 2; i++)
	{
		t_image[i] = port_id(s);
		PORT_OP(s, &s->globals, OP_IMAGE, t_image[i], s->t_float, 1u, 0, i ? 1u : 0u, 0, 1, 0);
		f->sampled_types[i] = port_id(s);
		PORT_OP(s, &s->globals, OP_SAMPLED_IMAGE, f->sampled_types[i], t_image[i]);
		p_sampled[i] = port_id(s);
		PORT_OP(s, &s->globals, OP_POINTER, p_sampled[i], 0, f->sampled_types[i]);
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD mode = key->modes[stage];
		int cube = mode == 3 || mode == 11 || mode == 12;
		if ((mode == 1 || mode == 3 || mode == 9 || mode == 11 || mode == 12) && (key->reads & (1u << stage)))
		{
			f->samplers[stage] = port_variable(s, p_sampled[cube], 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->samplers[stage], 34, 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->samplers[stage], 33, stage);
		}
	}
	function = port_id(s);
	port_spirv_head(s, 4, function, interface, n);
	PORT_OP(s, &s->head, OP_MODE, function, 7);                            /* OriginUpperLeft */
	if (key->depth == 2)
		PORT_OP(s, &s->head, OP_MODE, function, 12);                       /* DepthReplacing */

	PORT_OP(s, &s->code, OP_FUNCTION, s->t_void, function, 0, s->t_function);
	entry = port_id(s);
	PORT_OP(s, &s->code, OP_LABEL, entry);
	zero = port_f(s, 0.0f);
	for (i = 0; i < PORT_FRAGMENT_INPUTS; i++)
	{
		uint32_t vector = port_load(s, s->t_vec4, inputs[i]);
		for (c = 0; c < 4; c++)
			loaded[i][c] = port_extract(s, vector, c);
	}
	/* each stage's level of detail. A flat texture read at the stage's own
	   coordinates: the triangle's number, or where that is -1 (the
	   corners' w differ) the one at the pixel (its column and row: the
	   place less a half), worked out behind a branch that a triangle with
	   one w never takes. A cube map or a dot-product read: at the pixel
	   always, where the stage reads (below); here the coordinates it
	   needs there and their changes, from the planes. */
	{
		DWORD flat = 0, needs = key->program ? port_pixel_lookup_needs(key->modes, key->reads) : 0;
		uint32_t across = 0, down = 0, q = 0;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			f->lods[stage] = loaded[6][stage];
			if (f->samplers[stage] && !port_pixel_mode_looks_up(key->modes[stage]))
				flat |= 1u << stage;
		}
		if (flat || needs)
		{
			uint32_t place = port_load(s, s->t_vec4, frag_coord);
			across = port_xsub(s, port_xsub(s, port_extract(s, place, 0), port_f(s, 0.5f)), loaded[7][3]);
			down = port_xsub(s, port_xsub(s, port_extract(s, place, 1), port_f(s, 0.5f)), loaded[8][0]);
			q = port_xadd(s, port_xadd(s, loaded[7][0], port_xmul(s, loaded[7][1], across)),
				port_xmul(s, loaded[7][2], down));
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
					plane[k] = loaded[10 + (at + k) / 4][(at + k) % 4];
				port_lods_value(s, plane, across, down, q, loaded[7][1], loaded[7][2], value);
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
					uint32_t marked = port_cmp(s, OP_FLESS, loaded[6][stage], zero);
					any = any ? port_bool2(s, OP_OR, any, marked) : marked;
				}
			PORT_OP(s, &s->code, OP_MERGE, joined, 0);
			PORT_OP(s, &s->code, OP_BRANCH_IF, any, worked, joined);
			PORT_OP(s, &s->code, OP_LABEL, worked);
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				if (flat & (1u << stage))
					at_pixel[stage] = port_pixel_lod_ids(f, stage, loaded, across, down, q);
			PORT_OP(s, &s->code, OP_BRANCH, joined);
			PORT_OP(s, &s->code, OP_LABEL, joined);
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				if (flat & (1u << stage))
				{
					f->lods[stage] = port_id(s);
					PORT_OP(s, &s->code, OP_PHI, s->t_float, f->lods[stage], at_pixel[stage], worked, loaded[6][stage],
						entry);
				}
		}
	}
	if (!key->program)
	{
		/* no program: the vertex colour */
		for (c = 0; c < 4; c++)
			out[c] = loaded[0][c];
	}
	else
	{
		for (i = 0; i < 16; i++)
			for (c = 0; c < 4; c++)
				f->regs[i][c] = zero;
		for (c = 0; c < 4; c++)
		{
			f->regs[4][c] = port_clampf(s, loaded[0][c], 0.0f, 1.0f);
			f->regs[5][c] = port_clampf(s, loaded[1][c], 0.0f, 1.0f);
			f->regs[3][c] = port_uniform(f, PORT_U_FOG, c);
		}
		/* with fog, the fog register's alpha is the fog factor weighed
		   across the triangle, within 0 to 1 (port_pixel_shade) */
		if (key->fog)
			f->regs[3][3] = port_clampf(s, loaded[9][0], 0.0f, 1.0f);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			dots[stage] = zero;
			for (c = 0; c < 3; c++)
				vectors[stage][c] = zero;
		}
		/* the texture stages (port_pixel_shade) */
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			uint32_t *t = f->regs[8 + stage], *coord = loaded[2 + stage];
			DWORD mode = key->modes[stage];
			int reads = (key->reads & (1u << stage)) != 0;
			switch (mode)
			{
			case 1:
				if (!reads)
					break;
			{
				uint32_t q = port_select(s, port_cmp(s, OP_FNOTEQUAL, coord[3], zero), coord[3], port_f(s, 1.0f));
				port_sample_flat_ids(f, stage, port_div(s, coord[0], q), port_div(s, coord[1], q), t);
				break;
			}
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
					normal[2] = port_dot3(s, loaded[5], vector);
					f->lods[stage] = port_lookup_lod_ids(f, stage, mode, (uint32_t const (*)[3])vectors);
					port_sample_cube_ids(f, stage, normal, t);
				}
				else if (mode == 12)
				{
					uint32_t normal[3], eye[3], reflection[3], length, along;
					normal[0] = dots[1];
					normal[1] = dots[2];
					normal[2] = dots[3];
					eye[0] = loaded[3][3];
					eye[1] = loaded[4][3];
					eye[2] = loaded[5][3];
					length = port_dot3(s, normal, normal);
					along = port_dot3(s, normal, eye);
					along = port_select(s, port_cmp(s, OP_FGREATER, length, zero),
						port_div(s, port_mul(s, port_f(s, 2.0f), along), length), zero);
					for (c = 0; c < 3; c++)
						reflection[c] = port_sub(s, port_mul(s, normal[c], along), eye[c]);
					f->lods[stage] = port_lookup_lod_ids(f, stage, mode, (uint32_t const (*)[3])vectors);
					port_sample_cube_ids(f, stage, reflection, t);
				}
				break;
			}
			default:
				break;
			}
		}
		/* R0 starts with stage 0's alpha */
		f->regs[12][3] = f->regs[8][3];
		/* the general combiners (port_combine) */
		{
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
					v1 = port_sub(s, port_f(s, 1.0f), v1);
				if (flags & 0x20)
					r0 = port_sub(s, port_f(s, 1.0f), r0);
				sum[c] = port_add(s, v1, r0);
				if (flags & 0x80)
					sum[c] = port_clampf(s, sum[c], 0.0f, 1.0f);
				ef[c] = port_mul(s, e[c], ff[c]);
			}
			port_final_ids(f, (key->final_abcd >> 24) & 0xff, sum, ef, 0, a);
			port_final_ids(f, (key->final_abcd >> 16) & 0xff, sum, ef, 0, b);
			port_final_ids(f, (key->final_abcd >> 8) & 0xff, sum, ef, 0, cc);
			port_final_ids(f, key->final_abcd & 0xff, sum, ef, 0, d);
			port_final_ids(f, (key->final_efg >> 8) & 0xff, sum, ef, 1, g);
			for (c = 0; c < 3; c++)
				out[c] = port_clampf(s, port_add(s, port_add(s, port_mul(s, a[c], b[c]),
					port_mul(s, port_sub(s, port_f(s, 1.0f), a[c]), cc[c])), d[c]), 0.0f, 1.0f);
			out[3] = port_clampf(s, g[0], 0.0f, 1.0f);
		}
	}
	/* the alpha test: the alpha as a byte (to the nearest, as lrintf)
	   against the reference */
	if (key->alpha_function)
	{
		int constant;
		uint32_t byte = port_ext1(s, GLSL_ROUND_EVEN, port_mul(s, port_clampf(s, out[3], 0.0f, 1.0f), port_f(s, 255.0f)));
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
	/* the depth on w: one over w from the triangle's depth plane at the
	   pixel's column and row (the place less a half), summed as the
	   software rasteriser sums it (port_triangle_depth_plane; each step
	   kept as it is written, never joined into one: the NoContraction
	   decoration), then w itself, left out beyond the depth clip planes,
	   in the depth word's 24-bit steps */
	if (key->depth == 2)
	{
		uint32_t place = port_load(s, s->t_vec4, frag_coord);
		uint32_t column = port_sub(s, port_extract(s, place, 0), port_f(s, 0.5f));
		uint32_t row = port_sub(s, port_extract(s, place, 1), port_f(s, 0.5f));
		uint32_t across = port_exact(s, port_mul(s, loaded[7][1], port_exact(s, port_sub(s, column, loaded[7][3]))));
		uint32_t down = port_exact(s, port_mul(s, loaded[7][2], port_exact(s, port_sub(s, row, loaded[8][0]))));
		uint32_t over = port_exact(s, port_add(s, port_exact(s, port_add(s, loaded[7][0], across)), down));
		uint32_t w = port_select(s, port_cmp(s, OP_FGREATER, over, zero), port_div(s, port_f(s, 1.0f), over), zero);
		uint32_t inside = port_bin(s, OP_AND, s->t_bool, port_cmp(s, OP_FGREATEREQUAL, w, port_uniform(f, PORT_U_TESTS, 1)),
			port_cmp(s, OP_FLESSEQUAL, w, port_uniform(f, PORT_U_TESTS, 2)));
		uint32_t outside = port_id(s);
		PORT_OP(s, &s->code, OP_NOT, s->t_bool, outside, inside);
		port_kill_if(s, outside);
		PORT_OP(s, &s->code, OP_STORE, depth_output,
			port_div(s, port_clampf(s, w, 0.0f, 16777215.0f), port_f(s, 16777215.0f)));
	}
	/* less PORT_RASTER_NUDGE, as the software rasteriser's bytes */
	{
		uint32_t vector = port_id(s), nudge = port_f(s, PORT_RASTER_NUDGE);
		for (c = 0; c < 4; c++)
			out[c] = port_sub(s, out[c], nudge);
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, vector, out[0], out[1], out[2], out[3]);
		PORT_OP(s, &s->code, OP_STORE, output, vector);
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
	key->depth = state->depth == 2 ? 2 : 0;
	key->alpha_function = state->alpha_test ? (state->alpha_function ? state->alpha_function : 0x207) : 0;
	if (state->alpha_test && key->alpha_function == 0x207)
		key->alpha_function = 0;
	if (!state->program)
		return;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		key->modes[i] = state->texture_modes[i];
		if (state->samplers[i].on)
			key->reads |= 1u << i;
		key->dot_mappings[i] = state->dot_mappings[i];
		key->input_textures[i] = state->input_textures[i];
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
