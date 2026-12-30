/* port/graphics/graphics_shader_internal.h defines the shared tools that graphics_shader_*.c uses
   to build SPIR-V shaders. The software renderer also uses the combiner words
   and the indices of the level-of-detail settings.

   Start with struct port_spirv for the words, types and constants of a module. The operation codes
   and helpers below it describe individual instructions. A helper that computes a value writes its
   instruction into the module and returns the ID of the result.

   For the state shared by the parts of a fragment shader, start with struct port_fragment. */

#ifndef GRAPHICS_SHADER_INTERNAL_H
#define GRAPHICS_SHADER_INTERNAL_H

#include "graphics_shader.h"

struct port_words
{
	uint32_t *words;
	size_t count, room;
};

/* the small integer constants kept by value (the uniform block's
   vectors, PORT_U_VECTORS, are fewer) */
#define PORT_U_VECTORS_ROOM 64

/* A module fails if either constant table fills and it needs another distinct value. */
#define PORT_SHADER_FLOATS 176
#define PORT_SHADER_INTS 48

struct port_spirv
{
	struct port_words head, notes, globals, code;
	uint32_t next;                 /* the next id */
	int failed;
	/* ids made once */
	uint32_t glsl, t_void, t_function, t_float, t_vec2, t_vec3, t_vec4, t_bool, t_int;
	uint32_t p_in_vec4, p_out_vec4, p_out_float, p_uniform_vec4;
	/* constants: their bits and ids */
	uint32_t constant_bits[PORT_SHADER_FLOATS], constant_ids[PORT_SHADER_FLOATS];
	int constants;
	int simulate_rounding_error;   /* tests perturb division and square root when the input's low bit is set */
	int corrects_rounding;         /* port_inverse and port_root take the steps to correct the card's results */
	uint32_t int_ids[PORT_U_VECTORS_ROOM];
	/* other integer constants: their values and ids */
	uint32_t int_values[PORT_SHADER_INTS], int_value_ids[PORT_SHADER_INTS];
	int ints;
	uint32_t true_id;
	uint32_t t_int_pair;           /* a structure of two 32-bit integers (a wide product), made when first needed */
	uint32_t t_uint;               /* a 32-bit integer without a sign (port_shader_remainder), made when first needed */
	int input_attachment;          /* the module reads an input attachment (its capability) */
	int first_lane;                /* the module reads a value of its subgroup's first lane (SPIR-V
	                                  1.3 and its two capabilities) */
	int may_contract;              /* the lighter shader allows this for color and texture work */
	int relaxed;                   /* there: what is worked out now may be in half precision (colors) */
};

int port_words_more(struct port_spirv *s, struct port_words *w, size_t n);

static inline void port_words_put(struct port_spirv *s, struct port_words *w, uint32_t word)
{
	if (w->count == w->room && !port_words_more(s, w, 1))
		return;
	w->words[w->count++] = word;
}

/* an instruction: its operation and operands (the word count is put first).
   A level's shaders are some millions of words. Workers can keep writing
   them after the game stops waiting. */
static inline void port_words_op(struct port_spirv *s, struct port_words *w, uint32_t code, int n,
	uint32_t const *operands)
{
	uint32_t *to;
	int i;
	if (w->room - w->count < (size_t)n + 1 && !port_words_more(s, w, (size_t)n + 1))
		return;
	to = w->words + w->count;
	to[0] = ((uint32_t)(n + 1) << 16) | code;
	for (i = 0; i < n; i++)
		to[i + 1] = operands[i];
	w->count += (size_t)n + 1;
}

#define PORT_OP(s, w, code, ...) \
	do { uint32_t const port_operands_[] = { __VA_ARGS__ }; \
		port_words_op((s), (w), (code), (int)(sizeof(port_operands_) / sizeof(uint32_t)), port_operands_); } while (0)

static inline uint32_t port_new_id(struct port_spirv *s)
{
	return s->next++;
}

/* the specification's numbers for what the shaders use: operations, */
enum
{
	OP_EXT_IMPORT = 11, OP_EXT = 12, OP_MEMORY_MODEL = 14, OP_ENTRY = 15, OP_MODE = 16, OP_CAPABILITY = 17,
	/* types, constants, variables */
	OP_VOID = 19, OP_BOOL = 20, OP_INT = 21, OP_FLOAT = 22, OP_VECTOR = 23, OP_IMAGE = 25, OP_SAMPLED_IMAGE = 27,
	OP_ARRAY = 28, OP_RUNTIME_ARRAY = 29, OP_STRUCT = 30, OP_POINTER = 32, OP_FUNCTION_TYPE = 33, OP_TRUE = 41,
	OP_CONSTANT = 43, OP_CONSTANT_COMPOSITE = 44, OP_FUNCTION = 54, OP_FUNCTION_END = 56, OP_VARIABLE = 59, OP_LOAD = 61,
	OP_STORE = 62, OP_ACCESS = 65, OP_DECORATE = 71, OP_MEMBER_DECORATE = 72, OP_CONSTRUCT = 80, OP_EXTRACT = 81,
	/* images (SAMPLE: through the card's filter; SAMPLE_BY: with the place's changes across a pixel given) */
	OP_IMAGE_SAMPLE = 87, OP_IMAGE_SAMPLE_BY = 88, OP_IMAGE_FETCH = 95, OP_IMAGE_GATHER = 96, OP_IMAGE_READ = 98,
	OP_IMAGE_OF = 100, OP_CHANGE_X = 207, OP_CHANGE_Y = 208,
	/* conversions and arithmetic */
	OP_CONVERT_F_TO_S = 110, OP_CONVERT_S_TO_F = 111, OP_BITCAST = 124, OP_FNEGATE = 127, OP_IADD = 128, OP_FADD = 129, OP_ISUB = 130,
	OP_FSUB = 131, OP_IMUL = 132, OP_FMUL = 133, OP_SDIV = 135, OP_FDIV = 136, OP_UMOD = 137,
	OP_VECTOR_TIMES_SCALAR = 142, OP_SMUL_EXTENDED = 152,
	/* conditions and whole numbers' bits */
	OP_OR = 166, OP_AND = 167, OP_NOT = 168, OP_SELECT = 169, OP_IEQUAL = 170, OP_INOTEQUAL = 171, OP_UGREATER = 172,
	OP_UGREATEREQUAL = 174, OP_SGREATEREQUAL = 175, OP_ULESS = 176, OP_SLESS = 177, OP_ULESSEQUAL = 178, OP_FEQUAL = 180,
	OP_FNOTEQUAL = 182, OP_UNORDERED_NOTEQUAL = 183, OP_FLESS = 184, OP_FGREATER = 186, OP_FLESSEQUAL = 188,
	OP_FGREATEREQUAL = 190, OP_SHIFT_RIGHT_LOGICAL = 194, OP_SHIFT_RIGHT_ARITHMETIC = 195,
	OP_SHIFT_LEFT_LOGICAL = 196, OP_BITWISE_OR = 197, OP_BITWISE_XOR = 198, OP_BITWISE_AND = 199,
	/* the flow */
	OP_PHI = 245, OP_MERGE = 247, OP_LABEL = 248, OP_BRANCH = 249, OP_BRANCH_IF = 250, OP_KILL = 252, OP_RETURN = 253,
	OP_BROADCAST_FIRST = 338       /* a value of the subgroup's first lane */
};
/* the GLSL450 extended instructions, */
enum
{
	GLSL_ROUND_EVEN = 2, GLSL_FABS = 4, GLSL_FLOOR = 8, GLSL_SQRT = 31, GLSL_SCLAMP = 45, GLSL_NCLAMP = 81
};
/* what a decoration says, */
enum
{
	DECORATION_RELAXED_PRECISION = 0, DECORATION_BLOCK = 2, DECORATION_BUFFER_BLOCK = 3, DECORATION_ARRAY_STRIDE = 6,
	DECORATION_BUILT_IN = 11, DECORATION_NO_PERSPECTIVE = 13, DECORATION_FLAT = 14, DECORATION_INVARIANT = 18,
	DECORATION_NON_WRITABLE = 24, DECORATION_LOCATION = 30,
	DECORATION_BINDING = 33, DECORATION_SET = 34, DECORATION_OFFSET = 35, DECORATION_NO_CONTRACTION = 42,
	DECORATION_INPUT_ATTACHMENT = 43
};
/* the built-in variables, */
enum
{
	BUILT_IN_POSITION = 0, BUILT_IN_FRAG_COORD = 15, BUILT_IN_FRAG_DEPTH = 22, BUILT_IN_INVOCATION = 28,
	BUILT_IN_VERTEX_INDEX = 42
};
/* where a variable lies (RESOURCE: an image, bound to the set), and the kinds of shader */
enum { STORAGE_RESOURCE = 0, STORAGE_INPUT = 1, STORAGE_UNIFORM = 2, STORAGE_OUTPUT = 3, STORAGE_PUSH = 9 };
enum { SHADER_VERTEX = 0, SHADER_FRAGMENT = 4, SHADER_COMPUTE = 5 };

/* ---- a module, its constants and its variables (graphics_shader_spirv.c) ----

   port_spirv_start comes first. Set input_attachment and first_lane before port_spirv_head, which writes their
   capabilities. port_spirv_finish frees the module's buffers and returns the words for the caller to free, or NULL
   if the module failed or memory ran out.

   port_const_int and port_const_bits both give a 32-bit integer constant. Use port_const_int for small numbers. It
   finds 0 to PORT_U_VECTORS_ROOM - 1 without a search and hands all others to port_const_bits.

   port_discard_if leaves the pixel out where the condition holds. It returns the label of the block where the code
   goes on. */

void port_spirv_start(struct port_spirv *s);
uint32_t port_const_f(struct port_spirv *s, float value);
uint32_t port_const_int(struct port_spirv *s, int value);
uint32_t port_const_bits(struct port_spirv *s, uint32_t value);
uint32_t *port_spirv_finish(struct port_spirv *s, size_t *count);
void port_spirv_head(struct port_spirv *s, uint32_t model, uint32_t function, uint32_t const *interface, int n);
uint32_t port_discard_if(struct port_spirv *s, uint32_t condition);
void port_shader_set_division(struct port_shader_key const *key, struct port_spirv *s);

/* graphics_shader_fixed.c */
void port_shader_begin(struct port_spirv *s, uint32_t function);
uint32_t *port_shader_end(struct port_spirv *s, size_t *count);

/* ---- single steps ---- */

/* Allocate an ID for an instruction's result. When the lighter shader allows
   reduced precision for colors or texels, mark non-Boolean results so the
   card may use half precision. */
static inline uint32_t port_result(struct port_spirv *s, uint32_t type)
{
	uint32_t id = port_new_id(s);
	if (s->relaxed && type != s->t_bool)
		PORT_OP(s, &s->notes, OP_DECORATE, id, DECORATION_RELAXED_PRECISION);
	return id;
}

/* an operation of one operand */
static inline uint32_t port_unary(struct port_spirv *s, uint32_t code, uint32_t type, uint32_t a)
{
	uint32_t id = port_result(s, type);
	PORT_OP(s, &s->code, code, type, id, a);
	return id;
}

static inline uint32_t port_binary(struct port_spirv *s, uint32_t code, uint32_t type, uint32_t a, uint32_t b)
{
	uint32_t id = port_result(s, type);
	PORT_OP(s, &s->code, code, type, id, a, b);
	return id;
}

/* Mark a result so that no later step may be joined with it (decoration 42, NoContraction), and
   return its ID. The host device's compiler then does each multiply and add as written.
   Every floating-point sum, difference, product and quotient of the exact shaders is marked.
   Without the mark a compiler may take the combiners' A x B + (1 - A) x C in another order, and
   about one pixel in a million comes out a step from the software path's (combine_test.cpp).
   The lighter way leaves color and texture arithmetic unmarked. Its depth conversion uses the exact rules. */
static inline uint32_t port_uncontracted(struct port_spirv *s, uint32_t id)
{
	if (!s->may_contract)
		PORT_OP(s, &s->notes, OP_DECORATE, id, DECORATION_NO_CONTRACTION);
	return id;
}

static inline uint32_t port_add(struct port_spirv *s, uint32_t a,
	uint32_t b) { return port_uncontracted(s, port_binary(s, OP_FADD, s->t_float, a, b)); }
static inline uint32_t port_sub(struct port_spirv *s, uint32_t a,
	uint32_t b) { return port_uncontracted(s, port_binary(s, OP_FSUB, s->t_float, a, b)); }
static inline uint32_t port_mul(struct port_spirv *s, uint32_t a,
	uint32_t b) { return port_uncontracted(s, port_binary(s, OP_FMUL, s->t_float, a, b)); }

static inline uint32_t port_binary_bool(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b)
{
	return port_binary(s, code, s->t_bool, a, b);
}

static inline uint32_t port_relation(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b)
{
	return port_binary_bool(s, code, a, b);
}

static inline uint32_t port_negate(struct port_spirv *s, uint32_t a)
{
	return port_unary(s, OP_FNEGATE, s->t_float, a);
}

static inline uint32_t port_select(struct port_spirv *s, uint32_t condition, uint32_t a, uint32_t b)
{
	uint32_t id = port_result(s, s->t_float);
	PORT_OP(s, &s->code, OP_SELECT, s->t_float, id, condition, a, b);
	return id;
}

static inline uint32_t port_glsl1(struct port_spirv *s, uint32_t which, uint32_t a)
{
	uint32_t id = port_result(s, s->t_float);
	PORT_OP(s, &s->code, OP_EXT, s->t_float, id, s->glsl, which, a);
	return id;
}

static inline uint32_t port_glsl3(struct port_spirv *s, uint32_t which, uint32_t a, uint32_t b, uint32_t c)
{
	uint32_t id = port_result(s, s->t_float);
	PORT_OP(s, &s->code, OP_EXT, s->t_float, id, s->glsl, which, a, b, c);
	return id;
}

/* within low and high (a value below low gives low, above high gives high).
   NaN gives low here, where graphics_plan.h's port_clamp keeps it: the plain
   clamp leaves open which end it gives then, and a card may show a full
   channel where another shows a black one */
static inline uint32_t port_clamp_between(struct port_spirv *s, uint32_t a, float low, float high)
{
	return port_glsl3(s, GLSL_NCLAMP, a, port_const_f(s, low), port_const_f(s, high));
}

static inline uint32_t port_extract(struct port_spirv *s, uint32_t vector, int part)
{
	uint32_t id = port_result(s, s->t_float);
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_float, id, vector, (uint32_t)part);
	return id;
}

static inline uint32_t port_load(struct port_spirv *s, uint32_t type, uint32_t pointer)
{
	uint32_t id = port_new_id(s);
	PORT_OP(s, &s->code, OP_LOAD, type, id, pointer);
	return id;
}

/* a variable: its pointer type and storage class (in the declarations) */
static inline uint32_t port_declare(struct port_spirv *s, uint32_t pointer_type, uint32_t storage)
{
	uint32_t id = port_new_id(s);
	PORT_OP(s, &s->globals, OP_VARIABLE, pointer_type, id, storage);
	return id;
}

/* Mark the vertex position invariant so later passes cover the same pixels. */
static inline void port_shader_position(struct port_spirv *s, uint32_t position)
{
	PORT_OP(s, &s->notes, OP_DECORATE, position, DECORATION_BUILT_IN, BUILT_IN_POSITION);
	PORT_OP(s, &s->notes, OP_DECORATE, position, DECORATION_INVARIANT);
}

static inline uint32_t port_binary_int(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b)
{
	return port_binary(s, code, s->t_int, a, b);
}

static inline uint32_t port_select_int(struct port_spirv *s, uint32_t condition, uint32_t a, uint32_t b)
{
	uint32_t id = port_new_id(s);
	PORT_OP(s, &s->code, OP_SELECT, s->t_int, id, condition, a, b);
	return id;
}

/* the constant true, made once */
static inline uint32_t port_const_true(struct port_spirv *s)
{
	if (!s->true_id)
	{
		s->true_id = port_new_id(s);
		PORT_OP(s, &s->globals, OP_TRUE, s->t_bool, s->true_id);
	}
	return s->true_id;
}

static inline uint32_t port_not(struct port_spirv *s, uint32_t a)
{
	return port_unary(s, OP_NOT, s->t_bool, a);
}

/* an operation on the four parts of a texel at once, marked by port_uncontracted */
static inline uint32_t port_texel_binary(struct port_spirv *s, uint32_t code, uint32_t a, uint32_t b)
{
	return port_uncontracted(s, port_binary(s, code, s->t_vec4, a, b));
}

static inline uint32_t port_texel_scale(struct port_spirv *s, uint32_t vector, uint32_t scalar)
{
	return port_uncontracted(s, port_binary(s, OP_VECTOR_TIMES_SCALAR, s->t_vec4, vector, scalar));
}

/* ---- Arithmetic and conversion helpers (graphics_shader_spirv.c).
   The exact path uses these to match the processor's results. port_inverse and
   port_root correct the card's results when s->corrects_rounding is set. Otherwise they
   use the card's own division and square root.
   port_over_constant takes one of the PORT_OVER_ pairs (graphics_shader.h).
   port_to_whole returns the ID of a float truncated toward zero to an integer.
   The shader produces 0x80000000 for magnitudes of at least 2^31, infinities and NaNs.
   The other two take fewer steps and require whole floats.
   port_to_whole_small accepts values from 0 up to but excluding 2^23.
   port_to_whole_in_range accepts magnitudes below 2^31. ---- */

uint32_t port_inverse(struct port_spirv *s, uint32_t b);
uint32_t port_root(struct port_spirv *s, uint32_t x);
uint32_t port_over_constant(struct port_spirv *s, uint32_t k, float first, float rest);
uint32_t port_to_whole(struct port_spirv *s, uint32_t x);
uint32_t port_to_whole_small(struct port_spirv *s, uint32_t x);
uint32_t port_to_whole_in_range(struct port_spirv *s, uint32_t x);

/* ---- what the vertex shader passes to the fragment shader (graphics_shader_vertex.c) ---- */

/* The full vertex shader interface uses 24 rows from the corners' buffer
   (PORT_PIXEL_TRIANGLE_FLOATS in graphics_shader.h). Each row holds four floats.
   Row 0 supplies the position. Rows 1 through 23 correspond to fragment inputs
   0 through 22. With port_shader_few_outputs, the vertex shader skips the flat rows
   and passes the record's first vector index so the fragment shader can read them.

   Rows from the current corner:
    0       Position adjusted for the device's window coordinates (vulkan/pixel_draw.h).
    1-6     Color, specular color and four sets of texture coordinates.
   10       Fog factor, then 1/w or 1 for plane interpolation, then x and y as the software path uses them.

   Rows from the triangle's record are flat, so all three corners share their values:
    7       Level of detail for each of the four texture stages.
    8-9     Depth or 1/w plane, index of the triangle's first float in the buffer, flag for interpolation
            through 1/w, and reciprocal of the area or plane denominator.
   11-22    Planes of each texture coordinate divided by w, in port_lod_planes order.
            Only stages that need planes have their rows filled. If depth does not use w and any corner
            fails the positive w test, the planes use 1 in place of 1/w.
   23       Window z plane for depth on z, the first three numbers from port_triangle_z_plane. */
#define PORT_CORNER_VECTORS 24
/* The rows as the fragment shader's inputs, which leave out the place and so count from row 1.
   The 1/w plane occupies three components. Its origin follows across the row boundary. */
#define PORT_SHADER_LODS_INPUT 6
#define PORT_SHADER_W_INPUT 7
#define PORT_SHADER_ORIGIN_Y_INPUT 8
/* The first corner's offset and the interpolation parameters share the origin's y vector. */
#define PORT_SHADER_TRIANGLE_INPUT PORT_SHADER_ORIGIN_Y_INPUT
#define PORT_SHADER_FOG_INPUT 9
#define PORT_SHADER_LOD_PLANES_INPUT 10
#define PORT_SHADER_Z_INPUT 22
#define PORT_FLAT_ROW(r) (((r) >= 7 && (r) <= 9) || (r) >= 11)
/* what the fragment shader takes of them: all but the place */
#define PORT_FRAGMENT_INPUTS (PORT_CORNER_VECTORS - 1)

/* When the device has too few input components, the vertex shader uses the first flat input's
   location to pass the index of the triangle record's first vector in the corners' buffer. */
#define PORT_FEW_LOCATION 6

extern int port_shader_few_outputs;
int port_corner_row(int r);
uint32_t port_vertex_index(struct port_spirv *s);
uint32_t port_declare_corners(struct port_spirv *s, uint32_t type, uint32_t stride, uint32_t *pointer);

/* ---- a fragment shader as its parts are written ---- */

/* The two comparison codes below D3DCMP_EQUAL in the device's ordering. */
enum { PORT_SHADER_COMPARE_NEVER = 0x200, PORT_SHADER_COMPARE_LESS = 0x201 };

typedef char port_check_uniform_room[PORT_U_STIPPLE + PORT_U_STIPPLE_VECTORS <= PORT_U_VECTORS_ROOM ? 1 : -1];

struct port_fragment
{
	struct port_spirv s;
	struct port_shader_key const *key;
	uint32_t uniform;            /* the uniform buffer's variable */
	uint32_t w;                  /* with the depth on w, one over the plane of 1/w at the pixel (port_inverse) */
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
	/* the corners' buffer: the variable, a pointer to a vector of four floats
	   in it, and the corners' vectors available for reuse in the current block
	   (port_shader_corner_vector), 0 for one unavailable there */
	uint32_t corners, p_corner_vector;
	uint32_t corner_vectors[3][PORT_PIXEL_CORNER_FLOATS / 4];
	/* the target's color image as an input attachment (with key->blend):
	   the variable and its type */
	uint32_t target, t_subpass;
	/* the depth buffer's depth part as an input attachment (with
	   key->depth_read): the variable */
	uint32_t depth_target;
	uint32_t lods[PORT_TEXTURE_STAGES];   /* the level of detail of each stage's read */
	/* each stage's four coordinates at the pixel and their changes across
	   one pixel in x and in y, from the triangle's planes, for the stages
	   a cube map, dot product or read along a slant needs (port_pixel_lods_at's point) */
	uint32_t point[PORT_TEXTURE_STAGES][3][4];
	/* the pixel program's registers by their PORT_REG_ numbers (graphics_plan.h): the IDs of red, green, blue
	   and alpha */
	uint32_t regs[16][4];
	/* the lighter way's: the types of its cube and volume images (0: not
	   made), and whether its colors and its texels are good enough in half
	   precision */
	uint32_t light_types[3];
	int colors_relaxed, texels_relaxed;
	/* Coordinates for choosing a flat texture's mip level before water displaces
	   the sample. A zero first ID means to use the sampling coordinates. */
	uint32_t level_place[2];
	/* the variables of the interface: the vertex shader's outputs (0: read
	   from the corners' buffer or unused), the record's first vector index in place of the flat ones, the
	   color, the depth and the pixel's place; and the inputs' numbers */
	uint32_t inputs[PORT_FRAGMENT_INPUTS], number, output, depth_output, frag_coord;
	uint32_t loaded[PORT_FRAGMENT_INPUTS][4];
};

/* Read the current pixel from a color or depth input attachment at offset (0, 0). */
static inline __attribute__((always_inline)) uint32_t port_shader_attachment_pixel(struct port_fragment *f,
	uint32_t attachment)
{
	struct port_spirv *s = &f->s;
	uint32_t image = port_load(s, f->t_subpass, attachment), pixel = port_new_id(s), origin = port_new_id(s);
	PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, f->t_ivec2, origin, port_const_int(s, 0), port_const_int(s, 0));
	PORT_OP(s, &s->code, OP_IMAGE_READ, s->t_vec4, pixel, image, origin);
	return pixel;
}

/* a where the condition holds, else b, for four parts (version 1.0 wants
   a condition for each part) */
static inline uint32_t port_texel_select(struct port_fragment *f, uint32_t condition, uint32_t a, uint32_t b)
{
	struct port_spirv *s = &f->s;
	uint32_t conditions = port_new_id(s), id = port_new_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, f->t_bvec4, conditions, condition, condition, condition, condition);
	PORT_OP(s, &s->code, OP_SELECT, s->t_vec4, id, conditions, a, b);
	return id;
}

/* graphics_shader_fragment.c */
uint32_t port_uniform(struct port_fragment *f, int index, int part);
uint32_t port_uniform_vector(struct port_fragment *f, int index);
/* The eight values written by port_stage_lod_numbers occupy two uniform vectors per stage. */
enum
{
	PORT_LOD_U_SCALE, PORT_LOD_V_SCALE, PORT_LOD_BIAS, PORT_LOD_LAST,
	PORT_LOD_FIRST, PORT_LOD_MIP_READS, PORT_LOD_HELD, PORT_LOD_MIP_LINEAR, PORT_LOD_FIELDS
};

/* Read one level-of-detail setting, using the key when it fixes the value. */
static inline uint32_t port_shader_lod_number(struct port_fragment *f, DWORD stage, int field)
{
	return port_uniform(f, PORT_U_LOD + 2 * (int)stage + field / 4, field % 4);
}

uint32_t port_shader_color(struct port_spirv *s, uint32_t out[4]);
int port_fragment_outputs(struct port_fragment *f, uint32_t *interface);
void port_fragment_entry(struct port_fragment *f, uint32_t const *interface, int n, int depth_greater);
void port_fragment_offsets(struct port_fragment *f, uint32_t *across, uint32_t *down);
void port_fragment_uniforms(struct port_fragment *f);
void port_fragment_textures(struct port_fragment *f);
uint32_t port_shader_stipple(struct port_fragment *f, uint32_t frag_coord);
uint32_t port_shader_depth_fraction(struct port_spirv *s, uint32_t fraction);

/* graphics_shader_light.c: the lighter way's fragment shader, and its reads by the card's own filter */
uint32_t *port_light_fragment(struct port_shader_key const *key, size_t *count);
int port_light_filters(struct port_fragment const *f, DWORD stage);
uint32_t port_light_sampler(struct port_fragment *f, DWORD stage);
void port_light_sample(struct port_fragment *f, DWORD stage, uint32_t const coord[3], int wanted, uint32_t out[4]);
void port_light_flat(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4]);
void port_light_shadow(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4]);

/* graphics_shader_weigh.c */
uint32_t port_shader_weigh(struct port_fragment *f, uint32_t loaded[PORT_FRAGMENT_INPUTS][4], uint32_t frag_coord);

/* graphics_shader_lod.c (RHO: the squared change across a pixel in texels, adjusted for reads along a slant) */
uint32_t port_shader_dot3(struct port_spirv *s, uint32_t const a[3], uint32_t const b[3]);
uint32_t port_shader_lod_of(struct port_fragment *f, DWORD stage, uint32_t rho);
void port_shader_cube_place(struct port_spirv *s, uint32_t const direction[3], uint32_t place[3], uint32_t *valid);
uint32_t port_shader_lookup_lod(struct port_fragment *f, DWORD stage, DWORD mode,
	uint32_t const vectors[PORT_TEXTURE_STAGES][3]);
void port_fragment_lods(struct port_fragment *f, uint32_t entry);

/* graphics_shader_texture.c */
uint32_t port_shader_shadow_passes(struct port_fragment *f, uint32_t depth, int *always);
void port_shader_sample_lod(struct port_fragment *f, DWORD stage, int texture_kind, uint32_t u, uint32_t v,
	uint32_t face_or_w, uint32_t out[4]);
void port_shader_sample_flat(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4]);
void port_shader_sample_shadow(struct port_fragment *f, DWORD stage, uint32_t const coord[4], uint32_t over,
	uint32_t out[4]);
void port_shader_sample_cube(struct port_fragment *f, DWORD stage, uint32_t const direction[3], uint32_t out[4]);

/* The console's combiner words, shared by both software paths and the shader builder. */
#define PORT_AB_BLUE_TO_ALPHA 0x80000u
#define PORT_CD_BLUE_TO_ALPHA 0x40000u

/* Low byte of PSFinalCombinerInputsEFG. */
#define PORT_FINAL_INVERT_V1 0x40u
#define PORT_FINAL_INVERT_R0 0x20u
#define PORT_FINAL_CLAMP_SUM 0x80u

struct port_plan_outputs
{
	unsigned ab, cd, sum;
};

/* Decode the destinations of AB, CD and their sum or choice. Register zero discards the result. */
static inline __attribute__((always_inline)) struct port_plan_outputs port_plan_outputs_of(DWORD word)
{
	struct port_plan_outputs const out = { (word >> 4) & 15, word & 15, (word >> 8) & 15 };
	return out;
}

/* graphics_shader_combine.c */

/* Return the number of general combiner stages to process.
   The low byte gives the count. Limit it to the eight stages with register settings. */
static inline __attribute__((always_inline)) DWORD port_shader_stage_count(struct port_shader_key const *key)
{
	DWORD const count = key->combiners & 0xff;
	DWORD const room = sizeof(key->stage_rgb_in) / sizeof(key->stage_rgb_in[0]);
	return count < room ? count : room;
}

void port_shader_blend(struct port_fragment *f, uint32_t out[4]);
void port_fragment_program(struct port_fragment *f, uint32_t out[4]);
void port_fragment_alpha_test(struct port_fragment *f, uint32_t alpha);

#endif
